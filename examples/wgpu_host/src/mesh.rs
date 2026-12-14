use crate::{feed::*, ffi::*, gpu::*};
use anyhow::{Result, ensure};
use glam::{Mat4, Vec3};
use wgpu::{BindGroup, Buffer, BufferUsages as Usage, IndexFormat, RenderPass};

pub struct Mesh {
    pub bounds: (Vec3, Vec3),
    pub topology: u32,
    pub solid: bool,
    pub ccw: bool,
    pub normals: bool,
    pub glyph: bool,
    pub tc3: bool,
    pub colors: u32,
    pub vertices: Vec<[f32; STRIDE]>,
    pub indices: Vec<u32>,
    // Hash of the packed vertices and indices, taken once per immutable
    // upload. Equal meshes share instanced draws; a hit still compares bytes.
    pub fingerprint: u64,
    pub vb: Buffer,
    pub ib: Option<Buffer>,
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
    // Equal packed vertex and index data.
    pub fn same_data(&self, other: &Mesh) -> bool {
        self.fingerprint == other.fingerprint
            && self.indices == other.indices
            && bytemuck::cast_slice::<_, u8>(&self.vertices)
                == bytemuck::cast_slice::<_, u8>(&other.vertices)
    }
    pub fn read(g: &Gpu, s: &Session, id: u32, particle: Option<Mat4>) -> Result<Self> {
        unsafe {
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
                    } else {
                        x3d_session_item_deformed_mesh(s.raw, id, p)
                    }
                })?,
                x3d_mesh_free,
            );
            let m = out(|p| x3d_mesh_view(mesh.0, p))?;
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
                let p = out(|p| x3d_mesh_texcoord_set(mesh.0, k, p))?;
                sets.push(slice(&mesh, p.cast::<[f32; 2]>(), n));
            }
            if sets.is_empty() {
                sets.push(uv);
            }
            let mut p = std::ptr::null();
            if x3d_mesh_texcoord_set3(mesh.0, 0, &mut p) != 0 || p.is_null() {
                x3d_mesh_texcoords3(mesh.0, &mut p);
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
            let vb = if n == 0 {
                g.buffer(&[0u32; 4], Usage::STORAGE | Usage::VERTEX)
            } else {
                g.buffer(
                    bytemuck::cast_slice::<_, f32>(&vertices),
                    Usage::STORAGE | Usage::VERTEX,
                )
            };
            let ib =
                (!indices.is_empty()).then(|| g.buffer(&indices, Usage::STORAGE | Usage::INDEX));
            Ok(Self {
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
                fingerprint: fingerprint(&vertices, &indices),
                vertices,
                indices,
                vb,
                ib,
            })
        }
    }
    pub fn count(&self) -> u32 {
        (if self.ib.is_some() {
            self.indices.len()
        } else {
            self.vertices.len()
        }) as u32
    }
    pub fn triangles(&self, pass: &mut RenderPass) {
        pass.set_vertex_buffer(0, self.vb.slice(..));
        if let Some(ib) = &self.ib {
            pass.set_index_buffer(ib.slice(..), IndexFormat::Uint32);
            pass.draw_indexed(0..self.count(), 0, 0..1);
        } else {
            pass.draw(0..self.count(), 0..1);
        }
    }
    pub fn primitive(&self, g: &Gpu, m: &x3d_material_data) -> BindGroup {
        let dash = if self.topology == X3D_LINES
            && m.line_applied != 0
            && (2..=5).contains(&m.line_type)
        {
            g.storage(&[m.line_type as f32, m.linewidth_scale.max(1.)])
        } else {
            g.empty.clone()
        };
        g.group(
            &g.prim,
            &[
                self.vb.as_entire_binding(),
                self.ib.as_ref().unwrap_or(&g.empty).as_entire_binding(),
                dash.as_entire_binding(),
            ],
        )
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
