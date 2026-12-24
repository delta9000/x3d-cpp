use crate::{
    feed::*,
    ffi::*,
    gpu::*,
    occluders::{self, Triangle},
    program::Attributes,
};
use anyhow::{Result, ensure};
use glam::{Mat4, Vec3};
use std::{
    cell::RefCell,
    collections::HashMap,
    ops::Deref,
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
            if status == X3D_ERR_ARGUMENT as x3d_status {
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
            ensure!(
                v < u32::MAX as usize
                    && v + n + 1 + 2 * k <= cap
                    && 3 * (n + v) <= cap
                    && 32 * j + 6 * n <= cap
                    && v.div_ceil(64) <= limits.max_compute_workgroups_per_dimension as usize,
                "skin exceeds storage binding limit"
            );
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

/// Packed vertices and indices with their buffers. Equal meshes share one.
pub struct Upload {
    pub vertices: Vec<[f32; STRIDE]>,
    pub indices: Vec<u32>,
    // Hash of the packed vertices and indices, taken once per immutable
    // upload. Equal meshes share instanced draws; a hit still compares bytes.
    pub fingerprint: u64,
    pub vb: Buffer,
    pub ib: Option<Buffer>,
    // The bindings of `prim` without a line pattern.
    primitive: OnceLock<BindGroup>,
}
impl Upload {
    fn new(
        g: &Gpu,
        vertices: Vec<[f32; STRIDE]>,
        indices: Vec<u32>,
        fingerprint: u64,
        usage: Usage,
    ) -> Self {
        let vb = if vertices.is_empty() {
            g.buffer(&[0u32; 4], usage)
        } else {
            g.buffer(bytemuck::cast_slice::<_, f32>(&vertices), usage)
        };
        let ib = (!indices.is_empty()).then(|| g.buffer(&indices, Usage::STORAGE | Usage::INDEX));
        Self {
            vertices,
            indices,
            fingerprint,
            vb,
            ib,
            primitive: OnceLock::new(),
        }
    }
    fn holds(&self, vertices: &[[f32; STRIDE]], indices: &[u32]) -> bool {
        self.indices == indices
            && bytemuck::cast_slice::<_, u8>(&self.vertices)
                == bytemuck::cast_slice::<_, u8>(vertices)
    }
}

/// The uploads of a device that a mesh still holds, by fingerprint. wgpu clears
/// and grows its tracking tables to the number of live buffers in every pass,
/// so a buffer per placement would cost every eye CPU time.
#[derive(Default)]
pub struct Uploads {
    live: HashMap<u64, Vec<Weak<Upload>>>,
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
        vertices: Vec<[f32; STRIDE]>,
        indices: Vec<u32>,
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
        if let Some(upload) = held.find(|u| u.holds(&vertices, &indices)) {
            return upload;
        }
        let usage = Usage::STORAGE | Usage::VERTEX;
        let upload = Arc::new(Upload::new(g, vertices, indices, fingerprint, usage));
        uploads.push(Arc::downgrade(&upload));
        upload
    }
}

pub struct Mesh {
    pub bounds: (Vec3, Vec3),
    pub topology: u32,
    pub solid: bool,
    pub ccw: bool,
    pub normals: bool,
    pub glyph: bool,
    pub tc3: bool,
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
fn fingerprint(vertices: &[[f32; STRIDE]], indices: &[u32]) -> u64 {
    use std::hash::{Hash, Hasher};
    let bytes: &[u8] = bytemuck::cast_slice(vertices);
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
            && (Arc::ptr_eq(&self.upload, &other.upload)
                || self.fingerprint == other.fingerprint
                    && self.holds(&other.vertices, &other.indices))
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
            let cap = g.device.limits().max_storage_buffer_binding_size as usize;
            ensure!(
                n <= cap / (4 * STRIDE) && m.index_count <= cap / 4,
                "mesh exceeds storage binding limit"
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
            let mut p = std::ptr::null();
            if x3d_mesh_texcoord_set3_at(mesh.0, 0, &mut p) != X3D_OK as x3d_status {
                p = std::ptr::null();
            }
            let coords = slice(&mesh, p.cast::<[f32; 3]>(), n);
            let mut lo = Vec3::INFINITY;
            let mut hi = Vec3::NEG_INFINITY;
            for &v in positions {
                lo = lo.min(v.into());
                hi = hi.max(v.into());
            }
            let mut vertices = vec![[0.; STRIDE]; n];
            for (i, v) in vertices.iter_mut().enumerate() {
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
                if let Some(tc) = coords.get(i) {
                    put(v, 19, tc);
                } else {
                    for k in 0..3 {
                        if hi[k] > lo[k] {
                            let num = if k == 2 { hi[k] - v[k] } else { v[k] - lo[k] };
                            v[19 + k] = num / (hi[k] - lo[k]);
                        }
                    }
                }
            }
            let indices = slice(&mesh, m.indices, m.index_count).to_vec();
            ensure!(
                indices.iter().all(|&i| (i as usize) < n),
                "mesh index outside vertex buffer"
            );
            let mut usage = Usage::STORAGE | Usage::VERTEX;
            let upload = if skin.is_none() && particle.is_none() {
                Uploads::share(&g.uploads, g, vertices, indices)
            } else {
                // Particles are read anew for every eye, so a hash buys nothing. A
                // skinned buffer can be read back to check it against the CPU skinner.
                if skin.is_some() {
                    usage |= Usage::COPY_SRC;
                }
                Arc::new(Upload::new(g, vertices, indices, 0, usage))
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
                tc3: !coords.is_empty(),
                colors: if colors.is_empty() {
                    0
                } else {
                    1 + m.color_alpha as u32
                },
                fog_depths: !fog.is_empty(),
                attributes: Attributes::read(g, &mesh, &m)?,
                upload,
                skin,
                triangle_order: OnceLock::new(),
                triangles: OnceLock::new(),
            };
            this.pose(g, s, id)?;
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
                        self.upload.vb.as_entire_binding(),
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
            let params = [v as u32, STRIDE as u32, j as u32, n as u32, flags, 0, 0, 0];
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
            for (i, vertex) in upload.vertices.iter_mut().enumerate() {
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
    pub fn count(&self) -> u32 {
        (if self.ib.is_some() {
            self.indices.len()
        } else {
            self.vertices.len()
        }) as u32
    }
    pub fn triangles(&self, pass: &mut RenderPass) {
        self.triangles_at(pass, 0);
    }
    pub(crate) fn triangles_at(&self, pass: &mut RenderPass, slot: u32) {
        pass.set_vertex_buffer(0, self.vb.slice(..));
        if let Some(ib) = &self.ib {
            pass.set_index_buffer(ib.slice(..), IndexFormat::Uint32);
            pass.draw_indexed(0..self.count(), 0, slot..slot + 1);
        } else {
            pass.draw(0..self.count(), slot..slot + 1);
        }
    }
    pub fn primitive(&self, g: &Gpu, m: &x3d_material_data) -> BindGroup {
        let group = |dash: &Buffer| {
            let ib = self.ib.as_ref().unwrap_or(&g.empty);
            g.group(
                &g.prim,
                &[&self.vb, ib, dash].map(|b| b.as_entire_binding()),
            )
        };
        let dashed =
            self.topology == X3D_LINES && m.line_applied != 0 && (2..=5).contains(&m.line_type);
        if dashed {
            group(&g.storage(&[m.line_type as f32, m.linewidth_scale.max(1.)]))
        } else {
            let plain = self.primitive.get_or_init(|| group(&g.empty));
            plain.clone()
        }
    }
    pub fn shape(&self, m: &x3d_material_data) -> Shape {
        match self.topology {
            X3D_LINES => Shape::Lines(m.line_applied != 0 && m.linewidth_scale >= 1.5),
            X3D_POINTS => Shape::Points,
            _ => Shape::Capture,
        }
    }
}
impl Shape {
    pub fn draw(self, pass: &mut RenderPass, count: u32, r: crate::camera::Rect, samples: u32) {
        match self {
            Shape::Lines(wide) => pass.draw(
                0..(r.w.max(r.h) + 2) * if wide { 6 } else { 1 },
                0..count / 2,
            ),
            Shape::Points => pass.draw(0..4, 0..count),
            Shape::Capture => pass.draw(0..count * 2, 0..samples),
            _ => unreachable!(),
        }
    }
}
