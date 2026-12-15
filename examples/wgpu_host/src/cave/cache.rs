// Persistent single-layer surface pass for the twelve CAVE views.
use super::{SIDE, Times, cpu};
use crate::{
    camera::*,
    feed::*,
    ffi::*,
    gpu::*,
    lighting::Illumination,
    material::Captures,
    render::{SKY, item_data},
};
use anyhow::Result;
use glam::Mat4;
use std::collections::HashMap;
use wgpu::{
    BindGroup, BindingResource, Buffer, BufferUsages as Usage, RenderPassDescriptor,
    RenderPipeline, TextureView,
};

struct Frame {
    uniform: Buffer,
    group: BindGroup,
    previous: [f32; FRAME_BYTES / 4],
}
struct Viewport {
    rect: Rect,
    triangles: bool,
    camera: Frame,
    masks: Vec<u16>,
}
struct Background {
    uniform: Buffer,
    group: BindGroup,
    pipeline: RenderPipeline,
}
struct Quantize {
    temp: TextureView,
    groups: [BindGroup; 2],
    pipeline: RenderPipeline,
}
// Compact slots are independent of SDK IDs and survive scene reordering.
// Only membership growth beyond capacity requires rebuilding the bindings.
type Matrices = [[f32; 16]; 2];
fn matrices(it: &Item) -> Matrices {
    [
        it.model.to_cols_array(),
        inverse(it.model).transpose().to_cols_array(),
    ]
}

// WGSL Update has a 16-byte aligned stride. The first record also carries
// the dispatch length so the final workgroup ignores stale upload data.
#[repr(C)]
#[derive(Clone, Copy, bytemuck::NoUninit)]
struct Update {
    matrices: Matrices,
    slot: u32,
    count: u32,
    padding: [u32; 2],
}
struct Updates {
    table: Buffer,
    upload: Buffer,
    pipeline: wgpu::ComputePipeline,
    group: BindGroup,
    free: Vec<u32>,
    data: Vec<Update>,
}
impl Updates {
    fn new(g: &Gpu, items: &[Item]) -> Self {
        let n = items.len().next_power_of_two();
        let mut initial = vec![[[0.; 16]; 2]; n];
        for (dst, it) in initial.iter_mut().zip(items) {
            *dst = matrices(it);
        }
        let table = g.storage(&initial);
        let upload = g.writable((n * size_of::<Update>()) as u64, Usage::STORAGE);
        let pipeline = g.compute("scatter", "scatter");
        let group = g.group(
            &pipeline.get_bind_group_layout(0),
            &[upload.as_entire_binding(), table.as_entire_binding()],
        );
        Self {
            table,
            upload,
            pipeline,
            group,
            free: (0..n as u32).rev().collect(),
            data: Vec::with_capacity(n),
        }
    }
    fn apply(&mut self, g: &Gpu, enc: &mut wgpu::CommandEncoder) {
        let count = self.data.len() as u32;
        if count == 0 {
            return;
        }
        self.data[0].count = count;
        write_buffer(g, &self.upload, 0, bytemuck::cast_slice(&self.data));
        let mut pass = enc.begin_compute_pass(&Default::default());
        pass.set_pipeline(&self.pipeline);
        pass.set_bind_group(0, &self.group, &[]);
        pass.dispatch_workgroups(count.div_ceil(64), 1, 1);
        self.data.clear();
    }
}

thread_local! { static WRITES: std::cell::Cell<u64> = const { std::cell::Cell::new(0) }; }
pub(super) fn writes() -> u64 {
    WRITES.get()
}
fn write_buffer(g: &Gpu, buffer: &Buffer, offset: u64, bytes: &[u8]) {
    WRITES.set(writes() + 1);
    g.queue.write_buffer(buffer, offset, bytes);
}

// Item without its two matrices, plus the aligned slot header.
const STRIDE_BYTES: u64 = ITEM_BYTES as u64 - 112;
struct Bundle {
    commands: wgpu::RenderBundle,
    viewport: usize,
    clip: Rect,
    members: Vec<usize>,
    draws: usize,
    active: bool,
}
struct Placement {
    slot: u32,
    id: u32,
    flipped: bool,
    uniform: Option<Buffer>,
    item: BindGroup,
    material: BindGroup,
    primitive: BindGroup,
    viewport: usize,
    clip: Rect,
    shape: Shape,
    blend: bool,
    pipelines: [RenderPipeline; 2],
    count: u32,
}
pub(super) struct Cache {
    updates: Updates,
    items: Buffer,
    slots: Buffer,
    instances: BindGroup,
    selection: Vec<u32>,
    bundles: Vec<Bundle>,
    dirty: bool,
    frames: Vec<Viewport>,
    illumination: Illumination,
    lights: Buffer,
    background: Option<Background>,
    quantize: Option<Quantize>,
    placements: Vec<Placement>,
    indices: HashMap<u32, usize>,
    transparent: Vec<(usize, f32)>,
    plain: BindGroup,
    color: TextureView,
    depth: TextureView,
    resolved: TextureView,
    encode: RenderPipeline,
    resolve: BindGroup,
    clear: RenderPipeline,
}
impl Cache {
    pub fn new(g: &Gpu, s: &Scene, images: &Captures) -> Result<Option<Self>> {
        let layer = &s.layers[0];
        let r = Rect::full(SIDE, SIDE);
        if !s.lights.retainable()
            || !s.cubes.is_empty()
            || !s.rendered.is_empty()
            || !r.region(layer.data.viewport, false).valid()
        {
            return Ok(None);
        }
        let mut enc = g.device.create_command_encoder(&Default::default());
        let illumination = s.lights.prepare(g, &mut enc, images)?;
        g.queue.submit([enc.finish()]);
        let lights = g.buffer(
            &s.lights.light_data(Mat4::IDENTITY),
            Usage::STORAGE | Usage::COPY_DST,
        );
        let background = if layer
            .env
            .background_data(Camera::from(layer.data.camera), r, false)
            .is_some()
        {
            let pipeline = g.pipeline(Kind::Background, 1);
            let uniform = g.writable(BG_BYTES as _, Usage::UNIFORM);
            let group = layer
                .env
                .background_group(g, &pipeline.get_bind_group_layout(0), &uniform)
                .unwrap();
            Some(Background {
                uniform,
                group,
                pipeline,
            })
        } else {
            None
        };
        let target = |format| level(&texture(&g.device, [SIDE, SIDE, 1], format, 1, 1), 0, 0);
        let color = target(TARGET);
        let encode = g.pipeline(Kind::Encode, 1);
        let resolve = g.group(
            &encode.get_bind_group_layout(0),
            &[BindingResource::TextureView(&color)],
        );
        let capacity = s.items.len().next_power_of_two() as u64;
        if capacity * STRIDE_BYTES > g.device.limits().max_storage_buffer_binding_size as u64 {
            return Ok(None);
        }
        let updates = Updates::new(g, &s.items);
        let items = g.writable(capacity * STRIDE_BYTES, Usage::STORAGE);
        let slots = g.writable(capacity * 4, Usage::STORAGE);
        let instances = g.group(
            &g.instances,
            &[
                items.as_entire_binding(),
                updates.table.as_entire_binding(),
                slots.as_entire_binding(),
            ],
        );
        let mut cache = Self {
            updates,
            items,
            slots,
            instances,
            selection: Vec::with_capacity(capacity as usize),
            bundles: Vec::new(),
            dirty: true,
            frames: Vec::new(),
            illumination,
            lights,
            background,
            quantize: None,
            placements: Vec::with_capacity(s.items.len()),
            indices: HashMap::with_capacity(s.items.len()),
            transparent: Vec::with_capacity(s.items.len()),
            plain: crate::material::Material::default().group(g, images),
            color,
            depth: target(DEPTH),
            resolved: target(COLOR),
            encode,
            resolve,
            clear: g.pipeline(Kind::Clear, 1),
        };
        for it in &s.items {
            if !cache.insert(g, s, it, images) {
                return Ok(None);
            }
        }
        Ok(Some(cache))
    }

    pub fn remove(&mut self, id: u32) {
        if let Some(i) = self.indices.remove(&id) {
            self.dirty = true;
            self.updates.free.push(self.placements.swap_remove(i).slot);
            if let Some(moved) = self.placements.get(i) {
                self.indices.insert(moved.id, i);
            }
        }
    }
    // Restore scene order after membership changes. Draws can then walk
    // contiguous placements without hashing every visible ID for every eye.
    pub fn reindex(&mut self) {
        self.placements.sort_unstable_by_key(|p| p.id);
        for (i, p) in self.placements.iter().enumerate() {
            self.indices.insert(p.id, i);
        }
    }
    pub fn index(&self, id: u32) -> Option<usize> {
        self.indices.get(&id).copied()
    }
    pub fn insert(&mut self, g: &Gpu, s: &Scene, it: &Item, images: &Captures) -> bool {
        let Content::Surface(surface) = &it.content else {
            return false;
        };
        let (mesh, mat) = surface.as_ref();
        let r = Rect::full(SIDE, SIDE);
        if it.info.kind != X3D_ITEM_MESH
            || it.target != 0
            || it.info.layer != s.layers[0].data.ordinal
        {
            return false;
        }
        let rect = r.region(it.info.viewport, false);
        let clip = rect.intersect(r.region(it.clip, true));
        let triangles = mesh.topology == X3D_TRIANGLES;
        let viewport = self
            .frames
            .iter()
            .position(|f| f.rect == rect && f.triangles == triangles)
            .unwrap_or_else(|| {
                let camera = {
                    let uniform = g.writable(FRAME_BYTES as _, Usage::UNIFORM);
                    let group = s.lights.frame(
                        g,
                        &self.illumination,
                        &uniform,
                        &self.lights,
                        &g.empty_depth,
                        &g.empty,
                    );
                    Frame {
                        uniform,
                        group,
                        previous: [0.; FRAME_BYTES / 4],
                    }
                };
                self.frames.push(Viewport {
                    rect,
                    triangles,
                    camera,
                    masks: Vec::new(),
                });
                self.frames.len() - 1
            });
        let blend = mat.blended(mesh);
        if blend && self.quantize.is_none() {
            let temp = level(&texture(&g.device, [SIDE, SIDE, 1], TARGET, 1, 1), 0, 0);
            let pipeline = g.pipeline(Kind::Quantize, 1);
            let layout = pipeline.get_bind_group_layout(0);
            let groups =
                [&self.color, &temp].map(|v| g.group(&layout, &[BindingResource::TextureView(v)]));
            self.quantize = Some(Quantize {
                temp,
                groups,
                pipeline,
            });
        }
        let shape = mesh.shape(&mat.front);
        let primitive = mesh.primitive(g, &mat.front);
        let slot = match self.index(it.id) {
            Some(i) => self.placements[i].slot,
            None => {
                let Some(slot) = self.updates.free.pop() else {
                    return false;
                };
                slot
            }
        };
        // Replace the two uniform matrices with one aligned slot header.
        let mut f = item_data(s, &s.layers[0], SIDE, it, mesh, mat, blend);
        f[28] = f32::from_bits(slot);
        self.dirty |= !blend || self.index(it.id).is_some_and(|i| !self.placements[i].blend);
        let (uniform, item) = if triangles && !blend {
            write_buffer(
                g,
                &self.items,
                slot as u64 * STRIDE_BYTES,
                bytemuck::cast_slice(&f[28..]),
            );
            (None, self.instances.clone())
        } else {
            let uniform = g.buffer(&f[28..], Usage::UNIFORM | Usage::COPY_DST);
            let item = g.group(
                &g.retained,
                &[
                    uniform.as_entire_binding(),
                    self.updates.table.as_entire_binding(),
                ],
            );
            (Some(uniform), item)
        };
        let material = if mat.textured() {
            mat.group(g, images)
        } else {
            self.plain.clone()
        };
        let pipelines = [false, true].map(|flip| {
            g.pipeline(
                Kind::Surface {
                    retained: true,
                    shape,
                    solid: triangles && mesh.solid,
                    ccw: !triangles || mesh.ccw != flip,
                    blend,
                    env: it.env_range[1] > 0,
                },
                1,
            )
        });
        let placement = Placement {
            slot,
            id: it.id,
            flipped: it.model.determinant() < 0.,
            uniform,
            item,
            material,
            primitive,
            viewport,
            clip,
            shape,
            blend,
            pipelines,
            count: if triangles || mesh.ib.is_some() {
                mesh.count()
            } else {
                0
            },
        };
        if let Some(i) = self.index(it.id) {
            self.placements[i] = placement;
        } else {
            self.indices.insert(it.id, self.placements.len());
            self.placements.push(placement);
        }
        true
    }
    pub fn material(&mut self, g: &Gpu, s: &Scene, it: &Item, images: &Captures) -> bool {
        let Content::Surface(surface) = &it.content else {
            return false;
        };
        let (mesh, mat) = surface.as_ref();
        if mat.blended(mesh)
            || self.placements[self.indices[&it.id]].blend
            || mesh.topology == X3D_LINES
        {
            return self.insert(g, s, it, images);
        }
        let p = &mut self.placements[self.indices[&it.id]];
        self.dirty |= mat.textured() || p.material != self.plain;
        p.material = if mat.textured() {
            mat.group(g, images)
        } else {
            self.plain.clone()
        };
        let data = item_data(s, &s.layers[0], SIDE, it, mesh, mat, false);
        let (buffer, offset) = match &p.uniform {
            Some(buf) => (buf, 0),
            None => (&self.items, p.slot as u64 * STRIDE_BYTES),
        };
        write_buffer(g, buffer, offset + 16, bytemuck::cast_slice(&data[32..]));
        true
    }
    pub fn transform(&mut self, it: &Item) {
        let p = &mut self.placements[self.indices[&it.id]];
        let flip = it.model.determinant() < 0.;
        self.dirty |= !p.blend && flip != p.flipped && p.pipelines[0] != p.pipelines[1];
        p.flipped = flip;
        self.updates.data.push(Update {
            matrices: matrices(it),
            slot: p.slot,
            count: 0,
            padding: [0; 2],
        });
    }

    // Bundles cannot inherit bindings from a pass. Queue writes before each
    // eye's submit update the same bound camera and visibility buffers.
    fn record(&mut self, g: &Gpu, s: &Scene) {
        self.bundles.clear();
        let mut groups = std::collections::BTreeMap::new();
        for (i, p) in self.placements.iter().enumerate() {
            if p.blend || p.count == 0 || !p.clip.valid() {
                continue;
            }
            let pipeline = &p.pipelines[p.flipped as usize];
            let r = p.clip;
            // Lines and points already use instance_index for their geometry.
            let key = (
                pipeline,
                &p.material,
                p.viewport,
                [r.x, r.y, r.w, r.h],
                p.uniform.as_ref().map(|_| i),
            );
            groups.entry(key).or_insert_with(Vec::new).push(i);
        }
        let mut first = 0;
        for ((pipeline, material, viewport, _, _), indices) in groups {
            let frame = &self.frames[viewport];
            let head = &self.placements[indices[0]];
            let mut encoder =
                g.device
                    .create_render_bundle_encoder(&wgpu::RenderBundleEncoderDescriptor {
                        label: None,
                        color_formats: &[Some(TARGET)],
                        depth_stencil: Some(wgpu::RenderBundleDepthStencil {
                            format: DEPTH,
                            depth_read_only: false,
                            stencil_read_only: true,
                        }),
                        sample_count: 1,
                        multiview: None,
                    });
            encoder.set_pipeline(pipeline);
            encoder.set_bind_group(0, &frame.camera.group, &[]);
            encoder.set_bind_group(1, &head.item, &[]);
            encoder.set_bind_group(2, material, &[]);
            // Compare full packed vertex and index data, preserving first
            // occurrence order and scene order within each instance run.
            let mut meshes = HashMap::new();
            let mut runs = Vec::<Vec<usize>>::new();
            for i in indices {
                let Content::Surface(surface) = &s.items[i].content else {
                    unreachable!()
                };
                let mesh = &surface.0;
                let key = (
                    bytemuck::cast_slice::<_, u8>(&mesh.vertices),
                    mesh.indices.as_slice(),
                );
                let run = *meshes.entry(key).or_insert_with(|| {
                    runs.push(Vec::new());
                    runs.len() - 1
                });
                runs[run].push(i);
            }
            let draws = runs.len();
            let mut members = Vec::new();
            for run in runs {
                let p = &self.placements[run[0]];
                encoder.set_bind_group(3, &p.primitive, &[]);
                match p.shape {
                    Shape::Capture => {
                        let end = first + run.len() as u32;
                        encoder.draw(0..p.count * 2, first..end);
                        first = end;
                    }
                    Shape::Lines(wide) => encoder.draw(
                        0..(frame.rect.w.max(frame.rect.h) + 2) * if wide { 6 } else { 1 },
                        0..p.count / 2,
                    ),
                    Shape::Points => encoder.draw(0..4, 0..p.count),
                    _ => unreachable!(),
                }
                members.extend(run);
            }
            self.bundles.push(Bundle {
                commands: encoder.finish(&Default::default()),
                viewport,
                clip: head.clip,
                members,
                draws,
                active: false,
            });
        }
        self.dirty = false;
    }

    pub fn draw(
        &mut self,
        g: &Gpu,
        s: &Scene,
        (view, projection): (Mat4, Mat4),
        times: &mut Times,
    ) -> Result<()> {
        let layer = &s.layers[0];
        let region = Rect::full(SIDE, SIDE).region(layer.data.viewport, false);
        let start = cpu();
        for frame in &mut self.frames {
            let r = frame.rect;
            if r.valid() {
                frame.masks = s.session.visibility(&[projection * view], r.w, r.h)?;
            }
        }
        times.visible += cpu() - start;
        let start = cpu();
        self.transparent.clear();
        if self.dirty {
            self.record(g, s);
        }
        self.selection.clear();
        let mut opaque = 0;
        let mut upload = false;
        for bundle in &mut self.bundles {
            let masks = &self.frames[bundle.viewport].masks;
            bundle.active = false;
            for &i in &bundle.members {
                let p = &self.placements[i];
                let visible = masks[p.id as usize] != 0;
                opaque += visible as usize;
                bundle.active |= visible;
                if p.shape == Shape::Capture {
                    self.selection.push(if visible { p.slot } else { u32::MAX });
                    upload |= visible;
                }
            }
        }
        if upload {
            write_buffer(g, &self.slots, 0, bytemuck::cast_slice(&self.selection));
        }
        if self.quantize.is_some() {
            for (i, p) in self.placements.iter().enumerate() {
                if p.blend
                    && p.count != 0
                    && p.clip.valid()
                    && self.frames[p.viewport].masks[p.id as usize] != 0
                {
                    let it = &s.items[i];
                    self.transparent
                        .push((i, point(view, point(it.model, it.center)).z));
                }
            }
            self.transparent
                .sort_unstable_by(|a, b| a.1.total_cmp(&b.1).then(a.0.cmp(&b.0)));
        }
        let mut camera = Camera::from(layer.data.camera);
        camera.view = view;
        camera.host_projection = Some(projection);
        camera.ortho = projection.w_axis.w != 0.;
        if !s.lights.list.is_empty() {
            write_buffer(
                g,
                &self.lights,
                0,
                bytemuck::cast_slice(&s.lights.light_data(view)),
            );
        }
        if let Some(bg) = &self.background {
            let data = layer.env.background_data(camera, region, false).unwrap();
            write_buffer(g, &bg.uniform, 0, bytemuck::cast_slice(&data));
        }
        for frame in &mut self.frames {
            if !frame.rect.valid() {
                continue;
            }
            let eye = &mut frame.camera;
            let data = s.lights.camera(
                camera,
                frame.rect,
                layer.data.headlight != 0,
                frame.triangles,
                None,
            );
            if bytemuck::cast_slice::<_, u8>(&eye.previous) != bytemuck::cast_slice(&data) {
                write_buffer(g, &eye.uniform, 0, bytemuck::cast_slice(&data));
                eye.previous = data;
            }
        }
        times.groups += cpu() - start;
        let mut enc = g.device.create_command_encoder(&Default::default());
        self.updates.apply(g, &mut enc);
        times.prepared += opaque + self.transparent.len();
        times.drawn += opaque + self.transparent.len();

        {
            let mut pass = enc.begin_render_pass(&RenderPassDescriptor {
                color_attachments: &[Some(color(&self.color, Some(SKY)))],
                depth_stencil_attachment: Some(depth(&self.depth, Some(0.), false)),
                ..Default::default()
            });
            region.set(region, &mut pass, SIDE);
            pass.set_pipeline(&self.clear);
            pass.draw(0..3, 0..1);
            if let Some(bg) = &self.background {
                pass.set_pipeline(&bg.pipeline);
                pass.set_bind_group(0, &bg.group, &[]);
                pass.draw(0..3, 0..1);
            }
            for bundle in &self.bundles {
                if bundle.active {
                    self.frames[bundle.viewport]
                        .rect
                        .set(bundle.clip, &mut pass, SIDE);
                    pass.execute_bundles([&bundle.commands]);
                    times.pipelines += 1;
                    times.bindings += 3 + bundle.draws;
                    times.calls += bundle.draws;
                }
            }
            // Quantization between transparent draws starts a fresh pass.
            for (order, &(i, _)) in self.transparent.iter().enumerate() {
                let p = &self.placements[i];
                if order != 0 {
                    drop(pass);
                    let q = self.quantize.as_ref().unwrap();
                    for (target, group) in [&q.temp, &self.color].into_iter().zip(&q.groups) {
                        let mut round = enc.begin_render_pass(&RenderPassDescriptor {
                            color_attachments: &[Some(color(
                                target,
                                Some(wgpu::Color::TRANSPARENT),
                            ))],
                            ..Default::default()
                        });
                        round.set_pipeline(&q.pipeline);
                        round.set_bind_group(0, group, &[]);
                        round.draw(0..3, 0..1);
                    }
                    pass = enc.begin_render_pass(&RenderPassDescriptor {
                        color_attachments: &[Some(color(&self.color, None))],
                        depth_stencil_attachment: Some(depth(&self.depth, None, false)),
                        ..Default::default()
                    });
                }
                let frame = &self.frames[p.viewport];
                frame.rect.set(p.clip, &mut pass, SIDE);
                times.pipelines += 1;
                times.bindings += 4;
                times.calls += 1;
                pass.set_pipeline(&p.pipelines[p.flipped as usize]);
                pass.set_bind_group(0, &frame.camera.group, &[]);
                pass.set_bind_group(1, &p.item, &[]);
                pass.set_bind_group(2, &p.material, &[]);
                pass.set_bind_group(3, &p.primitive, &[]);
                p.shape.draw(&mut pass, p.count, frame.rect, 1);
            }
        }
        {
            let mut pass = enc.begin_render_pass(&RenderPassDescriptor {
                color_attachments: &[Some(color(&self.resolved, Some(wgpu::Color::TRANSPARENT)))],
                ..Default::default()
            });
            pass.set_pipeline(&self.encode);
            pass.set_bind_group(0, &self.resolve, &[]);
            pass.draw(0..3, 0..1);
        }
        let cmd = enc.finish();
        let start = cpu();
        g.queue.submit([cmd]);
        times.submit += cpu() - start;
        Ok(())
    }
}

// pixels.py uses independent snapshots. Exercise the retained resources too,
// including an unchanged camera, moving placement and an empty side view.
#[test]
#[ignore = "requires Vulkan and generated animated50.x3d in X3D_BENCH_DIR"]
fn retained_pixels() -> Result<()> {
    let path = std::path::PathBuf::from(std::env::var("X3D_BENCH_DIR")?).join("animated50.x3d");
    let g = Gpu::new()?;
    for path in [path, std::path::PathBuf::from("tests/mixed.x3d")] {
        compare_retained(&g, &path)?;
    }
    Ok(())
}

#[test]
#[ignore = "requires Vulkan and generated city100 and inline80 in X3D_BENCH_DIR"]
fn retained_multi_mesh() -> Result<()> {
    let dir = std::path::PathBuf::from(std::env::var("X3D_BENCH_DIR")?);
    let g = Gpu::new()?;
    for scene in ["city100.x3d", "inline80.x3d"] {
        compare_retained(&g, &dir.join(scene))?;
    }
    Ok(())
}

#[cfg(test)]
fn compare_retained(g: &Gpu, path: &std::path::Path) -> Result<()> {
    let mut session = Session::load(path, SIDE, SIDE)?;
    session.fit = false;
    let layer = unsafe { out(|p| x3d_session_layer(session.raw, 0, p))? };
    let room = inverse(Mat4::from_cols_array(&layer.camera.view));
    let cameras = super::views(&session, room, 0.)?;
    let mut scene = session.tick(g, 0., false)?;
    let mut reference = Session::load(path, SIDE, SIDE)?;
    reference.fit = false;
    super::views(&reference, room, 0.)?;
    reference.tick(g, 0., false)?;
    let mut images = Captures::new();
    let mut cache = Cache::new(g, &scene, &images)?;
    let mut previous = None;
    for (t, index) in [(0.01, 0), (0.2, 0), (0.3, 1), (0.4, 2)] {
        let before = created();
        super::advance(g, &mut scene, &mut cache, &images, t)?;
        let c = cache.as_mut().expect("expected persistent surfaces");
        if path.ends_with("mixed.x3d") {
            // A single nonzero slot moves among static placements.
            assert_eq!(c.updates.data.len(), 1);
            assert_ne!(c.updates.data[0].slot, 0);
        }
        let camera = cameras[index];
        let mut times = Times::default();
        if previous.is_some() {
            assert!(!c.dirty, "ordinary motion must reuse recorded commands");
        }
        c.draw(g, &scene, camera, &mut times)?;
        if path.ends_with("animated50.x3d") && index == 0 {
            assert_eq!(times.drawn, 2500);
            assert_eq!((times.pipelines, times.bindings, times.calls), (1, 4, 1));
        }
        assert!(c.updates.data.is_empty());
        assert_eq!(created(), before);
        let actual = Scene::readback(
            g,
            g.device.create_command_encoder(&Default::default()),
            c.resolved.texture(),
        )?;
        let snapshot = reference.tick(g, t, false)?;
        let expected = snapshot.pixels(g, SIDE, SIDE, 1, Some(camera), &mut images, None)?;
        assert_eq!(
            actual.iter().zip(&expected).filter(|(a, b)| a != b).count(),
            0
        );
        if let Some(last) = previous
            && path.ends_with("animated50.x3d")
        {
            assert!(actual != last);
        }
        previous = Some(actual);
    }
    Ok(())
}

#[test]
#[ignore = "requires Vulkan and generated scenes in X3D_BENCH_DIR"]
fn retained_cave_views() -> Result<()> {
    let dir = std::path::PathBuf::from(std::env::var("X3D_BENCH_DIR")?);
    let g = Gpu::new()?;
    for (name, meshes, last_frame) in [("city100", 4, 3), ("inline80", 4, 3), ("animated50", 1, 4)]
    {
        let mut session = Session::load(&dir.join(format!("{name}.x3d")), SIDE, SIDE)?;
        session.fit = false;
        let layer = unsafe { out(|p| x3d_session_layer(session.raw, 0, p))? };
        let mut room = inverse(Mat4::from_cols_array(&layer.camera.view));
        super::views(&session, room, 0.)?;
        let mut scene = session.tick(&g, 0., false)?;
        let mut images = Captures::new();
        let mut cache = Cache::new(&g, &scene, &images)?;
        // Match the benchmark's two warmups and first measured frame.
        for frame in 1..=last_frame {
            if frame == 4 {
                // Inside the box grid, exercise partial visibility on every wall.
                room = Mat4::from_translation(glam::Vec3::new(49., 1., -49.));
            }
            let t = frame as f64 / 90.;
            let cameras = super::views(scene.session, room, t)?;
            assert_eq!(cameras.len(), 12);
            super::advance(&g, &mut scene, &mut cache, &images, t)?;
            let c = cache.as_mut().expect("expected retained CAVE rendering");
            let mut outputs = Vec::new();
            for &camera in &cameras {
                // Reset per eye, including commands charged at bundle replay.
                let mut times = Times::default();
                c.draw(&g, &scene, camera, &mut times)?;
                if frame >= 3 {
                    let pixels = Scene::readback(
                        &g,
                        g.device.create_command_encoder(&Default::default()),
                        c.resolved.texture(),
                    )?;
                    outputs.push((pixels, times));
                }
                g.device.poll(wgpu::PollType::wait_indefinitely())?;
            }
            if frame < 3 {
                continue;
            }
            assert_eq!(outputs.len(), cameras.len());
            for (eye, ((actual, times), camera)) in outputs.into_iter().zip(cameras).enumerate() {
                let (view, projection) = camera;
                let visible = scene
                    .session
                    .visibility(&[projection * view], SIDE, SIDE)?
                    .into_iter()
                    .filter(|&mask| mask != 0)
                    .count();
                let expected = scene.pixels(&g, SIDE, SIDE, 1, Some(camera), &mut images, None)?;
                let label = format!("{name} frame={frame} view={eye}");
                println!(
                    "{label} visible={visible} draws={} pipelines={} bindings={} match={}",
                    times.calls,
                    times.pipelines,
                    times.bindings,
                    actual == expected
                );
                assert!(visible == 0 || times.calls > 0, "{label}: missing draws");
                assert!(
                    frame != 4 || visible > 0,
                    "{label}: expected a populated view"
                );
                assert_eq!(times.drawn, visible, "{label}");
                // One opaque bundle per populated eye, one draw per mesh.
                let commands = if visible == 0 {
                    (0, 0, 0)
                } else {
                    (1, 3 + meshes, meshes)
                };
                assert_eq!(
                    (times.pipelines, times.bindings, times.calls),
                    commands,
                    "{label}"
                );
                assert!(actual == expected, "{label}: image mismatch");
            }
        }
    }
    assert_eq!(crate::gpu::validation_errors(), 0, "Vulkan validation errors");
    Ok(())
}
