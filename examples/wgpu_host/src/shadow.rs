// Fit hard shadows to indexed placements in each light's scope. Keep the
// binary32 multiply order here: it can change the selected depth texel.
use crate::{camera::*, feed::Session, feed::seen, ffi::*, gpu::*, lighting::*, render::Draw};
use glam::{Mat4, Vec3};
use std::collections::HashMap;
use wgpu::{BindGroup, Buffer, BufferUsages, CommandEncoder, RenderPassDescriptor, Texture};

fn rotation(axis: Vec3) -> Mat4 {
    let d = axis.normalize();
    let s = d
        .cross(if d.y.abs() > 0.99 { Vec3::X } else { Vec3::Y })
        .normalize();
    Mat4::from_cols(
        s.extend(0.),
        s.cross(d).extend(0.),
        (-d).extend(0.),
        glam::Vec4::W,
    )
    .transpose()
}
// Same conservative receiver bounds as ShadowMap.hpp. Never divide by
// an infinite far plane's zero normal.
fn clip_receivers(lo: &mut Vec3, hi: &mut Vec3, clip: Mat4) -> bool {
    let m = clip.to_cols_array();
    for axis in [2, 0, 1] {
        for sign in [1., -1.] {
            let plane = |c: usize| {
                (if axis == 2 && sign == 1. {
                    0.
                } else {
                    m[4 * c + 3] as f64
                }) + sign * m[4 * c + axis] as f64
            };
            let mut d = plane(3);
            for i in 0..3 {
                d += plane(i) * (if plane(i) > 0. { hi[i] } else { lo[i] }) as f64;
            }
            if d < 0. {
                return false;
            }
            for i in 0..3 {
                if plane(i) > 0. {
                    lo[i] = lo[i].max((hi[i] as f64 - d / plane(i)) as f32);
                }
                if plane(i) < 0. {
                    hi[i] = hi[i].min((lo[i] as f64 - d / plane(i)) as f32);
                }
            }
        }
    }
    true
}

fn frusta(l: &x3d_light_data, scoped: &[&Draw], clip: Option<Mat4>) -> Vec<(Mat4, Mat4)> {
    let mut p = Mat4::ZERO;
    let direction = l.direction.into();
    if l.type_ == X3D_LIGHT_DIRECTIONAL {
        let (mut lo, mut hi) = (Vec3::INFINITY, Vec3::NEG_INFINITY);
        for draw in scoped {
            for v in draw.mesh.vertices.iter() {
                let pos = draw.it.model.transform_point3(Vec3::from_slice(v));
                if pos.is_finite() {
                    lo = lo.min(pos);
                    hi = hi.max(pos);
                }
            }
        }
        let depth = (hi - lo).as_dvec3().length() as f32 * (65. / 64.);
        if let Some(m) = clip {
            if !clip_receivers(&mut lo, &mut hi, m) {
                return vec![];
            }
        }
        let radius = (hi - lo).as_dvec3().length() as f32 * (0.5 * 65. / 64.);
        if !(radius > 0. && radius.is_finite() && radius.recip().is_finite())
            || direction == Vec3::ZERO
        {
            return vec![];
        }
        p.x_axis.x = radius.recip();
        p.y_axis.y = p.x_axis.x;
        p.z_axis.z = -0.5 / if clip.is_some() { depth } else { radius };
        p.w_axis.z = 0.5;
        p.w_axis.w = 1.;
        return vec![(
            rotation(direction) * Mat4::from_translation((lo + hi) * -0.5),
            p,
        )];
    }
    let near = l.radius / 4096.;
    if near <= 0. || !near.is_finite() {
        return vec![];
    }
    let frame = Mat4::from_cols_array(&l.world_to_falloff)
        * Mat4::from_translation(-Vec3::from(l.location));
    p.x_axis.x = 1.;
    p.y_axis.y = 1.;
    p.z_axis.z = -4096. / 4095.;
    p.z_axis.w = -1.;
    p.w_axis.z = near * p.z_axis.z;
    if l.type_ == X3D_LIGHT_SPOT && l.cut_off_angle < 1.4 {
        let axis = frame.transform_vector3(direction);
        if axis == Vec3::ZERO || l.cut_off_angle <= 0. {
            return vec![];
        }
        p.x_axis.x = l.cut_off_angle.tan().recip();
        p.y_axis.y = p.x_axis.x;
        return vec![(rotation(axis) * frame, p)];
    }
    cube_views(Vec3::ZERO).map(|v| (v * frame, p)).to_vec()
}

fn face_masks(s: &Session, views: &[(Mat4, Mat4)]) -> anyhow::Result<Vec<u16>> {
    let matrices: Vec<_> = views.iter().map(|&(v, p)| p * v).collect();
    s.visibility(&matrices, SHADOW_SIDE as _, SHADOW_SIDE as _)
}

// Snapshot draws can query the session directly. A room queries positional
// lights once on the feed thread, before any target starts drawing.
pub(crate) enum ShadowVisibility<'a> {
    Snapshot(&'a Session),
    Room(&'a HashMap<usize, Vec<u16>>),
}
pub struct Shadows {
    pub lights: Buffer,
    pub depth: Texture,
    pub matrices: Vec<[f32; 16]>,
}
// World-space light views and depth layers. A retained target can use one
// set for all eyes unless a directional light fits its receivers to the eye.
pub(crate) struct ShadowMaps {
    pub depth: Texture,
    frames: Vec<(Buffer, BindGroup)>,
    views: Vec<(Mat4, Mat4)>,
    ranges: Vec<(usize, usize, usize)>,
    /// What a cache drew them from. None when they hold shapes of one eye.
    pub drawn: Option<(u64, Option<Mat4>)>,
    /// Times drawn, for the tests.
    pub draws: usize,
}
impl ShadowMaps {
    pub fn new(g: &Gpu) -> Self {
        Self {
            depth: g.empty_depth.clone(),
            frames: Vec::new(),
            views: Vec::new(),
            ranges: Vec::new(),
            drawn: None,
            draws: 0,
        }
    }
    pub fn eye(&self, lights: &Lights, view: Mat4, data: &mut [f32]) -> Vec<[f32; 16]> {
        for &(i, first, count) in &self.ranges {
            let f = &mut data[i * LIGHT_BYTES / 4..];
            f[19] = lights.list[i].shadow_intensity.min(1.);
            uint(f, 32, &[first as _, count as _]);
        }
        let inv = inverse(view);
        self.views
            .iter()
            .map(|&(v, p)| (p * (v * inv)).to_cols_array())
            .collect()
    }
}
impl Lights {
    pub(crate) fn positional_masks(&self, s: &Session) -> anyhow::Result<HashMap<usize, Vec<u16>>> {
        let mut masks = HashMap::new();
        for (i, l) in self.shadow_lights() {
            if l.type_ == X3D_LIGHT_DIRECTIONAL {
                continue;
            }
            let views = frusta(l, &[], None);
            if !views.is_empty() {
                masks.insert(i, face_masks(s, &views)?);
            }
            if masks.len() == MAX_SHADOW_FACES {
                break;
            }
        }
        Ok(masks)
    }
    pub fn light_data(&self, view: Mat4, head: Option<x3d_light_data>) -> Vec<f32> {
        let inv = inverse(view);
        let mut data = vec![0.; (self.list.len() + 1) * LIGHT_BYTES / 4];
        for (i, l) in self.list.iter().chain(head.as_ref()).enumerate() {
            let off = i * LIGHT_BYTES / 4;
            let f = &mut data[off..];
            let m = if i == self.list.len() {
                Mat4::IDENTITY
            } else {
                view
            };
            put(f, 0, &dir(m, l.direction.into()).to_array());
            f[3] = (l.type_ - 1) as _;
            put(f, 4, &point(m, l.location.into()).to_array());
            f[7] = l.radius;
            put(f, 8, &l.color.map(|x| x * l.intensity));
            f[11] = l.beam_width;
            put(f, 12, &l.color.map(|x| x * l.ambient_intensity));
            f[15] = l.cut_off_angle;
            put(f, 16, &l.attenuation);
            if l.type_ != X3D_LIGHT_DIRECTIONAL {
                put(
                    f,
                    20,
                    &(Mat4::from_cols_array(&l.world_to_falloff) * inv).to_cols_array()[..12],
                );
            }
        }
        data
    }
    pub fn shadows(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        illum: &Illumination,
        view: Mat4,
        head: Option<x3d_light_data>,
        draws: &[Draw],
        clip: Option<Mat4>,
        session: &crate::feed::Session,
    ) -> anyhow::Result<Shadows> {
        let mut maps = ShadowMaps::new(g);
        self.draw_shadows(
            g,
            enc,
            illum,
            draws,
            clip,
            ShadowVisibility::Snapshot(session),
            &mut maps,
        )?;
        let mut data = self.light_data(view, head);
        let matrices = maps.eye(self, view, &mut data);
        Ok(Shadows {
            lights: g.storage(&data),
            depth: maps.depth,
            matrices,
        })
    }
    pub(crate) fn draw_shadows(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        illum: &Illumination,
        draws: &[Draw],
        clip: Option<Mat4>,
        visibility: ShadowVisibility,
        maps: &mut ShadowMaps,
    ) -> anyhow::Result<()> {
        maps.draws += 1;
        maps.ranges.clear();
        maps.views.clear();
        let mut faces = Vec::new();
        for (i, l) in self.shadow_lights() {
            if faces.len() == MAX_SHADOW_FACES {
                break;
            }
            let scoped = draws
                .iter()
                .filter(|d| d.mesh.indexed() && d.it.lights.contains(&(i as u32)))
                .collect::<Vec<_>>();
            let casters = scoped
                .iter()
                .copied()
                .filter(|d| {
                    !d.blend
                        && d.it.info.cast_shadow != 0
                        && d.mesh.topology == X3D_TOPOLOGY_TRIANGLES
                })
                .collect::<Vec<_>>();
            if casters.is_empty() {
                continue;
            }
            let views = frusta(l, &scoped, clip);
            if views.is_empty() || faces.len() + views.len() > MAX_SHADOW_FACES {
                continue;
            }
            maps.ranges.push((i, faces.len(), views.len()));
            // A missing mask (including an eye-fitted directional map)
            // leaves clipping to the GPU. Never cull by the wall camera.
            let snapshot;
            let masks = match visibility {
                ShadowVisibility::Snapshot(s) => {
                    snapshot = face_masks(s, &views)?;
                    Some(&snapshot)
                }
                ShadowVisibility::Room(masks) => masks.get(&i),
            };
            for (i, (v, p)) in views.into_iter().enumerate() {
                let visible = casters
                    .iter()
                    .copied()
                    .filter(|d| masks.is_none_or(|m| seen(m, d.it.id) & (1 << i) != 0))
                    .collect::<Vec<_>>();
                faces.push((v, p, visible));
            }
        }
        if faces.len() > maps.frames.len() {
            maps.depth = texture(
                &g.device,
                [SHADOW_SIDE as _, SHADOW_SIDE as _, faces.len() as _],
                DEPTH,
                1,
                1,
            );
            while maps.frames.len() < faces.len() {
                let uniform = g.writable(FRAME_BYTES as _, BufferUsages::UNIFORM);
                let frame = self.frame(g, illum, &uniform, &g.empty, &g.empty_depth, &g.empty);
                maps.frames.push((uniform, frame));
            }
        }
        for (layer, (v, p, casters)) in faces.into_iter().enumerate() {
            maps.views.push((v, p));
            let mut f = [0.; FRAME_BYTES / 4];
            put(&mut f, 0, &v.to_cols_array());
            put(&mut f, 16, &p.to_cols_array());
            put(&mut f, 36, &[SHADOW_SIDE as f32; 2]);
            put(
                &mut f,
                EYE_TO_WORLD_OFF / 4,
                &inverse(v).to_cols_array()[..12],
            );
            let (uniform, frame) = &maps.frames[layer];
            g.queue.write_buffer(uniform, 0, bytemuck::cast_slice(&f));
            let mut pass = enc.begin_render_pass(&RenderPassDescriptor {
                depth_stencil_attachment: Some(depth(
                    &level(&maps.depth, layer as _, 0),
                    Some(1.),
                    false,
                )),
                ..Default::default()
            });
            pass.set_bind_group(0, frame, &[]);
            for d in casters {
                let m = d.mat.front;
                let discard = d.it.info.clip_plane_count > 0
                    || d.mesh.glyph
                    || m.filled == 0
                    || m.alpha_mode == X3D_ALPHA_MASK;
                pass.set_pipeline(&g.pipeline(
                    Kind::Surface {
                        retained: d.slot.is_some(),
                        shape: if discard { Shape::Shadow } else { Shape::Depth },
                        polygons: Polygons::Filled,
                        solid: false,
                        ccw: d.mesh.ccw,
                        blend: false,
                        env: false,
                        wide: d.mesh.wide(),
                    },
                    1,
                ));
                pass.set_bind_group(1, &d.item, &[]);
                if discard {
                    pass.set_bind_group(2, &d.textures, &[]);
                }
                d.mesh.triangles_at(&mut pass, d.slot.unwrap_or(0));
            }
        }
        Ok(())
    }
}
