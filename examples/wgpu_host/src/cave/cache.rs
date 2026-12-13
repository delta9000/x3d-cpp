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
// Pack the transform delta into a single queue write. Copies into the
// existing item uniforms precede the first retained pass of the frame.
type Matrices = [[f32; 16]; 2];
const MATRIX_BYTES: u64 = std::mem::size_of::<Matrices>() as u64;
struct Updates {
    upload: Buffer,
    ids: Vec<u32>,
    data: Vec<Matrices>,
}
impl Updates {
    fn new(g: &Gpu, n: usize) -> Self {
        Self {
            upload: g.writable(n as u64 * MATRIX_BYTES, Usage::COPY_SRC),
            ids: Vec::with_capacity(n),
            data: Vec::with_capacity(n),
        }
    }
    fn apply(
        &mut self,
        g: &Gpu,
        enc: &mut wgpu::CommandEncoder,
        placements: &HashMap<u32, Placement>,
    ) {
        if self.ids.is_empty() {
            return;
        }
        g.queue
            .write_buffer(&self.upload, 0, bytemuck::cast_slice(&self.data));
        for (i, id) in self.ids.drain(..).enumerate() {
            enc.copy_buffer_to_buffer(
                &self.upload,
                i as u64 * MATRIX_BYTES,
                &placements[&id].uniform,
                0,
                MATRIX_BYTES,
            );
        }
        self.data.clear();
    }
}

struct Placement {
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
    placements: HashMap<u32, Placement>,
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
            updates: Updates::new(g, s.items.len()),
            frames: Vec::new(),
            illumination,
            lights,
            background,
            quantize: None,
            placements: Default::default(),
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
        self.placements.remove(&id);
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
        let f = item_data(s, &s.layers[0], SIDE, it, mesh, mat, blend);
        let uniform = g.buffer(&f, Usage::UNIFORM | Usage::COPY_DST);
        let item = g.group(&g.item, &[uniform.as_entire_binding()]);
        let material = if mat.textured() {
            mat.group(g, images)
        } else {
            self.plain.clone()
        };
        let pipelines = [false, true].map(|flip| {
            g.pipeline(
                Kind::Surface {
                    shape,
                    solid: triangles && mesh.solid,
                    ccw: !triangles || mesh.ccw != flip,
                    blend,
                    env: it.env_range[1] > 0,
                },
                1,
            )
        });
        self.placements.insert(
            it.id,
            Placement {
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
            },
        );
        true
    }
    pub fn material(&mut self, g: &Gpu, s: &Scene, it: &Item, images: &Captures) -> bool {
        let Content::Surface(surface) = &it.content else {
            return false;
        };
        let (mesh, mat) = surface.as_ref();
        if mat.blended(mesh) || self.placements[&it.id].blend || mesh.topology == X3D_LINES {
            return self.insert(g, s, it, images);
        }
        let p = self.placements.get_mut(&it.id).unwrap();
        p.material = if mat.textured() {
            mat.group(g, images)
        } else {
            self.plain.clone()
        };
        let data = item_data(s, &s.layers[0], SIDE, it, mesh, mat, false);
        g.queue
            .write_buffer(&p.uniform, MATRIX_BYTES, bytemuck::cast_slice(&data[32..]));
        true
    }
    pub fn begin_updates(&mut self, g: &Gpu, n: usize) {
        debug_assert!(self.updates.ids.is_empty());
        if n as u64 * MATRIX_BYTES > self.updates.upload.size() {
            self.updates = Updates::new(g, n.next_power_of_two());
        }
        self.visible.reserve(n.saturating_sub(self.visible.len()));
    }
    pub fn transform(&mut self, it: &Item) {
        self.updates.ids.push(it.id);
        self.updates.data.push([
            it.model.to_cols_array(),
            inverse(it.model).transpose().to_cols_array(),
        ]);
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
        for (i, it) in s.items.iter().enumerate() {
            let p = &self.placements[&it.id];
            if p.count == 0 || !p.clip.valid() || self.frames[p.viewport].masks[it.id as usize] == 0
            {
                continue;
            }
            let z = if p.blend {
                transparent = true;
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
            g.queue.write_buffer(
                &self.lights,
                0,
                bytemuck::cast_slice(&s.lights.light_data(view)),
            );
        }
        if let Some(bg) = &self.background {
            let data = layer.env.background_data(camera, region, false).unwrap();
            g.queue
                .write_buffer(&bg.uniform, 0, bytemuck::cast_slice(&data));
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
                g.queue
                    .write_buffer(&eye.uniform, 0, bytemuck::cast_slice(&data));
                eye.previous = data;
            }
        }
        times.groups += cpu() - start;
        let mut enc = g.device.create_command_encoder(&Default::default());
        self.updates.apply(g, &mut enc, &self.placements);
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
            for &(i, _) in &self.visible {
                let it = &s.items[i];
                let p = &self.placements[&it.id];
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
                }
                blended |= p.blend;
                let frame = &self.frames[p.viewport];
                if current != Some((p.viewport, p.clip)) {
                    frame.rect.set(p.clip, &mut pass, SIDE);
                    pass.set_bind_group(0, &frame.eyes[index].group, &[]);
                    current = Some((p.viewport, p.clip));
                }
                pass.set_pipeline(&p.pipelines[(it.model.determinant() < 0.) as usize]);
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
        let camera = cameras[index];
        c.draw(g, &scene, index, camera, &mut Times::default())?;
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
