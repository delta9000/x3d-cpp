use crate::{feed::*, ffi::*, gpu::*};
use anyhow::{Result, ensure};
use glam::{Mat4, Vec2, Vec3, Vec4, Vec4Swizzles};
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
    pub vb: Buffer,
    pub ib: Option<Buffer>,
}
impl Mesh {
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
    // Coverage and perspective interpolation use the same clip vertices.
    // Only coverage snaps to the CPU rasterizer's 1/16-pixel grid. The
    // primitive buffer used by line stippling is free on triangle draws.
    fn projected(&self, g: &Gpu, mvp: Mat4, r: crate::camera::Rect) -> Result<(BindGroup, u32)> {
        let mut clip: Vec<_> = self
            .vertices
            .iter()
            .map(|v| mvp * Vec3::from_slice(v).extend(1.))
            .collect();
        let distance = |v: Vec4| v.w - v.z;
        let mut vb = self.vb.clone();
        let mut ib = self.ib.as_ref().unwrap_or(&g.empty).clone();
        let mut count = self.count();
        // The near plane cuts the original triangle before its reciprocal w
        // and its attribute weights are computed. Keep the original indices
        // and append intersections only for triangles crossing that plane.
        if self.ib.is_some() && clip.iter().any(|&c| distance(c) < 0.) {
            let mut vertices = self.vertices.clone();
            let mut indices = Vec::new();
            let limit = g.device.limits().max_storage_buffer_binding_size as usize;
            for tri in self.indices.as_chunks::<3>().0 {
                let mut polygon = [0; 4];
                let mut len = 0;
                for k in 0..3 {
                    let a = tri[k] as usize;
                    let b = tri[(k + 1) % 3] as usize;
                    let da = distance(clip[a]);
                    let db = distance(clip[b]);
                    if da >= 0. {
                        polygon[len] = a as u32;
                        len += 1;
                    }
                    if (da >= 0.) != (db >= 0.) {
                        let t = da / (da - db);
                        ensure!(
                            vertices.len() < limit / (STRIDE * 4),
                            "clipped vertices exceed binding limit"
                        );
                        polygon[len] = vertices.len() as u32;
                        len += 1;
                        let (u, v) = (&vertices[a], &vertices[b]);
                        vertices.push(std::array::from_fn(|i| u[i] + (v[i] - u[i]) * t));
                        clip.push(clip[a] + (clip[b] - clip[a]) * t);
                    }
                }
                for k in 2..len {
                    ensure!(
                        indices.len() + 3 <= limit / 4,
                        "clipped indices exceed binding limit"
                    );
                    indices.extend([polygon[0], polygon[k - 1], polygon[k]]);
                }
            }
            count = indices.len() as u32;
            vb = g.storage(bytemuck::cast_slice::<_, f32>(&vertices));
            ib = g.storage(&indices);
        }
        let viewport = Vec2::new(r.w as f32, r.h as f32);
        let projected = clip
            .into_iter()
            .map(|c| {
                let iw = if c.w == 0. { 1e12 } else { 1. / c.w };
                let ndc = c * iw;
                let xy = (ndc.xy() * 0.5 + 0.5) * viewport;
                let snapped = (xy * 16.).round() / 16.;
                let pos = snapped / viewport * 2. - 1.;
                [
                    xy.x + r.x as f32,
                    xy.y + r.y as f32,
                    ndc.z,
                    iw,
                    pos.x * c.w,
                    pos.y * c.w,
                    c.z,
                    c.w,
                ]
            })
            .collect::<Vec<_>>();
        let coords = g.storage(&projected);
        Ok((
            g.group(
                &g.prim,
                &[
                    vb.as_entire_binding(),
                    ib.as_entire_binding(),
                    coords.as_entire_binding(),
                ],
            ),
            count,
        ))
    }
    // Continuous pattern distance along a chain of clipped segments.
    pub fn primitive(
        &self,
        g: &Gpu,
        m: &x3d_material_data,
        mvp: Mat4,
        r: crate::camera::Rect,
    ) -> Result<(BindGroup, u32)> {
        if self.topology == X3D_TRIANGLES {
            return self.projected(g, mvp, r);
        }
        let (w, h) = (r.w, r.h);
        let mut dash = vec![1f32, 1., 0., 0.];
        if self.topology == X3D_LINES && m.line_applied != 0 && (2..=5).contains(&m.line_type) {
            dash = vec![m.line_type as f32, m.linewidth_scale.max(1.)];
            let clip = |i: u32| {
                mvp.as_dmat4()
                    * Vec3::from_slice(&self.vertices[i as usize])
                        .as_dvec3()
                        .extend(1.)
            };
            let mut along = 0.;
            let mut last = None;
            for pair in self.indices.as_chunks::<2>().0 {
                if last != Some(pair[0]) {
                    along = 0.;
                }
                last = Some(pair[1]);
                dash.push(along as f32);
                let (a, b) = (clip(pair[0]), clip(pair[1]));
                let planes =
                    |v: glam::DVec4| [v.w - v.x, v.w + v.x, v.w - v.y, v.w + v.y, v.z, v.w - v.z];
                let (mut enter, mut leave) = (0f64, 1f64);
                for (x, y) in planes(a).into_iter().zip(planes(b)) {
                    if x < 0. && y < 0. {
                        leave = -1.;
                        break;
                    }
                    if x < 0. {
                        enter = enter.max(x / (x - y));
                    }
                    if y < 0. {
                        leave = leave.min(x / (x - y));
                    }
                }
                let (p, q) = (a.lerp(b, enter), a.lerp(b, leave));
                if enter <= leave && p.w > 0. && q.w > 0. {
                    let d = (q / q.w - p / p.w) * 0.5;
                    along += (d.x * w as f64).hypot(d.y * h as f64);
                }
            }
        }
        let dash = g.storage(&dash);
        Ok((
            g.group(
                &g.prim,
                &[
                    self.vb.as_entire_binding(),
                    self.ib.as_ref().unwrap_or(&g.empty).as_entire_binding(),
                    dash.as_entire_binding(),
                ],
            ),
            self.count(),
        ))
    }
}
