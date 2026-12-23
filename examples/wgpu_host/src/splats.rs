use crate::{feed::*, ffi::*, gpu::*};
use anyhow::{Result, ensure};
use glam::{DMat3, DQuat, Mat4, Vec3};
use std::{
    collections::HashMap,
    sync::{Arc, Weak},
};
use wgpu::{
    BindingResource, BindingResource::TextureView as Tex, Buffer, BufferBinding,
    BufferUsages as Usage, CommandEncoder, ComputePass, TextureView,
};

/// The attributes of one splat payload, borrowed from the runtime.
pub struct Splats {
    handle: Owned<x3d_splats>,
    data: x3d_splat_data,
}
// SAFETY: the handle is immutable and the library lets any thread view, cut or
// free it. Only one thread frees it, when the last Arc goes.
unsafe impl Send for Splats {}
unsafe impl Sync for Splats {}
impl Splats {
    pub fn read(s: &Session, id: u32) -> Result<Arc<Self>> {
        let handle = unsafe { out(|p| x3d_session_item_splats(s.raw, id, p))? };
        Self::from_handle(handle)
    }
    fn from_handle(handle: *mut x3d_splats) -> Result<Arc<Self>> {
        let handle = Owned(handle, x3d_splats_free);
        let data = unsafe { sized(|p, n| x3d_splats_view(handle.0, p, n))? };
        let s = Self { handle, data };
        let n = s.count();
        ensure!(
            n <= 1 << 24 && (0..=3).contains(&s.data.sh_degree),
            "invalid splat count or degree"
        );
        ensure!(
            s.positions().len() == n
                && s.scales().len() == n
                && s.rotations().len() == n
                && s.opacities().len() == n
                && s.sh().len() == 3 * n * s.coefficients(),
            "missing splat attributes"
        );
        Ok(Arc::new(s))
    }
    pub fn count(&self) -> usize {
        self.data.count
    }
    // RGB coefficients per splat.
    fn coefficients(&self) -> usize {
        (self.data.sh_degree as usize + 1).pow(2)
    }
    // SAFETY: the library keeps these arrays until the handle is freed.
    fn slice<T>(&self, p: *const f32, count: usize) -> &[T] {
        unsafe { slice(&self.handle, p.cast(), count) }
    }
    pub fn positions(&self) -> &[[f32; 3]] {
        self.slice(self.data.positions, self.count())
    }
    fn scales(&self) -> &[[f32; 3]] {
        self.slice(self.data.scales, self.count())
    }
    fn rotations(&self) -> &[[f32; 4]] {
        self.slice(self.data.rotations, self.count())
    }
    fn opacities(&self) -> &[f32] {
        self.slice(self.data.opacities, self.count())
    }
    fn sh(&self) -> &[f32] {
        self.slice(self.data.sh, 3 * self.count() * self.coefficients())
    }
}

/// Level of detail for the splats of a layer (ADR-0121).
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct Lod {
    /// Refine splats wider than this many pixels.
    pub pixels: f64,
    /// Most splats per layer.
    pub budget: u32,
}
/// What a cut depends on besides the placements.
#[derive(Clone, Copy, PartialEq)]
pub(crate) struct LodView {
    pub lod: Lod,
    pub view: Mat4,
    pub projection: Mat4,
    pub size: [u32; 2],
}
impl LodView {
    fn options(&self) -> x3d_splat_lod {
        x3d_splat_lod {
            struct_size: size_of::<x3d_splat_lod>() as _,
            budget: self.lod.budget,
            pixels: self.lod.pixels,
            view: self.view.to_cols_array(),
            projection: self.projection.to_cols_array(),
            width: self.size[0],
            height: self.size[1],
        }
    }
    // The runtime's merged splats, one set per placement.
    fn cut(&self, items: &[Placed]) -> Result<Vec<Arc<Splats>>> {
        let sources: Vec<_> = items.iter().map(|(_, s)| s.handle.0.cast_const()).collect();
        let worlds: Vec<_> = items.iter().map(|(m, _)| m.to_cols_array()).collect();
        let lod = self.options();
        let mut cut = vec![std::ptr::null_mut(); items.len()];
        check(unsafe {
            x3d_splats_cut(
                sources.as_ptr(),
                worlds.as_ptr().cast(),
                items.len(),
                &lod,
                cut.as_mut_ptr(),
            )
        })?;
        // Own every handle before one can fail.
        let cut: Vec<_> = cut.into_iter().map(Splats::from_handle).collect();
        cut.into_iter().collect()
    }
}

/// A placement's local-to-world matrix and its splats.
pub(crate) type Placed<'a> = (Mat4, &'a Arc<Splats>);
type Sources = Vec<(Weak<Splats>, Mat4)>;
fn alive(sources: &Sources) -> bool {
    sources.iter().all(|(s, _)| s.strong_count() > 0)
}
fn same_payloads(sources: &Sources, items: &[Placed]) -> bool {
    sources.len() == items.len()
        && (sources.iter().zip(items)).all(|((s, _), (_, t))| s.as_ptr() == Arc::as_ptr(t))
}

/// What `composite` projects: the inputs of project.slang after the frame.
struct Drawn {
    inputs: [Buffer; 5],
    count: u32,
    lod: bool,
}
/// The attributes and draw order of the splats of a layer, kept while the
/// session keeps their payload. An eye that moves only sorts again.
struct Batch {
    sources: Sources,
    starts: Vec<[usize; 2]>,
    drawn: Drawn,
    sort: Sort,
    eye: Option<[f32; 4]>,
}
/// The merged splats of one view, kept while the view and placements stay.
struct Cut {
    key: LodView,
    sources: Sources,
    splats: CutSplats,
    used: (u64, u64), // frame, then turn within the cache
}
enum CutSplats {
    /// Taken by the runtime for one view.
    Runtime(Batch),
    /// Taken by the GPU, again for each view.
    Gpu(Cutter),
}
/// Batches by their payloads, cuts by their views, and work buffers that every
/// composite reuses.
#[derive(Default)]
pub struct Cache {
    batches: Vec<Batch>,
    cuts: Vec<Cut>,
    trees: Vec<Weak<Trees>>,
    frame: u64,
    turn: u64,
    scratch: HashMap<&'static str, Buffer>,
}
/// Splats that `prepare` sorted for one composite.
#[derive(Clone, Copy)]
pub(crate) enum Prepared {
    Batch(usize),
    Cut(usize),
}
impl Cache {
    // The most views a session registers. Beyond it, or for a host that never
    // ticks, the least recently used cut makes room.
    const CUTS: usize = 16;

    /// Start a frame. A new cut may then replace one that no view of this
    /// frame has drawn, so moving eyes keep as many cuts as there are views.
    pub(crate) fn begin_frame(&mut self) {
        self.frame += 1;
        let frame = self.frame;
        (self.cuts).retain(|c| frame - c.used.0 <= Self::CUTS as u64);
    }
    /// Sort the splats for `view` into an order that `composite` draws, merged
    /// to the level of detail if one is given. None without splats.
    pub(crate) fn prepare(
        &mut self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        items: &[Placed],
        view: Mat4,
        lod: Option<LodView>,
    ) -> Result<Option<Prepared>> {
        self.batches.retain(|b| alive(&b.sources));
        self.cuts.retain(|c| alive(&c.sources));
        if items.iter().all(|(_, s)| s.count() == 0) {
            return Ok(None);
        }
        if let Some(key) = lod {
            return Ok(Some(Prepared::Cut(self.cut(g, enc, items, key)?)));
        }
        let index = match (self.batches.iter()).position(|b| same_payloads(&b.sources, items)) {
            Some(index) => index,
            None => {
                self.batches.push(Batch::new(g, items, false)?);
                self.batches.len() - 1
            }
        };
        self.batches[index].update(g, enc, items, eye(view));
        Ok(Some(Prepared::Batch(index)))
    }
    fn cut(
        &mut self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        items: &[Placed],
        key: LodView,
    ) -> Result<usize> {
        self.turn += 1;
        let used = (self.frame, self.turn);
        let kept = self.cuts.iter().position(|c| {
            c.key == key
                && same_payloads(&c.sources, items)
                && (c.sources.iter().zip(items)).all(|((_, m), (n, _))| m == n)
        });
        if let Some(index) = kept {
            self.cuts[index].used = used;
            return Ok(index);
        }
        // A view that moved takes over the buffers of its last cut.
        let reusable = |c: &Cut| {
            matches!(c.splats, CutSplats::Gpu(_))
                && c.key.lod.budget == key.lod.budget
                && same_payloads(&c.sources, items)
        };
        let full = self.cuts.len() == Self::CUTS;
        let old = (0..self.cuts.len())
            .filter(|&i| full || self.cuts[i].used.0 < self.frame)
            .min_by_key(|&i| (!reusable(&self.cuts[i]), self.cuts[i].used));
        let sources = items.iter().map(|(m, s)| (Arc::downgrade(s), *m)).collect();
        if let Some(i) = old
            && reusable(&self.cuts[i])
        {
            let cut = &mut self.cuts[i];
            (cut.key, cut.sources, cut.used) = (key, sources, used);
            if let CutSplats::Gpu(cutter) = &cut.splats {
                cutter.take(g, enc, items, &key)?;
            }
            return Ok(i);
        }
        let splats = match self.cutter(g, items, key.lod.budget)? {
            Some(cutter) => {
                cutter.take(g, enc, items, &key)?;
                CutSplats::Gpu(cutter)
            }
            None => {
                let parts = key.cut(items)?;
                let parts: Vec<_> = (items.iter().zip(&parts))
                    .map(|((m, _), s)| (*m, s))
                    .collect();
                let mut batch = Batch::new(g, &parts, true)?;
                batch.update(g, enc, &parts, eye(key.view));
                CutSplats::Runtime(batch)
            }
        };
        let cut = Cut {
            key,
            sources,
            splats,
            used,
        };
        if let Some(i) = old {
            self.cuts[i] = cut;
            return Ok(i);
        }
        self.cuts.push(cut);
        Ok(self.cuts.len() - 1)
    }
    // None when the device cannot hold the hierarchies or dispatch the cut.
    fn cutter(&mut self, g: &Gpu, items: &[Placed], budget: u32) -> Result<Option<Cutter>> {
        let limits = g.device.limits();
        let shape = CutShape::new(items, budget);
        if shape.blocks.len() > (limits.max_compute_workgroups_per_dimension as usize).min(65535)
            || limits.max_storage_buffers_per_shader_stage < 8
            || shape.capacity as u64 * 48 > limits.max_storage_buffer_binding_size
        {
            return Ok(None);
        }
        self.trees.retain(|t| t.strong_count() > 0);
        let kept = (self.trees.iter().filter_map(Weak::upgrade))
            .find(|t| same_payloads(&t.sources, items));
        let trees = match kept {
            Some(trees) => trees,
            None => {
                let Some(trees) = Trees::new(g, items)?.map(Arc::new) else {
                    return Ok(None);
                };
                self.trees.push(Arc::downgrade(&trees));
                trees
            }
        };
        Cutter::new(g, items, shape, trees).map(Some)
    }
    fn drawn(&self, prepared: Prepared) -> &Drawn {
        match prepared {
            Prepared::Batch(i) => &self.batches[i].drawn,
            Prepared::Cut(i) => match &self.cuts[i].splats {
                CutSplats::Runtime(batch) => &batch.drawn,
                CutSplats::Gpu(cutter) => &cutter.drawn,
            },
        }
    }
    fn scratch(&mut self, g: &Gpu, name: &'static str, size: u64) -> Buffer {
        let old = self.scratch.get(name).filter(|b| b.size() >= size);
        old.cloned().unwrap_or_else(|| {
            let buffer = storage(g, size);
            self.scratch.insert(name, buffer.clone());
            buffer
        })
    }
}
impl Batch {
    fn new(g: &Gpu, items: &[Placed], lod: bool) -> Result<Self> {
        let (mut n, mut coefficients) = (0, 0);
        let mut starts = Vec::new();
        for (_, s) in items {
            starts.push([n, coefficients]);
            n += s.count();
            coefficients += s.sh().len();
        }
        let limit = g.device.limits().max_storage_buffer_binding_size as usize;
        ensure!(
            n <= limit / 48 && items.len() <= limit / 48 && coefficients <= limit / 4,
            "splat attributes exceed storage limit"
        );
        let sort = Sort::new(g, n as u32, lod)?;
        let buffer = |size: usize| storage(g, size as u64);
        let inputs = [
            sort.order.clone(),
            buffer(n * 16),
            buffer(n * 32),
            buffer(items.len() * 48),
            buffer(coefficients * 4),
        ];
        for ((_, s), start) in items.iter().zip(&starts) {
            let at = 4 * start[1] as u64;
            g.queue
                .write_buffer(&inputs[4], at, bytemuck::cast_slice(s.sh()));
        }
        Ok(Self {
            // No finite placement equals this one, so the first update writes every item.
            sources: items
                .iter()
                .map(|(_, s)| (Arc::downgrade(s), Mat4::NAN))
                .collect(),
            starts,
            drawn: Drawn {
                inputs,
                count: n as u32,
                lod,
            },
            sort,
            eye: None,
        })
    }

    // Write the placements that moved, then sort when the eye or a centre did.
    fn update(&mut self, g: &Gpu, enc: &mut CommandEncoder, items: &[Placed], eye: [f32; 4]) {
        for (j, (model, s)) in items.iter().enumerate() {
            if self.sources[j].1 == *model {
                continue;
            }
            self.sources[j].1 = *model;
            self.eye = None;
            self.place(g, j, *model, s);
        }
        if self.eye != Some(eye) {
            self.eye = Some(eye);
            self.sort
                .run(g, enc, &self.drawn.inputs[1], self.drawn.count, eye);
        }
    }
    fn place(&self, g: &Gpu, j: usize, model: Mat4, s: &Splats) {
        let [first, base] = self.starts[j];
        let m = DMat3::from_mat4(model.as_dmat4());
        let axes = axes(model, s, self.drawn.lod);
        let mut centers = Vec::with_capacity(s.count());
        let mut shapes = Vec::with_capacity(s.count());
        let (scales, rotations, opacities) = (s.scales(), s.rotations(), s.opacities());
        for (i, &pos) in s.positions().iter().enumerate() {
            let a = Vec3::from(scales[i]);
            let pitch = a.min_element();
            let smooth = (a * a + Vec3::splat(0.2 * pitch * pitch)).map(f32::sqrt);
            let ratio = a / smooth;
            let comp = if pitch > 0. {
                ratio.x * ratio.y * ratio.z
            } else {
                1.
            };
            centers.push(
                model
                    .transform_point3(pos.into())
                    .extend(opacities[i] * comp)
                    .to_array(),
            );
            let rot = DQuat::from_array(rotations[i].map(f64::from));
            let mr = m * DMat3::from_quat(rot) * DMat3::from_diagonal(smooth.as_dvec3());
            let c = (mr * mr.transpose()).as_mat3();
            let offset = base + i * 3 * s.coefficients();
            shapes.push([
                c.x_axis.x,
                c.x_axis.y,
                c.x_axis.z,
                c.y_axis.y,
                c.y_axis.z,
                c.z_axis.z,
                f32::from_bits(j as _),
                f32::from_bits(offset as _),
            ]);
        }
        let write = |buffer, stride: usize, at: usize, data: &[u8]| {
            g.queue.write_buffer(buffer, (stride * at) as u64, data)
        };
        let [_, centres, covariances, placements, _] = &self.drawn.inputs;
        write(centres, 16, first, bytemuck::cast_slice(&centers));
        write(covariances, 32, first, bytemuck::cast_slice(&shapes));
        write(placements, 48, j, bytemuck::cast_slice(&axes));
    }
}

// Normalised model columns, the SH degree and the transfer of a placement (project.slang).
fn axes(model: Mat4, s: &Splats, lod: bool) -> [[f32; 4]; 3] {
    let m = DMat3::from_mat4(model.as_dmat4());
    let transfer = match (s.data.linear_color != 0, lod) {
        (true, _) => 1.,
        (false, true) => 2.,
        (false, false) => 0.,
    };
    let last = [s.data.sh_degree as f32, transfer, 0.];
    std::array::from_fn(|i| {
        let axis = m.col(i).normalize_or_zero().as_vec3();
        axis.extend(last[i]).to_array()
    })
}

/// The hierarchies of the payloads of a layer (ADR-0121), shared by every cut
/// of them. The arrays hold 2 count nodes per payload.
struct Trees {
    sources: Sources,
    // Of each placement: its first node and first coefficient.
    starts: Vec<[usize; 2]>,
    nodes: Buffer,
    reaches: Buffer,
    attributes: Buffer,
    sh: Buffer,
}
impl Trees {
    // None when an array exceeds the device's limits.
    fn new(g: &Gpu, items: &[Placed]) -> Result<Option<Self>> {
        let mut payloads: Vec<(&Splats, [usize; 2])> = Vec::new();
        let mut size = [0, 0];
        let mut starts = Vec::new();
        for (_, s) in items {
            // Placements of one payload share its centres.
            let known = (payloads.iter()).find(|(p, _)| p.data.positions == s.data.positions);
            starts.push(known.map_or(size, |(_, at)| *at));
            if known.is_none() {
                payloads.push((s, size));
                size[0] += 2 * s.count();
                size[1] += 2 * s.sh().len();
            }
        }
        let limits = g.device.limits();
        let limit = (limits.max_storage_buffer_binding_size).min(limits.max_buffer_size) as usize;
        if size[0] > limit / 32 || size[1] > limit / 4 {
            return Ok(None);
        }
        let buffer = |size: usize| storage(g, size as u64);
        let trees = Self {
            sources: (items.iter().map(|(_, s)| (Arc::downgrade(s), Mat4::NAN))).collect(),
            starts,
            nodes: buffer(size[0] * 16),
            reaches: buffer(size[0] * 4),
            attributes: buffer(size[0] * 32),
            sh: buffer(size[1] * 4),
        };
        for (s, at) in payloads {
            if s.count() > 0 {
                trees.upload(g, s, at)?;
            }
        }
        Ok(Some(trees))
    }
    fn upload(&self, g: &Gpu, s: &Splats, [node, sh]: [usize; 2]) -> Result<()> {
        let parents = Splats::from_handle(unsafe { out(|p| x3d_splats_parents(s.handle.0, p))? })?;
        let n = s.count();
        let extents: &[f32] = parents.slice(parents.data.extents, n);
        let leaves: &[u32] = parents.slice(parents.data.leaves.cast(), n);
        let leaves = || leaves.iter().map(|&i| i as usize);
        let write = |buffer, first: usize, data: &[u8]| {
            g.queue.write_buffer(buffer, first as u64, data);
        };
        let nodes: Vec<[f32; 4]> = (parents.positions().iter().zip(extents))
            .map(|(&[x, y, z], &extent)| [x, y, z, extent])
            .chain(leaves().map(|i| {
                let [x, y, z] = s.positions()[i];
                [x, y, z, 0.]
            }))
            .collect();
        write(&self.nodes, 16 * node, bytemuck::cast_slice(&nodes));
        let attributes = |s: &Splats, i: usize| {
            let ([x, y, z], [a, b, c, d]) = (s.scales()[i], s.rotations()[i]);
            [x, y, z, s.opacities()[i], a, b, c, d]
        };
        let attributes: Vec<[f32; 8]> = (0..n)
            .map(|i| attributes(&parents, i))
            .chain(leaves().map(|i| attributes(s, i)))
            .collect();
        let attributes = bytemuck::cast_slice(&attributes);
        write(&self.attributes, 32 * node, attributes);
        let reaches: &[f32] = parents.slice(parents.data.reaches, n);
        write(&self.reaches, 4 * node, bytemuck::cast_slice(reaches));
        write(&self.sh, 4 * sh, bytemuck::cast_slice(parents.sh()));
        let width = 3 * s.coefficients();
        let mut authored = Vec::with_capacity(n * width);
        for i in leaves() {
            authored.extend_from_slice(&s.sh()[i * width..][..width]);
        }
        let at = 4 * (sh + n * width);
        write(&self.sh, at, bytemuck::cast_slice(&authored));
        Ok(())
    }
}

/// The blocks of 256 slots that cut.slang dispatches, by placement.
struct CutShape {
    starts: Vec<u32>,
    blocks: Vec<u32>,
    splits: u32,
    capacity: u32,
}
impl CutShape {
    fn new(items: &[Placed], budget: u32) -> Self {
        let (mut starts, mut blocks) = (Vec::new(), Vec::new());
        let (mut roots, mut leaves) = (0, 0);
        for (j, (_, s)) in items.iter().enumerate() {
            starts.push(256 * blocks.len() as u32);
            if s.count() > 0 && roots < budget {
                roots += 1;
                leaves += s.count() as u64;
                blocks.resize(blocks.len() + (2 * s.count()).div_ceil(256), j as u32);
            }
        }
        Self {
            starts,
            blocks,
            splits: budget - roots,
            capacity: leaves.min(budget as u64) as u32,
        }
    }
}
/// The buffers that cut and sort a layer on the GPU for one view at a time.
struct Cutter {
    trees: Arc<Trees>,
    shape: CutShape,
    blocks: Buffer,
    sizes: Buffer,
    state: Buffer,
    drawn: Drawn,
    sort: Sort,
}
impl Cutter {
    // cut.slang: bytes of the state before STARTS.
    const HEADER: u64 = 16 + 256 * 4;

    fn new(g: &Gpu, items: &[Placed], shape: CutShape, trees: Arc<Trees>) -> Result<Self> {
        let count = shape.capacity;
        let sort = Sort::new(g, count, true)?;
        let inputs = [
            sort.order.clone(),
            storage(g, count as u64 * 16),
            storage(g, count as u64 * 32),
            storage(g, items.len() as u64 * 48),
            trees.sh.clone(),
        ];
        let blocks = shape.blocks.len() as u64;
        Ok(Self {
            blocks: g.storage(&shape.blocks),
            sizes: storage(g, blocks * 1024),
            state: storage(g, Self::HEADER + blocks * 4),
            drawn: Drawn {
                inputs,
                count,
                lod: true,
            },
            trees,
            shape,
            sort,
        })
    }
    // Cut and sort for a view, in the order of the encoder.
    fn take(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        items: &[Placed],
        view: &LodView,
    ) -> Result<()> {
        let options = view.options();
        let mut placed: Vec<[f32; 48]> = Vec::with_capacity(items.len());
        let mut columns = Vec::with_capacity(items.len());
        for (j, (model, s)) in items.iter().enumerate() {
            let model = model.to_cols_array();
            let mut to = [0.; 48];
            to[..16].copy_from_slice(&model);
            let rows = to[16..40].as_mut_ptr();
            check(unsafe { x3d_splats_lod_rows(&options, model.as_ptr(), rows) })?;
            let [node, sh] = self.trees.starts[j].map(|i| i as u32);
            let width = 3 * s.coefficients() as u32;
            let words = [self.shape.starts[j], node, sh, s.count() as u32, width];
            to[40..45].copy_from_slice(&words.map(f32::from_bits));
            placed.push(to);
            columns.push(axes(items[j].0, s, true));
        }
        let columns = g.buffer(&columns, Usage::COPY_SRC);
        enc.copy_buffer_to_buffer(&columns, 0, &self.drawn.inputs[3], 0, columns.size());
        let pixels = (view.lod.pixels as f32).clamp(f32::MIN_POSITIVE, f32::MAX);
        let blocks = self.shape.blocks.len() as u32;
        let params = [self.shape.splits, pixels.to_bits(), blocks, 0];
        let [shared, measured, emitted] = &g.cut;
        let bind = |layout, buffers: &[&Buffer]| {
            let resources: Vec<_> = buffers.iter().map(|b| b.as_entire_binding()).collect();
            g.group(layout, &resources)
        };
        let shared = bind(
            shared,
            &[
                &g.buffer(&params, Usage::UNIFORM),
                &g.storage(&placed),
                &self.blocks,
                &self.sizes,
                &self.state,
            ],
        );
        let (trees, [_, centres, shapes, ..]) = (&self.trees, &self.drawn.inputs);
        let measured = bind(measured, &[&trees.nodes, &trees.reaches]);
        let emitted = bind(emitted, &[&trees.nodes, &trees.attributes, centres, shapes]);
        enc.clear_buffer(&self.state, 0, Some(Self::HEADER));
        enc.clear_buffer(centres, 0, None);
        let mut pass = enc.begin_compute_pass(&Default::default());
        let run = |pass: &mut ComputePass, entry, n| {
            pass.set_pipeline(&g.compute("splat-cut", entry));
            pass.dispatch_workgroups(n, 1, 1);
        };
        pass.set_bind_group(0, &shared, &[]);
        pass.set_bind_group(1, &measured, &[]);
        run(&mut pass, "measure", blocks);
        run(&mut pass, "settle", blocks);
        for _ in 0..7 {
            run(&mut pass, "tally", blocks);
            run(&mut pass, "refine", 1);
        }
        run(&mut pass, "count", blocks);
        run(&mut pass, "prefix", 1);
        pass.set_bind_group(1, &emitted, &[]);
        run(&mut pass, "emit", blocks);
        drop(pass);
        self.sort
            .run(g, enc, centres, self.drawn.count, eye(view.view));
        Ok(())
    }
}
impl Cache {
    pub(crate) fn composite(
        &mut self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        prepared: Prepared,
        frame: [f32; FRAME_BYTES / 4],
        color: &TextureView,
        depth: &TextureView,
    ) {
        let [w, h] = [frame[36] as u32, frame[37] as u32];
        let frame = g.uniform(&frame);
        let (count, lod) = (self.drawn(prepared).count, self.drawn(prepared).lod);
        let size = count as u64 * 48;
        let projected = self.scratch(g, "projected", size);
        let projected = bind(&projected, size);
        let pipeline = g.compute("splat-project", "project");
        let inputs = std::iter::once(&frame)
            .chain(&self.drawn(prepared).inputs)
            .map(Buffer::as_entire_binding)
            .chain([projected.clone()])
            .collect::<Vec<_>>();
        let group = g.group(&pipeline.get_bind_group_layout(0), &inputs);
        // List the splats of each tile in draw order, as listSplatTiles in splat-tiles.js.
        let cells = w.div_ceil(16) * h.div_ceil(16);
        let limit = g.device.limits().max_storage_buffer_binding_size;
        let capacity = (4 * count as u64).max(65536).min(limit / 8);
        let digits = (32 - (cells - 1).leading_zeros()).div_ceil(4);
        let blocks = (16 * capacity.div_ceil(128)).max(count.div_ceil(128) as u64);
        let mut list = |name, size| (self.scratch(g, name, size), size);
        let buffers = [
            list("pairs", capacity * 8),
            list("sorted", capacity * 8),
            list("offsets", blocks * 4),
            list("grid", 112 + cells as u64 * 8),
        ];
        let [pairs, sorted, offsets, grid] = buffers.each_ref().map(|(b, size)| bind(b, *size));
        let lists = |step: u32, from: u32| {
            let params = g.buffer(&[step, 0, 0, 0], Usage::UNIFORM);
            let (src, dst) = if from % 2 == 1 {
                (&sorted, &pairs)
            } else {
                (&pairs, &sorted)
            };
            let params = params.as_entire_binding();
            let frame = frame.as_entire_binding();
            let resources = [frame, params, projected.clone(), src.clone(), dst.clone()];
            g.group(
                &g.tiles,
                &[&resources[..], &[offsets.clone(), grid.clone()]].concat(),
            )
        };
        enc.clear_buffer(&buffers[3].0, 0, Some(buffers[3].1));
        let mut pass = enc.begin_compute_pass(&Default::default());
        pass.set_pipeline(&pipeline);
        pass.set_bind_group(0, &group, &[]);
        let groups = count.div_ceil(64);
        pass.dispatch_workgroups(groups.min(65535), groups.div_ceil(65535), 1);
        let run = |pass: &mut ComputePass, entry, n| {
            pass.set_pipeline(&g.compute("splat-tiles", entry));
            pass.dispatch_workgroups(n, 1, 1);
        };
        let per_splat = count.div_ceil(8192);
        let per_pair = capacity.div_ceil(8192) as u32;
        pass.set_bind_group(0, &lists(0, 0), &[]);
        run(&mut pass, "measure", per_splat);
        run(&mut pass, "choose", 1);
        run(&mut pass, "count", per_splat);
        run(&mut pass, "prefix", 1);
        run(&mut pass, "emit", per_splat);
        for i in 0..digits {
            pass.set_bind_group(0, &lists(i + 1, i), &[]);
            run(&mut pass, "histogram", per_pair);
            run(&mut pass, "prefix", 1);
            run(&mut pass, "scatter", per_pair);
        }
        pass.set_bind_group(0, &lists(0, digits), &[]);
        run(&mut pass, "ranges", per_pair);
        drop(pass);
        let listed = if digits % 2 == 1 { sorted } else { pairs };

        // Bridge the native float attachment to the browser's byte samples.
        // Keep each sample separate until the scene's final resolve.
        let scratch = || {
            level(
                &texture(
                    &g.device,
                    [color.texture().width(), color.texture().height(), 1],
                    COLOR,
                    color.texture().sample_count(),
                    1,
                ),
                0,
                0,
            )
        };
        let scene = scratch();
        let target = scratch();
        g.fullscreen(enc, Kind::Encode, &scene, &[Tex(color)]);
        g.fullscreen(
            enc,
            Kind::Splat { lod },
            &target,
            &[
                frame.as_entire_binding(),
                projected.clone(),
                grid.clone(),
                listed,
                Tex(&scene),
                Tex(depth),
            ],
        );
        g.fullscreen(enc, Kind::Quantize, color, &[Tex(&target)]);
    }
}

fn storage(g: &Gpu, size: u64) -> Buffer {
    let read = if cfg!(test) {
        Usage::COPY_SRC
    } else {
        Usage::empty()
    };
    g.writable(size, Usage::STORAGE | read)
}
fn bind(buffer: &Buffer, size: u64) -> BindingResource<'_> {
    BindingResource::Buffer(BufferBinding {
        buffer,
        offset: 0,
        size: std::num::NonZero::new(size),
    })
}

// Use the same affine cofactor order as the reference. Eye rounding
// determines which equal-distance splats need the tie pass.
fn eye(view: Mat4) -> [f32; 4] {
    let m = view.to_cols_array();
    let det = m[0] * (m[5] * m[10] - m[9] * m[6])
        + m[1] * (m[8] * m[6] - m[4] * m[10])
        + m[2] * (m[4] * m[9] - m[8] * m[5]);
    let mut out = [0.; 4];
    if det != 0. {
        for (i, x) in out[..3].iter_mut().enumerate() {
            let a = if i == 0 { 4 } else { 0 };
            let b = if i == 2 { 4 } else { 8 };
            let v = m[a] * m[b + 2] * m[13] - m[a] * m[b + 1] * m[14] + m[b] * m[a + 1] * m[14]
                - m[b] * m[a + 2] * m[13]
                - m[12] * m[a + 1] * m[b + 2]
                + m[12] * m[a + 2] * m[b + 1];
            *x = v * (if i == 1 { -1. } else { 1. } / det);
        }
    }
    out
}
/// The distance sort of sort.slang over `n` splats and its buffers. A stable one
/// keeps equal distances in input order, not in that of projectSplats.
struct Sort {
    order: Buffer,
    tmp: Buffer,
    offsets: Buffer,
    scratch: Buffer,
    jobs: Buffer,
    dispatch: [Buffer; 2],
    levels: Buffer,
    stable: bool,
}
impl Sort {
    // Tiles, large ranges per level, levels and leaves of the tie pass.
    fn shape(n: u32) -> [u32; 4] {
        let capacity = n.div_ceil(1024);
        let depth = 2 * n.ilog2();
        let leaves = n.min(1 + 2 * capacity * depth);
        [n.div_ceil(128), capacity, depth, leaves]
    }
    fn new(g: &Gpu, n: u32, stable: bool) -> Result<Self> {
        ensure!(
            n.div_ceil(256) <= g.device.limits().max_compute_workgroups_per_dimension,
            "splat dispatch limit"
        );
        let [tiles, capacity, depth, leaves] = Self::shape(n);
        let buffer = |size| storage(g, size as u64);
        let levels = vec![[0u32, 1, 1]; depth.max(1) as usize];
        Ok(Self {
            order: buffer(n * 8),
            tmp: buffer(n * 8),
            offsets: buffer(tiles * 64),
            scratch: buffer(if stable { 8 } else { n * 8 }),
            jobs: buffer(if stable {
                32
            } else {
                (1 + 2 * capacity + leaves) * 16
            }),
            dispatch: [0, 1]
                .map(|_| g.writable(levels.len() as u64 * 12, Usage::INDIRECT | Usage::STORAGE)),
            levels: g.buffer(&levels, Usage::COPY_SRC),
            stable,
        })
    }
    fn run(&self, g: &Gpu, enc: &mut CommandEncoder, centers: &Buffer, n: u32, eye: [f32; 4]) {
        let [tiles, capacity, depth, leaves] = Self::shape(n);
        let camera = g.uniform(&eye);
        let group = |step, reverse, write: usize| {
            let params = g.buffer(&[step, tiles, capacity, depth], Usage::UNIFORM);
            let (a, b) = if reverse {
                (&self.tmp, &self.order)
            } else {
                (&self.order, &self.tmp)
            };
            g.group(
                &g.sort,
                &[
                    &params,
                    &camera,
                    centers,
                    a,
                    b,
                    &self.offsets,
                    &self.scratch,
                    &self.jobs,
                    &self.dispatch[write],
                ]
                .map(Buffer::as_entire_binding),
            )
        };
        if !self.stable {
            enc.clear_buffer(&self.jobs, 0, Some(4));
            for buffer in &self.dispatch {
                enc.copy_buffer_to_buffer(&self.levels, 0, buffer, 0, self.levels.size());
            }
        }
        let mut pass = enc.begin_compute_pass(&Default::default());
        let run = |pass: &mut ComputePass, entry, n| {
            pass.set_pipeline(&g.compute("splat-sort", entry));
            pass.dispatch_workgroups(n, 1, 1);
        };
        pass.set_bind_group(0, &group(0, false, 0), &[]);
        run(&mut pass, "keys", n.div_ceil(256));
        for i in 0..8 {
            pass.set_bind_group(0, &group(i, i % 2 != 0, 0), &[]);
            run(&mut pass, "histogram", tiles.div_ceil(64));
            run(&mut pass, "prefix", 1);
            run(&mut pass, "scatter", tiles.div_ceil(64));
        }
        if n > 16 && !self.stable {
            pass.set_bind_group(0, &group(0, false, 0), &[]);
            run(&mut pass, "ties", n.div_ceil(256));
            if n > 1024 {
                for i in 0..depth {
                    let k = i as usize % 2;
                    pass.set_bind_group(0, &group(i, false, 1 - k), &[]);
                    pass.set_pipeline(&g.compute("splat-sort", "partitionRange"));
                    pass.dispatch_workgroups_indirect(&self.dispatch[k], 12 * i as u64);
                }
            }
            run(&mut pass, "finishTies", leaves.div_ceil(64));
        }
    }
}

// A batch kept across eyes and placement moves draws what a new one does.
#[test]
#[ignore = "requires Vulkan"]
fn moved_splats() -> Result<()> {
    let g = Gpu::new()?;
    let session = Session::load(std::path::Path::new("tests/overlay.x3d"), 96, 96)?;
    let mut scene = session.tick(&g, 0., false)?;
    let mut images = crate::material::Captures::new();
    let projection = Mat4::from_cols_array(&[
        2.4, 0., 0., 0., 0., 2.4, 0., 0., 0., 0., 0., -1., 0., 0., 0.1, 0.,
    ]);
    let mut draw = |scene: &Scene, x: f32| {
        let view = Mat4::from_translation(Vec3::new(x, 0., -6.));
        scene.pixels(&g, 96, 96, 1, Some((view, projection)), &mut images, None)
    };
    let mut seen = Vec::new();
    for (x, shift) in [(0., 0.), (0.2, 0.), (0.2, 0.3), (0., 0.3)] {
        for it in &mut scene.items {
            if let Content::Splats(_) = it.content {
                it.model = Mat4::from_translation(Vec3::new(shift, 0., 0.));
            }
        }
        let kept = draw(&scene, x)?;
        let batches = std::mem::take(&mut g.splats.borrow_mut().batches);
        assert!(!batches.is_empty());
        assert!(kept == draw(&scene, x)?, "x={x} shift={shift}");
        g.splats.borrow_mut().batches = batches;
        assert!(!seen.contains(&kept));
        seen.push(kept);
    }
    assert_eq!(crate::gpu::validation_errors(), 0);
    Ok(())
}

// The GPU keeps the nodes that the runtime does, in the same order.
#[test]
#[ignore = "requires Vulkan"]
fn splat_cuts() -> Result<()> {
    let g = Gpu::new()?;
    let mut seed = 1u32;
    let mut random = |lo: f32, hi: f32| {
        seed = seed.wrapping_mul(1664525).wrapping_add(1013904223);
        lo + (hi - lo) * (seed >> 8) as f32 / (1 << 24) as f32
    };
    let mut scene = String::from("<X3D profile='Full' version='4.1'><Scene>");
    for (name, n) in [("A", 5000), ("B", 1), ("C", 129)] {
        let mut list = |per: usize, lo, hi| {
            let values: Vec<_> = (0..n * per).map(|_| random(lo, hi).to_string()).collect();
            values.join(" ")
        };
        scene += &format!(
            "<GaussianSplats DEF='{name}' positions='{}' scales='{}' orientations='{}' \
             opacities='{}' sphericalHarmonicsDegree0Coef0='{}'/>",
            list(3, -4., 4.),
            list(3, 0.01, 0.2),
            list(4, -1., 1.),
            list(1, 0., 1.),
            list(3, -1., 1.)
        );
    }
    scene += "<Transform><GaussianSplats USE='A'/></Transform></Scene></X3D>";
    let dir = std::env::temp_dir().join(format!("x3d-splat-cuts-{}", std::process::id()));
    std::fs::create_dir_all(&dir)?;
    let path = dir.join("cuts.x3d");
    std::fs::write(&path, scene)?;
    let session = Session::load(&path, 96, 96);
    std::fs::remove_dir_all(&dir)?;
    let scene = session?.tick(&g, 0., false)?;
    let splats: Vec<_> = (scene.items.iter())
        .filter_map(|it| match &it.content {
            Content::Splats(s) => Some(s),
            _ => None,
        })
        .collect();
    assert_eq!(splats.len(), 4);
    let projection = Mat4::from_cols_array(&[
        2.4, 0., 0., 0., 0., 2.4, 0., 0., 0., 0., 0., -1., 0., 0., 0.1, 0.,
    ]);
    let mut cache = Cache::default();
    for round in 0..12 {
        // From inside the clouds and from outside.
        let distance = if round % 2 == 0 { 1. } else { 20. };
        let mut offset = |by: f32| Vec3::new(random(-by, by), random(-by, by), random(-by, by));
        let axis = offset(1.).normalize();
        let view = Mat4::from_translation(offset(1.) - distance * Vec3::Z)
            * Mat4::from_axis_angle(axis, round as f32);
        let items: Vec<Placed> = (splats.iter())
            .map(|s| {
                let turn = glam::Quat::from_axis_angle(offset(1.).normalize(), 1.);
                let scale = Vec3::ONE + offset(0.5);
                let model = Mat4::from_scale_rotation_translation(scale, turn, offset(3.));
                (model, *s)
            })
            .collect();
        for (pixels, budget) in [
            (0.1, 1),
            (0.1, 3),
            (0.1, 4),
            (0.1, 900),
            (3., 9000),
            (1e-6, 20000),
        ] {
            let key = LodView {
                lod: Lod { pixels, budget },
                view,
                projection,
                size: [640, 480],
            };
            let mut enc = g.device.create_command_encoder(&Default::default());
            let cutter = cache.cutter(&g, &items, budget)?.expect("a GPU cut");
            cutter.take(&g, &mut enc, &items, &key)?;
            let centres = &cutter.drawn.inputs[1];
            let copy = g.writable(centres.size(), Usage::MAP_READ);
            enc.copy_buffer_to_buffer(centres, 0, &copy, 0, centres.size());
            g.queue.submit([enc.finish()]);
            copy.map_async(wgpu::MapMode::Read, .., |r| r.unwrap());
            g.device.poll(wgpu::PollType::wait_indefinitely())?;
            let bytes = copy.get_mapped_range(..)?;
            let found: &[[f32; 4]] = bytemuck::cast_slice(&bytes);
            let mut expected = Vec::new();
            for ((model, _), s) in items.iter().zip(key.cut(&items)?) {
                for &p in s.positions() {
                    expected.push(model.transform_point3(p.into()));
                }
            }
            assert!(expected.len() <= found.len());
            for (i, found) in found.iter().enumerate() {
                let position = Vec3::new(found[0], found[1], found[2]);
                let expected = expected.get(i).copied().unwrap_or(Vec3::ZERO);
                assert!(
                    position.abs_diff_eq(expected, 1e-4),
                    "round {round}, {pixels} px, {budget} splats: {i} is {position}, not {expected}"
                );
            }
        }
    }
    assert_eq!(crate::gpu::validation_errors(), 0);
    Ok(())
}

// Two eyes keep a cut each, however far they move, and a kept cut draws what a new one does.
#[test]
#[ignore = "requires Vulkan"]
fn splat_lod_eyes() -> Result<()> {
    let g = Gpu::new()?;
    let session = Session::load(std::path::Path::new("tests/overlay.x3d"), 96, 96)?;
    let scene = session.tick(&g, 0., false)?;
    let mut images = crate::material::Captures::new();
    let projection = Mat4::from_cols_array(&[
        2.4, 0., 0., 0., 0., 2.4, 0., 0., 0., 0., 0., -1., 0., 0., 0.1, 0.,
    ]);
    let mut draw = |x: f32| {
        let view = Mat4::from_translation(Vec3::new(x, 0., -6.));
        scene.pixels(&g, 96, 96, 1, Some((view, projection)), &mut images, None)
    };
    let full = draw(0.)?;
    session.splat_lod.set(Some(Lod {
        pixels: 0.01,
        budget: 1,
    }));
    let merged = draw(0.)?;
    assert!(merged != full);
    assert!(merged == draw(0.)?);
    let cuts = || g.splats.borrow().cuts.len();
    // One per layer, RenderedTexture and cube face with splats. Only the active
    // layer follows the eye, so a second eye adds one.
    let one_eye = cuts();
    for x in [0.1, 0.2, 0.3] {
        g.splats.borrow_mut().begin_frame();
        for eye in [x, -x] {
            let kept = draw(eye)?;
            assert!(kept == draw(eye)?, "eye={eye}");
        }
        assert_eq!(cuts(), one_eye + 1);
    }
    // Frames without the eyes drop their cuts.
    for _ in 0..=Cache::CUTS {
        g.splats.borrow_mut().begin_frame();
    }
    assert_eq!(cuts(), 0);
    session.splat_lod.set(None);
    assert!(draw(0.)? == full);
    assert_eq!(crate::gpu::validation_errors(), 0);
    Ok(())
}
