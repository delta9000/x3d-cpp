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
    eyes: Vec<Frame>,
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

struct Placement {
    slot: u32,
    id: u32,
    flipped: bool,
    uniform: Buffer,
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
    frames: Vec<Viewport>,
    illumination: Illumination,
    lights: Buffer,
    background: Option<Background>,
    quantize: Option<Quantize>,
    placements: Vec<Placement>,
    indices: HashMap<u32, usize>,
    visible: Vec<(usize, f32)>,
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
        let mut cache = Self {
            updates: Updates::new(g, &s.items),
            frames: Vec::new(),
            illumination,
            lights,
            background,
            quantize: None,
            placements: Vec::with_capacity(s.items.len()),
            indices: HashMap::with_capacity(s.items.len()),
            visible: Vec::with_capacity(s.items.len()),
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
                let eyes = (0..12)
                    .map(|_| {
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
                    })
                    .collect();
                self.frames.push(Viewport {
                    rect,
                    triangles,
                    eyes,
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
        let uniform = g.buffer(&f[28..], Usage::UNIFORM | Usage::COPY_DST);
        let item = g.group(
            &g.retained,
            &[
                uniform.as_entire_binding(),
                self.updates.table.as_entire_binding(),
            ],
        );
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
        p.material = if mat.textured() {
            mat.group(g, images)
        } else {
            self.plain.clone()
        };
        let data = item_data(s, &s.layers[0], SIDE, it, mesh, mat, false);
        write_buffer(g, &p.uniform, 16, bytemuck::cast_slice(&data[32..]));
        true
    }
    pub fn transform(&mut self, it: &Item) {
        let p = &mut self.placements[self.indices[&it.id]];
        p.flipped = it.model.determinant() < 0.;
        self.updates.data.push(Update {
            matrices: matrices(it),
            slot: p.slot,
            count: 0,
            padding: [0; 2],
        });
    }

    pub fn draw(
        &mut self,
        g: &Gpu,
        s: &Scene,
        index: usize,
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
        self.visible.clear();
        let mut transparent = false;
        for (i, p) in self.placements.iter().enumerate() {
            if p.count == 0 || !p.clip.valid() || self.frames[p.viewport].masks[p.id as usize] == 0
            {
                continue;
            }
            let z = if p.blend {
                transparent = true;
                let it = &s.items[i];
                point(view, point(it.model, it.center)).z
            } else {
                f32::NEG_INFINITY
            };
            self.visible.push((i, z));
        }
        if transparent {
            self.visible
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
            let eye = &mut frame.eyes[index];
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
        times.prepared += self.visible.len();
        times.drawn += self.visible.len();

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
            let mut blended = false;
            let mut current = None;
            let mut pipeline = None;
            let mut material = None;
            for &(i, _) in &self.visible {
                let p = &self.placements[i];
                if blended && p.blend {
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
                    current = None;
                    pipeline = None;
                    material = None;
                }
                blended |= p.blend;
                let frame = &self.frames[p.viewport];
                if current != Some((p.viewport, p.clip)) {
                    frame.rect.set(p.clip, &mut pass, SIDE);
                    pass.set_bind_group(0, &frame.eyes[index].group, &[]);
                    current = Some((p.viewport, p.clip));
                }
                let next = &p.pipelines[p.flipped as usize];
                if pipeline != Some(next) {
                    pass.set_pipeline(next);
                    pipeline = Some(next);
                }
                pass.set_bind_group(1, &p.item, &[]);
                if material != Some(&p.material) {
                    pass.set_bind_group(2, &p.material, &[]);
                    material = Some(&p.material);
                }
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
        c.draw(g, &scene, index, camera, &mut Times::default())?;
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
