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

pub struct Splats {
    positions: Vec<[f32; 3]>,
    scales: Vec<[f32; 3]>,
    rotations: Vec<[f32; 4]>,
    alpha: Vec<f32>,
    sh: Vec<f32>,
    degree: i32,
    linear: u8,
}
impl Splats {
    pub fn read(s: &Session, id: u32, positions: &[[f32; 3]]) -> Result<Arc<Self>> {
        unsafe {
            let h = Owned(
                out(|p| x3d_session_item_splats(s.raw, id, p))?,
                x3d_splats_free,
            );
            let d = sized(|p, n| x3d_splats_view(h.0, p, n))?;
            let n = d.count;
            ensure!(
                n == positions.len() && n <= 1 << 24 && (0..=3).contains(&d.sh_degree),
                "invalid splat count or degree"
            );
            let scales = slice(&h, d.scales.cast(), n).to_vec();
            let rotations = slice(&h, d.rotations.cast(), n).to_vec();
            let alpha = slice(&h, d.opacities, n).to_vec();
            ensure!(
                scales.len() == n && rotations.len() == n && alpha.len() == n,
                "missing splat attributes"
            );
            let count = n * 3 * (d.sh_degree as usize + 1).pow(2);
            let mut sh = slice(&h, d.sh, count).to_vec();
            sh.resize(count, 0.);
            Ok(Arc::new(Self {
                positions: positions.to_vec(),
                scales,
                rotations,
                alpha,
                sh,
                degree: d.sh_degree,
                linear: d.linear_color,
            }))
        }
    }
}
/// The attributes and draw order of the splats of a layer, kept while the
/// session keeps their payload. An eye that moves only sorts again.
struct Batch {
    sources: Vec<(Weak<Splats>, Mat4)>,
    starts: Vec<[usize; 2]>,
    inputs: [Buffer; 5],
    count: u32,
    sort: Sort,
    eye: Option<[f32; 4]>,
}
/// Batches by their payloads, and work buffers that every composite reuses.
#[derive(Default)]
pub struct Cache {
    batches: Vec<Batch>,
    scratch: HashMap<&'static str, Buffer>,
}
impl Cache {
    /// Sort the splats for `view` into an order that `composite` draws. None without splats.
    pub fn prepare(
        &mut self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        items: &[(&Item, &Arc<Splats>)],
        view: Mat4,
    ) -> Result<Option<usize>> {
        self.batches
            .retain(|b| b.sources.iter().all(|(s, _)| s.strong_count() > 0));
        if items.iter().all(|(_, s)| s.positions.is_empty()) {
            return Ok(None);
        }
        let index = match self.batches.iter().position(|b| b.holds(items)) {
            Some(index) => index,
            None => {
                self.batches.push(Batch::new(g, items)?);
                self.batches.len() - 1
            }
        };
        self.batches[index].update(g, enc, items, eye(view));
        Ok(Some(index))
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
    fn holds(&self, items: &[(&Item, &Arc<Splats>)]) -> bool {
        self.sources.len() == items.len()
            && (self.sources.iter().zip(items)).all(|((s, _), (_, t))| s.as_ptr() == Arc::as_ptr(t))
    }
    fn new(g: &Gpu, items: &[(&Item, &Arc<Splats>)]) -> Result<Self> {
        let (mut n, mut coefficients) = (0, 0);
        let mut starts = Vec::new();
        for (_, s) in items {
            starts.push([n, coefficients]);
            n += s.positions.len();
            coefficients += s.sh.len();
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
                .write_buffer(&inputs[4], at, bytemuck::cast_slice(&s.sh));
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
        })
    }

    // Write the placements that moved, then sort when the eye or a centre did.
    fn update(
        &mut self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        items: &[(&Item, &Arc<Splats>)],
        eye: [f32; 4],
    ) {
        for (j, (it, s)) in items.iter().enumerate() {
            if self.sources[j].1 == it.model {
                continue;
            }
            self.sources[j].1 = it.model;
            self.eye = None;
            self.place(g, j, it.model, s);
        }
        if self.eye != Some(eye) {
            self.eye = Some(eye);
            self.sort.run(g, enc, &self.inputs[1], self.count, eye);
        }
    }
    fn place(&self, g: &Gpu, j: usize, model: Mat4, s: &Splats) {
        let [first, base] = self.starts[j];
        let m = DMat3::from_mat4(model.as_dmat4());
        let mut axes = [[0.; 4]; 3];
        for (col, out) in axes.iter_mut().enumerate() {
            let axis = m.col(col).normalize_or_zero().as_vec3();
            *out = axis
                .extend([s.degree as f32, s.linear as f32, 0.][col])
                .to_array();
        }
        let mut centers = Vec::with_capacity(s.positions.len());
        let mut shapes = Vec::with_capacity(s.positions.len());
        for (i, &pos) in s.positions.iter().enumerate() {
            let a = Vec3::from(s.scales[i]);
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
                    .extend(s.alpha[i] * comp)
                    .to_array(),
            );
            let rot = DQuat::from_array(s.rotations[i].map(f64::from));
            let mr = m * DMat3::from_quat(rot) * DMat3::from_diagonal(smooth.as_dvec3());
            let c = (mr * mr.transpose()).as_mat3();
            let offset = base + i * 3 * (s.degree as usize + 1).pow(2);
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
    pub fn composite(
        &mut self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        batch: usize,
        frame: [f32; FRAME_BYTES / 4],
        color: &TextureView,
        depth: &TextureView,
    ) {
        let [w, h] = [frame[36] as u32, frame[37] as u32];
        let frame = g.uniform(&frame);
        let count = self.batches[batch].count;
        let size = count as u64 * 48;
        let projected = self.scratch(g, "projected", size);
        let projected = bind(&projected, size);
        let pipeline = g.compute("splat-project", "project");
        let inputs = std::iter::once(&frame)
            .chain(&self.batches[batch].inputs)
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
            Kind::Splat,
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
