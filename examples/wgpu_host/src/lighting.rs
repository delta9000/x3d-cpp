use crate::{
    camera::*,
    feed::*,
    ffi::*,
    gpu::*,
    images::*,
    material::{Captures, wrap},
};
use anyhow::{Result, ensure};
use glam::Mat4;
use wgpu::{
    BindGroup, BindingResource::TextureView as Tex, Buffer, BufferUsages as Usage, CommandEncoder,
    Texture,
};

pub struct Environment {
    pub fog: x3d_local_fog_data,
    background: Option<(Texture, Mat4, [f32; BG_BYTES / 4])>,
}
impl Environment {
    pub fn read(
        g: &Gpu,
        s: &Session,
        handle: Owned<x3d_environment>,
        target: bool,
    ) -> Result<Self> {
        unsafe {
            let e = out(|p| x3d_environment_view(handle.0, p))?;
            let fog = x3d_local_fog_data {
                color: e.fog_color,
                fog_type: e.fog_type,
                visibility_range: e.fog_visibility_range,
            };
            if e.has_background == 0 {
                return Ok(Self {
                    fog,
                    background: None,
                });
            }
            let mut f = [0.; BG_BYTES / 4];
            f[19] = 1. - e.background_transparency;
            for (k, (colors, n, angles, a)) in [
                (
                    e.sky_color,
                    e.sky_color_count,
                    e.sky_angle,
                    e.sky_angle_count,
                ),
                (
                    e.ground_color,
                    e.ground_color_count,
                    e.ground_angle,
                    e.ground_angle_count,
                ),
            ]
            .into_iter()
            .enumerate()
            {
                let o = 24 + k * 64;
                uint(&mut f, 20 + k * 2, &[n.min(16) as _, a.min(15) as _]);
                let angles = slice(&handle, angles, a);
                for (i, rgb) in slice(&handle, colors.cast::<[f32; 3]>(), n.min(16))
                    .iter()
                    .enumerate()
                {
                    let rgb = if n == 1 && e.background_transparency == 0. {
                        rgb.map(|v| (v * 255. + 0.5).floor() / 255.)
                    } else {
                        *rgb
                    };
                    put(&mut f, o + i * 4, &rgb);
                    if i > 0 && i <= a {
                        f[o + i * 4 + 3] = angles[i - 1];
                    }
                }
                if k == 1 && a > 0 && n <= a {
                    f[o + a.min(15) * 4 + 3] = angles[a - 1];
                }
            }
            let mut images = Vec::new();
            for (k, i) in FACES.into_iter().enumerate() {
                let t = out(|p| x3d_environment_face(handle.0, i, p)).ok();
                images.push(t.and_then(|t| {
                    uint(
                        &mut f,
                        176 + k * 4,
                        &[
                            if t.repeat_s == 0 { 3 } else { 1 },
                            if t.repeat_t == 0 { 3 } else { 1 },
                            1,
                        ],
                    );
                    image(s, &t, g.device.limits().max_texture_dimension_2d)
                }));
            }
            let (tex, rects) = atlas(g, &images)?;
            put(&mut f, 152, rects.as_flattened());
            uint(
                &mut f,
                201,
                &[(target && images.iter().any(Option::is_some)) as _],
            );
            Ok(Self {
                fog,
                background: Some((
                    tex,
                    inverse(Mat4::from_cols_array(&e.background_orientation)),
                    f,
                )),
            })
        }
    }
    pub fn group(
        &self,
        g: &Gpu,
        layout: &wgpu::BindGroupLayout,
        camera: Camera,
        r: Rect,
        capture: bool,
    ) -> Option<BindGroup> {
        let (tex, orientation, data) = self.background.as_ref()?;
        let mut f = *data;
        let proj = camera.projection(r, false);
        put(
            &mut f,
            0,
            &mul(*orientation, inverse(camera.view)).to_cols_array(),
        );
        f[16] = proj.x_axis.x;
        f[17] = proj.y_axis.y;
        uint(&mut f, 18, &[camera.ortho as _]);
        uint(&mut f, 200, &[capture as _]);
        Some(g.group(
            layout,
            &[g.uniform(&f).as_entire_binding(), Tex(&level(tex, 0, 0))],
        ))
    }
}
struct Projector {
    data: x3d_projector_data,
    rect: [f32; 4],
    sampler: [u32; 3],
    border: [f32; 4],
}
#[derive(Default)]
struct CubeRef {
    target: u64,
    nearest: bool,
    texture: Option<Texture>,
}
impl CubeRef {
    fn get<'a>(&'a self, images: &'a Captures) -> Option<&'a Texture> {
        self.texture.as_ref().or_else(|| images.get(&self.target))
    }
}
struct EnvironmentLight {
    layer: i32,
    target: u64,
    diffuse: CubeRef,
    specular: CubeRef,
    words: [f32; ENV_BYTES / 4],
    authored: bool,
}
pub struct Lights {
    pub list: Vec<x3d_light_data>,
    indices: Buffer,
    projectors: Vec<Projector>,
    atlas: Texture,
    env: Vec<EnvironmentLight>,
    env_indices: Buffer,
}
pub struct Illumination {
    env: Buffer,
    specular: Texture,
}
impl Lights {
    pub fn read(g: &Gpu, s: &Session, items: &mut [Item]) -> Result<Self> {
        let limit = g.device.limits().max_texture_dimension_2d;
        unsafe {
            let h = Owned(out(|p| x3d_session_lights(s.raw, p))?, x3d_lights_free);
            let mut list = Vec::new();
            for i in 0..out(|p| x3d_lights_count(h.0, p))? {
                list.push(out(|p| x3d_lights_get(h.0, i, p))?);
            }
            let pp = Owned(
                out(|p| x3d_session_projectors(s.raw, p))?,
                x3d_projectors_free,
            );
            let mut projectors = Vec::new();
            let mut imgs = Vec::new();
            for i in 0..out(|p| x3d_projectors_count(pp.0, p))?.min(MAX_PROJECTORS) {
                let data = out(|p| x3d_projectors_get(pp.0, i, p))?;
                let t = out(|p| x3d_projectors_texture(pp.0, i, p)).unwrap_or_default();
                let [u, v] = wrap(&t);
                projectors.push(Projector {
                    data,
                    rect: [0.; 4],
                    sampler: [u, v, t.mag_filter],
                    border: t.border_color,
                });
                imgs.push(image(s, &t, limit));
            }
            let (atlas, regions) = atlas(g, &imgs)?;
            for (p, r) in projectors.iter_mut().zip(regions) {
                p.rect = r;
            }
            let ep = Owned(
                out(|p| x3d_session_environment_lights(s.raw, p))?,
                x3d_environment_lights_free,
            );
            let mut env = Vec::new();
            for i in 0..out(|p| x3d_environment_lights_count(ep.0, p))? {
                let e = out(|p| x3d_environment_lights_get(ep.0, i, p))?;
                let cube = |which, has: u8| -> Result<CubeRef> {
                    if has == 0 {
                        return Ok(CubeRef::default());
                    }
                    let t = out(|p| x3d_environment_lights_texture(ep.0, i, which, p))?;
                    let texture = image(s, &t, limit)
                        .filter(|im| im.d == 6)
                        .map(|im| upload(g, &im, false, false))
                        .transpose()?;
                    Ok(CubeRef {
                        target: t.target,
                        texture,
                        nearest: matches!(t.mag_filter, 3 | 4),
                    })
                };
                let diffuse = cube(0, e.has_diffuse_texture)?;
                let specular = cube(1, e.has_specular_texture)?;
                let mut f = [0.; ENV_BYTES / 4];
                put(&mut f, 0, &e.environment_to_world[..12]);
                put(&mut f, 12, &e.color.map(|x| x * e.intensity));
                put(&mut f, 16, &e.color.map(|x| x * e.ambient_intensity));
                let authored = !e.diffuse_coefficients.is_null();
                uint(&mut f, 15, &[(!authored && diffuse.target != 0) as _]);
                uint(
                    &mut f,
                    19,
                    &[(specular.target != 0) as u32 + 2 * specular.nearest as u32],
                );
                for (j, rgb) in slice(&ep, e.diffuse_coefficients.cast::<[f32; 3]>(), 9)
                    .iter()
                    .enumerate()
                {
                    put(&mut f, 24 + j * 4, rgb);
                }
                env.push(EnvironmentLight {
                    layer: e.layer,
                    target: e.target,
                    diffuse,
                    specular,
                    words: f,
                    authored,
                });
            }
            let mut env_ids = Vec::new();
            let mut ids = Vec::new();
            for it in items {
                it.light_start = ids.len() as u32;
                ids.push(it.lights.len() as u32);
                ids.extend(&it.lights);
                if !projectors.is_empty() {
                    for k in
                        indices(|p, n, c| x3d_projectors_for_item(pp.0, s.raw, it.id, p, n, c))?
                    {
                        if (k as usize) < projectors.len() {
                            it.projectors |= 1 << k;
                        }
                    }
                }
                if !env.is_empty() {
                    let start = env_ids.len();
                    for k in indices(|p, n, c| {
                        x3d_environment_lights_for_item(ep.0, s.raw, it.id, p, n, c)
                    })? {
                        let e = &env[k as usize];
                        if e.target == it.target && (it.target != 0 || e.layer == it.info.layer) {
                            env_ids.push(k);
                        }
                    }
                    it.env_range = [start as _, (env_ids.len() - start) as _];
                }
            }
            Ok(Self {
                list,
                indices: g.storage(&ids),
                projectors,
                atlas,
                env,
                env_indices: g.storage(&env_ids),
            })
        }
    }
    pub fn uses(&self, target: u64, layer: i32) -> bool {
        self.env.iter().any(|l| {
            l.layer == layer
                && l.target == 0
                && (l.diffuse.target == target || l.specular.target == target)
        })
    }
    pub fn prepare(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        images: &Captures,
    ) -> Result<Illumination> {
        if self.env.is_empty() {
            return Ok(Illumination {
                env: g.empty.clone(),
                specular: g.white.clone(),
            });
        }
        let mut data = Vec::new();
        let mut copies = Vec::new();
        let (mut width, mut height, mut row, mut layer) = (0, 0, 0, 0);
        for e in &self.env {
            let mut f = e.words;
            if let Some(t) = e.specular.get(images) {
                if row + t.height() > g.device.limits().max_texture_dimension_2d {
                    row = 0;
                    layer += 6;
                }
                uint(&mut f, 20, &[row, layer, t.width(), t.height()]);
                copies.push((t, [0, row, layer]));
                row += t.height();
                height = height.max(row);
                width = width.max(t.width());
            }
            data.extend(f);
        }
        let specular = if copies.is_empty() {
            g.white.clone()
        } else {
            ensure!(
                layer + 6 <= g.device.limits().max_texture_array_layers,
                "specular atlas too large"
            );
            let atlas = texture(&g.device, [width, height, layer + 6], COLOR, 1, 1);
            for (t, origin) in copies {
                enc.copy_texture_to_texture(
                    t.as_image_copy(),
                    wgpu::TexelCopyTextureInfo {
                        origin: origin3d(origin),
                        ..atlas.as_image_copy()
                    },
                    t.size(),
                );
            }
            atlas
        };
        let env = g.buffer(&data, Usage::STORAGE | Usage::COPY_DST);
        for (i, e) in self.env.iter().enumerate() {
            if e.authored {
                continue;
            }
            if let Some(t) = e.diffuse.get(images) {
                let columns = g.storage(&vec![0u32; 6 * t.width() as usize * SH_BYTES / 4]);
                let sh = g.buffer(&[0u32; SH_BYTES / 4], Usage::STORAGE | Usage::COPY_SRC);
                let project = g.compute("project");
                let convolve = g.compute("convolve");
                let a = g.group(
                    &project.get_bind_group_layout(0),
                    &[Tex(&array_view(t)), columns.as_entire_binding()],
                );
                let b = g.group_from(
                    &convolve.get_bind_group_layout(0),
                    1,
                    &[columns.as_entire_binding(), sh.as_entire_binding()],
                );
                let mut pass = enc.begin_compute_pass(&Default::default());
                pass.set_pipeline(&project);
                pass.set_bind_group(0, &a, &[]);
                pass.dispatch_workgroups(t.width().div_ceil(64), 6, 1);
                pass.set_pipeline(&convolve);
                pass.set_bind_group(0, &b, &[]);
                pass.dispatch_workgroups(1, 1, 1);
                drop(pass);
                enc.copy_buffer_to_buffer(&sh, 0, &env, (i * ENV_BYTES + 96) as _, SH_BYTES as u64);
            }
        }
        Ok(Illumination { env, specular })
    }
    pub fn frame(
        &self,
        g: &Gpu,
        illum: &Illumination,
        f: &[f32],
        lights: &Buffer,
        shadow: &Texture,
    ) -> BindGroup {
        g.group(
            &g.frame,
            &[
                g.uniform(f).as_entire_binding(),
                Tex(&level(&self.atlas, 0, 0)),
                Tex(&level(&g.glyphs, 0, 0)),
                illum.env.as_entire_binding(),
                self.env_indices.as_entire_binding(),
                Tex(&array_view(&illum.specular)),
                Tex(&array_view(shadow)),
                lights.as_entire_binding(),
                self.indices.as_entire_binding(),
            ],
        )
    }
    pub fn camera(
        &self,
        cam: Camera,
        r: Rect,
        headlight: bool,
        splat: bool,
    ) -> [f32; FRAME_BYTES / 4] {
        let mut f = [0.; FRAME_BYTES / 4];
        let view = cam.view;
        put(&mut f, 0, &view.to_cols_array());
        put(&mut f, 16, &cam.projection(r, splat).to_cols_array());
        uint(
            &mut f,
            32,
            &[
                self.list.len() as _,
                headlight as _,
                self.projectors.len() as _,
                splat as _,
            ],
        );
        put(&mut f, 36, &[r.w as _, r.h as _, r.x as _, r.y as _]);
        for (i, p) in self.projectors.iter().enumerate() {
            let o = (PROJ_OFF + i * PROJ_BYTES) / 4;
            let t = &p.data;
            let parallel = t.type_ == X3D_PROJECTOR_PARALLEL;
            put(&mut f, o, &t.view);
            put(&mut f, o + 16, &t.projection);
            put(&mut f, o + 32, &p.rect);
            uint(&mut f, o + 36, &p.sampler);
            uint(&mut f, o + 39, &[parallel as _]);
            put(&mut f, o + 40, &p.border);
            put(&mut f, o + 44, &[t.near_distance, t.far_distance]);
            put(
                &mut f,
                o + 48,
                &if parallel {
                    dir(view, t.direction.into())
                } else {
                    point(view, t.location.into())
                }
                .to_array(),
            );
            put(&mut f, o + 52, &t.color.map(|x| x * t.intensity));
            put(&mut f, o + 56, &t.color.map(|x| x * t.ambient_intensity));
        }
        put(
            &mut f,
            EYE_TO_WORLD_OFF / 4,
            &inverse(view).to_cols_array()[..12],
        );
        f
    }
}
