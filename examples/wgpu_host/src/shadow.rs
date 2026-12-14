// Fit hard shadows to indexed placements in each light's scope. Keep the
// binary32 multiply order here: it can change the selected depth texel.
use crate::{camera::*, ffi::*, gpu::*, lighting::*, render::Draw};
use glam::{Mat4, Vec3};
use wgpu::{Buffer, CommandEncoder, RenderPassDescriptor, Texture};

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
            for v in &draw.mesh.vertices {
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
pub struct Shadows {
    pub lights: Buffer,
    pub depth: Texture,
    pub matrices: Vec<[f32; 16]>,
}
impl Lights {
    pub fn light_data(&self, view: Mat4) -> Vec<f32> {
        let inv = inverse(view);
        let mut data = vec![0.; (self.list.len() + 1) * LIGHT_BYTES / 4];
        let forward = self
            .head
            .map_or(Vec3::NEG_Z, |f| dir(view, f).normalize_or(Vec3::NEG_Z));
        let head = x3d_light_data {
            type_: X3D_LIGHT_DIRECTIONAL,
            direction: forward.to_array(),
            color: [1.; 3],
            intensity: 1.,
            attenuation: [1., 0., 0.],
            ..Default::default()
        };
        for (i, l) in self.list.iter().chain([&head]).enumerate() {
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
        draws: &[Draw],
        clip: Option<Mat4>,
        session: &crate::feed::Session,
    ) -> anyhow::Result<Shadows> {
        let inv = inverse(view);
        let mut data = self.light_data(view);
        let mut faces = Vec::new();
        for (i, l) in self.list.iter().enumerate() {
            let f = &mut data[i * LIGHT_BYTES / 4..];
            if l.shadows == 0 || l.shadow_intensity <= 0. || faces.len() == MAX_SHADOW_FACES {
                continue;
            }
            let scoped = draws
                .iter()
                .filter(|d| d.mesh.ib.is_some() && d.it.lights.contains(&(i as u32)))
                .collect::<Vec<_>>();
            let casters = scoped
                .iter()
                .copied()
                .filter(|d| {
                    !d.blend && d.it.info.cast_shadow != 0 && d.mesh.topology == X3D_TRIANGLES
                })
                .collect::<Vec<_>>();
            if casters.is_empty() {
                continue;
            }
            let views = frusta(l, &scoped, clip);
            if views.is_empty() || faces.len() + views.len() > MAX_SHADOW_FACES {
                continue;
            }
            f[19] = l.shadow_intensity.min(1.);
            uint(f, 32, &[faces.len() as _, views.len() as _]);
            let matrices: Vec<_> = views.iter().map(|&(v, p)| p * v).collect();
            let masks = session.visibility(&matrices, SHADOW_SIDE as _, SHADOW_SIDE as _)?;
            for (i, (v, p)) in views.into_iter().enumerate() {
                let visible = casters
                    .iter()
                    .copied()
                    .filter(|d| masks[d.it.id as usize] & (1 << i) != 0)
                    .collect::<Vec<_>>();
                faces.push((v, p, visible));
            }
        }
        let mut result = Shadows {
            lights: g.storage(&data),
            depth: g.empty_depth.clone(),
            matrices: Vec::new(),
        };
        if faces.is_empty() {
            return Ok(result);
        }
        result.depth = texture(
            &g.device,
            [SHADOW_SIDE as _, SHADOW_SIDE as _, faces.len() as _],
            DEPTH,
            1,
            1,
        );
        for (layer, (v, p, casters)) in faces.into_iter().enumerate() {
            result.matrices.push((p * (v * inv)).to_cols_array());
            let mut f = [0.; FRAME_BYTES / 4];
            put(&mut f, 0, &v.to_cols_array());
            put(&mut f, 16, &p.to_cols_array());
            put(&mut f, 36, &[SHADOW_SIDE as f32; 2]);
            put(
                &mut f,
                EYE_TO_WORLD_OFF / 4,
                &inverse(v).to_cols_array()[..12],
            );
            let frame = self.frame(g, illum, &g.uniform(&f), &g.empty, &g.empty_depth, &g.empty);
            let mut pass = enc.begin_render_pass(&RenderPassDescriptor {
                depth_stencil_attachment: Some(depth(
                    &level(&result.depth, layer as _, 0),
                    Some(1.),
                    false,
                )),
                ..Default::default()
            });
            pass.set_bind_group(0, &frame, &[]);
            for d in casters {
                let m = d.mat.front;
                let discard = d.it.info.clip_plane_count > 0
                    || d.mesh.glyph
                    || m.filled == 0
                    || m.alpha_mode == X3D_ALPHA_MASK;
                pass.set_pipeline(&g.pipeline(
                    Kind::Surface {
                        retained: false,
                        shape: if discard { Shape::Shadow } else { Shape::Depth },
                        solid: false,
                        ccw: d.mesh.ccw,
                        blend: false,
                        env: false,
                    },
                    1,
                ));
                pass.set_bind_group(1, &d.item, &[]);
                if discard {
                    pass.set_bind_group(2, &d.textures, &[]);
                }
                d.mesh.triangles(&mut pass);
            }
        }
        Ok(result)
    }
}
