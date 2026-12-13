// Persistent opaque triangle pass. The offscreen renderer still handles
// captures, compositing, view-dependent lighting and near-plane clipping.
use super::{SIDE, Times, cpu};
use crate::{
    camera::*,
    feed::*,
    ffi::*,
    gpu::*,
    material::Captures,
    mesh::screen,
    render::{SKY, item_data},
};
use anyhow::Result;
use glam::{Mat4, Vec2, Vec3};
use std::{collections::HashMap, ops::Range};
use wgpu::{
    BindGroup, BindingResource, Buffer, BufferBinding, BufferSize, BufferUsages as Usage,
    RenderPassDescriptor, RenderPipeline, TextureView,
};

struct Eye {
    uniform: Buffer,
    group: BindGroup,
    previous: [f32; FRAME_BYTES / 4],
}

// Suballocate projected positions. The queue consumes one contiguous span
// per touched page before the eye's pass. Submission orders reuse across eyes.
struct Page {
    buffer: Buffer,
    data: Vec<[f32; 8]>,
    free: Vec<Range<usize>>,
    dirty: Range<usize>,
}
impl Page {
    fn take(&mut self, n: usize) -> Option<usize> {
        let i = self.free.iter().position(|r| r.len() >= n)?;
        let start = self.free[i].start;
        self.free[i].start += n;
        if self.free[i].is_empty() {
            self.free.swap_remove(i);
        }
        Some(start)
    }
    fn flush(&mut self, g: &Gpu) {
        if !self.dirty.is_empty() {
            g.queue.write_buffer(
                &self.buffer,
                (self.dirty.start * 32) as _,
                bytemuck::cast_slice(&self.data[self.dirty.clone()]),
            );
            self.dirty = self.data.len()..0;
        }
    }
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
    page: usize,
    range: Range<usize>,
    pipelines: [RenderPipeline; 2],
    count: u32,
}
pub(super) struct Cache {
    updates: Updates,
    eyes: Vec<Eye>,
    pages: Vec<Page>,
    placements: HashMap<u32, Placement>,
    visible: Vec<usize>,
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
        if !s.lights.simple()
            || layer.env.has_background()
            || !s.cubes.is_empty()
            || !s.rendered.is_empty()
            || r.region(layer.data.viewport, false) != r
            || s.items.is_empty()
        {
            return Ok(None);
        }
        let mut enc = g.device.create_command_encoder(&Default::default());
        let illum = s.lights.prepare(g, &mut enc, images)?;
        let shadows =
            s.lights
                .shadows(g, &mut enc, &illum, Mat4::IDENTITY, &[], None, s.session)?;
        let eyes = (0..12)
            .map(|_| {
                let uniform = g.writable(FRAME_BYTES as _, Usage::UNIFORM);
                let group = s.lights.frame(
                    g,
                    &illum,
                    &uniform,
                    &shadows.lights,
                    &shadows.depth,
                    &g.empty,
                );
                Eye {
                    uniform,
                    group,
                    previous: [0.; FRAME_BYTES / 4],
                }
            })
            .collect();
        let target = |format| level(&texture(&g.device, [SIDE, SIDE, 1], format, 1, 1), 0, 0);
        let color = target(TARGET);
        let encode = g.pipeline(Kind::Encode, 1);
        let resolve = g.group(
            &encode.get_bind_group_layout(0),
            &[BindingResource::TextureView(&color)],
        );
        let mut cache = Self {
            updates: Updates::new(g, s.items.len()),
            eyes,
            pages: Vec::new(),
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
        if let Some(p) = self.placements.remove(&id) {
            self.pages[p.page].free.push(p.range);
        }
    }
    pub fn insert(&mut self, g: &Gpu, s: &Scene, it: &Item, images: &Captures) -> bool {
        let Content::Surface(surface) = &it.content else {
            return false;
        };
        let (mesh, mat) = surface.as_ref();
        let r = Rect::full(SIDE, SIDE);
        if it.info.kind != X3D_ITEM_MESH
            || mesh.topology != X3D_TRIANGLES
            || mesh.count() == 0
            || mat.blended(mesh)
            || it.target != 0
            || it.info.layer != s.layers[0].data.ordinal
            || r.region(it.info.viewport, false) != r
            || r.region(it.clip, true) != r
        {
            return false;
        }
        let n = mesh.vertices.len();
        if n * 32 > g.device.limits().max_storage_buffer_binding_size as usize {
            return false;
        }
        let size = n.next_multiple_of(
            (g.device.limits().min_storage_buffer_offset_alignment as usize).div_ceil(32),
        );
        let (page, start) = self
            .pages
            .iter_mut()
            .enumerate()
            .find_map(|(i, p)| p.take(size).map(|a| (i, a)))
            .unwrap_or_else(|| {
                let capacity = size.max(1 << 17);
                self.pages.push(Page {
                    buffer: g.writable((capacity * 32) as _, Usage::STORAGE),
                    data: vec![[0.; 8]; capacity],
                    free: vec![size..capacity],
                    dirty: capacity..0,
                });
                (self.pages.len() - 1, 0)
            });
        let primitive = g.group(
            &g.prim,
            &[
                mesh.vb.as_entire_binding(),
                mesh.ib.as_ref().unwrap_or(&g.empty).as_entire_binding(),
                BindingResource::Buffer(BufferBinding {
                    buffer: &self.pages[page].buffer,
                    offset: (start * 32) as _,
                    size: BufferSize::new((n * 32) as _),
                }),
            ],
        );
        let f = item_data(s, &s.layers[0], SIDE, it, mesh, mat, false);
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
                    shape: Shape::Capture,
                    solid: mesh.solid,
                    ccw: mesh.ccw != flip,
                    blend: false,
                    env: false,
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
                page,
                range: start..start + size,
                pipelines,
                count: mesh.count(),
            },
        );
        true
    }
    pub fn material(&mut self, g: &Gpu, s: &Scene, it: &Item, images: &Captures) -> bool {
        let Content::Surface(surface) = &it.content else {
            return false;
        };
        let (mesh, mat) = surface.as_ref();
        if mat.blended(mesh) {
            return false;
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
    ) -> Result<bool> {
        let r = Rect::full(SIDE, SIDE);
        let start = cpu();
        let masks = s.session.visibility(&[projection * view], SIDE, SIDE)?;
        times.visible += cpu() - start;
        let start = cpu();
        self.visible.clear();
        self.visible.extend(
            s.items
                .iter()
                .enumerate()
                .filter_map(|(i, it)| (masks[it.id as usize] != 0).then_some(i)),
        );
        let eye = &mut self.eyes[index];
        let layer = &s.layers[0];
        let mut camera = Camera::from(layer.data.camera);
        camera.view = view;
        camera.host_projection = Some(projection);
        let data = s
            .lights
            .camera(camera, r, layer.data.headlight != 0, true, None);
        if bytemuck::cast_slice::<_, u8>(&eye.previous) != bytemuck::cast_slice(&data) {
            g.queue
                .write_buffer(&eye.uniform, 0, bytemuck::cast_slice(&data));
            eye.previous = data;
        }
        times.groups += cpu() - start;
        let mut enc = g.device.create_command_encoder(&Default::default());
        self.updates.apply(g, &mut enc, &self.placements);
        for &i in &self.visible {
            let it = &s.items[i];
            let p = &self.placements[&it.id];
            let Content::Surface(surface) = &it.content else {
                unreachable!()
            };
            let mesh = &surface.0;
            let mvp = projection * (view * it.model);
            let page = &mut self.pages[p.page];
            let start = p.range.start;
            let end = start + mesh.vertices.len();
            for (out, v) in page.data[start..end].iter_mut().zip(&mesh.vertices) {
                let c = mvp * Vec3::from_slice(v).extend(1.);
                if mesh.ib.is_some() && c.w - c.z < 0. {
                    // Preserve any pending transform copies for subsequent eyes.
                    let cmd = enc.finish();
                    let start = cpu();
                    g.queue.submit([cmd]);
                    times.submit += cpu() - start;
                    return Ok(false);
                }
                *out = screen(c, Vec2::splat(SIDE as _), r);
            }
            page.dirty.start = page.dirty.start.min(start);
            page.dirty.end = page.dirty.end.max(end);
        }
        for page in &mut self.pages {
            page.flush(g)
        }
        times.prepared += self.visible.len();
        times.drawn += self.visible.len();

        {
            let mut pass = enc.begin_render_pass(&RenderPassDescriptor {
                color_attachments: &[Some(color(&self.color, Some(SKY)))],
                depth_stencil_attachment: Some(depth(&self.depth, Some(0.), false)),
                ..Default::default()
            });
            pass.set_pipeline(&self.clear);
            pass.draw(0..3, 0..1);
            pass.set_bind_group(0, &eye.group, &[]);
            for &i in &self.visible {
                let it = &s.items[i];
                let p = &self.placements[&it.id];
                pass.set_pipeline(&p.pipelines[(it.model.determinant() < 0.) as usize]);
                pass.set_bind_group(1, &p.item, &[]);
                pass.set_bind_group(2, &p.material, &[]);
                pass.set_bind_group(3, &p.primitive, &[]);
                pass.draw(0..p.count, 0..1);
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
        Ok(true)
    }
}

// pixels.py uses independent snapshots. Exercise the retained resources too,
// including an unchanged camera, moving placement and an empty side view.
#[test]
#[ignore = "requires Vulkan and generated animated50.x3d in X3D_BENCH_DIR"]
fn retained_pixels() -> Result<()> {
    let path = std::path::PathBuf::from(std::env::var("X3D_BENCH_DIR")?).join("animated50.x3d");
    let g = Gpu::new()?;
    let mut session = Session::load(&path, SIDE, SIDE)?;
    session.fit = false;
    let layer = unsafe { out(|p| x3d_session_layer(session.raw, 0, p))? };
    let room = inverse(Mat4::from_cols_array(&layer.camera.view));
    let cameras = super::views(&session, room, 0.)?;
    let mut scene = session.tick(&g, 0., false)?;
    let mut reference = Session::load(&path, SIDE, SIDE)?;
    reference.fit = false;
    super::views(&reference, room, 0.)?;
    reference.tick(&g, 0., false)?;
    let mut images = Captures::new();
    let mut cache = Cache::new(&g, &scene, &images)?;
    let mut previous = None;
    for (t, index) in [(0.01, 0), (0.2, 0), (0.3, 1), (0.4, 2)] {
        let before = created();
        super::advance(&g, &mut scene, &mut cache, &images, t)?;
        let c = cache.as_mut().expect("expected persistent surfaces");
        let camera = cameras[index];
        assert!(c.draw(&g, &scene, index, camera, &mut Times::default())?);
        assert_eq!(created(), before);
        let actual = Scene::readback(
            &g,
            g.device.create_command_encoder(&Default::default()),
            c.resolved.texture(),
        )?;
        let snapshot = reference.tick(&g, t, false)?;
        let expected = snapshot.pixels(&g, SIDE, SIDE, 1, Some(camera), &mut images, None)?;
        assert_eq!(
            actual.iter().zip(&expected).filter(|(a, b)| a != b).count(),
            0
        );
        if let Some(last) = previous {
            assert!(actual != last);
        }
        previous = Some(actual);
    }
    Ok(())
}
