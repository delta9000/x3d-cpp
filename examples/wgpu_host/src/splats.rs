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
    // The runtime's merged splats, one set per placement.
    fn cut(&self, items: &[Placed]) -> Result<Vec<Arc<Splats>>> {
        let sources: Vec<_> = items.iter().map(|(_, s)| s.handle.0.cast_const()).collect();
        let worlds: Vec<_> = items.iter().map(|(m, _)| m.to_cols_array()).collect();
        let lod = x3d_splat_lod {
            struct_size: size_of::<x3d_splat_lod>() as _,
            budget: self.lod.budget,
            pixels: self.lod.pixels,
            view: self.view.to_cols_array(),
            projection: self.projection.to_cols_array(),
            width: self.size[0],
            height: self.size[1],
        };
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

/// The attributes and draw order of the splats of a layer, kept while the
/// session keeps their payload. An eye that moves only sorts again.
struct Batch {
    sources: Sources,
    starts: Vec<[usize; 2]>,
    inputs: [Buffer; 5],
    count: u32,
    sort: Sort,
    eye: Option<[f32; 4]>,
    lod: bool,
}
/// The merged splats of one view, kept while the view and placements stay.
struct Cut {
    key: LodView,
    sources: Sources,
    batch: Batch,
    used: (u64, u64), // frame, then turn within the cache
}
/// Batches by their payloads, cuts by their views, and work buffers that every
/// composite reuses.
#[derive(Default)]
pub struct Cache {
    batches: Vec<Batch>,
    cuts: Vec<Cut>,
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
        let parts = key.cut(items)?;
        let parts: Vec<_> = items
            .iter()
            .zip(&parts)
            .map(|((m, _), s)| (*m, s))
            .collect();
        let mut batch = Batch::new(g, &parts, true)?;
        batch.update(g, enc, &parts, eye(key.view));
        let cut = Cut {
            key,
            sources: (items.iter().map(|(m, s)| (Arc::downgrade(s), *m))).collect(),
            batch,
            used,
        };
        let oldest = (0..self.cuts.len()).min_by_key(|&i| self.cuts[i].used);
        if let Some(i) = oldest
            && (self.cuts[i].used.0 < self.frame || self.cuts.len() == Self::CUTS)
        {
            self.cuts[i] = cut;
            return Ok(i);
        }
        self.cuts.push(cut);
        Ok(self.cuts.len() - 1)
    }
    fn batch(&self, prepared: Prepared) -> &Batch {
        match prepared {
            Prepared::Batch(i) => &self.batches[i],
            Prepared::Cut(i) => &self.cuts[i].batch,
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
        let sort = Sort::new(g, n as u32)?;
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
            inputs,
            count: n as u32,
            sort,
            eye: None,
            lod,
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
            self.sort.run(g, enc, &self.inputs[1], self.count, eye);
        }
    }
    fn place(&self, g: &Gpu, j: usize, model: Mat4, s: &Splats) {
        let [first, base] = self.starts[j];
        let m = DMat3::from_mat4(model.as_dmat4());
        let transfer = if s.data.linear_color != 0 {
            1.
        } else if self.lod {
            2.
        } else {
            0.
        };
        let mut axes = [[0.; 4]; 3];
        for (col, out) in axes.iter_mut().enumerate() {
            let axis = m.col(col).normalize_or_zero().as_vec3();
            *out = axis
                .extend([s.data.sh_degree as f32, transfer, 0.][col])
                .to_array();
        }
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
        write(&self.inputs[1], 16, first, bytemuck::cast_slice(&centers));
        write(&self.inputs[2], 32, first, bytemuck::cast_slice(&shapes));
        write(&self.inputs[3], 48, j, bytemuck::cast_slice(&axes));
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
        let (count, lod) = (self.batch(prepared).count, self.batch(prepared).lod);
        let size = count as u64 * 48;
        let projected = self.scratch(g, "projected", size);
        let projected = bind(&projected, size);
        let pipeline = g.compute("splat-project", "project");
        let inputs = std::iter::once(&frame)
            .chain(&self.batch(prepared).inputs)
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
    g.writable(size, Usage::STORAGE)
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
/// The distance sort of sort.wgsl over `n` splats and its buffers.
struct Sort {
    order: Buffer,
    tmp: Buffer,
    offsets: Buffer,
    scratch: Buffer,
    jobs: Buffer,
    dispatch: [Buffer; 2],
    levels: Buffer,
}
impl Sort {
    // Tiles, large ranges per level, levels and leaves of the tie pass.
    fn shape(n: u32) -> [u32; 4] {
        let capacity = n.div_ceil(1024);
        let depth = 2 * n.ilog2();
        let leaves = n.min(1 + 2 * capacity * depth);
        [n.div_ceil(128), capacity, depth, leaves]
    }
    fn new(g: &Gpu, n: u32) -> Result<Self> {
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
            scratch: buffer(n * 8),
            jobs: buffer((1 + 2 * capacity + leaves) * 16),
            dispatch: [0, 1]
                .map(|_| g.writable(levels.len() as u64 * 12, Usage::INDIRECT | Usage::STORAGE)),
            levels: g.buffer(&levels, Usage::COPY_SRC),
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
        enc.clear_buffer(&self.jobs, 0, Some(4));
        for buffer in &self.dispatch {
            enc.copy_buffer_to_buffer(&self.levels, 0, buffer, 0, self.levels.size());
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
        if n > 16 {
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
