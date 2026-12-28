use crate::{
    feed::*,
    ffi::*,
    gpu::*,
    occluders::{self, Triangle},
    program::Attributes,
};
use anyhow::{Result, ensure};
use glam::{Mat4, Vec2, Vec3, Vec4, Vec4Swizzles};
use std::{
    cell::RefCell,
    collections::HashMap,
    ops::{Deref, Index, Range},
    sync::{Arc, OnceLock, Weak},
};
use wgpu::{BindGroup, Buffer, BufferUsages as Usage, IndexFormat, RenderPass};

// HAnim skinning on the GPU (ADR-0055) with the browser renderer's `skin`
// compute module: the mesh's own vertex buffer holds the rest mesh, and each
// pose rewrites its positions and normals. `indices` holds the corner
// sources, the source_count + 1 influence offsets, then (joint, weight bits)
// pairs; `bind` the bind positions, then the corner normals; `pose` the
// palette, the normal palette, then the pre and post displacer offsets.
pub struct Skin {
    vertex_count: u32,
    source_count: u32,
    joint_count: u32,
    pub normals: bool,
    pub displacers: bool,
    sources: Vec<u32>,
    rest: Vec<[f32; 3]>,
    indices: Buffer,
    bind: Buffer,
    params: Buffer,
    pose: Option<(Buffer, BindGroup)>,
    // Bytes written by the last pose: the per-frame upload.
    pub uploaded: u64,
}
impl Skin {
    fn read(g: &Gpu, s: &Session, id: u32) -> Result<Option<Self>> {
        unsafe {
            let mut raw = std::ptr::null_mut();
            let status = x3d_session_item_skin(s.raw, id, &mut raw);
            if status == X3D_ERR_ARGUMENT {
                return Ok(None);
            }
            check(status)?;
            let skin = Owned(raw, x3d_skin_free);
            let d = sized(|p, n| x3d_skin_view(skin.0, p, n))?;
            let (v, n, k, j) = (
                d.vertex_count,
                d.source_count,
                d.influence_count,
                d.joint_count,
            );
            let limits = g.device.limits();
            let cap = limits.max_storage_buffer_binding_size as usize / 4;
            // The SDK poses what the device cannot.
            if v >= u32::MAX as usize
                || v + n + 1 + 2 * k > cap
                || 3 * (n + v) > cap
                || WIDE_STRIDE * v > cap
                || 32 * j + 6 * n > cap
                || v.div_ceil(64) > limits.max_compute_workgroups_per_dimension as usize
            {
                return Ok(None);
            }
            let sources = slice(&skin, d.corner_sources, v).to_vec();
            let offsets = slice(&skin, d.influence_offsets, n + 1);
            ensure!(
                sources.len() == v
                    && sources
                        .iter()
                        .all(|&i| i == X3D_SKIN_KEEP || (i as usize) < n)
                    && offsets.len() == n + 1
                    && offsets.windows(2).all(|w| w[0] <= w[1])
                    && offsets[n] as usize <= k
                    && slice(&skin, d.bind_positions, 3 * n).len() == 3 * n,
                "malformed skin"
            );
            let mut indices = Vec::with_capacity(v + n + 1 + 2 * k);
            indices.extend_from_slice(&sources);
            indices.extend_from_slice(offsets);
            let joints = slice(&skin, d.influence_joints, k);
            let weights = slice(&skin, d.influence_weights, k);
            ensure!(joints.len() == k && weights.len() == k, "malformed skin");
            for (&joint, &weight) in joints.iter().zip(weights) {
                indices.extend([joint, weight.to_bits()]);
            }
            let normals = slice(&skin, d.corner_normals, 3 * v);
            let mut bind = slice(&skin, d.bind_positions, 3 * n).to_vec();
            bind.extend_from_slice(normals);
            let storage = |data: &[u8]| {
                let mut bytes = data.to_vec();
                bytes.resize(bytes.len().max(16), 0);
                g.buffer(&bytes, Usage::STORAGE)
            };
            Ok(Some(Self {
                vertex_count: v as u32,
                source_count: n as u32,
                joint_count: j as u32,
                normals: !normals.is_empty(),
                displacers: d.has_displacers != 0,
                sources,
                rest: Vec::new(),
                indices: storage(bytemuck::cast_slice(&indices)),
                bind: storage(bytemuck::cast_slice(&bind)),
                params: g.writable(32, Usage::UNIFORM),
                pose: None,
                uploaded: 0,
            }))
        }
    }
}

/// Vertices of `stride` floats each: STRIDE, or WIDE_STRIDE with several sets
/// of 3D texture coordinates or with weights for them.
pub struct Vertices {
    data: Vec<f32>,
    pub stride: usize,
}
impl Vertices {
    pub fn len(&self) -> usize {
        self.data.len() / self.stride
    }
    pub fn iter(&self) -> std::slice::ChunksExact<'_, f32> {
        self.data.chunks_exact(self.stride)
    }
}
impl Index<usize> for Vertices {
    type Output = [f32];
    fn index(&self, i: usize) -> &[f32] {
        &self.data[i * self.stride..][..self.stride]
    }
}

/// Buffers that hold some primitives of a mesh, mostly all of them.
pub struct Part {
    pub vb: Buffer,
    pub ib: Option<Buffer>,
    pub count: u32,
    vertices: u32,
    // The bindings of `prim` without a line pattern.
    primitive: OnceLock<BindGroup>,
}
impl Part {
    fn new(g: &Gpu, vertices: &[f32], stride: usize, indices: &[u32], usage: Usage) -> Self {
        let vb = if vertices.is_empty() {
            g.buffer(&[0u32; 4], usage)
        } else {
            g.buffer(vertices, usage)
        };
        let count = vertices.len() / stride;
        let ib = (!indices.is_empty()).then(|| g.buffer(indices, Usage::STORAGE | Usage::INDEX));
        Self {
            vb,
            ib,
            count: corners(count, indices),
            vertices: count as u32,
            primitive: OnceLock::new(),
        }
    }
    /// The vertices that draw [`Shape::Corners`]. A mesh has no vertex that is
    /// not a corner.
    pub fn corners(&self) -> Range<u32> {
        0..6 * self.vertices
    }
    // The bindings of `prim`, with a line pattern's words if it has one.
    fn primitive(&self, g: &Gpu, pattern: Option<&[f32]>) -> BindGroup {
        match pattern {
            Some(words) => self.with_storage(g, &g.storage(words)),
            None => self
                .primitive
                .get_or_init(|| self.with_storage(g, &g.empty))
                .clone(),
        }
    }
    fn with_storage(&self, g: &Gpu, extra: &Buffer) -> BindGroup {
        let ib = self.ib.as_ref().unwrap_or(&g.empty);
        g.group(
            &g.prim,
            &[&self.vb, ib, extra].map(|b| b.as_entire_binding()),
        )
    }
}
/// Where a line pattern is laid out: from a mesh's space to clip space, and
/// the size of the viewport.
#[derive(Clone, Copy)]
pub struct Screen {
    pub clip: Mat4,
    pub size: [u32; 2],
}
// The segments of a chain up to which the shader finds a pattern's offsets. It
// walks back along the chain, which costs the square of the length.
const WALKED_CHAIN: usize = 512;
fn joined(indices: &[u32], segment: usize) -> bool {
    segment > 0 && indices[2 * segment] == indices[2 * segment - 1]
}
fn longest_chain(indices: &[u32]) -> usize {
    let (mut longest, mut length) = (0, 0);
    for segment in 0..indices.len() / 2 {
        length = if joined(indices, segment) {
            length + 1
        } else {
            1
        };
        longest = longest.max(length);
    }
    longest
}
// The pixels of its chain before each segment, as Rasterizer::drawLines counts
// them: the length inside the view volume.
fn pattern_offsets(vertices: &Vertices, indices: &[u32], screen: Screen) -> Vec<f32> {
    let clip = |i: u32| screen.clip * Vec3::from_slice(&vertices[i as usize]).extend(1.);
    let half = Vec2::from(screen.size.map(|n| n as f32)) * 0.5;
    let mut along = 0.;
    let mut b = Vec4::ZERO;
    (0..indices.len() / 2)
        .map(|segment| {
            let a = if joined(indices, segment) {
                b
            } else {
                along = 0.;
                clip(indices[2 * segment])
            };
            b = clip(indices[2 * segment + 1]);
            let before = along;
            let (mut enter, mut leave) = (0f32, 1f32);
            let planes = |c: Vec4| [c.w - c.x, c.w + c.x, c.w - c.y, c.w + c.y, c.z, c.w - c.z];
            for (da, db) in planes(a).into_iter().zip(planes(b)) {
                if da < 0. && db < 0. {
                    leave = -1.;
                } else if da < 0. {
                    enter = enter.max(da / (da - db));
                } else if db < 0. {
                    leave = leave.min(da / (da - db));
                }
            }
            if enter <= leave {
                let (start, end) = (a.lerp(b, enter), a.lerp(b, leave));
                if start.w > 0. && end.w > 0. {
                    let pixels = |c: Vec4| c.xy() / c.w * half;
                    along += pixels(start).distance(pixels(end));
                }
            }
            before
        })
        .collect()
}
fn corners(vertices: usize, indices: &[u32]) -> u32 {
    (if indices.is_empty() {
        vertices
    } else {
        indices.len()
    }) as u32
}

// Cuts a mesh into pieces of so many vertices and indices at most, whole
// primitives of `corners` vertices each. The indices are inside the vertices.
fn pieces(
    vertices: &Vertices,
    indices: &[u32],
    corners: usize,
    [most_vertices, most_indices]: [usize; 2],
    mut each: impl FnMut(&[f32], &[u32]),
) {
    if vertices.len() <= most_vertices && indices.len() <= most_indices {
        return each(&vertices.data, indices);
    }
    if indices.is_empty() {
        let size = most_vertices / corners * corners;
        let pieces = vertices.data.chunks(size * vertices.stride);
        return pieces.for_each(|piece| each(piece, &[]));
    }
    // Where a vertex is in the piece, if it is the piece's own.
    let mut placed = vec![(u32::MAX, 0); vertices.len()];
    let (mut own, mut picked, mut number) = (Vec::new(), Vec::new(), 0);
    let stride = vertices.stride;
    for primitive in indices.chunks(corners) {
        if own.len() / stride + corners > most_vertices || picked.len() + corners > most_indices {
            each(&own, &picked);
            own.clear();
            picked.clear();
            number += 1;
        }
        for &i in primitive {
            let place = &mut placed[i as usize];
            if place.0 != number {
                *place = (number, (own.len() / stride) as u32);
                own.extend_from_slice(&vertices[i as usize]);
            }
            picked.push(place.1);
        }
    }
    if !picked.is_empty() {
        each(&own, &picked);
    }
}

/// Packed vertices and indices with their buffers. Equal meshes share one.
struct NormalFrames {
    key: u64,
    // Keep the source alive while any binding uses this stream.
    _ranges: Option<Arc<FrameRanges>>,
    words: Vec<f32>,
    groups: Vec<BindGroup>,
}
pub struct Upload {
    mappings: std::sync::Mutex<Vec<Weak<NormalFrames>>>,
    pub vertices: Vertices,
    pub indices: Vec<u32>,
    // Hash of the packed vertices and indices, taken once per immutable
    // upload. Equal meshes share instanced draws; a hit still compares bytes.
    pub fingerprint: u64,
    topology: u32,
    // The most segments of a line that follow on from each other.
    chain: usize,
    /// One, unless the device cannot bind that much at once.
    pub parts: Arc<[Part]>,
    // The buffers of a mesh in several parts for an author's program, whose
    // vertex attributes follow the mesh's own vertices.
    whole: OnceLock<Option<Part>>,
}
impl Upload {
    fn new(
        g: &Gpu,
        vertices: Vertices,
        indices: Vec<u32>,
        topology: u32,
        fingerprint: u64,
        usage: Usage,
    ) -> Self {
        let limits = g.device.limits();
        let cap = (limits.max_storage_buffer_binding_size).min(limits.max_buffer_size) as usize;
        let corners = match topology {
            X3D_TOPOLOGY_LINES => 2,
            X3D_TOPOLOGY_POINTS => 1,
            _ => 3,
        };
        let chain = if topology == X3D_TOPOLOGY_LINES {
            longest_chain(&indices)
        } else {
            0
        };
        let mut parts = Vec::new();
        let stride = vertices.stride;
        // A triangle's optional coefficients take four floats for three indices.
        let most = [
            cap / (4 * stride),
            if corners == 3 { cap / 16 * 3 } else { cap / 4 },
        ];
        pieces(&vertices, &indices, corners, most, |vertices, indices| {
            parts.push(Part::new(g, vertices, stride, indices, usage));
        });
        Self {
            vertices,
            indices,
            fingerprint,
            topology,
            chain,
            parts: parts.into(),
            mappings: Default::default(),
            whole: OnceLock::new(),
        }
    }
    /// The mesh in one pair of buffers to draw from, if the device can hold it.
    pub(crate) fn whole(&self, g: &Gpu) -> Option<&Part> {
        if let [part] = &self.parts[..] {
            return Some(part);
        }
        let whole = self.whole.get_or_init(|| {
            let Vertices { data, stride } = &self.vertices;
            let size = size_of_val(&data[..]).max(size_of_val(&self.indices[..]));
            let fits = size as u64 <= g.device.limits().max_buffer_size;
            fits.then(|| Part::new(g, data, *stride, &self.indices, Usage::VERTEX))
        });
        whole.as_ref()
    }
    fn holds(&self, vertices: &Vertices, indices: &[u32], topology: u32) -> bool {
        self.topology == topology
            && self.indices == indices
            && self.vertices.stride == vertices.stride
            && bytemuck::cast_slice::<_, u8>(&self.vertices.data)
                == bytemuck::cast_slice::<_, u8>(&vertices.data)
    }
}

/// The uploads of a device that a mesh still holds, by fingerprint. wgpu clears
/// and grows its tracking tables to the number of live buffers in every pass,
/// so a buffer per placement would cost every eye CPU time.
#[derive(Default)]
pub struct Uploads {
    live: HashMap<u64, Vec<Weak<Upload>>>,
    ranges: HashMap<u64, Weak<FrameRanges>>,
    range_sweep: usize,
    // Entries at which released uploads are dropped from the table.
    sweep: usize,
}
impl Uploads {
    #[cfg(test)]
    pub fn live(&self) -> usize {
        let uploads = self.live.values().flatten();
        uploads.filter(|u| u.strong_count() > 0).count()
    }
    fn share(
        table: &RefCell<Self>,
        g: &Gpu,
        vertices: Vertices,
        indices: Vec<u32>,
        topology: u32,
    ) -> Arc<Upload> {
        let fingerprint = fingerprint(&vertices, &indices);
        let mut table = table.borrow_mut();
        if table.live.len() >= table.sweep {
            table.live.retain(|_, uploads| {
                uploads.retain(|u| u.strong_count() > 0);
                !uploads.is_empty()
            });
            table.sweep = (2 * table.live.len()).max(64);
        }
        let uploads = table.live.entry(fingerprint).or_default();
        uploads.retain(|u| u.strong_count() > 0);
        let mut held = uploads.iter().filter_map(Weak::upgrade);
        if let Some(upload) = held.find(|u| u.holds(&vertices, &indices, topology)) {
            return upload;
        }
        let usage = Usage::STORAGE | Usage::VERTEX;
        let upload = Arc::new(Upload::new(
            g,
            vertices,
            indices,
            topology,
            fingerprint,
            usage,
        ));
        uploads.push(Arc::downgrade(&upload));
        upload
    }
}

// Uncached coefficients are independent of the placement's packed vertex
// buffers. Weak entries share storage across poses without pinning dead data.
pub(crate) struct FrameRanges {
    buffers: Vec<Buffer>,
    capacity: u64,
}

impl FrameRanges {
    fn upload(
        g: &Gpu,
        key: u64,
        count: usize,
        mut read: impl FnMut(usize, &mut [f32]) -> Result<()>,
    ) -> Result<Arc<Self>> {
        let mut table = g.uploads.borrow_mut();
        if let Some(held) = table.ranges.get(&key).and_then(Weak::upgrade) {
            return Ok(held);
        }
        if table.ranges.len() >= table.range_sweep {
            table.ranges.retain(|_, entry| entry.strong_count() != 0);
            table.range_sweep = (table.ranges.len() * 2).max(64);
        }
        let limits = g.device.limits();
        let capacity = (limits
            .max_storage_buffer_binding_size
            .min(limits.max_buffer_size)
            / 16) as usize;
        let mut buffers = Vec::new();
        for first in (0..count).step_by(capacity) {
            let n = capacity.min(count - first);
            // Map at creation so an interrupted read drops all work before
            // publishing the weak entry or queuing any GPU writes.
            record_creation();
            let buffer = g.device.create_buffer(&wgpu::BufferDescriptor {
                label: Some("normal frame ranges"),
                size: n as u64 * 16,
                usage: Usage::STORAGE | Usage::COPY_SRC,
                mapped_at_creation: true,
            });
            {
                let mut bytes = buffer.slice(..).get_mapped_range_mut()?;
                let mut scratch = vec![0f32; n.min(16384) * 4];
                for i in (0..n).step_by(16384) {
                    let end = n.min(i + 16384);
                    let words = &mut scratch[..(end - i) * 4];
                    read(first + i, words)?;
                    bytes
                        .slice(i * 16..end * 16)
                        .copy_from_slice(bytemuck::cast_slice(words));
                }
            }
            buffer.unmap();
            buffers.push(buffer);
        }
        let result = Arc::new(Self {
            buffers,
            capacity: capacity as u64 * 16,
        });
        table.ranges.insert(key, Arc::downgrade(&result));
        Ok(result)
    }

    fn read(g: &Gpu, s: &Session, id: u32, key: u64, count: usize) -> Result<Arc<Self>> {
        Self::upload(g, key, count, |first, words| unsafe {
            check(x3d_session_item_normal_frame_range(
                s.raw,
                id,
                first,
                words.len() / 4,
                words.as_mut_ptr(),
            ))
        })
    }

    // Stage all new range reads before mutating a retained replica. Failure
    // drops the batch and leaves previously committed bindings intact.
    pub(crate) fn prepare(
        g: &Gpu,
        s: &Session,
        ids: impl Iterator<Item = u32>,
    ) -> Result<Vec<Arc<Self>>> {
        let mut pending = HashMap::new();
        for id in ids {
            let (mut data, mut count) = (std::ptr::null(), 0);
            unsafe {
                check(x3d_session_item_normal_frames(
                    s.raw, id, &mut data, &mut count,
                ))?;
                if count > 0 && data.is_null() {
                    let key = out(|p| x3d_session_item_normal_frame_key(s.raw, id, p))?;
                    if let std::collections::hash_map::Entry::Vacant(slot) = pending.entry(key) {
                        slot.insert(Self::read(g, s, id, key, count)?);
                    }
                }
            }
        }
        Ok(pending.into_values().collect())
    }

    // A vertex partition can end before a coefficient buffer does. Repack
    // only split draws, keeping the original triangle order.
    fn groups(&self, g: &Gpu, parts: &[Part]) -> Vec<BindGroup> {
        if let [part] = parts {
            return vec![part.with_storage(g, &self.buffers[0])];
        }
        let mut encoder = g.device.create_command_encoder(&Default::default());
        let mut at = 0;
        let mut groups = Vec::new();
        for part in parts {
            let bytes = u64::from(part.count / 3) * 16;
            let buffer = g.writable(bytes, Usage::STORAGE);
            let mut dst = 0;
            while dst < bytes {
                let source = &self.buffers[(at / self.capacity) as usize];
                let offset = at % self.capacity;
                let n = (bytes - dst).min(source.size() - offset);
                encoder.copy_buffer_to_buffer(source, offset, &buffer, dst, n);
                dst += n;
                at += n;
            }
            groups.push(part.with_storage(g, &buffer));
        }
        g.queue.submit([encoder.finish()]);
        groups
    }
}

pub struct Mesh {
    frames: Option<Arc<NormalFrames>>,
    pub bounds: (Vec3, Vec3),
    pub topology: u32,
    pub solid: bool,
    pub ccw: bool,
    pub normals: bool,
    pub glyph: bool,
    /// Bit k for authored 3D texture coordinates in set k.
    pub coords3: u32,
    pub colors: u32,
    pub fog_depths: bool,
    pub(crate) attributes: Option<Attributes>,
    // A skinned or particle mesh owns its upload.
    upload: Arc<Upload>,
    pub skin: Option<Box<Skin>>,
    // Taken when the mesh first shadows a projector. A pose keeps the order.
    triangle_order: OnceLock<Vec<u32>>,
    triangles: OnceLock<Vec<Triangle>>,
}
impl Deref for Mesh {
    type Target = Upload;
    fn deref(&self) -> &Upload {
        &self.upload
    }
}
thread_local! { static HASHED: std::cell::Cell<u64> = const { std::cell::Cell::new(0) }; }
// Bytes fingerprinted on this thread, for tests of incremental updates.
pub fn hashed() -> u64 {
    HASHED.get()
}
fn fingerprint(vertices: &Vertices, indices: &[u32]) -> u64 {
    use std::hash::{Hash, Hasher};
    let bytes: &[u8] = bytemuck::cast_slice(&vertices.data);
    let index_bytes: &[u8] = bytemuck::cast_slice(indices);
    HASHED.set(hashed() + (bytes.len() + index_bytes.len()) as u64);
    let mut h = std::hash::DefaultHasher::new();
    bytes.hash(&mut h);
    index_bytes.hash(&mut h);
    h.finish()
}
impl Mesh {
    /// The posed triangles, neighbours close together, for `occluders`.
    pub fn caster_triangles(&self) -> &[Triangle] {
        self.triangles.get_or_init(|| {
            let corners = self.indices.as_chunks::<3>().0;
            let triangle = |t: &[u32; 3]| t.map(|i| Vec3::from_slice(&self.vertices[i as usize]));
            let order = (self.triangle_order)
                .get_or_init(|| occluders::triangle_order(corners.iter().map(triangle)));
            let ordered = order.iter().map(|&i| triangle(&corners[i as usize]));
            ordered.collect()
        })
    }
    // Equal packed vertex and index data.
    // A skinned mesh draws its own pose and is never shared.
    pub fn same_data(&self, other: &Mesh) -> bool {
        self.skin.is_none()
            && other.skin.is_none()
            && match (&self.frames, &other.frames) {
                (None, None) => true,
                (Some(a), Some(b)) => Arc::ptr_eq(a, b),
                _ => false,
            }
            && (Arc::ptr_eq(&self.upload, &other.upload)
                || self.fingerprint == other.fingerprint
                    && self.holds(&other.vertices, &other.indices, other.upload.topology))
    }
    /// Line segments without normals or colours.
    pub(crate) fn lines(g: &Gpu, points: &[Vec3], segments: &[u32]) -> Self {
        let mut bounds = (Vec3::INFINITY, Vec3::NEG_INFINITY);
        let mut data = Vec::with_capacity(points.len() * STRIDE);
        for p in points {
            bounds = (bounds.0.min(*p), bounds.1.max(*p));
            let mut v = [0.; STRIDE];
            put(&mut v, 0, &p.to_array());
            put(&mut v, 6, &[1.; 4]);
            v[10] = -1.;
            data.extend_from_slice(&v);
        }
        let stride = STRIDE;
        let vertices = Vertices { data, stride };
        let topology = X3D_TOPOLOGY_LINES;
        Self {
            bounds,
            topology,
            solid: false,
            ccw: true,
            normals: false,
            glyph: false,
            coords3: 0,
            colors: 0,
            fog_depths: false,
            attributes: None,
            frames: None,
            upload: Uploads::share(&g.uploads, g, vertices, segments.to_vec(), topology),
            skin: None,
            triangle_order: OnceLock::new(),
            triangles: OnceLock::new(),
        }
    }
    pub fn read(g: &Gpu, s: &Session, id: u32, particle: Option<Mat4>) -> Result<Self> {
        unsafe {
            let skin = match particle {
                None => Skin::read(g, s, id)?,
                Some(_) => None,
            };
            let mesh = Owned(
                out(|p| {
                    if let Some(inv) = particle {
                        x3d_session_item_particle_mesh(
                            s.raw,
                            id,
                            inv.x_axis.as_ref().as_ptr(),
                            inv.y_axis.as_ref().as_ptr(),
                            p,
                        )
                    } else if skin.is_some() {
                        x3d_session_item_mesh(s.raw, id, p)
                    } else {
                        x3d_session_item_deformed_mesh(s.raw, id, p)
                    }
                })?,
                x3d_mesh_free,
            );
            let m = sized(|p, n| x3d_mesh_view(mesh.0, p, n))?;
            let n = m.vertex_count;
            ensure!(
                n < u32::MAX as usize && m.index_count < u32::MAX as usize,
                "a mesh with too many vertices"
            );
            let positions = slice(&mesh, m.positions.cast::<[f32; 3]>(), n);
            let normals = slice(&mesh, m.normals.cast::<[f32; 3]>(), n);
            let colors = slice(&mesh, m.colors.cast::<[f32; 4]>(), n);
            let fog = slice(&mesh, m.fog_depths, n);
            let uv = slice(&mesh, m.texcoords.cast::<[f32; 2]>(), n);
            let mut sets = vec![];
            for k in 0..m.texcoord_set_count.min(4) {
                let p = out(|p| x3d_mesh_texcoord_set_at(mesh.0, k, p))?;
                sets.push(slice(&mesh, p.cast::<[f32; 2]>(), n));
            }
            if sets.is_empty() {
                sets.push(uv);
            }
            // The authored 3D coordinates of each channel, whose set is the last
            // one past the mesh's own.
            let last = m.texcoord_set_count.max(1) - 1;
            let channel = |k: usize, read: unsafe extern "C" fn(_, _, _) -> _| {
                let mut p = std::ptr::null::<f32>();
                let status: x3d_status = read(mesh.0.cast_const(), k.min(last), &mut p as *mut _);
                if status == X3D_OK {
                    p
                } else {
                    std::ptr::null()
                }
            };
            let coords = std::array::from_fn::<_, 4, _>(|k| {
                let p = channel(k, x3d_mesh_texcoord_set3_at);
                slice(&mesh, p.cast::<[f32; 3]>(), n)
            });
            let weights = std::array::from_fn::<_, 4, _>(|k| {
                if m.topology == X3D_TOPOLOGY_TRIANGLES {
                    slice(&mesh, channel(k, x3d_mesh_texcoord_weights_at), n)
                } else {
                    &[]
                }
            });
            let weighted = weights.iter().any(|set| !set.is_empty());
            let mut authored = coords.iter().filter(|set| !set.is_empty());
            let first = authored.next().copied();
            // One set of 3D coordinates serves every channel that has any.
            let wide = weighted
                || m.topology == X3D_TOPOLOGY_TRIANGLES
                    && authored.any(|set| Some(set.as_ptr()) != first.map(<[_]>::as_ptr));
            let flags = if weighted { WEIGHTED_COORDS as u32 } else { 0 };
            let coords3 = (0..4).fold(flags, |mask, k| mask | (!coords[k].is_empty() as u32) << k);
            let mut lo = Vec3::INFINITY;
            let mut hi = Vec3::NEG_INFINITY;
            for &v in positions {
                lo = lo.min(v.into());
                hi = hi.max(v.into());
            }
            let stride = if wide { WIDE_STRIDE } else { STRIDE };
            let mut data = vec![0.; n * stride];
            for (i, v) in data.chunks_exact_mut(stride).enumerate() {
                put(v, 0, &positions[i]);
                if let Some(normal) = normals.get(i) {
                    put(v, 3, normal);
                }
                put(v, 6, colors.get(i).unwrap_or(&[1.; 4]));
                v[10] = fog.get(i).copied().unwrap_or(-1.);
                for k in 0..4 {
                    let stream = if k == 3 && m.glyph_mesh != 0 {
                        uv
                    } else {
                        sets[k.min(sets.len() - 1)]
                    };
                    if let Some(tc) = stream.get(i) {
                        put(v, 11 + k * 2, tc);
                    }
                }
                if wide {
                    for (k, set) in coords.iter().enumerate() {
                        if let Some(tc) = set.get(i) {
                            put(v, TC3 + k * 3, tc);
                        }
                    }
                    for (k, set) in weights.iter().enumerate() {
                        v[TC_WEIGHTS + k] = set.get(i).copied().unwrap_or(1.);
                    }
                } else if let Some(set) = first {
                    put(v, TC3, &set[i]);
                } else {
                    for k in 0..3 {
                        if hi[k] > lo[k] {
                            let num = if k == 2 { hi[k] - v[k] } else { v[k] - lo[k] };
                            v[TC3 + k] = num / (hi[k] - lo[k]);
                        }
                    }
                }
            }
            let vertices = Vertices { data, stride };
            let indices = slice(&mesh, m.indices, m.index_count).to_vec();
            ensure!(
                indices.iter().all(|&i| (i as usize) < n),
                "mesh index outside vertex buffer"
            );
            let mut usage = Usage::STORAGE | Usage::VERTEX;
            let upload = if skin.is_none() && particle.is_none() {
                Uploads::share(&g.uploads, g, vertices, indices, m.topology)
            } else {
                // Particles are read anew for every eye, so a hash buys nothing. A
                // skinned buffer can be read back to check it against the CPU skinner.
                if skin.is_some() {
                    usage |= Usage::COPY_SRC;
                }
                Arc::new(Upload::new(g, vertices, indices, m.topology, 0, usage))
            };
            let skin = match skin {
                Some(mut skin) => {
                    ensure!(skin.vertex_count as usize == n, "skin and mesh disagree");
                    skin.rest = positions.to_vec();
                    Some(Box::new(skin))
                }
                None => None,
            };
            let mut this = Self {
                bounds: (lo, hi),
                topology: m.topology,
                ccw: m.ccw != 0,
                solid: m.solid != 0 && m.glyph_mesh == 0,
                normals: !normals.is_empty(),
                glyph: m.glyph_mesh != 0,
                coords3,
                colors: if colors.is_empty() {
                    0
                } else {
                    1 + m.color_alpha as u32
                },
                fog_depths: !fog.is_empty(),
                attributes: Attributes::read(g, &mesh, &m)?,
                upload,
                frames: None,
                skin,
                triangle_order: OnceLock::new(),
                triangles: OnceLock::new(),
            };
            this.pose(g, s, id)?;
            if particle.is_none() {
                this.refresh_frames(g, s, id)?;
            }
            Ok(this)
        }
    }
    // Skin the vertex buffer to the placement's current pose, and keep the
    // posed positions and bounds on the CPU for shadow and projector fits.
    // Does nothing for a mesh without a skin.
    pub fn pose(&mut self, g: &Gpu, s: &Session, id: u32) -> Result<()> {
        let Some(skin) = self.skin.as_deref_mut() else {
            return Ok(());
        };
        self.triangles = OnceLock::new();
        let (j, n, v) = (
            skin.joint_count as usize,
            skin.source_count as usize,
            skin.vertex_count as usize,
        );
        unsafe {
            let pose = Owned(
                out(|p| x3d_session_item_skin_pose(s.raw, id, p))?,
                x3d_skin_pose_free,
            );
            let p = sized(|q, n| x3d_skin_pose_view(pose.0, q, n))?;
            ensure!(
                p.joint_count == j && p.source_count == n,
                "skin pose does not match its skin"
            );
            let offsets = [p.pre_offsets, p.post_offsets].map(|o| slice(&pose, o, 3 * n));
            let displaced = skin.displacers && offsets.iter().any(|o| !o.is_empty());
            let mut values = Vec::with_capacity(32 * j + 6 * n);
            values.extend_from_slice(slice(&pose, p.palette, 16 * j));
            values.extend_from_slice(slice(&pose, p.normal_palette, 16 * j));
            ensure!(values.len() == 32 * j, "skin pose without a palette");
            if displaced {
                for o in offsets {
                    if o.is_empty() {
                        values.resize(values.len() + 3 * n, 0.);
                    } else {
                        values.extend_from_slice(o);
                    }
                }
            }
            let posed = slice(&pose, p.posed_positions.cast::<[f32; 3]>(), n);
            ensure!(posed.len() == n, "skin pose without posed positions");
            let bytes = (4 * values.len()).max(16) as u64;
            let pipeline = g.compute("skin", "skin");
            if skin.pose.as_ref().is_none_or(|(b, _)| b.size() < bytes) {
                let buffer = g.writable(bytes, Usage::STORAGE);
                let group = g.group(
                    &pipeline.get_bind_group_layout(0),
                    &[
                        skin.params.as_entire_binding(),
                        self.upload.parts[0].vb.as_entire_binding(),
                        skin.indices.as_entire_binding(),
                        skin.bind.as_entire_binding(),
                        buffer.as_entire_binding(),
                    ],
                );
                skin.pose = Some((buffer, group));
            }
            let (buffer, group) = skin.pose.as_ref().unwrap();
            if !values.is_empty() {
                g.queue
                    .write_buffer(buffer, 0, bytemuck::cast_slice(&values));
            }
            let flags = skin.normals as u32 | (displaced as u32) << 1;
            // The native module's `zero` (params[5]) must stay zero.
            let stride = self.upload.vertices.stride as u32;
            let params = [v as u32, stride, j as u32, n as u32, flags, 0, 0, 0];
            g.queue
                .write_buffer(&skin.params, 0, bytemuck::cast_slice(&params));
            skin.uploaded = 4 * values.len() as u64 + 32;
            if v > 0 {
                let mut enc = g.device.create_command_encoder(&Default::default());
                {
                    let mut pass = enc.begin_compute_pass(&Default::default());
                    pass.set_pipeline(&pipeline);
                    pass.set_bind_group(0, group, &[]);
                    pass.dispatch_workgroups((v as u32).div_ceil(64), 1, 1);
                }
                g.queue.submit([enc.finish()]);
            }
            // The positions the shader writes: posed sources by corner.
            let (mut lo, mut hi) = (Vec3::INFINITY, Vec3::NEG_INFINITY);
            let upload = Arc::get_mut(&mut self.upload).expect("a skinned mesh owns its upload");
            for (i, vertex) in upload
                .vertices
                .data
                .chunks_exact_mut(stride as usize)
                .enumerate()
            {
                let s = skin.sources[i];
                let xyz = if s == X3D_SKIN_KEEP {
                    skin.rest[i]
                } else {
                    posed[s as usize]
                };
                put(vertex, 0, &xyz);
                lo = lo.min(xyz.into());
                hi = hi.max(xyz.into());
            }
            self.bounds = (lo, hi);
        }
        Ok(())
    }
    pub fn mapped(&self) -> bool {
        self.frames.is_some()
    }
    pub fn refresh_frames(&mut self, g: &Gpu, s: &Session, id: u32) -> Result<()> {
        let mut data = std::ptr::null();
        let mut count = 0;
        // The session keeps these words until a mutation. Compare or copy before returning.
        unsafe {
            check(x3d_session_item_normal_frames(
                s.raw, id, &mut data, &mut count,
            ))?;
        }
        if count == 0 {
            self.frames = None;
            return Ok(());
        }
        ensure!(
            count * 3 == self.count() as usize,
            "normal mapping has different topology"
        );
        let key = unsafe { out(|p| x3d_session_item_normal_frame_key(s.raw, id, p))? };
        let words = unsafe { slice(s, data, count * 4) };
        let mut variants = self.upload.mappings.lock().unwrap();
        variants.retain(|entry| entry.strong_count() != 0);
        if let Some(shared) = variants
            .iter()
            .filter_map(Weak::upgrade)
            .find(|f| f.key == key || (!words.is_empty() && f.words == words))
        {
            self.frames = Some(shared);
            return Ok(());
        }
        if data.is_null() {
            let ranges = FrameRanges::read(g, s, id, key, count)?;
            let frames = Arc::new(NormalFrames {
                key,
                words: Vec::new(),
                groups: ranges.groups(g, &self.upload.parts),
                _ranges: Some(ranges),
            });
            variants.push(Arc::downgrade(&frames));
            self.frames = Some(frames);
            return Ok(());
        }
        let mut rest = words;
        let groups = self
            .upload
            .parts
            .iter()
            .map(|part| {
                let own;
                (own, rest) = rest.split_at(part.count as usize / 3 * 4);
                part.primitive(g, Some(own))
            })
            .collect();
        let frames = Arc::new(NormalFrames {
            key,
            _ranges: None,
            words: words.to_vec(),
            groups,
        });
        variants.push(Arc::downgrade(&frames));
        self.frames = Some(frames);
        Ok(())
    }
    pub fn count(&self) -> u32 {
        corners(self.vertices.len(), &self.indices)
    }
    pub fn wide(&self) -> bool {
        self.vertices.stride == WIDE_STRIDE
    }
    pub(crate) fn triangles_at(&self, pass: &mut RenderPass, slot: u32) {
        for part in self.parts.iter() {
            pass.set_vertex_buffer(0, part.vb.slice(..));
            if let Some(ib) = &part.ib {
                pass.set_index_buffer(ib.slice(..), IndexFormat::Uint32);
                pass.draw_indexed(0..part.count, 0, slot..slot + 1);
            } else {
                pass.draw(0..part.count, slot..slot + 1);
            }
        }
    }
    fn dashed(&self, m: &x3d_material_data) -> bool {
        self.topology == X3D_TOPOLOGY_LINES && m.line_applied != 0 && (2..=5).contains(&m.line_type)
    }
    /// Whether the line pattern has to be laid out here for each eye.
    pub fn pattern_by_eye(&self, m: &x3d_material_data) -> bool {
        self.dashed(m) && (self.chain > WALKED_CHAIN || self.parts.len() > 1)
    }
    /// The bindings of each part. `screen` is where a pattern that
    /// `pattern_by_eye` is laid out.
    pub fn primitives(
        &self,
        g: &Gpu,
        m: &x3d_material_data,
        screen: Option<Screen>,
    ) -> Vec<BindGroup> {
        if let Some(frames) = &self.frames {
            return frames.groups.clone();
        }
        if !self.dashed(m) {
            return (self.parts.iter().map(|part| part.primitive(g, None))).collect();
        }
        let offsets = match screen {
            Some(screen) if self.pattern_by_eye(m) => {
                pattern_offsets(&self.vertices, &self.indices, screen)
            }
            _ => Vec::new(),
        };
        let follow = !offsets.is_empty();
        let head = [
            m.line_type as f32,
            m.linewidth_scale.max(1.),
            follow as u8 as f32,
        ];
        let mut rest = &offsets[..];
        let parts = self.parts.iter().map(|part| {
            let own;
            (own, rest) = rest.split_at(rest.len().min(part.count as usize / 2));
            part.primitive(g, Some(&[&head[..], own].concat()))
        });
        parts.collect()
    }
    pub fn indexed(&self) -> bool {
        !self.indices.is_empty()
    }
    pub fn polygons(&self, g: &Gpu) -> Polygons {
        match self.topology {
            X3D_TOPOLOGY_TRIANGLES if !self.glyph => g.polygons.get(),
            _ => Polygons::Filled,
        }
    }
    pub fn shape(&self, g: &Gpu, m: &x3d_material_data) -> Shape {
        match self.topology {
            X3D_TOPOLOGY_LINES => Shape::Lines(m.line_applied != 0 && m.linewidth_scale >= 1.5),
            X3D_TOPOLOGY_POINTS => Shape::Points,
            _ => match self.polygons(g) {
                Polygons::Points(side) => Shape::Corners(side),
                _ => Shape::Capture,
            },
        }
    }
}
impl Shape {
    pub fn draw(self, pass: &mut RenderPass, part: &Part, r: crate::camera::Rect, samples: u32) {
        let count = part.count;
        match self {
            Shape::Lines(wide) => pass.draw(
                0..(r.w.max(r.h) + 2) * if wide { 6 } else { 1 },
                0..count / 2,
            ),
            Shape::Segments(wide) => pass.draw(0..if wide { 12 } else { 6 }, 0..count / 2),
            Shape::Points => pass.draw(0..4, 0..count),
            Shape::Capture => pass.draw(0..count * 2, 0..samples),
            Shape::Corners(_) => pass.draw(part.corners(), 0..1),
            _ => unreachable!(),
        }
    }
}

#[test]
fn pieces_keep_every_primitive() {
    for (stride, corners) in [(STRIDE, 1), (STRIDE, 2), (STRIDE, 3), (WIDE_STRIDE, 3)] {
        // Each primitive reaches far back, so pieces have to copy vertices.
        let shared: Vec<u32> = (0..300).map(|i| i * 37 % 100).collect();
        for indices in [&shared[..], &[]] {
            let usable = 100 / corners * corners;
            let mut data = vec![0.; stride * if indices.is_empty() { usable } else { 100 }];
            for (i, v) in data.chunks_exact_mut(stride).enumerate() {
                v[0] = i as f32;
            }
            let vertices = &Vertices { data, stride };
            for most in [[1000, 1000], [10, 1000], [1000, 10], [7, 8]] {
                let (mut drawn, mut count) = (Vec::new(), 0);
                pieces(vertices, indices, corners, most, |own, picked| {
                    assert!(own.len() / stride <= most[0] && picked.len() <= most[1]);
                    let place = |i: &u32| own[*i as usize * stride] as u32;
                    if picked.is_empty() {
                        drawn.extend(own.iter().step_by(stride).map(|&v| v as u32));
                    } else {
                        drawn.extend(picked.iter().map(place));
                    }
                    assert_eq!(drawn.len() % corners, 0);
                    count += 1;
                });
                let all: Vec<u32> = (0..vertices.len() as u32).collect();
                assert_eq!(drawn, if indices.is_empty() { &all } else { indices });
                let fits = vertices.len() <= most[0] && indices.len() <= most[1];
                assert_eq!(count == 1, fits);
            }
        }
    }
}

#[test]
#[ignore = "requires Vulkan"]
fn streamed_frame_lifetime() -> Result<()> {
    let g = Gpu::new()?;
    for (placements, count) in [(10000, 2), (128, 16385), (32, 65536)] {
        let mut reads = 0;
        let key = u64::MAX - count as u64;
        let mut owners = Vec::new();
        for _ in 0..placements {
            owners.push(FrameRanges::upload(&g, key, count, |_, words| {
                reads += 1;
                words.fill(1.);
                Ok(())
            })?);
        }
        assert_eq!(reads, count.div_ceil(16384));
        assert_eq!(owners[0].buffers[0].size(), (count * 16) as u64);
        assert!(owners.iter().all(|v| Arc::ptr_eq(v, &owners[0])));
        let previous = Arc::downgrade(&owners[0]);
        for _ in 0..64 {
            let staged = FrameRanges::upload(&g, 1, 2, |_, _| Ok(()))?;
            let failure = FrameRanges::upload(&g, 2, 16385, |first, _| {
                ensure!(first == 0, "injected range error");
                Ok(())
            });
            assert!(failure.is_err());
            drop(staged);
            let table = g.uploads.borrow();
            assert!(table.ranges[&1].upgrade().is_none());
            assert!(!table.ranges.contains_key(&2));
            assert!(Arc::ptr_eq(&previous.upgrade().unwrap(), &owners[0]));
        }
        let different = FrameRanges::upload(&g, key - 1, count, |_, _| Ok(()))?;
        assert!(!Arc::ptr_eq(&different, &owners[0]));
        drop(owners);
        assert!(previous.upgrade().is_none());
    }
    Ok(())
}
