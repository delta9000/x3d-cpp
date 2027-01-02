// Persistent surface pass of the first layer for the twelve CAVE views.
//
// Exact mode reproduces the snapshot renderer pixel for pixel: capture entry
// points, float intermediates and rounding before every blend. Live mode draws
// eligible triangles with the browser's vs and fs from vertex buffers and
// blends straight into an 8-bit target. Smooth mode is live mode with four
// samples per pixel.
//
// What cannot be kept is drawn by the full renderer over the kept surfaces,
// sharing their depth: particles and consumers of captured images join the
// back-to-front list, volumes and splats follow it, then the later layers.
//
// A first layer that is not active keeps its own camera in every eye. The host
// cameras then belong to the full renderer's pass over a later layer.
#[cfg(test)]
use super::SIDE;
use super::{Eye, Retained, Source, Times, Visibility, cpu};
use crate::{
    camera::*,
    feed::*,
    ffi::*,
    gpu::*,
    lighting::{Illumination, Lights},
    material::{Captures, Requests},
    mesh::{Mesh, Part, Screen},
    program::Pass,
    render::{Draw, FOG_WORD, fog_words, item_data},
    shadow::{ShadowMaps, ShadowVisibility},
};
use anyhow::{Context, Result, ensure};
use glam::Mat4;
use std::{
    collections::{BTreeSet, HashMap},
    ops::Range,
    sync::Arc,
};
use wgpu::{
    BindGroup, BindingResource, Buffer, BufferUsages as Usage, IndexFormat, RenderPass,
    RenderPassDescriptor, RenderPipeline, TextureFormat, TextureView,
};

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Mode {
    Exact,
    Live,
    /// Live, with four samples per pixel.
    Smooth,
}
impl Mode {
    /// Samples per pixel of the depth target.
    pub fn samples(self) -> u32 {
        if self == Self::Smooth { 4 } else { 1 }
    }
}

struct Frame {
    uniform: Buffer,
    group: BindGroup,
    previous: [f32; FRAME_BYTES / 4],
}
struct Viewport {
    rect: Rect,
    triangles: bool,
    camera: Frame,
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

// Update in shaders/transforms.slang has a 16-byte aligned stride. The first record also carries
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
    // Where `data` may hold a slot's update.
    at: Vec<u32>,
}
impl Updates {
    fn new(g: &Gpu, n: usize) -> Self {
        let table = g.writable((n * size_of::<Matrices>()) as u64, Usage::STORAGE);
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
            at: vec![0; n],
        }
    }
    // The last update of a slot wins. A host may apply several deltas before
    // it draws, and the scatter pass runs in no order.
    fn push(&mut self, update: Update) {
        let at = &mut self.at[update.slot as usize];
        match self.data.get_mut(*at as usize) {
            Some(old) if old.slot == update.slot => *old = update,
            _ => {
                *at = self.data.len() as u32;
                self.data.push(update);
            }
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

// Items are ordered by ID.
fn find(items: &[Item], id: u32) -> usize {
    match items.get(id as usize) {
        Some(it) if it.id == id => id as usize,
        _ => items.binary_search_by_key(&id, |it| it.id).unwrap(),
    }
}

fn due_targets(s: &Scene) -> impl Iterator<Item = u64> {
    let rendered = s.rendered.iter().filter(|t| t.due).map(|t| t.target);
    rendered.chain(s.cubes.iter().filter(|c| c.due).map(|c| c.target))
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

// A surface of the first layer that is rebuilt for every eye.
struct Extra {
    frame: usize,
    pipeline: RenderPipeline,
    primitives: Vec<BindGroup>,
}
#[derive(Clone, Copy)]
enum Blended {
    Kept(usize),
    Extra(usize),
}

// One mesh within a group sharing pipeline, material, viewport and clip.
// Keep the ID and slot together so selection never walks the GPU handles.
struct Run {
    group: usize,
    mesh: usize,
    members: Vec<(u32, u32)>,
}
#[derive(Default)]
struct Selection {
    slots: Vec<u32>,
    draws: Vec<(usize, Range<u32>)>,
}
struct Placement {
    mapped: bool,
    slot: u32,
    id: u32,
    flipped: bool,
    uniform: Option<Buffer>,
    item: BindGroup,
    material: BindGroup,
    // For each part of the mesh, if the shape reads it as storage.
    primitives: Vec<BindGroup>,
    viewport: usize,
    clip: Rect,
    shape: Shape,
    blend: bool,
    // Of what the placement draws now: a mirrored one turns the other way.
    kind: Kind,
    pipeline: RenderPipeline,
    count: u32,
    parts: Arc<[Part]>,
}
impl Placement {
    // Instanced triangles select placement slots through `instances`.
    fn issue(&self, pass: &mut RenderPass, r: Rect, instances: Range<u32>) {
        for (i, part) in self.parts.iter().enumerate() {
            if let Some(group) = self.primitives.get(i) {
                pass.set_bind_group(3, group, &[]);
            }
            match self.shape {
                Shape::Triangles { mapped: true, .. } => {
                    pass.draw(0..part.count, instances.clone())
                }
                Shape::Triangles { .. } => {
                    pass.set_vertex_buffer(0, Some(part.vb.slice(..)));
                    if let Some(ib) = &part.ib {
                        pass.set_index_buffer(ib.slice(..), IndexFormat::Uint32);
                        pass.draw_indexed(0..part.count, 0, instances.clone());
                    } else {
                        pass.draw(0..part.count, instances.clone());
                    }
                }
                Shape::Capture => pass.draw(0..part.count * 2, instances.clone()),
                Shape::Corners(_) => pass.draw(part.corners(), instances.clone()),
                shape => shape.draw(pass, part, r, 1),
            }
        }
    }
    fn instanced(&self) -> bool {
        !self.blend && self.shape.surface()
    }
}
pub struct Cache {
    full: Rect,
    mode: Mode,
    format: TextureFormat,
    updates: Updates,
    items: Buffer,
    // What `items` holds, so a change to every item is one buffer write.
    mirror: Vec<u8>,
    slots: Buffer,
    instances: BindGroup,
    runs: Vec<Run>,
    blended: Vec<usize>,
    selected: Option<(Visibility, usize)>,
    eyes: [Selection; 16],
    packed: Vec<u32>,
    dirty: bool,
    frames: Vec<Viewport>,
    illumination: Illumination,
    lights: Buffer,
    shadows: ShadowMaps,
    // Casters of the shadowed projectors in the space of the current eye.
    casters: Buffer,
    caster_nodes: Vec<[f32; 4]>,
    // The first layer draws through its own camera: it is not active, or every
    // layer does. `own` is that camera and its masks for one frame.
    own_camera: bool,
    own: Option<(Visibility, Camera, Visibility)>,
    background: Option<Background>,
    quantize: Option<Quantize>,
    placements: Vec<Placement>,
    indices: HashMap<u32, usize>,
    // Eye distance and scene index order the transparent surfaces.
    transparent: Vec<(f32, u32, Blended)>,
    // Items the full renderer draws: surfaces merged by distance, and volumes
    // and splats drawn after all surfaces.
    dynamic: BTreeSet<u32>,
    overlaid: BTreeSet<u32>,
    later_layers: bool,
    // Images the runtime asked for since this cache last drew them.
    requested: Requests,
    captured: Captures,
    // Live drawing needs a float target under the full renderer's passes.
    live_color: Option<TextureView>,
    float_color: Option<TextureView>,
    plain: BindGroup,
    output: TextureFormat,
    color: Option<TextureView>,
    outputs: Option<(TextureView, TextureView)>,
    encode: Option<(RenderPipeline, BindGroup)>,
    clear: RenderPipeline,
}
impl Cache {
    pub fn new(
        g: &Gpu,
        s: &Scene,
        images: &Captures,
        mode: Mode,
        [width, height]: [u32; 2],
        output: TextureFormat,
    ) -> Result<Option<Self>> {
        anyhow::ensure!(
            matches!(
                output,
                TextureFormat::Rgba8Unorm | TextureFormat::Bgra8Unorm
            ),
            "output must be Rgba8Unorm or Bgra8Unorm"
        );
        anyhow::ensure!(
            mode != Mode::Exact || g.device.features().contains(Gpu::FEATURES),
            "exact mode needs blendable float targets"
        );
        let format = if mode == Mode::Exact { TARGET } else { output };
        let Some(layer) = s.layers.first() else {
            return Ok(None);
        };
        let r = Rect::full(width, height);
        anyhow::ensure!(
            r.valid() && width.max(height) <= g.device.limits().max_texture_dimension_2d,
            "invalid cache extent"
        );
        // The full passes need float targets.
        let later_layers = s.layers.len() > 1;
        if (later_layers && !g.device.features().contains(Gpu::FEATURES))
            || !r.region(layer.data.viewport, false).valid()
        {
            return Ok(None);
        }
        let mut enc = g.device.create_command_encoder(&Default::default());
        let illumination = s.lights.prepare(g, &mut enc, images)?;
        g.queue.submit([enc.finish()]);
        let lights = g.buffer(
            &s.lights.light_data(Mat4::IDENTITY, None),
            Usage::STORAGE | Usage::COPY_DST,
        );
        let background = if layer
            .env
            .background_data(Camera::from(layer.camera), r, false)
            .is_some()
        {
            let pipeline = g.pipeline_for(Kind::Background, mode.samples(), format);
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
        // Borrowed live draws allocate neither attachment. Only exact
        // rendering needs a private floating-point colour intermediate.
        let (color, encode) = if mode != Mode::Exact {
            (None, None)
        } else {
            let color = level(&texture(&g.device, [width, height, 1], format, 1, 1), 0, 0);
            let encode = g.pipeline_for(Kind::Encode, 1, output);
            let resolve = g.group(
                &encode.get_bind_group_layout(0),
                &[BindingResource::TextureView(&color)],
            );
            (Some(color), Some((encode, resolve)))
        };
        let capacity = s.items.len().next_power_of_two() as u64;
        if capacity * STRIDE_BYTES > g.device.limits().max_storage_buffer_binding_size {
            return Ok(None);
        }
        let updates = Updates::new(g, capacity as usize);
        let items = g.writable(capacity * STRIDE_BYTES, Usage::STORAGE);
        // One u32 per visible instance, at most one per eye in a mask.
        let slots = g.writable(capacity * 16 * 4, Usage::STORAGE);
        let instances = g.group(
            &g.instances,
            &[
                items.as_entire_binding(),
                updates.table.as_entire_binding(),
                slots.as_entire_binding(),
            ],
        );
        let mut cache = Self {
            full: r,
            output,
            mode,
            format,
            updates,
            items,
            mirror: vec![0; (capacity * STRIDE_BYTES) as usize],
            slots,
            instances,
            runs: Vec::new(),
            blended: Vec::new(),
            selected: None,
            eyes: Default::default(),
            packed: Vec::new(),
            dirty: true,
            frames: Vec::new(),
            illumination,
            lights,
            shadows: ShadowMaps::new(g),
            casters: g.empty.clone(),
            caster_nodes: Vec::new(),
            own_camera: layer.data.active == 0 || s.session.own_cameras.get(),
            own: None,
            background,
            quantize: None,
            placements: Vec::with_capacity(s.items.len()),
            indices: HashMap::with_capacity(s.items.len()),
            transparent: Vec::with_capacity(s.items.len()),
            dynamic: BTreeSet::new(),
            overlaid: BTreeSet::new(),
            later_layers,
            requested: due_targets(s).collect(),
            captured: images.clone(),
            live_color: None,
            float_color: None,
            plain: crate::material::Material::default().group(g, images),
            color,
            outputs: None,
            encode,
            clear: g.pipeline_for(Kind::Clear, mode.samples(), format),
        };
        for it in &s.items {
            if !cache.insert(g, s, it, images) {
                return Ok(None);
            }
        }
        // One write for the whole table. Later moves go through the scatter.
        let mut table = vec![[[0.; 16]; 2]; capacity as usize];
        for p in &cache.placements {
            table[p.slot as usize] = matrices(&s.items[find(&s.items, p.id)]);
        }
        write_buffer(g, &cache.updates.table, 0, bytemuck::cast_slice(&table));
        Ok(Some(cache))
    }

    pub fn remove(&mut self, id: u32) {
        self.dynamic.remove(&id);
        self.overlaid.remove(&id);
        self.drop_placement(id);
    }
    fn drop_placement(&mut self, id: u32) -> bool {
        let found = self.indices.remove(&id);
        if let Some(i) = found {
            self.dirty = true;
            self.updates.free.push(self.placements.swap_remove(i).slot);
            if let Some(moved) = self.placements.get(i) {
                self.indices.insert(moved.id, i);
            }
        }
        found.is_some()
    }
    // Restore scene order so transform deltas can use the scene's index.
    pub fn reindex(&mut self) {
        self.placements.sort_unstable_by_key(|p| p.id);
        for (i, p) in self.placements.iter().enumerate() {
            self.indices.insert(p.id, i);
        }
    }
    pub fn index(&self, id: u32) -> Option<usize> {
        self.indices.get(&id).copied()
    }
    // The camera uniform of a viewport, shared by its surfaces.
    fn viewport(&mut self, g: &Gpu, s: &Scene, rect: Rect, triangles: bool) -> usize {
        let found = self
            .frames
            .iter()
            .position(|f| f.rect == rect && f.triangles == triangles);
        found.unwrap_or_else(|| {
            let uniform = g.writable(FRAME_BYTES as _, Usage::UNIFORM);
            let group = s.lights.frame(
                g,
                &self.illumination,
                &uniform,
                &self.lights,
                &self.shadows.depth,
                &self.casters,
            );
            self.frames.push(Viewport {
                rect,
                triangles,
                camera: Frame {
                    uniform,
                    group,
                    previous: [0.; FRAME_BYTES / 4],
                },
            });
            self.frames.len() - 1
        })
    }
    // Bind the current illumination, shadow maps and casters to every frame.
    fn bind_frames(&mut self, g: &Gpu, lights: &crate::lighting::Lights) {
        for frame in &mut self.frames {
            frame.camera.group = lights.frame(
                g,
                &self.illumination,
                &frame.camera.uniform,
                &self.lights,
                &self.shadows.depth,
                &self.casters,
            );
        }
    }
    /// Draws part of the scene with the full renderer, which takes `&Scene`,
    /// or needs the session for the first layer's own camera.
    pub fn needs_scene(&self) -> bool {
        self.later_layers
            || !self.requested.is_empty()
            || self.own_camera
            || !self.dynamic.is_empty()
            || !self.overlaid.is_empty()
    }
    pub(super) fn requested(&self) -> &Requests {
        &self.requested
    }
    /// Add the images due in this tick. `scene` lists every image still wanted.
    pub(super) fn request(&mut self, scene: &Scene) {
        let rendered = scene.rendered.iter().map(|t| t.target);
        let live: Requests = rendered
            .chain(scene.cubes.iter().map(|c| c.target))
            .collect();
        self.requested.retain(|t| live.contains(t));
        self.requested.extend(due_targets(scene));
    }
    /// The images drawn for this cache so far.
    pub(crate) fn captures(&self) -> &Captures {
        &self.captured
    }
    pub(super) fn into_captures(self) -> (Captures, Requests) {
        (self.captured, self.requested)
    }
    pub(super) fn keep_requests(&mut self, requested: Requests) {
        self.requested = requested;
    }
    pub fn insert(&mut self, g: &Gpu, s: &Scene, it: &Item, images: &Captures) -> bool {
        // Capture targets and later layers belong to the full passes.
        if it.info.render_target != 0 || it.info.layer != s.layers[0].data.ordinal {
            self.remove(it.id);
            return true;
        }
        let Content::Surface(surface) = &it.content else {
            self.remove(it.id);
            self.overlaid.insert(it.id);
            return g.device.features().contains(Gpu::FEATURES);
        };
        let (mesh, mat) = surface.as_ref();
        let r = self.full;
        let rect = r.region(it.info.viewport, false);
        let clip = rect.intersect(r.region(it.info.clip, true));
        let triangles = mesh.topology == X3D_TOPOLOGY_TRIANGLES;
        let viewport = self.viewport(g, s, rect, triangles);
        let shape = self.shape(g, it, mesh, mat);
        // Particles face each eye, captured images are redrawn each frame, and
        // an author's program takes its uniforms from the session for each eye.
        // Exact triangles take an instance for every sample. A long line's
        // pattern is laid out for each eye.
        if it.info.kind != X3D_ITEM_KIND_MESH
            || mat.captured()
            || mesh.pattern_by_eye(&mat.front)
            || mat.program.is_some()
            || (shape == Shape::Capture && self.mode == Mode::Smooth)
        {
            if self.drop_placement(it.id) {
                self.reindex();
            }
            self.overlaid.remove(&it.id);
            self.dynamic.insert(it.id);
            return true;
        }
        self.dynamic.remove(&it.id);
        self.overlaid.remove(&it.id);
        let blend = mat.blended(mesh);
        if blend && self.mode == Mode::Exact {
            self.ensure_quantize(g);
        }
        let primitives = match shape {
            Shape::Triangles { mapped: false, .. } => Vec::new(),
            _ => mesh.primitives(g, &mat.front, None),
        };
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
        let mut f = item_data(s, &s.layers[0], self.full.h, it, mesh, mat, blend);
        f[28] = f32::from_bits(slot);
        self.dirty = true;
        let (uniform, item) = if triangles && !blend {
            self.write_item(
                g,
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
        let flipped = it.model.determinant() < 0.;
        let kind = Kind::Surface {
            retained: true,
            shape,
            polygons: mesh.polygons(g),
            solid: triangles && mesh.solid,
            ccw: !triangles || mesh.ccw != flipped,
            blend,
            env: it.env_range[1] > 0,
            wide: mesh.wide(),
        };
        let placement = Placement {
            mapped: mesh.mapped(),
            slot,
            id: it.id,
            flipped,
            uniform,
            item,
            material,
            primitives,
            viewport,
            clip,
            shape,
            blend,
            kind,
            pipeline: g.pipeline_for(kind, self.mode.samples(), self.format),
            count: if triangles || mesh.indexed() {
                mesh.count()
            } else {
                0
            },
            parts: mesh.parts.clone(),
        };
        if let Some(i) = self.index(it.id) {
            self.placements[i] = placement;
        } else {
            self.indices.insert(it.id, self.placements.len());
            self.placements.push(placement);
        }
        true
    }
    fn ensure_quantize(&mut self, g: &Gpu) {
        if self.quantize.is_some() {
            return;
        }
        let temp = level(
            &texture(&g.device, [self.full.w, self.full.h, 1], TARGET, 1, 1),
            0,
            0,
        );
        let pipeline = g.pipeline(Kind::Quantize, 1);
        let layout = pipeline.get_bind_group_layout(0);
        let groups = [self.color.as_ref().unwrap(), &temp]
            .map(|v| g.group(&layout, &[BindingResource::TextureView(v)]));
        self.quantize = Some(Quantize {
            temp,
            groups,
            pipeline,
        });
    }
    // Only exact mode has to draw a line in the steps of the CPU rasterizer,
    // which cost a vertex for each pixel of the target's longer side.
    fn stroke(&self, shape: Shape) -> Shape {
        match shape {
            Shape::Lines(wide) if self.mode != Mode::Exact => Shape::Segments(wide),
            shape => shape,
        }
    }
    fn shape(
        &self,
        g: &Gpu,
        it: &Item,
        mesh: &crate::mesh::Mesh,
        mat: &crate::material::Material,
    ) -> Shape {
        let shape = self.stroke(mesh.shape(g, &mat.front));
        if self.mode != Mode::Exact && shape == Shape::Capture && it.env_range[1] == 0 && mat.live()
        {
            Shape::Triangles {
                mapped: mesh.mapped(),
                classic: mat.classic && it.projectors == 0,
                full_coverage: !mat.blended(mesh)
                    && it.info.clip_plane_count == 0
                    && !mesh.glyph
                    && mat.front.filled != 0
                    && mat.front.alpha_mode != X3D_ALPHA_MASK,
                smooth_text: mesh.glyph && self.mode == Mode::Smooth,
            }
        } else {
            shape
        }
    }
    pub fn material(&mut self, g: &Gpu, s: &Scene, it: &Item, images: &Captures) -> bool {
        let Content::Surface(surface) = &it.content else {
            return false;
        };
        let (mesh, mat) = surface.as_ref();
        let Some(&i) = self.indices.get(&it.id) else {
            return self.insert(g, s, it, images);
        };
        let p = &self.placements[i];
        if mat.blended(mesh)
            || mat.captured()
            || mat.program.is_some()
            || mesh.mapped()
            || p.mapped
            || p.blend
            || mesh.topology == X3D_TOPOLOGY_LINES
            || self.shape(g, it, mesh, mat) != p.shape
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
        let data = item_data(s, &s.layers[0], self.full.h, it, mesh, mat, false);
        let data = bytemuck::cast_slice(&data[32..]);
        match &p.uniform {
            Some(buffer) => write_buffer(g, buffer, 16, data),
            None => {
                let offset = p.slot as u64 * STRIDE_BYTES + 16;
                self.write_item(g, offset, data);
            }
        }
        true
    }
    fn write_item(&mut self, g: &Gpu, offset: u64, bytes: &[u8]) {
        self.mirror[offset as usize..][..bytes.len()].copy_from_slice(bytes);
        write_buffer(g, &self.items, offset, bytes);
    }

    /// Rewrite the fog words of every placement, keeping its bindings.
    pub(super) fn refresh_illumination(&self, g: &Gpu, lights: &Lights) {
        lights.refresh_illumination(&self.illumination, |buffer, offset, bytes| {
            write_buffer(g, buffer, offset, bytes)
        });
    }

    pub(super) fn fog(&mut self, g: &Gpu, s: &Scene) {
        // Byte offset in an item record, which starts at item word 28.
        const OFFSET: usize = (FOG_WORD - 28) * 4;
        let mut changed: Option<Range<usize>> = None;
        for p in &self.placements {
            let it = &s.items[find(&s.items, p.id)];
            let words = fog_words(s, &s.layers[0], it);
            let bytes: &[u8] = bytemuck::cast_slice(&words);
            match &p.uniform {
                Some(buffer) => write_buffer(g, buffer, OFFSET as u64, bytes),
                None => {
                    let at = p.slot as usize * STRIDE_BYTES as usize + OFFSET;
                    let old = &mut self.mirror[at..][..bytes.len()];
                    if old != bytes {
                        old.copy_from_slice(bytes);
                        let r = changed.get_or_insert(at..at + bytes.len());
                        r.start = r.start.min(at);
                        r.end = r.end.max(at + bytes.len());
                    }
                }
            }
        }
        if let Some(r) = changed {
            write_buffer(g, &self.items, r.start as u64, &self.mirror[r]);
        }
    }

    pub fn transform(&mut self, g: &Gpu, it: &Item) {
        self.transform_at(g, it.id as usize, it);
    }
    // `hint` is the item's scene index, its placement index unless items are
    // drawn by the full renderer. Those read their matrix when drawn.
    pub(super) fn transform_at(&mut self, g: &Gpu, hint: usize, it: &Item) {
        let index = match self.placements.get(hint) {
            Some(p) if p.id == it.id => hint,
            _ => match self.indices.get(&it.id) {
                Some(&i) => i,
                None => return,
            },
        };
        let p = &mut self.placements[index];
        let flip = it.model.determinant() < 0.;
        if flip != p.flipped {
            p.flipped = flip;
            if let Kind::Surface { ccw, .. } = &mut p.kind
                && p.shape.surface()
            {
                *ccw = !*ccw;
                p.pipeline = g.pipeline_for(p.kind, self.mode.samples(), self.format);
                self.dirty |= !p.blend;
            }
        }
        self.updates.push(Update {
            matrices: matrices(it),
            slot: p.slot,
            count: 0,
            padding: [0; 2],
        });
    }

    fn group(&mut self, s: Retained<'_>) {
        self.runs.clear();
        self.blended.clear();
        // Groups follow their first member in scene order.
        let mut order: Vec<_> = (0..self.placements.len()).collect();
        order.sort_by_key(|&i| s.items[find(s.items, self.placements[i].id)].rank);
        let mut groups = Vec::<Vec<usize>>::new();
        let mut group_of = HashMap::new();
        for i in order {
            let p = &self.placements[i];
            if p.count == 0 || !p.clip.valid() {
                continue;
            }
            if p.blend {
                self.blended.push(i);
                continue;
            }
            let pipeline = &p.pipeline;
            let r = p.clip;
            // Lines and points already use instance_index for their geometry.
            let key = (
                pipeline,
                &p.material,
                p.viewport,
                [r.x, r.y, r.w, r.h],
                p.uniform.as_ref().map(|_| i),
            );
            let group = *group_of.entry(key).or_insert_with(|| {
                groups.push(Vec::new());
                groups.len() - 1
            });
            groups[group].push(i);
        }
        for indices in groups {
            let group = indices[0];
            // Group by the upload's fingerprint and confirm a hit with full
            // packed vertex and index data. Keep first occurrence order and
            // scene order within each instance run.
            let mesh = |i: usize| match &s.items[find(s.items, self.placements[i].id)].content {
                Content::Surface(surface) => &surface.0,
                _ => unreachable!(),
            };
            let mut meshes = HashMap::<u64, Vec<usize>>::new();
            for i in indices {
                let m = mesh(i);
                let candidates = meshes.entry(m.fingerprint).or_default();
                let found = candidates
                    .iter()
                    .copied()
                    .find(|&run| mesh(self.runs[run].mesh).same_data(m));
                let run = found.unwrap_or_else(|| {
                    let index = self.runs.len();
                    self.runs.push(Run {
                        group,
                        mesh: i,
                        members: Vec::new(),
                    });
                    candidates.push(index);
                    index
                });
                let p = &self.placements[i];
                self.runs[run].members.push((p.id, p.slot));
            }
        }
        self.dirty = false;
    }

    // Walk each run once for a batch of eyes. Append only the set bits, in
    // instance order, and upload all eyes' slot ranges in one queue write.
    fn select(&mut self, g: &Gpu, s: Retained<'_>, visibility: &Visibility, chunk: usize) {
        // Holding the immutable masks keeps their identity valid across draws,
        // including a host that revisits eyes or draws them out of order.
        if self.dirty {
            self.group(s);
        } else if let Some((previous, batch)) = &self.selected
            && *batch == chunk
            && previous.same_frame(visibility)
        {
            return;
        }
        for eye in &mut self.eyes {
            eye.slots.clear();
            eye.draws.clear();
        }
        for (i, run) in self.runs.iter().enumerate() {
            let p = &self.placements[run.mesh];
            let rect = self.frames[p.viewport].rect;
            let (masks, _) = visibility.eye((rect.w, rect.h), chunk * 16);
            let instanced = p.instanced();
            for &(id, slot) in &run.members {
                let mut bits = seen(masks, id);
                while bits != 0 {
                    let eye = &mut self.eyes[bits.trailing_zeros() as usize];
                    bits &= bits - 1;
                    let first = eye.slots.len() as u32;
                    if instanced {
                        eye.slots.push(slot);
                    }
                    if let Some((last, instances)) = eye.draws.last_mut()
                        && *last == i
                    {
                        instances.end += 1;
                    } else {
                        eye.draws.push((i, first..first + 1));
                    }
                }
            }
        }
        self.packed.clear();
        for eye in &mut self.eyes {
            let base = self.packed.len() as u32;
            self.packed.extend_from_slice(&eye.slots);
            for (_, instances) in &mut eye.draws {
                instances.start += base;
                instances.end += base;
            }
        }
        if !self.packed.is_empty() {
            write_buffer(g, &self.slots, 0, bytemuck::cast_slice(&self.packed));
        }
        self.selected = Some((visibility.clone(), chunk));
    }

    // Viewport sizes whose visibility the room must query for this cache.
    pub fn sizes(&self) -> impl Iterator<Item = (u32, u32)> + '_ {
        self.viewports().filter(|_| !self.own_camera)
    }
    fn viewports(&self) -> impl Iterator<Item = (u32, u32)> + '_ {
        self.frames
            .iter()
            .filter(|f| f.rect.valid())
            .map(|f| (f.rect.w, f.rect.h))
    }

    // The first layer's own camera and visibility. Every eye of a room frame
    // shares them.
    fn own_view(&mut self, g: &Gpu, s: &Scene, room: &Visibility) -> Result<(Camera, Visibility)> {
        if let Some((previous, camera, own)) = &self.own
            && previous.same_frame(room)
        {
            return Ok((*camera, own.clone()));
        }
        let camera = s.own_camera(g, &s.layers[0], [self.full.w, self.full.h])?;
        let mut masks = HashMap::new();
        for (w, h) in self.viewports() {
            if let std::collections::hash_map::Entry::Vacant(entry) = masks.entry((w, h)) {
                let clip = camera.projection(Rect::full(w, h)) * camera.view;
                entry.insert(vec![s.session.visibility(&[clip], w, h)?]);
            }
        }
        let own = Visibility {
            masks: masks.into(),
            casters: room.casters.clone(),
        };
        self.own = Some((room.clone(), camera, own.clone()));
        Ok((camera, own))
    }

    // Build the tree of the shadowed projectors' casters in the space of this eye.
    fn cast_projectors(
        &mut self,
        g: &Gpu,
        s: Retained<'_>,
        session: Option<&Session>,
        view: Mat4,
    ) -> Result<Option<f32>> {
        if !s.lights.projector_shadows() {
            return Ok(None);
        }
        let ordinal = s.layer.data.ordinal;
        let items: Vec<_> = s
            .items
            .iter()
            .filter(|it| it.info.render_target == 0 && it.info.layer == ordinal)
            .collect();
        let nodes = &mut self.caster_nodes;
        let scale = (s.lights).projector_casters(g, session, &items, &items, view, nodes)?;
        if scale.is_none() {
            return Ok(None);
        }
        // The shader reads the whole binding, so its size is the count.
        let size = size_of_val(&self.caster_nodes[..]) as u64;
        if self.casters.size() != size {
            self.casters = g.writable(size, Usage::STORAGE);
            self.bind_frames(g, s.lights);
        }
        let bytes = bytemuck::cast_slice(&self.caster_nodes);
        write_buffer(g, &self.casters, 0, bytes);
        Ok(scale)
    }

    // Use the complete placement set, before camera culling and grouping.
    // Colour and shadow passes read the same slots and posed vertex buffers.
    fn draw_shadows(
        &mut self,
        g: &Gpu,
        s: Retained<'_>,
        enc: &mut wgpu::CommandEncoder,
        clip: Option<Mat4>,
        visibility: &Visibility,
        extras: &[Draw],
    ) -> Result<()> {
        let mut draws: Vec<_> = self
            .placements
            .iter()
            .map(|p| {
                let it = &s.items[find(s.items, p.id)];
                let Content::Surface(surface) = &it.content else {
                    unreachable!()
                };
                Draw {
                    it,
                    mesh: &surface.0,
                    mat: &surface.1,
                    blend: p.blend,
                    item: p.item.clone(),
                    textures: p.material.clone(),
                    slot: Some(p.slot),
                    viewport: None,
                    author: None,
                }
            })
            .collect();
        draws.extend(extras.iter().map(|d| Draw {
            item: d.item.clone(),
            textures: d.textures.clone(),
            author: None,
            ..*d
        }));
        let depth = self.shadows.depth.clone();
        s.lights.draw_shadows(
            g,
            enc,
            &self.illumination,
            &draws,
            clip,
            ShadowVisibility::Room(&visibility.casters),
            &mut self.shadows,
        )?;
        if depth != self.shadows.depth {
            self.bind_frames(g, s.lights);
        }
        Ok(())
    }

    fn outputs(&mut self, g: &Gpu) -> &(TextureView, TextureView) {
        self.outputs.get_or_insert_with(|| {
            let view = |format, samples| {
                let size = [self.full.w, self.full.h, 1];
                level(&texture(&g.device, size, format, samples, 1), 0, 0)
            };
            (view(self.output, 1), view(DEPTH, self.mode.samples()))
        })
    }

    // Draw one room eye into the cache's own targets. Makes no session
    // calls: the room frame has already applied the delta and queried
    // visibility for every eye.
    pub fn draw(
        &mut self,
        g: &Gpu,
        s: &Scene,
        index: usize,
        eye: &Eye,
        visibility: &Visibility,
        times: &mut Times,
    ) -> Result<()> {
        let (color, depth) = self.outputs(g).clone();
        self.draw_into(g, s, index, eye, visibility, times, &color, &depth)
            .map(drop)
    }

    // Draw one room eye into host targets on the cache's device: a colour
    // view in the cache's output format and a Depth32Float view cleared to
    // zero, nearer surfaces greater (reverse Z). Both must match the cache size
    // and `color` is single-sampled. `depth_view` has the mode's samples. Exact mode still shades into its own float target
    // and encodes into `color`. Wait for the returned submission before a
    // consumer on another API samples the images, and do not pass them here
    // again until that consumer has finished with them.
    pub fn draw_into<'a>(
        &mut self,
        g: &Gpu,
        s: impl Source<'a>,
        index: usize,
        eye: &Eye,
        visibility: &Visibility,
        times: &mut Times,
        output: &TextureView,
        depth_view: &TextureView,
    ) -> Result<wgpu::SubmissionIndex> {
        anyhow::ensure!(
            eye.size == [self.full.w, self.full.h],
            "eye and cache size differ"
        );
        validate_targets(
            eye.size,
            self.output,
            output,
            self.mode.samples(),
            depth_view,
        )?;
        let samples = self.mode.samples();
        let (s, scene) = s.parts();
        let mixed = self.needs_scene();
        ensure!(
            scene.is_some() || !mixed,
            "this cache draws part of the scene in full: pass &Scene"
        );
        let host = scene.map_or(Some(eye.camera()), |s| s.session.host_camera(eye));
        let layer = s.layer;
        let mut camera = Camera::from(layer.camera);
        if let Some((view, projection)) = host {
            camera.view = view;
            camera.host_projection = Some(projection);
            camera.ortho = projection.w_axis.w != 0.;
        }
        let own;
        let (index, visibility) = match scene {
            Some(scene) if self.own_camera => {
                (camera, own) = self.own_view(g, scene, visibility)?;
                (0, &own)
            }
            _ => (index, visibility),
        };
        let view = camera.view;
        let region = self.full.region(layer.data.viewport, false);
        let mut enc = g.device.create_command_encoder(&Default::default());
        let shadowed = s.lights.casts_shadows();
        self.updates.apply(g, &mut enc);
        let [w, h] = eye.size;
        // RenderedTexture and cube passes do not depend on the eye.
        if let Some(scene) = scene
            && !self.requested.is_empty()
        {
            // Cube passes see the illumination of the previous images.
            let cubes = scene.draw_captures(
                g,
                &mut enc,
                &mut self.captured,
                &self.illumination,
                host,
                [w, h],
                &std::mem::take(&mut self.requested),
            )?;
            if cubes && s.lights.samples_captures() {
                self.illumination = s.lights.prepare(g, &mut enc, &self.captured)?;
                self.bind_frames(g, s.lights);
            }
        }
        // Particle meshes face this eye.
        let inv = inverse(view);
        let mut ids = Vec::with_capacity(self.dynamic.len());
        for &id in &self.dynamic {
            let i = find(s.items, id);
            let it = &s.items[i];
            let rect = self.full.region(it.info.viewport, false);
            let clip = rect.intersect(self.full.region(it.info.clip, true));
            let shown = clip.valid() && {
                let (masks, bit) = visibility.eye((rect.w, rect.h), index);
                seen(masks, id) & bit != 0
            };
            // A hidden surface still casts shadows.
            if !shown && !shadowed {
                continue;
            }
            let particles = match scene {
                Some(scene) if it.info.kind == X3D_ITEM_KIND_PARTICLES => {
                    Some(Mesh::read(g, &scene.session, id, Some(inv))?)
                }
                _ => None,
            };
            ids.push((i, particles, rect, shown.then_some((rect, clip))));
        }
        let head = layer.headlight(camera, s.lights.head, false);
        let mut draws = Vec::new();
        let mut extras = Vec::new();
        for &(i, ref particles, rect, viewport) in &ids {
            // needs_scene() held, so the scene is present.
            let Some(scene) = scene else { break };
            let it = &s.items[i];
            let Content::Surface(surface) = &it.content else {
                unreachable!()
            };
            let (base, mat) = surface.as_ref();
            let mesh = particles.as_ref().unwrap_or(base);
            let triangles = mesh.topology == X3D_TOPOLOGY_TRIANGLES;
            if mesh.count() == 0
                || ((it.info.kind == X3D_ITEM_KIND_PARTICLES || !triangles) && !mesh.indexed())
            {
                continue;
            }
            let blend = mat.blended(base);
            let f = item_data(scene, &scene.layers[0], h, it, mesh, mat, blend);
            let author = match (&mat.program, viewport) {
                (Some(author), Some(_)) => author.prepare(
                    g,
                    &mut enc,
                    &scene.session,
                    it,
                    mesh,
                    &self.captured,
                    Pass {
                        layer,
                        camera,
                        rect,
                        height: h,
                        headlight: head.is_some(),
                        format: self.format,
                        samples: self.mode.samples(),
                        blend,
                    },
                )?,
                _ => None,
            };
            let frame = self.viewport(g, scene, rect, triangles);
            extras.push(Extra {
                frame,
                pipeline: g.pipeline_for(
                    Kind::Surface {
                        retained: false,
                        shape: self.stroke(mesh.shape(g, &mat.front)),
                        polygons: mesh.polygons(g),
                        solid: triangles && mesh.solid,
                        ccw: !triangles || (mesh.ccw != (it.model.determinant() < 0.)),
                        blend,
                        env: it.env_range[1] > 0,
                        wide: mesh.wide(),
                    },
                    samples,
                    self.format,
                ),
                primitives: mesh.primitives(
                    g,
                    &mat.front,
                    viewport.map(|_| Screen {
                        clip: camera.projection(rect) * camera.view * it.model,
                        size: [rect.w, rect.h],
                    }),
                ),
            });
            draws.push(Draw {
                it,
                mesh,
                mat,
                blend,
                item: g.group(&g.item, &[g.uniform(&f).as_entire_binding()]),
                textures: mat.group(g, &self.captured),
                slot: None,
                viewport,
                author,
            });
        }
        if shadowed {
            // Point and spot maps are independent of the eye, but directional
            // fits use its clip planes.
            let clip = camera.host_projection.map(|p| p * view);
            let fitted = (s.lights.shadow_lights()).any(|(_, l)| l.type_ == X3D_LIGHT_DIRECTIONAL);
            let from = Some((s.revision, clip.filter(|_| fitted)));
            if self.dirty || !draws.is_empty() || self.shadows.drawn != from {
                self.draw_shadows(g, s, &mut enc, clip, visibility, &draws)?;
                self.shadows.drawn = from.filter(|_| draws.is_empty());
            }
        }
        let inverse_scale = self.cast_projectors(g, s, scene.map(|s| &*s.session), view)?;
        let start = cpu();
        self.select(g, s, visibility, index / 16);
        // Volumes, splats and later layers are drawn into a float target.
        let over = self.later_layers || !self.overlaid.is_empty();
        let target = |format| level(&texture(&g.device, [w, h, 1], format, samples, 1), 0, 0);
        if self.live_color.is_none() && (samples > 1 || (over && self.mode == Mode::Live)) {
            self.live_color = Some(target(self.output));
        }
        if over && self.mode != Mode::Exact {
            ensure!(
                g.device.features().contains(Gpu::FEATURES),
                "volumes, splats and layers need blendable float targets"
            );
            self.float_color.get_or_insert_with(|| target(TARGET));
        }
        self.transparent.clear();
        for &i in &self.blended {
            let p = &self.placements[i];
            let r = self.frames[p.viewport].rect;
            let (masks, bit) = visibility.eye((r.w, r.h), index);
            if seen(masks, p.id) & bit != 0 {
                let it = &s.items[find(s.items, p.id)];
                let z = eye_depth(view, it.model, it.center);
                self.transparent.push((z, it.rank, Blended::Kept(i)));
            }
        }
        for (k, d) in draws.iter().enumerate() {
            if d.blend && d.viewport.is_some() {
                let center = if d.it.info.kind == X3D_ITEM_KIND_PARTICLES {
                    glam::Vec3::ZERO
                } else {
                    d.it.center
                };
                let z = eye_depth(view, d.it.model, center);
                self.transparent.push((z, d.it.rank, Blended::Extra(k)));
            }
        }
        self.transparent
            .sort_unstable_by(|a, b| a.0.total_cmp(&b.0).then(a.1.cmp(&b.1)));
        let mut matrices = Vec::new();
        if !s.lights.list.is_empty() || head.is_some() {
            let mut data = s.lights.light_data(view, head);
            if shadowed {
                matrices = self.shadows.eye(s.lights, view, &mut data);
            }
            write_buffer(g, &self.lights, 0, bytemuck::cast_slice(&data));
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
            let mut data = s.lights.camera(
                camera,
                frame.rect,
                head.is_some(),
                // Exact mode reproduces the CPU's column order in vs.
                frame.triangles && self.mode == Mode::Exact,
                inverse_scale,
            );
            put(&mut data, SHADOW_OFF / 4, matrices.as_flattened());
            if bytemuck::cast_slice::<_, u8>(&eye.previous) != bytemuck::cast_slice(&data) {
                write_buffer(g, &eye.uniform, 0, bytemuck::cast_slice(&data));
                eye.previous = data;
            }
        }
        // An author's colours are not rounded to bytes in the shader.
        let unrounded = draws.iter().any(|d| d.author.is_some() && !d.blend);
        if self.mode == Mode::Exact && self.transparent.len() + unrounded as usize > 1 {
            self.ensure_quantize(g);
        }
        let color_view = match &self.live_color {
            Some(view) if over || samples > 1 => view,
            _ => self.color.as_ref().unwrap_or(output),
        };
        times.groups += cpu() - start;
        let kept = |t: &&(f32, u32, Blended)| matches!(t.2, Blended::Kept(_));
        let kept = self.transparent.iter().filter(kept).count();
        times.prepared += kept;
        times.drawn += kept;

        {
            let resolve = (samples > 1 && !over).then_some(output);
            let mut pass = enc.begin_render_pass(&RenderPassDescriptor {
                color_attachments: &[Some(wgpu::RenderPassColorAttachment {
                    resolve_target: resolve,
                    ..color(color_view, Some(wgpu::Color::BLACK))
                })],
                depth_stencil_attachment: Some(depth(depth_view, Some(0.), false)),
                ..Default::default()
            });
            region.set(region, &mut pass, self.full.h);
            pass.set_pipeline(&self.clear);
            pass.draw(0..3, 0..1);
            if let Some(bg) = &self.background {
                pass.set_pipeline(&bg.pipeline);
                pass.set_bind_group(0, &bg.group, &[]);
                pass.draw(0..3, 0..1);
            }
            let mut group = None;
            for (i, instances) in &self.eyes[index % 16].draws {
                let run = &self.runs[*i];
                let p = &self.placements[run.mesh];
                let frame = &self.frames[p.viewport];
                if group != Some(run.group) {
                    frame.rect.set(p.clip, &mut pass, self.full.h);
                    pass.set_pipeline(&p.pipeline);
                    pass.set_bind_group(0, &frame.camera.group, &[]);
                    pass.set_bind_group(1, &p.item, &[]);
                    pass.set_bind_group(2, &p.material, &[]);
                    group = Some(run.group);
                    times.pipelines += 1;
                    times.bindings += 3;
                }
                p.issue(&mut pass, frame.rect, instances.clone());
                times.prepared += instances.len();
                times.drawn += instances.len();
                times.bindings += 1;
                times.calls += 1;
            }
            let extra = |pass: &mut RenderPass, times: &mut Times, k: usize| {
                let (d, e) = (&draws[k], &extras[k]);
                let Some((r, clip)) = d.viewport else {
                    return;
                };
                r.set(clip, pass, self.full.h);
                if let Some(author) = &d.author {
                    author.draw(g, pass, d.mesh);
                } else {
                    pass.set_pipeline(&e.pipeline);
                    pass.set_bind_group(0, &self.frames[e.frame].camera.group, &[]);
                    pass.set_bind_group(1, &d.item, &[]);
                    pass.set_bind_group(2, &d.textures, &[]);
                    let shape = self.stroke(d.mesh.shape(g, &d.mat.front));
                    for (part, group) in d.mesh.parts.iter().zip(&e.primitives) {
                        pass.set_bind_group(3, group, &[]);
                        shape.draw(pass, part, r, samples);
                    }
                }
                times.prepared += 1;
                times.drawn += 1;
                times.pipelines += 1;
                times.bindings += 4;
                times.calls += 1;
            };
            for (k, d) in draws.iter().enumerate() {
                if !d.blend {
                    extra(&mut pass, times, k);
                }
            }
            // Quantization between transparent draws starts a fresh pass.
            for (order, &(_, _, blended)) in self.transparent.iter().enumerate() {
                if (order != 0 || unrounded) && self.mode == Mode::Exact {
                    drop(pass);
                    let q = self.quantize.as_ref().unwrap();
                    for (target, group) in [&q.temp, color_view].into_iter().zip(&q.groups) {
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
                        color_attachments: &[Some(color(color_view, None))],
                        depth_stencil_attachment: Some(depth(depth_view, None, false)),
                        ..Default::default()
                    });
                }
                let p = match blended {
                    Blended::Kept(i) => &self.placements[i],
                    Blended::Extra(k) => {
                        extra(&mut pass, times, k);
                        continue;
                    }
                };
                let frame = &self.frames[p.viewport];
                frame.rect.set(p.clip, &mut pass, self.full.h);
                times.pipelines += 1;
                times.bindings += 4;
                times.calls += 1;
                pass.set_pipeline(&p.pipeline);
                pass.set_bind_group(0, &frame.camera.group, &[]);
                pass.set_bind_group(1, &p.item, &[]);
                pass.set_bind_group(2, &p.material, &[]);
                p.issue(&mut pass, frame.rect, 0..1);
            }
        }
        if over && let Some(scene) = scene {
            // Live surfaces move to float for the full renderer's passes.
            let float = match (&self.live_color, &self.float_color) {
                (Some(bytes), Some(float)) => {
                    g.fullscreen(
                        &mut enc,
                        Kind::Quantize,
                        float,
                        &[BindingResource::TextureView(bytes)],
                    );
                    float
                }
                _ => self.color.as_ref().unwrap(),
            };
            scene.draw_over(
                g,
                &mut enc,
                &self.captured,
                &self.illumination,
                host,
                (float, depth_view),
                times,
            )?;
            if self.mode != Mode::Exact {
                g.fullscreen(
                    &mut enc,
                    if samples > 1 {
                        Kind::Resolve
                    } else {
                        Kind::Encode
                    },
                    output,
                    &[BindingResource::TextureView(float)],
                );
            }
        }
        if let Some((pipeline, group)) = &self.encode {
            let mut pass = enc.begin_render_pass(&RenderPassDescriptor {
                color_attachments: &[Some(color(output, Some(wgpu::Color::TRANSPARENT)))],
                ..Default::default()
            });
            pass.set_pipeline(pipeline);
            pass.set_bind_group(0, group, &[]);
            pass.draw(0..3, 0..1);
        }
        let cmd = enc.finish();
        let start = cpu();
        let submission = g.queue.submit([cmd]);
        times.submit += cpu() - start;
        submission.context("submission did not start")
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
    let session = Session::load(path, SIDE, SIDE)?;
    session.fit.set(false);
    let room = inverse(Mat4::from_cols_array(&session.layer_camera(0)?.view));
    let head = super::tracked(room, 0.);
    let eyes = super::walls(room, head, &[SIDE; 12])?;
    super::set_views(&session, &eyes)?;
    let mut scene = session.tick(g, 0., false)?;
    let reference = Session::load(path, SIDE, SIDE)?;
    reference.fit.set(false);
    super::set_views(&reference, &eyes)?;
    // wgpu scans the device's buffer set when a buffer is dropped. Keep
    // the thousands of short-lived reference buffers off the retained device.
    let reference_gpu = Gpu::new()?;
    unsafe { check(x3d_session_tick(reference.raw, 0.))? };
    let mut reference_images = Captures::new();
    let images = Captures::new();
    let mut targets = [super::Target {
        size: [SIDE; 2],
        eyes: 0..12,
        format: COLOR,
        cache: Cache::new(g, &scene, &images, Mode::Exact, [SIDE; 2], COLOR)?,
    }];
    // Allocate the standalone attachments before measuring steady-state creation.
    targets[0].cache.as_mut().unwrap().outputs(g);
    let mut previous = None;
    for (t, index) in [(0.01, 0), (0.2, 0), (0.3, 1), (0.4, 2)] {
        let before = created();
        let visibility = super::frame(
            g,
            &mut scene,
            &mut targets,
            &images,
            &eyes,
            head,
            t,
            Mode::Exact,
            &mut Times::default(),
        )?;
        let c = targets[0]
            .cache
            .as_mut()
            .expect("expected persistent surfaces");
        if path.ends_with("mixed.x3d") {
            // A single nonzero slot moves among static placements.
            assert_eq!(c.updates.data.len(), 1);
            assert_ne!(c.updates.data[0].slot, 0);
        }
        let camera = eyes[index].camera();
        let mut times = Times::default();
        if previous.is_some() {
            assert!(!c.dirty, "ordinary motion must reuse mesh groups");
        }
        c.draw(g, &scene, index, &eyes[index], &visibility, &mut times)?;
        if path.ends_with("animated50.x3d") && index == 0 {
            assert_eq!(times.drawn, 2500);
            assert_eq!((times.pipelines, times.bindings, times.calls), (1, 4, 1));
        }
        assert!(c.updates.data.is_empty());
        assert_eq!(created(), before);
        let actual = Scene::readback(
            g,
            g.device.create_command_encoder(&Default::default()),
            c.outputs.as_ref().unwrap().0.texture(),
        )?;
        let mut snapshot = reference.tick(&reference_gpu, t, false)?;
        snapshot.lights.head = scene.lights.head;
        let expected = snapshot.pixels(
            &reference_gpu,
            SIDE,
            SIDE,
            1,
            Some(camera),
            &mut reference_images,
            None,
        )?;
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
        let session = Session::load(&dir.join(format!("{name}.x3d")), SIDE, SIDE)?;
        session.fit.set(false);
        let mut room = inverse(Mat4::from_cols_array(&session.layer_camera(0)?.view));
        super::set_views(
            &session,
            &super::walls(room, super::tracked(room, 0.), &[SIDE; 12])?,
        )?;
        let mut scene = session.tick(&g, 0., false)?;
        let mut images = Captures::new();
        let mut targets = [super::Target {
            size: [SIDE; 2],
            eyes: 0..12,
            format: COLOR,
            cache: Cache::new(&g, &scene, &images, Mode::Exact, [SIDE; 2], COLOR)?,
        }];
        // Match the benchmark's two warmups and first measured frame.
        for frame in 1..=last_frame {
            if frame == 4 {
                // Inside the box grid, exercise partial visibility on every wall.
                room = Mat4::from_translation(glam::Vec3::new(49., 1., -49.));
            }
            let t = frame as f64 / 90.;
            let head = super::tracked(room, t);
            let eyes = super::walls(room, head, &[SIDE; 12])?;
            let cameras: Vec<_> = eyes.iter().map(super::Eye::camera).collect();
            let visibility = super::frame(
                &g,
                &mut scene,
                &mut targets,
                &images,
                &eyes,
                head,
                t,
                Mode::Exact,
                &mut Times::default(),
            )?;
            let c = targets[0]
                .cache
                .as_mut()
                .expect("expected retained CAVE rendering");
            let mut outputs = Vec::new();
            for (index, eye) in eyes.iter().enumerate() {
                // Count draw calls and bindings separately for each eye.
                let mut times = Times::default();
                c.draw(&g, &scene, index, eye, &visibility, &mut times)?;
                assert_eq!(c.eyes[index].slots.len(), times.drawn);
                if frame >= 3 {
                    let pixels = Scene::readback(
                        &g,
                        g.device.create_command_encoder(&Default::default()),
                        c.outputs.as_ref().unwrap().0.texture(),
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
                // One opaque group per populated eye, one draw per mesh.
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
    assert_eq!(
        crate::gpu::validation_errors(),
        0,
        "Vulkan validation errors"
    );
    Ok(())
}

// Foreground error of a live image against the exact reference. The most
// common reference colour is the background. Pixels that differ from it in
// either image are foreground. Hardware coverage moves silhouettes by up to
// a pixel, so each live pixel takes the closest reference colour among its
// 3 x 3 neighbours. `over` counts the largest channel difference above
// `tolerance`; `mean` averages the centre pixel's largest difference.
#[cfg(test)]
pub(crate) struct Error {
    pub foreground: usize,
    pub over: usize,
    pub mean: f64,
}
#[cfg(test)]
pub(crate) fn live_error(actual: &[u8], expected: &[u8], width: usize, tolerance: u8) -> Error {
    let height = expected.len() / 3 / width;
    let mut counts = HashMap::new();
    for px in expected.chunks_exact(3) {
        *counts.entry(px).or_insert(0usize) += 1;
    }
    let background = counts.into_iter().max_by_key(|&(_, n)| n).map(|(px, _)| px);
    let at = |image: &[u8], x: usize, y: usize| -> [u8; 3] {
        let o = (y * width + x) * 3;
        [image[o], image[o + 1], image[o + 2]]
    };
    let diff = |a: [u8; 3], b: [u8; 3]| (0..3).map(|k| a[k].abs_diff(b[k])).max().unwrap();
    let (mut foreground, mut over, mut sum) = (0, 0, 0u64);
    for y in 0..height {
        for x in 0..width {
            let (a, b) = (at(actual, x, y), at(expected, x, y));
            if Some(&a[..]) == background && Some(&b[..]) == background {
                continue;
            }
            foreground += 1;
            sum += diff(a, b) as u64;
            let mut best = u8::MAX;
            for ny in y.saturating_sub(1)..(y + 2).min(height) {
                for nx in x.saturating_sub(1)..(x + 2).min(width) {
                    best = best.min(diff(a, at(expected, nx, ny)));
                }
            }
            over += (best > tolerance) as usize;
        }
    }
    Error {
        foreground,
        over,
        mean: sum as f64 / foreground.max(1) as f64,
    }
}

// Live drawing has its own tolerance gate. Hardware interpolation and
// coverage move silhouettes, texel boundaries and glyph edges by a pixel.
// Byte blending rounds to nearest rather than half up.
#[test]
#[ignore = "requires Vulkan and generated scenes in X3D_BENCH_DIR"]
fn live_cave_views() -> Result<()> {
    let dir = std::path::PathBuf::from(std::env::var("X3D_BENCH_DIR")?);
    let g = Gpu::new()?;
    // From afar the generated grids are thousands of boxes a pixel or two
    // wide. Stand inside them, as retained_cave_views does, for real surfaces.
    let inside = Some(glam::Vec3::new(49., 1., -49.));
    for (path, inside) in [
        (std::path::PathBuf::from("tests/normal-frames.x3d"), None),
        (std::path::PathBuf::from("tests/live.x3d"), None),
        (std::path::PathBuf::from("tests/mixed.x3d"), None),
        (dir.join("animated50.x3d"), inside),
        (dir.join("city100.x3d"), inside),
    ] {
        let session = Session::load(&path, SIDE, SIDE)?;
        session.fit.set(false);
        let room = match inside {
            Some(at) => Mat4::from_translation(at),
            None => inverse(Mat4::from_cols_array(&session.layer_camera(0)?.view)),
        };
        super::set_views(
            &session,
            &super::walls(room, super::tracked(room, 0.), &[SIDE; 12])?,
        )?;
        let mut scene = session.tick(&g, 0., false)?;
        let mut images = Captures::new();
        let mut targets = [super::Target {
            size: [SIDE; 2],
            eyes: 0..12,
            format: COLOR,
            cache: Cache::new(&g, &scene, &images, Mode::Live, [SIDE; 2], COLOR)?,
        }];
        let live = targets[0].cache.as_ref().expect("expected live rendering");
        if path.ends_with("normal-frames.x3d") {
            assert!(
                live.placements
                    .iter()
                    .all(|p| matches!(p.shape, Shape::Triangles { mapped: true, .. }))
            );
            assert!(scene.items.len() == 2);
            let get = |i: usize| match &scene.items[i].content {
                Content::Surface(surface) => &surface.0,
                _ => unreachable!(),
            };
            assert!(get(0).same_data(get(1)));
        }
        assert!(
            live.placements
                .iter()
                .any(|p| matches!(p.shape, Shape::Triangles { .. }))
        );
        for frame in 1..=3 {
            let t = frame as f64 / 90.;
            let head = super::tracked(room, t);
            let eyes = super::walls(room, head, &[SIDE; 12])?;
            let visibility = super::frame(
                &g,
                &mut scene,
                &mut targets,
                &images,
                &eyes,
                head,
                t,
                Mode::Live,
                &mut Times::default(),
            )?;
            let c = targets[0].cache.as_mut().expect("expected live rendering");
            for (eye, room_eye) in eyes.iter().enumerate() {
                let camera = room_eye.camera();
                let mut times = Times::default();
                c.draw(&g, &scene, eye, room_eye, &visibility, &mut times)?;
                if frame < 3 {
                    continue;
                }
                let actual = Scene::readback(
                    &g,
                    g.device.create_command_encoder(&Default::default()),
                    c.outputs.as_ref().unwrap().0.texture(),
                )?;
                let expected = scene.pixels(&g, SIDE, SIDE, 1, Some(camera), &mut images, None)?;
                if let Ok(dir) = std::env::var("X3D_LIVE_OUT") {
                    let stem = path.file_stem().unwrap().to_string_lossy();
                    for (kind, image) in [("live", &actual), ("exact", &expected)] {
                        let mut ppm = format!("P6\n{SIDE} {SIDE}\n255\n").into_bytes();
                        ppm.extend_from_slice(image);
                        std::fs::write(format!("{dir}/{stem}-{eye}-{kind}.ppm"), ppm)?;
                    }
                }
                let e = live_error(&actual, &expected, SIDE as usize, 2);
                let label = format!("{} view={eye}", path.display());
                println!(
                    "{label} foreground={} over={} mean={:.3}",
                    e.foreground, e.over, e.mean
                );
                assert!(
                    e.over * 500 <= e.foreground,
                    "{label}: over 0.2% of the foreground beyond two steps"
                );
            }
        }
        if path.ends_with("city100.x3d") {
            // Only one mesh is visible. Eye 15 shares one instance with eye
            // zero, then a different chunk reuses bit zero for eye 16.
            let cache = targets[0].cache.as_mut().unwrap();
            let (a, first) = cache.runs[0].members[0];
            let (b, second) = cache.runs[0].members[1];
            let mut masks = vec![vec![0; scene.items.len()]; 2];
            masks[0][a as usize] = 0x8001;
            masks[0][b as usize] = 0x8000;
            masks[1][b as usize] = 1;
            let visibility = Visibility {
                masks: HashMap::from([((SIDE, SIDE), masks)]).into(),
                ..Default::default()
            };
            cache.select(&g, Retained::from(&scene), &visibility, 0);
            assert_eq!(cache.packed, [first, first, second]);
            assert_eq!(cache.eyes[0].draws, [(0, 0..1)]);
            assert!(cache.eyes[1].draws.is_empty());
            assert_eq!(cache.eyes[15].draws, [(0, 1..3)]);
            cache.select(&g, Retained::from(&scene), &visibility, 1);
            assert_eq!(cache.packed, [second]);
            assert_eq!(cache.eyes[0].draws, [(0, 0..1)]);
            assert!(cache.eyes[15].draws.is_empty());
        }
    }
    assert_eq!(
        crate::gpu::validation_errors(),
        0,
        "Vulkan validation errors"
    );
    Ok(())
}

#[test]
#[ignore = "requires Vulkan"]
fn shadowed_cave_views() -> Result<()> {
    let g = Gpu::new()?;
    let side = 256;
    let room = Mat4::IDENTITY;
    let eyes = super::walls(room, room, &[side; 12])?;
    let open = || -> Result<std::rc::Rc<Session>> {
        let session = Session::load(std::path::Path::new("tests/shadows.x3d"), side, side)?;
        session.fit.set(false);
        super::set_views(&session, &eyes)?;
        Ok(session)
    };
    for mode in [Mode::Exact, Mode::Live] {
        let (session, reference) = (open()?, open()?);
        let mut scene = session.tick(&g, 0., false)?;
        reference.tick(&g, 0., false)?;
        let mut images = Captures::new();
        let cache = Cache::new(&g, &scene, &images, mode, [side; 2], COLOR)?
            .expect("shadowed spot and point lights must be retained");
        let items = cache.items.clone();
        let mut targets = [super::Target {
            size: [side; 2],
            eyes: 0..12,
            format: COLOR,
            cache: Some(cache),
        }];
        // First only the point intensity changes, then a caster moves.
        // Finally the directional light starts casting, growing the array.
        let mut stills = 0;
        // Without a change no map is drawn again, except that the sun's fits each eye.
        for (t, layers) in [(0.2, 7), (0.4, 7), (0.4, 7), (0.7, 8)] {
            let still = scene.revision;
            let drawn = targets[0].cache.as_ref().unwrap().shadows.draws;
            let hashed = crate::mesh::hashed();
            let visibility = super::frame(
                &g,
                &mut scene,
                &mut targets,
                &images,
                &eyes,
                room,
                t,
                mode,
                &mut Times::default(),
            )?;
            let c = targets[0].cache.as_mut().expect("lost shadow cache");
            assert_eq!(c.items, items, "rebuilt the cache");
            assert_eq!(crate::mesh::hashed(), hashed);
            let lamp = scene
                .lights
                .list
                .iter()
                .find(|l| l.type_ == X3D_LIGHT_POINT)
                .unwrap();
            assert!((lamp.intensity - (1. - 0.7 * t as f32)).abs() < 1e-5);
            let still = still == scene.revision;
            assert!(!still || layers == 7);
            stills += usize::from(still);
            let mut snapshot = reference.tick(&g, t, false)?;
            for (i, eye) in eyes.iter().enumerate() {
                c.draw(&g, &scene, i, eye, &visibility, &mut Times::default())?;
                let actual = Scene::readback(
                    &g,
                    g.device.create_command_encoder(&Default::default()),
                    c.outputs.as_ref().unwrap().0.texture(),
                )?;
                let expected =
                    snapshot.pixels(&g, side, side, 1, Some(eye.camera()), &mut images, None)?;
                let label = format!("{mode:?} t={t} eye={i}");
                if mode == Mode::Exact {
                    assert!(actual == expected, "{label}: image mismatch");
                } else {
                    let e = live_error(&actual, &expected, side as usize, 2);
                    assert!(
                        e.over * 500 <= e.foreground,
                        "{label}: {}/{}",
                        e.over,
                        e.foreground
                    );
                }
                if i == 0 {
                    assert_eq!(c.shadows.depth.depth_or_array_layers(), layers);
                    // Also prove each light casts a visible shadow. A shared
                    // failure to enable shadows would pass image equality.
                    let saved = snapshot.lights.list.clone();
                    for light in &mut snapshot.lights.list {
                        light.shadows = 0;
                    }
                    let lit = snapshot.pixels(
                        &g,
                        side,
                        side,
                        1,
                        Some(eye.camera()),
                        &mut images,
                        None,
                    )?;
                    snapshot.lights.list = saved;
                    for channel in [0, 2] {
                        let darker = expected
                            .chunks_exact(3)
                            .zip(lit.chunks_exact(3))
                            .filter(|(a, b)| b[channel].saturating_sub(a[channel]) > 20)
                            .count();
                        assert!(darker > 100, "{label}: missing shadow in channel {channel}");
                    }
                }
            }
            let draws = targets[0].cache.as_ref().unwrap().shadows.draws - drawn;
            assert_eq!(
                draws,
                if still {
                    0
                } else if layers == 7 {
                    1
                } else {
                    12
                }
            );
        }
        assert_eq!(stills, 1);
    }
    assert_eq!(validation_errors(), 0, "Vulkan validation errors");
    Ok(())
}

// One room frame feeds two targets of different sizes. The second target's
// eyes keep their room-wide indices 6 to 11 for visibility. Each image must
// equal an independent session's snapshot render at the target's size.
#[cfg(test)]
fn compare_room(
    g: &Gpu,
    path: &std::path::Path,
    inside: Option<glam::Vec3>,
    times: &[f64],
    mut check: impl FnMut(f64, &Scene),
) -> Result<()> {
    let open = || -> Result<(std::rc::Rc<Session>, Mat4)> {
        let session = Session::load(path, SIDE, SIDE)?;
        session.fit.set(false);
        let room = match inside {
            Some(at) => Mat4::from_translation(at),
            None => inverse(Mat4::from_cols_array(&session.layer_camera(0)?.view)),
        };
        Ok((session, room))
    };
    let (session, room) = open()?;
    let (reference, _) = open()?;
    let mut sides = [SIDE; 12];
    sides[6..].fill(SIDE / 2);
    let eyes = super::walls(room, super::tracked(room, 0.), &sides)?;
    super::set_views(&session, &eyes)?;
    let mut scene = session.tick(g, 0., false)?;
    let mut images = Captures::new();
    let mut targets = [(0..6, SIDE), (6..12, SIDE / 2)].map(|(eyes, side)| super::Target {
        size: [side; 2],
        eyes,
        format: COLOR,
        cache: None,
    });
    for target in &mut targets {
        target.cache = Cache::new(g, &scene, &images, Mode::Exact, target.size, COLOR)?;
    }
    for &t in times {
        let head = super::tracked(room, t);
        let eyes = super::walls(room, head, &sides)?;
        let visibility = super::frame(
            g,
            &mut scene,
            &mut targets,
            &images,
            &eyes,
            head,
            t,
            Mode::Exact,
            &mut Times::default(),
        )?;
        check(t, &scene);
        super::set_views(&reference, &eyes)?;
        let mut snapshot = reference.tick(g, t, false)?;
        snapshot.lights.head = scene.lights.head;
        for target in &mut targets {
            let c = target.cache.as_mut().expect("expected retained rendering");
            for e in target.eyes.clone() {
                c.draw(g, &scene, e, &eyes[e], &visibility, &mut Times::default())?;
                let actual = Scene::readback(
                    g,
                    g.device.create_command_encoder(&Default::default()),
                    c.outputs.as_ref().unwrap().0.texture(),
                )?;
                let side = target.size[0];
                let expected =
                    snapshot.pixels(g, side, side, 1, Some(eyes[e].camera()), &mut images, None)?;
                let differ = actual.iter().zip(&expected).filter(|(a, b)| a != b).count();
                assert_eq!(differ, 0, "{} t={t} eye={e} side={side}", path.display());
            }
        }
    }
    Ok(())
}

#[test]
#[ignore = "requires Vulkan and generated animated50.x3d in X3D_BENCH_DIR"]
fn room_targets() -> Result<()> {
    let dir = std::path::PathBuf::from(std::env::var("X3D_BENCH_DIR")?);
    let g = Gpu::new()?;
    let inside = Some(glam::Vec3::new(49., 1., -49.));
    compare_room(
        &g,
        &dir.join("animated50.x3d"),
        inside,
        &[0.05, 0.1],
        |_, _| {},
    )?;
    // The Switch removes the box and adds the sphere in one delta. The
    // sphere takes the box's freed ID, so the removal must apply first.
    let mut ids = HashMap::new();
    let mut reused = false;
    compare_room(
        &g,
        std::path::Path::new("tests/swap.x3d"),
        None,
        &[0.25, 0.75, 1.25],
        |t, scene| {
            // The newly mounted shape shares the unchanged cone's light
            // membership. It can use the same packed range even on ID reuse.
            if t > 0.5 {
                assert_eq!(scene.items.len(), 2);
                let (a, b) = (&scene.items[0], &scene.items[1]);
                assert!(!a.lights.is_empty() && a.lights == b.lights);
                assert_eq!(a.light_start, b.light_start);
            }
            for it in &scene.items {
                let Content::Surface(surface) = &it.content else {
                    continue;
                };
                let count = surface.0.vertices.len();
                reused |= ids.insert(it.id, count).is_some_and(|n| n != count);
            }
        },
    )?;
    assert!(reused, "expected the sphere to reuse the box's ID");
    assert_eq!(
        crate::gpu::validation_errors(),
        0,
        "Vulkan validation errors"
    );
    Ok(())
}

// The headlight follows the tracked head in every eye. A surface spanning
// the front wall and the floor is lit by N.L of the head's forward vector,
// with the head level and pitched down 30 degrees, until a ROUTE turns the
// headlight off without a lighting change in the delta.
#[test]
#[ignore = "requires Vulkan"]
fn headlight_follows_head() -> Result<()> {
    let g = Gpu::new()?;
    for mode in [Mode::Exact, Mode::Live] {
        let session = Session::load(std::path::Path::new("tests/headlight.x3d"), SIDE, SIDE)?;
        session.fit.set(false);
        let room = inverse(Mat4::from_cols_array(&session.layer_camera(0)?.view));
        let sides = [SIDE; 12];
        super::set_views(&session, &super::walls(room, room, &sides)?)?;
        let mut scene = session.tick(&g, 0., false)?;
        let images = Captures::new();
        let mut targets = [super::Target {
            size: [SIDE; 2],
            eyes: 0..12,
            format: COLOR,
            cache: Cache::new(&g, &scene, &images, mode, [SIDE; 2], COLOR)?,
        }];
        for (t, pitch, lit) in [(0.1, 0f32, true), (0.2, -30., true), (0.7, -30., false)] {
            let head = room * Mat4::from_rotation_x(pitch.to_radians());
            let eyes = super::walls(room, head, &sides)?;
            let visibility = super::frame(
                &g,
                &mut scene,
                &mut targets,
                &images,
                &eyes,
                head,
                t,
                mode,
                &mut Times::default(),
            )?;
            assert_eq!(scene.layers[0].data.headlight != 0, lit);
            let c = targets[0]
                .cache
                .as_mut()
                .expect("expected retained rendering");
            // Eyes 0 and 1 look through the front wall, 10 and 11 through the floor.
            let angle = pitch.to_radians();
            for (e, cosine) in [
                (0, angle.cos()),
                (1, angle.cos()),
                (10, -angle.sin()),
                (11, -angle.sin()),
            ] {
                c.draw(&g, &scene, e, &eyes[e], &visibility, &mut Times::default())?;
                let pixels = Scene::readback(
                    &g,
                    g.device.create_command_encoder(&Default::default()),
                    c.outputs.as_ref().unwrap().0.texture(),
                )?;
                let o = ((SIDE / 2 * SIDE + SIDE / 2) * 3) as usize;
                let expected = if lit { (cosine * 255.).round() } else { 0. };
                let label = format!("{mode:?} t={t} pitch={pitch} eye={e}");
                for &channel in &pixels[o..o + 3] {
                    assert!(
                        (channel as f32 - expected).abs() <= 2.,
                        "{label}: {channel} expected {expected}"
                    );
                }
            }
            if !lit {
                // The ROUTE switched off the authored headlight. Override it
                // without changing the field or inheriting the tracked pitch.
                scene.lights.head = Some(scene.layers[0].forward());
                for (override_mode, front, floor) in [
                    (Headlight::On, 255, 0),
                    (Headlight::Ambient(0.5), 26, 26),
                    (Headlight::Off, 0, 0),
                ] {
                    scene.layers[0].lighting = override_mode;
                    for (e, expected) in [(0, front), (10, floor)] {
                        c.draw(&g, &scene, e, &eyes[e], &visibility, &mut Times::default())?;
                        let pixels = Scene::readback(
                            &g,
                            g.device.create_command_encoder(&Default::default()),
                            c.outputs.as_ref().unwrap().0.texture(),
                        )?;
                        let center = ((SIDE / 2 * SIDE + SIDE / 2) * 3) as usize;
                        assert!(
                            pixels[center].abs_diff(expected) <= 1,
                            "{mode:?} {override_mode:?} eye {e}: {}",
                            pixels[center]
                        );
                    }
                }
                assert_eq!(scene.layers[0].data.headlight, 0);
            }
        }
    }
    assert_eq!(
        crate::gpu::validation_errors(),
        0,
        "Vulkan validation errors"
    );
    Ok(())
}

// Small edits stay incremental under a scoped light. A morphing face is
// fingerprinted alone and keeps its packed light offset, so the cache is not
// rebuilt. A box turns transparent and back to opaque. Exact mode must equal
// an independent session; live mode stays within its foreground tolerance.
#[test]
#[ignore = "requires Vulkan"]
fn small_edits() -> Result<()> {
    let g = Gpu::new()?;
    let path = std::path::Path::new("tests/edits.x3d");
    for mode in [Mode::Exact, Mode::Live] {
        let open = || -> Result<std::rc::Rc<Session>> {
            let session = Session::load(path, SIDE, SIDE)?;
            session.fit.set(false);
            Ok(session)
        };
        let (session, reference) = (open()?, open()?);
        let room = inverse(Mat4::from_cols_array(&session.layer_camera(0)?.view));
        let head = super::tracked(room, 0.);
        let eyes = super::walls(room, head, &[SIDE; 12])?;
        super::set_views(&session, &eyes)?;
        let mut scene = session.tick(&g, 0., false)?;
        assert!(scene.lights.scoped());
        let mut images = Captures::new();
        let mut targets = [super::Target {
            size: [SIDE; 2],
            eyes: 0..12,
            format: COLOR,
            cache: Cache::new(&g, &scene, &images, mode, [SIDE; 2], COLOR)?,
        }];
        let total: usize = scene
            .items
            .iter()
            .map(|it| match &it.content {
                Content::Surface(s) => {
                    s.0.vertices.len() * s.0.vertices.stride * 4 + s.0.indices.len() * 4
                }
                _ => 0,
            })
            .sum();
        for (t, transparent) in [(0.1, false), (0.2, false), (0.5, true), (0.8, false)] {
            let (objects, hashed) = (created(), crate::mesh::hashed());
            let visibility = super::frame(
                &g,
                &mut scene,
                &mut targets,
                &images,
                &eyes,
                head,
                t,
                mode,
                &mut Times::default(),
            )?;
            let objects = created() - objects;
            let hashed = (crate::mesh::hashed() - hashed) as usize;
            let label = format!("{mode:?} t={t}");
            assert!(
                hashed > 0 && hashed * 10 < total,
                "{label}: hashed {hashed} of {total}"
            );
            assert!(
                objects < 24,
                "{label}: {objects} objects, expected no rebuild"
            );
            let c = targets[0]
                .cache
                .as_mut()
                .expect("expected retained rendering");
            let blended = c.placements.iter().filter(|p| p.blend).count();
            assert_eq!(blended, transparent as usize, "{label}");
            super::set_views(&reference, &eyes)?;
            let snapshot = reference.tick(&g, t, false)?;
            for e in [0, 1] {
                c.draw(&g, &scene, e, &eyes[e], &visibility, &mut Times::default())?;
                let actual = Scene::readback(
                    &g,
                    g.device.create_command_encoder(&Default::default()),
                    c.outputs.as_ref().unwrap().0.texture(),
                )?;
                let expected = snapshot.pixels(
                    &g,
                    SIDE,
                    SIDE,
                    1,
                    Some(eyes[e].camera()),
                    &mut images,
                    None,
                )?;
                let error = live_error(&actual, &expected, SIDE as usize, 2);
                if mode == Mode::Exact {
                    assert!(actual == expected, "{label} eye={e}: image mismatch");
                } else {
                    assert!(error.over * 500 <= error.foreground, "{label} eye={e}");
                }
            }
        }
    }
    assert_eq!(
        crate::gpu::validation_errors(),
        0,
        "Vulkan validation errors"
    );
    Ok(())
}

// Kept surfaces under everything the full renderer adds, against the full
// renderer alone: exact output is equal, live output within the live bound.
#[test]
#[ignore = "requires Vulkan"]
fn mixed_cave_views() -> Result<()> {
    let g = Gpu::new()?;
    let path = std::path::Path::new("tests/overlay.x3d");
    for mode in [Mode::Exact, Mode::Live] {
        let session = Session::load(path, SIDE, SIDE)?;
        session.fit.set(false);
        let room = inverse(Mat4::from_cols_array(&session.layer_camera(0)?.view));
        let head = super::tracked(room, 0.);
        let eyes = super::walls(room, head, &[SIDE; 12])?;
        super::set_views(&session, &eyes)?;
        let mut scene = session.tick(&g, 0., false)?;
        let mut images = Captures::new();
        let mut targets = [super::Target {
            size: [SIDE; 2],
            eyes: 0..12,
            format: COLOR,
            cache: Cache::new(&g, &scene, &images, mode, [SIDE; 2], COLOR)?,
        }];
        let c = targets[0]
            .cache
            .as_ref()
            .expect("expected retained surfaces");
        assert!(c.needs_scene() && !c.requested.is_empty() && c.later_layers);
        assert!(!c.dynamic.is_empty() && c.overlaid.len() == 2);
        assert!(c.placements.len() >= 3);
        for t in [0.5, 1., 1.5] {
            let visibility = super::frame(
                &g,
                &mut scene,
                &mut targets,
                &images,
                &eyes,
                head,
                t,
                mode,
                &mut Times::default(),
            )?;
            let c = targets[0]
                .cache
                .as_mut()
                .expect("expected retained surfaces");
            let live = c.dynamic.iter().any(|&id| {
                Mesh::read(&g, &scene.session, id, Some(Mat4::IDENTITY))
                    .is_ok_and(|mesh| mesh.count() > 0)
                    && scene.items[find(&scene.items, id)].info.kind == X3D_ITEM_KIND_PARTICLES
            });
            assert!(live, "t={t}: no live particles");
            // Both eyes of the front wall share one capture pass.
            for e in [0, 1, 2] {
                c.draw(&g, &scene, e, &eyes[e], &visibility, &mut Times::default())?;
                let actual = Scene::readback(
                    &g,
                    g.device.create_command_encoder(&Default::default()),
                    c.outputs.as_ref().unwrap().0.texture(),
                )?;
                let camera = Some(eyes[e].camera());
                let expected = scene.pixels(&g, SIDE, SIDE, 1, camera, &mut images, None)?;
                let different = actual.iter().zip(&expected).filter(|(a, b)| a != b).count();
                let error = live_error(&actual, &expected, SIDE as usize, 2);
                println!(
                    "{mode:?} t={t} view={e} differing_bytes={different} over={} foreground={}",
                    error.over, error.foreground
                );
                if mode == Mode::Exact {
                    assert_eq!(different, 0, "{mode:?} t={t} view={e}");
                } else {
                    assert!(error.over * 500 <= error.foreground, "t={t} view={e}");
                }
            }
            let color = level(&texture(&g.device, [SIDE, SIDE, 1], COLOR, 1, 1), 0, 0);
            let depth = level(&texture(&g.device, [SIDE, SIDE, 1], DEPTH, 1, 1), 0, 0);
            let kept = Retained::from(&scene);
            assert!(
                c.draw_into(
                    &g,
                    kept,
                    0,
                    &eyes[0],
                    &visibility,
                    &mut Times::default(),
                    &color,
                    &depth
                )
                .is_err()
            );
        }
    }
    assert_eq!(
        crate::gpu::validation_errors(),
        0,
        "Vulkan validation errors"
    );
    Ok(())
}

// Shadowed projectors, an EnvironmentLight lit by drawn cube maps, a first
// layer with its own camera and scene shader programs keep their surfaces from
// frame to frame.
#[test]
#[ignore = "requires Vulkan"]
fn dependent_cave_views() -> Result<()> {
    let g = Gpu::new()?;
    let side = 256;
    for name in ["projectors", "environment", "backdrop", "programs"] {
        let path = std::path::PathBuf::from(format!("tests/{name}.x3d"));
        for mode in [Mode::Exact, Mode::Live] {
            let open = || -> Result<std::rc::Rc<Session>> {
                let session = Session::load(&path, side, side)?;
                session.fit.set(false);
                Ok(session)
            };
            let (session, reference) = (open()?, open()?);
            let active = session.active_layer()?;
            let room = inverse(Mat4::from_cols_array(&session.layer_camera(active)?.view));
            let eyes = super::walls(room, super::tracked(room, 0.), &[side; 12])?;
            super::set_views(&session, &eyes)?;
            super::set_views(&reference, &eyes)?;
            let mut scene = session.tick(&g, 0., false)?;
            reference.tick(&g, 0., false)?;
            let images = Captures::new();
            let cache = Cache::new(&g, &scene, &images, mode, [side; 2], COLOR)?
                .expect("expected retained surfaces");
            assert_eq!(cache.needs_scene(), name != "projectors");
            let items = cache.items.clone();
            let mut targets = [super::Target {
                size: [side; 2],
                eyes: 0..12,
                format: COLOR,
                cache: Some(cache),
            }];
            // The full renderer redraws cube maps for every eye. Start each
            // eye of a frame from the images of the previous frame.
            let mut before = Captures::new();
            let mut previous = Vec::new();
            for t in [0.5, 1., 1.5] {
                // A new background rebuilds the cache, which must keep the
                // cube images its light samples.
                let edit = name == "environment" && t == 1.5;
                for s in [&session, &reference].into_iter().filter(|_| edit) {
                    let color = [0.7f32, 0.2, 0.2];
                    unsafe {
                        let sky = out(|p| x3d_session_find_def(s.raw, c"Sky".as_ptr(), p))?;
                        check(x3d_session_set_field(
                            s.raw,
                            sky,
                            c"skyColor".as_ptr(),
                            &x3d_value {
                                type_: X3D_MFCOLOR,
                                count: 1,
                                data: color.as_ptr().cast(),
                            },
                        ))?;
                    }
                }
                let head = super::tracked(room, t);
                let eyes = super::walls(room, head, &[side; 12])?;
                let visibility = super::frame(
                    &g,
                    &mut scene,
                    &mut targets,
                    &images,
                    &eyes,
                    head,
                    t,
                    mode,
                    &mut Times::default(),
                )?;
                let c = targets[0].cache.as_mut().expect("lost the cache");
                assert_eq!(c.items != items, edit, "{name} t={t}: rebuilt the cache");
                super::set_views(&reference, &eyes)?;
                let mut snapshot = reference.tick(&g, t, false)?;
                snapshot.lights.head = scene.lights.head;
                let mut after = Captures::new();
                for e in [0, 1, 4, 6] {
                    c.draw(&g, &scene, e, &eyes[e], &visibility, &mut Times::default())?;
                    let actual = Scene::readback(
                        &g,
                        g.device.create_command_encoder(&Default::default()),
                        c.outputs.as_ref().unwrap().0.texture(),
                    )?;
                    let camera = Some(eyes[e].camera());
                    after = before.clone();
                    let expected = snapshot.pixels(&g, side, side, 1, camera, &mut after, None)?;
                    let differ = actual.iter().zip(&expected).filter(|(a, b)| a != b).count();
                    let error = live_error(&actual, &expected, side as usize, 2);
                    let label = format!("{name} {mode:?} t={t} eye={e}");
                    println!(
                        "{label} differing_bytes={differ} over={} foreground={}",
                        error.over, error.foreground
                    );
                    if mode == Mode::Exact {
                        assert_eq!(differ, 0, "{label}");
                    } else {
                        assert!(error.over * 500 <= error.foreground, "{label}");
                    }
                    if e != 0 {
                        continue;
                    }
                    assert!(expected != previous, "{label}: nothing moved");
                    // A shared failure to shadow, light or run a program would pass equality.
                    let kept: Vec<_> = snapshot
                        .items
                        .iter_mut()
                        .map(|it| (std::mem::take(&mut it.info.cast_shadow), it.env_range))
                        .collect();
                    if name == "environment" {
                        snapshot
                            .items
                            .iter_mut()
                            .for_each(|it| it.env_range = [0; 2]);
                    }
                    let programs: Vec<_> = snapshot
                        .items
                        .iter_mut()
                        .map(|it| match &mut it.content {
                            Content::Surface(surface) => surface.1.program.take(),
                            _ => None,
                        })
                        .collect();
                    let plain =
                        snapshot.pixels(&g, side, side, 1, camera, &mut before.clone(), None)?;
                    for (it, program) in snapshot.items.iter_mut().zip(programs) {
                        if let Content::Surface(surface) = &mut it.content {
                            surface.1.program = program;
                        }
                    }
                    for (it, (cast, env)) in snapshot.items.iter_mut().zip(kept) {
                        (it.info.cast_shadow, it.env_range) = (cast, env);
                    }
                    let changed = expected
                        .chunks_exact(3)
                        .zip(plain.chunks_exact(3))
                        .filter(|(a, b)| (0..3).any(|k| a[k].abs_diff(b[k]) > 20))
                        .count();
                    assert!(changed > 100, "{label}: only {changed} pixels depend on it");
                    previous = expected;
                }
                before = after;
            }
        }
    }
    assert_eq!(validation_errors(), 0, "Vulkan validation errors");
    Ok(())
}

// A light that was off when the scene loaded brings its cube maps with it.
#[test]
#[ignore = "requires Vulkan"]
fn cube_light_switched_on() -> Result<()> {
    let g = Gpu::new()?;
    let session = Session::load(std::path::Path::new("tests/environment.x3d"), SIDE, SIDE)?;
    session.fit.set(false);
    let switch = |on: u8| unsafe {
        let light = out(|p| x3d_session_find_def(session.raw, c"Light".as_ptr(), p))?;
        check(x3d_session_set_field(
            session.raw,
            light,
            c"on".as_ptr(),
            &x3d_value {
                type_: X3D_SFBOOL,
                count: 1,
                data: (&raw const on).cast(),
            },
        ))
    };
    switch(0)?;
    let room = inverse(Mat4::from_cols_array(
        &session.layer_camera(session.active_layer()?)?.view,
    ));
    let head = super::tracked(room, 0.);
    let eyes = super::walls(room, head, &[SIDE; 12])?;
    super::set_views(&session, &eyes)?;
    let mut scene = session.tick(&g, 0., false)?;
    assert_eq!(scene.cubes.len(), 0);
    let images = Captures::new();
    let mut targets = [super::Target {
        size: [SIDE; 2],
        eyes: 0..12,
        format: COLOR,
        cache: Cache::new(&g, &scene, &images, Mode::Live, [SIDE; 2], COLOR)?,
    }];
    let mut frame = |t: f64| {
        super::frame(
            &g,
            &mut scene,
            &mut targets,
            &images,
            &eyes,
            head,
            t,
            Mode::Live,
            &mut Times::default(),
        )?;
        anyhow::Ok(scene.cubes.len())
    };
    assert_eq!(frame(0.5)?, 0);
    switch(1)?;
    assert_eq!(frame(1.)?, 2);
    switch(0)?;
    assert_eq!(frame(1.5)?, 0);
    assert_eq!(validation_errors(), 0, "Vulkan validation errors");
    Ok(())
}

// Materials that name one image share one texture, which a material edit
// reuses and the last scene frees.
// Edit one scene over several room frames. After every frame that `drawn`
// selects, the retained picture must equal an independent snapshot's.
// `check` gets the frame, the picture and whether the cache was rebuilt.
#[cfg(test)]
fn compare_edits(
    name: &str,
    frames: usize,
    edit: impl Fn(usize, &Session) -> Result<()>,
    drawn: impl Fn(usize) -> bool,
    mut check: impl FnMut(usize, Vec<u8>, bool),
) -> Result<()> {
    let g = Gpu::new()?;
    let side = 128;
    let path = std::path::PathBuf::from(format!("tests/{name}.x3d"));
    let open = || -> Result<std::rc::Rc<Session>> {
        let session = Session::load(&path, side, side)?;
        session.fit.set(false);
        Ok(session)
    };
    let (session, reference) = (open()?, open()?);
    let active = session.active_layer()?;
    let room = inverse(Mat4::from_cols_array(&session.layer_camera(active)?.view));
    let head = super::tracked(room, 0.);
    let eyes = super::walls(room, head, &[side; 12])?;
    super::set_views(&session, &eyes)?;
    super::set_views(&reference, &eyes)?;
    let mut scene = session.tick(&g, 0., false)?;
    // The reference draws every frame and keeps its captured images.
    let mut kept = Captures::new();
    let camera = Some(eyes[0].camera());
    let mut render = |s: &Scene| s.pixels(&g, side, side, 1, camera, &mut kept, None);
    render(&reference.tick(&g, 0., false)?)?;
    let images = Captures::new();
    let mut targets = [super::Target {
        size: [side; 2],
        eyes: 0..12,
        format: COLOR,
        cache: Cache::new(&g, &scene, &images, Mode::Exact, [side; 2], COLOR)?,
    }];
    for i in 0..frames {
        edit(i, &session)?;
        edit(i, &reference)?;
        let t = (i + 1) as f64;
        let items = targets[0].cache.as_ref().unwrap().items.clone();
        let times = &mut Times::default();
        let visibility = super::frame(
            &g,
            &mut scene,
            &mut targets,
            &images,
            &eyes,
            head,
            t,
            Mode::Exact,
            times,
        )?;
        let mut snapshot = reference.tick(&g, t, false)?;
        snapshot.lights.head = scene.lights.head;
        let expected = render(&snapshot)?;
        if !drawn(i) {
            continue;
        }
        let c = targets[0].cache.as_mut().expect("lost the cache");
        c.draw(&g, &scene, 0, &eyes[0], &visibility, times)?;
        let actual = Scene::readback(
            &g,
            g.device.create_command_encoder(&Default::default()),
            c.outputs.as_ref().unwrap().0.texture(),
        )?;
        let differ = actual.iter().zip(&expected).filter(|(a, b)| a != b).count();
        assert_eq!(differ, 0, "{name} frame {i}");
        check(i, expected, c.items != items);
    }
    Ok(())
}
#[cfg(test)]
pub(crate) fn set(
    s: &Session,
    def: &std::ffi::CStr,
    field: &std::ffi::CStr,
    type_: x3d_field_type,
    value: &[f32],
) -> Result<()> {
    unsafe {
        let node = out(|p| x3d_session_find_def(s.raw, def.as_ptr(), p))?;
        let data = value.as_ptr().cast();
        let value = x3d_value {
            type_,
            count: match type_ {
                X3D_MFFLOAT | X3D_MFINT32 => value.len(),
                _ => 1,
            },
            data,
        };
        check(x3d_session_set_field(s.raw, node, field.as_ptr(), &value))
    }
}

#[test]
#[ignore = "requires Vulkan"]
fn unflagged_edits() -> Result<()> {
    // The last value says whether the edit rebuilds the cache.
    let edits: [(_, _, _, &[f32], bool); 10] = [
        (c"Sky", c"skyColor", X3D_MFCOLOR, &[0.7, 0.2, 0.2], true),
        (c"Mist", c"visibilityRange", X3D_SFFLOAT, &[12.], false),
        (c"Beam", c"location", X3D_SFVEC3F, &[0.5, 0., 6.], false),
        (c"Beam", c"intensity", X3D_SFFLOAT, &[0.5], false),
        (c"Glow", c"intensity", X3D_SFFLOAT, &[1.], false),
        (c"Glow", c"color", X3D_SFCOLOR, &[0.2, 1., 0.2], false),
        (
            c"Glow",
            c"diffuseCoefficients",
            X3D_MFFLOAT,
            &[2.; 27],
            false,
        ),
        (c"Glow", c"diffuseCoefficients", X3D_MFFLOAT, &[], true),
        (
            c"Glow",
            c"diffuseCoefficients",
            X3D_MFFLOAT,
            &[1.; 27],
            true,
        ),
        (c"Beam", c"on", X3D_SFBOOL, &[0.], true),
    ];
    let edit = |i: usize, s: &Session| match edits.get(i) {
        Some(&(def, field, type_, value, _)) => set(s, def, field, type_, value),
        None => Ok(()),
    };
    let mut previous = Vec::new();
    // The last frame changes nothing and must keep the cache.
    let frames = edits.len() + 1;
    compare_edits(
        "unflagged",
        frames,
        edit,
        |_| true,
        |i, picture, rebuilt| {
            match edits.get(i) {
                Some(edit) => {
                    assert!(picture != previous, "{edit:?} is invisible");
                    assert_eq!(rebuilt, edit.4, "{edit:?}");
                }
                None => assert!(!rebuilt),
            }
            previous = picture;
        },
    )
}

// A field and a texture of a program change what it draws and keep the cache.
#[test]
#[ignore = "requires Vulkan"]
fn program_edits() -> Result<()> {
    let edits: [(_, _, _, &[f32]); 2] = [
        (c"Swell", c"tint", X3D_SFCOLOR, &[1., 0.2, 0.6]),
        (c"Swell", c"fraction", X3D_SFFLOAT, &[2.]),
    ];
    let mut previous = Vec::new();
    compare_edits(
        "programs",
        edits.len() + 1,
        |i, s| match edits.get(i) {
            Some(&(def, field, type_, value)) => set(s, def, field, type_, value),
            None => Ok(()),
        },
        |_| true,
        |i, picture, _| {
            assert!(picture != previous, "frame {i} changed nothing");
            previous = picture;
        },
    )
}

// Placements that enter the scene before others already drawn, coplanar with
// them or blended at their distance, take their place in the scene order.
#[test]
#[ignore = "requires Vulkan"]
fn draw_order_after_edits() -> Result<()> {
    let edits = [(c"Tile", 0.), (c"Glass", 0.), (c"Tile", -1.), (c"Tile", 0.)];
    let mut previous = Vec::new();
    compare_edits(
        "order",
        edits.len(),
        |i, s| set(s, edits[i].0, c"whichChoice", X3D_SFINT32, &[edits[i].1]),
        |_| true,
        |i, picture, _| {
            assert!(picture != previous, "edit {i} is invisible");
            previous = picture;
        },
    )
}

// Boxes that bboxDisplay shows, moves with their nodes and hides again. No
// delta lists them.
#[test]
#[ignore = "requires Vulkan"]
fn displayed_boxes() -> Result<()> {
    let on = [f32::from_bits(1)];
    let turned = [1., 0., 0., 1.];
    let edits: [(_, _, _, &[f32]); 6] = [
        (c"Turned", c"bboxDisplay", X3D_SFBOOL, &on),
        (c"Turned", c"rotation", X3D_SFROTATION, &turned),
        (c"Unseen", c"translation", X3D_SFVEC3F, &[1.5, 1.5, 0.]),
        (c"Framed", c"bboxDisplay", X3D_SFBOOL, &on),
        (c"Pictured", c"rotation", X3D_SFROTATION, &turned),
        (c"Hidden", c"bboxDisplay", X3D_SFBOOL, &[0.]),
    ];
    let edit = |i: usize, s: &Session| {
        let (def, field, type_, value) = edits[i];
        set(s, def, field, type_, value)
    };
    let mut previous = Vec::new();
    compare_edits(
        "boxes",
        edits.len(),
        edit,
        |_| true,
        |i, pixels, _| {
            assert!(pixels != previous, "edit {i} shows nothing");
            previous = pixels;
        },
    )
}

#[test]
#[ignore = "requires Vulkan"]
fn undrawn_frames() -> Result<()> {
    // More moves than the scene has items, with no draw in between.
    let edit = |i: usize, s: &Session| {
        set(
            s,
            c"Moving",
            c"translation",
            X3D_SFVEC3F,
            &[0.05 * i as f32, 0., 0.],
        )
    };
    compare_edits(
        "mixed",
        40,
        edit,
        |i| i == 39,
        |_, _, rebuilt| assert!(!rebuilt),
    )
}

// Shapes that turn inside out and back, opaque and see-through, drawn or not.
#[test]
#[ignore = "requires Vulkan"]
fn mirrored_shapes() -> Result<()> {
    let edit = |i: usize, s: &Session| {
        for (name, frames) in [(c"Moving", [1, 2, 4]), (c"Solid", [2, 5, 6])] {
            let x = if frames.contains(&i) { -1. } else { 1. };
            set(s, name, c"scale", X3D_SFVEC3F, &[x, 1., 0.7])?;
        }
        Ok(())
    };
    compare_edits(
        "mixed",
        8,
        edit,
        |i| i != 3 && i != 5,
        |_, _, rebuilt| assert!(!rebuilt),
    )
}

// Images that the runtime wants once, asked for in ticks that are not drawn:
// on load and after edits. A new viewport replaces the scene and the cache,
// at first with nothing to draw and then while a request waits.
#[test]
#[ignore = "requires Vulkan"]
fn undrawn_captures() -> Result<()> {
    // Any write to a RenderedTexture asks for its image again.
    let repaint = |s: &Session, color: [f32; 3]| {
        let dimensions = [32, 32, 4].map(f32::from_bits);
        set(s, c"Inner", c"skyColor", X3D_MFCOLOR, &color)?;
        set(s, c"Picture", c"dimensions", X3D_MFINT32, &dimensions)
    };
    let crop = |s: &Session, right| {
        let bounds = [0., right, 0., 1.];
        set(s, c"Frame", c"clipBoundary", X3D_MFFLOAT, &bounds)
    };
    let edit = |i: usize, s: &Session| match i {
        2 => repaint(s, [0.2, 0.1, 0.9]),
        4 => crop(s, 0.75),
        6 => repaint(s, [0.9, 0.1, 0.2]),
        7 => crop(s, 1.),
        _ => Ok(()),
    };
    let mut pictures = Vec::new();
    compare_edits(
        "one-shot",
        8,
        edit,
        |i| i % 2 == 1 || i == 4,
        |_, picture, _| pictures.push(picture),
    )?;
    // Frames 1, 3, 4, 5 and 7.
    assert_ne!(pictures[0], pictures[1], "the edited image never showed");
    assert_ne!(pictures[0], pictures[4], "the edited image never showed");
    Ok(())
}

#[test]
#[ignore = "requires Vulkan"]
fn shared_images() -> Result<()> {
    let g = Gpu::new()?;
    let session = Session::load(std::path::Path::new("tests/shared-images.x3d"), SIDE, SIDE)?;
    let mut scene = session.tick(&g, 0., false)?;
    let images = |scene: &Scene| -> Vec<_> {
        scene
            .items
            .iter()
            .flat_map(|it| match &it.content {
                Content::Surface(surface) => surface.1.images().collect(),
                _ => Vec::new(),
            })
            .collect()
    };
    let first = images(&scene);
    assert_eq!((first.len(), g.images.live()), (3, 1));
    assert!(first.iter().all(|i| std::sync::Arc::ptr_eq(i, &first[0])));
    let shared = std::sync::Arc::downgrade(&first[0]);
    drop(first);
    let mut targets = [];
    for t in [0.2, 0.4] {
        unsafe { check(x3d_session_tick(session.raw, t))? };
        let delta = unsafe {
            Owned(
                out(|p| x3d_session_delta(session.raw, X3D_VIEW_NONE, p))?,
                x3d_delta_free,
            )
        };
        let applied = super::apply_delta(
            &g,
            &mut scene,
            &mut targets,
            &Captures::new(),
            &delta,
            Mode::Exact,
        )?;
        assert_eq!(applied, super::Apply::Applied);
        let next = images(&scene);
        let kept = shared.upgrade().expect("image decoded again");
        assert!(next.iter().all(|i| std::sync::Arc::ptr_eq(i, &kept)));
    }
    drop(scene);
    assert_eq!(g.images.live(), 0);
    assert!(shared.upgrade().is_none());
    Ok(())
}

// Equal meshes hold one vertex and one index buffer, a later read finds them
// while any item is alive, and the last item releases them.
#[test]
#[ignore = "requires Vulkan"]
fn shared_meshes() -> Result<()> {
    let g = Gpu::new()?;
    let session = Session::load(std::path::Path::new("tests/shared-images.x3d"), SIDE, SIDE)?;
    let scene = session.tick(&g, 0., false)?;
    let mesh = |i: usize| match &scene.items[i].content {
        Content::Surface(surface) => &surface.0,
        _ => panic!("item {i} is no surface"),
    };
    assert_eq!((scene.items.len(), g.uploads.borrow().live()), (3, 1));
    let before = created();
    let again = Mesh::read(&g, &session, scene.items[2].id, None)?;
    assert_eq!(created(), before, "an equal mesh made new GPU objects");
    for m in [mesh(1), mesh(2), &again] {
        assert!(Arc::ptr_eq(&m.parts, &mesh(0).parts) && m.same_data(mesh(0)));
    }
    drop(scene);
    assert_eq!(g.uploads.borrow().live(), 1);
    drop(again);
    assert_eq!(g.uploads.borrow().live(), 0);
    Ok(())
}

// A host supplies its own device, queue and targets: a Bgra8Unorm colour
// view and a reverse-Z Depth32Float view. Live output must equal the same
// eye drawn by an Rgba8Unorm cache with channels swapped, and exact output
// must equal the snapshot renderer. Depth holds reverse-Z values where
// opaque surfaces cover the eye and zero elsewhere.
#[test]
#[ignore = "requires Vulkan"]
fn draw_into_host_targets() -> Result<()> {
    let own = Gpu::new()?;
    let g = Gpu::from_device(own.device.clone(), own.queue.clone())?;
    let path = std::path::Path::new("tests/live.x3d");
    let host = |format| {
        g.device.create_texture(&wgpu::TextureDescriptor {
            label: None,
            size: wgpu::Extent3d {
                width: SIDE,
                height: SIDE,
                depth_or_array_layers: 1,
            },
            mip_level_count: 1,
            sample_count: 1,
            dimension: wgpu::TextureDimension::D2,
            format,
            usage: wgpu::TextureUsages::RENDER_ATTACHMENT | wgpu::TextureUsages::COPY_SRC,
            view_formats: &[],
            texture_binding_view_dimension: None,
        })
    };
    let color_texture = host(TextureFormat::Bgra8Unorm);
    let depth_texture = host(DEPTH);
    let color_view = color_texture.create_view(&Default::default());
    let depth_view = depth_texture.create_view(&Default::default());
    for mode in [Mode::Live, Mode::Exact] {
        let session = Session::load(path, SIDE, SIDE)?;
        session.fit.set(false);
        let room = inverse(Mat4::from_cols_array(&session.layer_camera(0)?.view));
        let head = super::tracked(room, 0.);
        let eyes = super::walls(room, head, &[SIDE; 12])?;
        super::set_views(&session, &eyes)?;
        let mut scene = session.tick(&g, 0., false)?;
        let mut images = Captures::new();
        let mut targets = [TextureFormat::Bgra8Unorm, COLOR].map(|format| super::Target {
            size: [SIDE; 2],
            eyes: 0..2,
            format,
            cache: None,
        });
        for target in &mut targets {
            target.cache = Cache::new(&g, &scene, &images, mode, [SIDE; 2], target.format)?;
        }
        // The second frame reuses the mesh groups and targets.
        for t in [0.05, 0.1] {
            let visibility = super::frame(
                &g,
                &mut scene,
                &mut targets,
                &images,
                &eyes,
                head,
                t,
                mode,
                &mut Times::default(),
            )?;
            for e in 0..2 {
                let [bgra, rgba] = &mut targets;
                let c = bgra.cache.as_mut().unwrap();
                let submission = c.draw_into(
                    &g,
                    &scene,
                    e,
                    &eyes[e],
                    &visibility,
                    &mut Times::default(),
                    &color_view,
                    &depth_view,
                )?;
                g.device.poll(wgpu::PollType::Wait {
                    submission_index: Some(submission),
                    timeout: None,
                })?;
                let encoder = || g.device.create_command_encoder(&Default::default());
                let actual: Vec<u8> = Scene::texels(&g, encoder(), &color_texture)?
                    .iter()
                    .flat_map(|p| [p[2], p[1], p[0]])
                    .collect();
                let label = format!("{mode:?} t={t} eye={e}");
                let expected = if mode == Mode::Live {
                    let c = rgba.cache.as_mut().unwrap();
                    c.draw(&g, &scene, e, &eyes[e], &visibility, &mut Times::default())?;
                    Scene::readback(&g, encoder(), c.outputs.as_ref().unwrap().0.texture())?
                } else {
                    scene.pixels(&g, SIDE, SIDE, 1, Some(eyes[e].camera()), &mut images, None)?
                };
                assert!(actual == expected, "{label}: image mismatch");
                let depths: Vec<f32> = Scene::texels(&g, encoder(), &depth_texture)?
                    .iter()
                    .map(|p| f32::from_le_bytes(*p))
                    .collect();
                let covered = depths.iter().filter(|&&d| d > 0.).count();
                assert!(depths.iter().all(|d| (0. ..=1.).contains(d)), "{label}");
                assert!(
                    covered > 10_000 && depths[0] == 0.,
                    "{label}: {covered} covered"
                );
            }
        }
    }
    assert_eq!(
        crate::gpu::validation_errors(),
        0,
        "Vulkan validation errors"
    );
    Ok(())
}

// GPU skinning: each new pose rewrites the skinned mesh's vertex buffer in
// place (no re-read, fingerprint or new buffers), the buffer equals the
// SDK's CPU-deformed mesh, and the retained frame equals the snapshot.
#[test]
#[ignore = "requires Vulkan"]
fn skinned_poses() -> Result<()> {
    check_poses("tests/skin.x3d", false)
}

#[test]
#[ignore = "requires Vulkan"]
fn skinned_normal_frames() -> Result<()> {
    check_poses("tests/skin-normal.x3d", true)
}

#[cfg(test)]
fn check_poses(file: &str, mapped: bool) -> Result<()> {
    let g = Gpu::new()?;
    let path = std::path::Path::new(file);
    let read = |buffer: &Buffer| -> Result<Vec<f32>> {
        crate::gpu::record_creation();
        let copy = g.device.create_buffer(&wgpu::BufferDescriptor {
            label: None,
            size: buffer.size(),
            usage: Usage::MAP_READ | Usage::COPY_DST,
            mapped_at_creation: false,
        });
        let mut enc = g.device.create_command_encoder(&Default::default());
        enc.copy_buffer_to_buffer(buffer, 0, &copy, 0, buffer.size());
        g.queue.submit([enc.finish()]);
        let (tx, rx) = std::sync::mpsc::sync_channel(1);
        copy.slice(..).map_async(wgpu::MapMode::Read, move |r| {
            let _ = tx.send(r);
        });
        g.device.poll(wgpu::PollType::wait_indefinitely())?;
        rx.recv()??;
        let values = bytemuck::cast_slice(&copy.slice(..).get_mapped_range()?).to_vec();
        Ok(values)
    };
    for mode in [Mode::Exact, Mode::Live] {
        let open = || -> Result<std::rc::Rc<Session>> {
            let session = Session::load(path, SIDE, SIDE)?;
            session.fit.set(false);
            Ok(session)
        };
        let (session, reference) = (open()?, open()?);
        let room = inverse(Mat4::from_cols_array(&session.layer_camera(0)?.view));
        let head = super::tracked(room, 0.);
        let eyes = super::walls(room, head, &[SIDE; 12])?;
        super::set_views(&session, &eyes)?;
        let mut scene = session.tick(&g, 0., false)?;
        // A looping clock of a 4.1 file starts at the session's first tick.
        reference.tick(&g, 0., false)?;
        let mut images = Captures::new();
        let mut targets = [super::Target {
            size: [SIDE; 2],
            eyes: 0..12,
            format: COLOR,
            cache: Cache::new(&g, &scene, &images, mode, [SIDE; 2], COLOR)?,
        }];
        let mut previous = Vec::new();
        for t in [0.3, 0.6, 1.1, 1.5] {
            let (objects, hashed) = (created(), crate::mesh::hashed());
            let visibility = super::frame(
                &g,
                &mut scene,
                &mut targets,
                &images,
                &eyes,
                head,
                t,
                mode,
                &mut Times::default(),
            )?;
            let label = format!("{mode:?} t={t}");
            assert_eq!(crate::mesh::hashed(), hashed, "{label}: mesh re-read");
            assert_eq!(created(), objects, "{label}: new GPU objects");
            let mut skins = 0;
            for it in &scene.items {
                let Content::Surface(surface) = &it.content else {
                    continue;
                };
                let mesh = &surface.0;
                let Some(skin) = &mesh.skin else {
                    continue;
                };
                assert_eq!(mesh.mapped(), mapped);
                skins += 1;
                assert!(
                    skin.normals && skin.displacers,
                    "{label}: test covers normals and displacers"
                );
                let full = mesh.vertices.len() * mesh.vertices.stride * 4;
                assert!(
                    skin.uploaded > 0 && skin.uploaded * 10 < full as u64,
                    "{label}: uploaded {} of {full}",
                    skin.uploaded
                );
                let gpu = read(&mesh.parts[0].vb)?;
                let cpu = unsafe {
                    Owned(
                        out(|p| x3d_session_item_deformed_mesh(scene.session.raw, it.id, p))?,
                        x3d_mesh_free,
                    )
                };
                let m = unsafe { sized(|p, n| x3d_mesh_view(cpu.0, p, n))? };
                let n = m.vertex_count;
                assert_eq!(n, mesh.vertices.len());
                let positions = unsafe { slice(&cpu, m.positions, 3 * n) };
                let normals = unsafe { slice(&cpu, m.normals, 3 * n) };
                for i in 0..n {
                    let v = &gpu[i * mesh.vertices.stride..];
                    assert_eq!(v[..3], positions[3 * i..3 * i + 3], "{label}: position {i}");
                    assert_eq!(mesh.vertices[i][..3], positions[3 * i..3 * i + 3]);
                    assert_eq!(v[3..6], normals[3 * i..3 * i + 3], "{label}: normal {i}");
                }
                previous.push(gpu);
            }
            assert_eq!(skins, 1, "{label}: expected one GPU skin");
            super::set_views(&reference, &eyes)?;
            let snapshot = reference.tick(&g, t, false)?;
            let c = targets[0]
                .cache
                .as_mut()
                .expect("expected retained rendering");
            for e in [0, 1] {
                c.draw(&g, &scene, e, &eyes[e], &visibility, &mut Times::default())?;
                let actual = Scene::readback(
                    &g,
                    g.device.create_command_encoder(&Default::default()),
                    c.outputs.as_ref().unwrap().0.texture(),
                )?;
                let expected = snapshot.pixels(
                    &g,
                    SIDE,
                    SIDE,
                    1,
                    Some(eyes[e].camera()),
                    &mut images,
                    None,
                )?;
                let error = live_error(&actual, &expected, SIDE as usize, 2);
                if mode == Mode::Exact {
                    assert!(actual == expected, "{label} eye={e}: image mismatch");
                } else {
                    assert!(error.over * 500 <= error.foreground, "{label} eye={e}");
                }
            }
        }
        // The arm moves between the sampled poses.
        assert!(
            previous.windows(2).all(|w| w[0] != w[1]),
            "{mode:?}: pose never changed"
        );
    }
    assert_eq!(
        crate::gpu::validation_errors(),
        0,
        "Vulkan validation errors"
    );
    Ok(())
}
