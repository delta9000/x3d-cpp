use crate::{
    camera::*,
    feed::*,
    ffi::*,
    gpu::*,
    images::*,
    material::{Captures, wrap},
};
use anyhow::{Context, Result, ensure};
use glam::{Mat4, Vec3};
use wgpu::{
    BindGroup, BindingResource::TextureView as Tex, Buffer, BufferUsages as Usage, CommandEncoder,
    Texture,
};

pub struct Environment {
    pub fog: x3d_local_fog_data,
    key: Vec<u8>,
    background: Option<(Texture, Mat4, [f32; BG_BYTES / 4])>,
}
fn fog(e: &x3d_environment_data) -> x3d_local_fog_data {
    x3d_local_fog_data {
        color: e.fog_color,
        fog_type: e.fog_type,
        visibility_range: e.fog_visibility_range,
    }
}
// What a background shows: its colours, and its images as `identify` names them.
unsafe fn background_key(
    handle: &Owned<x3d_environment>,
    e: &x3d_environment_data,
) -> Result<Vec<u8>> {
    let mut key = Vec::new();
    unsafe {
        for (p, n) in [
            (e.sky_color, 3 * e.sky_color_count),
            (e.sky_angle, e.sky_angle_count),
            (e.ground_color, 3 * e.ground_color_count),
            (e.ground_angle, e.ground_angle_count),
        ] {
            field(&mut key, bytemuck::cast_slice(slice(handle, p, n)));
        }
        let rest = (
            e.has_background,
            e.background_transparency,
            e.background_orientation,
        );
        field(&mut key, format!("{rest:?}").as_bytes());
        for i in FACES {
            let t = sized(|p, n| x3d_environment_face(handle.0, i, p, n)).unwrap_or_default();
            field(&mut key, &[t.repeat_s, t.repeat_t]);
            identify(&mut key, &t);
        }
    }
    Ok(key)
}
// What a projector or EnvironmentLight samples: the image, its faces and its sampler.
unsafe fn sampled_key(key: &mut Vec<u8>, t: &x3d_texture_data) {
    let sampler = (
        t.target,
        t.stage_count,
        wrap(t),
        t.mag_filter,
        t.border_color,
    );
    field(key, format!("{sampler:?}").as_bytes());
    unsafe { identify(key, t) };
}
impl Environment {
    /// Read a layer again that no delta flag covers. True for a new background.
    pub fn refresh(
        &mut self,
        g: &Gpu,
        s: &Session,
        handle: Owned<x3d_environment>,
    ) -> Result<bool> {
        let e = unsafe { sized(|p, n| x3d_environment_view(handle.0, p, n))? };
        if unsafe { background_key(&handle, &e)? } == self.key {
            self.fog = fog(&e);
            return Ok(false);
        }
        *self = Self::read(g, s, handle, false)?;
        Ok(true)
    }
    /// Take a new global fog without reading the background images again.
    pub fn refresh_fog(&mut self, handle: Owned<x3d_environment>) -> Result<()> {
        self.fog = fog(&unsafe { sized(|p, n| x3d_environment_view(handle.0, p, n))? });
        Ok(())
    }
    pub fn read(
        g: &Gpu,
        s: &Session,
        handle: Owned<x3d_environment>,
        target: bool,
    ) -> Result<Self> {
        unsafe {
            let e = sized(|p, n| x3d_environment_view(handle.0, p, n))?;
            let fog = fog(&e);
            let key = background_key(&handle, &e)?;
            if e.has_background == 0 {
                return Ok(Self {
                    fog,
                    key,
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
                let t = sized(|p, n| x3d_environment_face(handle.0, i, p, n)).ok();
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
                key,
                background: Some((
                    tex,
                    inverse(Mat4::from_cols_array(&e.background_orientation)),
                    f,
                )),
            })
        }
    }
    pub fn background_data(
        &self,
        camera: Camera,
        r: Rect,
        capture: bool,
    ) -> Option<[f32; BG_BYTES / 4]> {
        let (_, orientation, data) = self.background.as_ref()?;
        let mut f = *data;
        let proj = camera.projection(r);
        put(
            &mut f,
            0,
            &mul(*orientation, inverse(camera.view)).to_cols_array(),
        );
        f[16] = proj.x_axis.x;
        f[17] = proj.y_axis.y;
        f[202] = proj.z_axis.x;
        f[203] = proj.z_axis.y;
        uint(&mut f, 18, &[camera.ortho as _]);
        uint(&mut f, 200, &[capture as _]);
        Some(f)
    }
    pub fn background_group(
        &self,
        g: &Gpu,
        layout: &wgpu::BindGroupLayout,
        uniform: &Buffer,
    ) -> Option<BindGroup> {
        let (tex, _, _) = self.background.as_ref()?;
        Some(g.group(
            layout,
            &[uniform.as_entire_binding(), Tex(&level(tex, 0, 0))],
        ))
    }
}
struct Projector {
    data: x3d_projector_data,
    rect: [f32; 4],
    sampler: [u32; 3],
    border: [f32; 4],
}
impl Projector {
    fn casts_shadows(&self) -> bool {
        self.data.shadows != 0 && self.data.shadow_intensity > 0.
    }
}
#[derive(Default)]
struct CubeRef {
    target: u64,
    nearest: u32,
    sizes: Option<[[u32; 2]; 6]>,
    texture: Option<Texture>,
}
impl CubeRef {
    fn face_sizes(&self, t: &Texture) -> [[u32; 2]; 6] {
        self.sizes.unwrap_or([[t.width(), t.height()]; 6])
    }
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
    // World forward of a tracked head. The headlight points along it in
    // every eye; without one it points along each camera's -Z.
    pub head: Option<glam::Vec3>,
    indices: Buffer,
    projectors: Vec<Projector>,
    atlas: Texture,
    env: Vec<EnvironmentLight>,
    env_indices: Buffer,
    // Everything about the projectors and EnvironmentLights that `read` used.
    key: Vec<u8>,
}
pub struct Illumination {
    env: Buffer,
    specular: Texture,
}
impl Lights {
    fn read_list(s: &Session) -> Result<Vec<x3d_light_data>> {
        unsafe {
            let h = Owned(out(|p| x3d_session_lights(s.raw, p))?, x3d_lights_free);
            let mut list = Vec::new();
            for i in 0..out(|p| x3d_lights_count(h.0, p))? {
                list.push(sized(|p, n| x3d_lights_at(h.0, i, p, n))?);
            }
            Ok(list)
        }
    }
    // A lights_changed delta can change scope even at the same light count.
    // Keep the packed offsets and GPU bindings only if every list still fits.
    pub fn refresh(&mut self, s: &Session, items: &mut [Item]) -> Result<bool> {
        let list = Self::read_list(s)?;
        let mut reusable = list.len() == self.list.len();
        for it in items {
            let lights =
                indices(|p, n, c| unsafe { x3d_session_item_lights(s.raw, it.id, p, n, c) })?;
            if lights != it.lights {
                it.lights = lights;
                reusable = false;
            }
        }
        self.list = list;
        Ok(reusable)
    }
    // Lists every projector and EnvironmentLight with the items it reaches.
    fn projected_key(s: &Session, items: &[Item]) -> Result<Vec<u8>> {
        let mut key = Vec::new();
        unsafe {
            let mut scoped = false;
            let pp = Owned(
                out(|p| x3d_session_projectors(s.raw, p))?,
                x3d_projectors_free,
            );
            let projectors = out(|p| x3d_projectors_count(pp.0, p))?;
            for i in 0..projectors.min(MAX_PROJECTORS) {
                let data = sized(|p, n| x3d_projectors_at(pp.0, i, p, n))?;
                scoped |= data.global == 0;
                field(&mut key, format!("{data:?}").as_bytes());
                let t = sized(|p, n| x3d_projectors_texture(pp.0, i, p, n)).unwrap_or_default();
                sampled_key(&mut key, &t);
            }
            let ep = Owned(
                out(|p| x3d_session_environment_lights(s.raw, p))?,
                x3d_environment_lights_free,
            );
            let lights = out(|p| x3d_environment_lights_count(ep.0, p))?;
            for i in 0..lights {
                let mut e = sized(|p, n| x3d_environment_lights_at(ep.0, i, p, n))?;
                scoped |= e.global == 0;
                let coefficients = slice(&ep, e.diffuse_coefficients, 27);
                field(&mut key, bytemuck::cast_slice(coefficients));
                e.diffuse_coefficients = std::ptr::null();
                field(&mut key, format!("{e:?}").as_bytes());
                for which in [X3D_ENVIRONMENT_DIFFUSE, X3D_ENVIRONMENT_SPECULAR] {
                    let t = sized(|p, n| x3d_environment_lights_texture(ep.0, i, which, p, n))
                        .unwrap_or_default();
                    sampled_key(&mut key, &t);
                    for k in 0..t.stage_count.min(FACES.len()) {
                        let face = sized(|p, n| {
                            x3d_environment_lights_texture_stage_at(ep.0, i, which, k, p, n)
                        });
                        sampled_key(&mut key, &face.unwrap_or_default());
                    }
                }
            }
            if scoped {
                for it in items {
                    for list in [
                        indices(|p, n, c| x3d_projectors_for_item(pp.0, s.raw, it.id, p, n, c))?,
                        indices(|p, n, c| {
                            x3d_environment_lights_for_item(ep.0, s.raw, it.id, p, n, c)
                        })?,
                    ] {
                        field(&mut key, bytemuck::cast_slice(&list));
                    }
                }
            }
        }
        Ok(key)
    }
    /// The projectors and EnvironmentLights differ from the ones read. No
    /// delta flag covers them.
    pub fn projected_changed(&self, s: &Session, items: &[Item]) -> Result<bool> {
        Ok(Self::projected_key(s, items)? != self.key)
    }
    pub fn read(g: &Gpu, s: &Session, items: &mut [Item]) -> Result<Self> {
        let key = Self::projected_key(s, items)?;
        let limit = g.device.limits().max_texture_dimension_2d;
        let list = Self::read_list(s)?;
        unsafe {
            let pp = Owned(
                out(|p| x3d_session_projectors(s.raw, p))?,
                x3d_projectors_free,
            );
            let mut projectors = Vec::new();
            let mut imgs = Vec::new();
            for i in 0..out(|p| x3d_projectors_count(pp.0, p))?.min(MAX_PROJECTORS) {
                let data = sized(|p, n| x3d_projectors_at(pp.0, i, p, n))?;
                let t = sized(|p, n| x3d_projectors_texture(pp.0, i, p, n)).unwrap_or_default();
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
                let e = sized(|p, n| x3d_environment_lights_at(ep.0, i, p, n))?;
                let cube = |which: x3d_environment_texture, has: u8| -> Result<CubeRef> {
                    if has == 0 {
                        return Ok(CubeRef::default());
                    }
                    let t = sized(|p, n| x3d_environment_lights_texture(ep.0, i, which, p, n))?;
                    let nearest = |mag| matches!(mag, X3D_MAG_NEAREST_PIXEL | X3D_MAG_FASTEST);
                    let mut cube = CubeRef {
                        target: t.target,
                        nearest: if nearest(t.mag_filter) { 0x3f } else { 0 },
                        ..Default::default()
                    };
                    if t.source != X3D_TEXTURE_CUBE {
                        return Ok(cube);
                    }
                    if t.stage_count == 0 || (!t.rgba.is_null() && t.depth == 6) {
                        cube.texture = image(s, &t, limit)
                            .filter(|im| im.d == 6)
                            .map(|im| upload(g, &im, false, false))
                            .transpose()?;
                        return Ok(cube);
                    }
                    cube.nearest = 0;
                    let mut sizes = [[0; 2]; 6];
                    let mut faces = Vec::new();
                    let (mut w, mut h) = (1, 1);
                    for (k, stage) in FACES.into_iter().enumerate() {
                        if stage >= t.stage_count {
                            continue;
                        }
                        let Ok(face) = sized(|p, n| {
                            x3d_environment_lights_texture_stage_at(ep.0, i, which, stage, p, n)
                        }) else {
                            continue;
                        };
                        if nearest(face.mag_filter) {
                            cube.nearest |= 1 << k;
                        }
                        if let Some(im) = image(s, &face, limit) {
                            sizes[k] = [im.w, im.h];
                            w = w.max(im.w);
                            h = h.max(im.h);
                            faces.push((k, im));
                        }
                    }
                    // Diffuse projection needs every face. Missing specular faces sample white.
                    if (which == X3D_ENVIRONMENT_DIFFUSE && faces.len() != 6)
                        || w as u64 * h as u64 * 6 > 1 << 28
                    {
                        return Ok(cube);
                    }
                    let tex = texture(&g.device, [w, h, 6], COLOR, 1, 1);
                    for (k, im) in faces {
                        write(&g.queue, &tex, [0, 0, k as _], [im.w, im.h, 1], &im.data);
                    }
                    cube.sizes = Some(sizes);
                    cube.texture = Some(tex);
                    Ok(cube)
                };
                let diffuse = cube(X3D_ENVIRONMENT_DIFFUSE, e.has_diffuse_texture)?;
                let specular = cube(X3D_ENVIRONMENT_SPECULAR, e.has_specular_texture)?;
                let mut f = [0.; ENV_BYTES / 4];
                put(&mut f, 0, &e.environment_to_world[..12]);
                put(&mut f, 12, &e.color.map(|x| x * e.intensity));
                put(&mut f, 16, &e.color.map(|x| x * e.ambient_intensity));
                let authored = !e.diffuse_coefficients.is_null();
                uint(&mut f, 15, &[(!authored && diffuse.target != 0) as _]);
                uint(&mut f, 19, &[(specular.target != 0) as u32]);
                for (j, rgb) in slice(&ep, e.diffuse_coefficients.cast::<[f32; 3]>(), 9)
                    .iter()
                    .enumerate()
                {
                    // Irradiance as authored; the shader reads irradiance / pi.
                    put(&mut f, 36 + j * 4, &rgb.map(|x| x * std::f32::consts::FRAC_1_PI));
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
                it.projectors = 0;
                it.env_range = [0; 2];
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
                        if e.target == it.info.render_target
                            && (it.info.render_target != 0 || e.layer == it.info.layer)
                        {
                            env_ids.push(k);
                        }
                    }
                    it.env_range = [start as _, (env_ids.len() - start) as _];
                }
            }
            Ok(Self {
                list,
                head: None,
                indices: g.storage(&ids),
                projectors,
                atlas,
                env,
                env_indices: g.storage(&env_ids),
                key,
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
                uint(&mut f, 20, &[row, layer, 1, e.specular.nearest]);
                uint(&mut f, 24, e.specular.face_sizes(t).as_flattened());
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
                let project = g.compute("irradiance", "project");
                let convolve = g.compute("irradiance", "convolve");
                let sizes = e.diffuse.face_sizes(t).map(|[w, h]| [0, w, h, 0]);
                let faces = g.buffer(&sizes, Usage::UNIFORM);
                crate::gpu::record_creation();
                let a = g.device.create_bind_group(&wgpu::BindGroupDescriptor {
                    label: None,
                    layout: &project.get_bind_group_layout(0),
                    entries: &[
                        wgpu::BindGroupEntry {
                            binding: 0,
                            resource: Tex(&array_view(t)),
                        },
                        wgpu::BindGroupEntry {
                            binding: 1,
                            resource: columns.as_entire_binding(),
                        },
                        wgpu::BindGroupEntry {
                            binding: 3,
                            resource: faces.as_entire_binding(),
                        },
                    ],
                });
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
                enc.copy_buffer_to_buffer(
                    &sh,
                    0,
                    &env,
                    (i * ENV_BYTES + 144) as _,
                    SH_BYTES as u64,
                );
            }
        }
        Ok(Illumination { env, specular })
    }
    /// Eye-space casters of the shadowed projectors and their scale. None when
    /// no projector shadow can reach an item. Volumes need the session.
    pub fn projector_triangles(
        &self,
        g: &Gpu,
        session: Option<&Session>,
        items: &[&Item],
        bounds: &[&Item],
        view: Mat4,
    ) -> Result<Option<(Vec<[f32; 4]>, f32)>> {
        let active = self.projectors.iter().enumerate().any(|(i, p)| {
            p.casts_shadows() && items.iter().any(|it| it.projectors & (1 << i) != 0)
        });
        if !active {
            return Ok(None);
        }

        // Bounds include cube users excluded from a capture face.
        let (mut lo, mut hi) = (Vec3::INFINITY, Vec3::NEG_INFINITY);
        for it in bounds {
            if it.lo.x > it.hi.x {
                continue;
            }
            for c in 0..8 {
                let corner = Vec3::from_array(std::array::from_fn(|j| {
                    if c & (1 << j) == 0 {
                        it.lo[j]
                    } else {
                        it.hi[j]
                    }
                }));
                let p = it.model.transform_point3(corner);
                lo = lo.min(p);
                hi = hi.max(p);
            }
        }
        let diag = (hi - lo).as_dvec3().length() as f32;
        let scale = if diag > 0. && lo.x <= hi.x {
            diag.recip()
        } else {
            1.
        };
        // Use indexed placements before particle expansion, clipping or material tests.
        let mut vertices = Vec::new();
        let limit = g.device.limits().max_storage_buffer_binding_size as usize / 16;
        for it in items {
            if it.info.cast_shadow == 0 {
                continue;
            }
            let volume;
            let mesh = match &it.content {
                Content::Surface(surface) => &surface.0,
                Content::Volume(_) => {
                    let session = session.context("a volume caster needs the session")?;
                    volume = crate::mesh::Mesh::read(g, session, it.id, None)?;
                    &volume
                }
                Content::Splats(_) => continue,
            };
            if mesh.topology != X3D_TRIANGLES {
                continue;
            }
            let count = mesh.indices.len() / 3 * 3;
            ensure!(
                count <= limit - vertices.len(),
                "projector triangles exceed storage binding limit"
            );
            let mv = view * it.model;
            for &index in &mesh.indices[..count] {
                let p = Vec3::from_slice(&mesh.vertices[index as usize]);
                vertices.push((mv.transform_point3(p) * scale).extend(0.).to_array());
            }
        }
        Ok((!vertices.is_empty()).then_some((vertices, scale)))
    }
    // An item's packed light offset stays valid while its scoped light list,
    // layer and target are unchanged. Projector masks and EnvironmentLight
    // ranges are not kept per item, so their presence forces a rebuild.
    pub fn reusable_offsets(&self) -> bool {
        self.projectors.is_empty() && self.env.is_empty()
    }
    pub fn scoped(&self) -> bool {
        !self.list.is_empty() || !self.projectors.is_empty() || !self.env.is_empty()
    }
    pub(crate) fn projector_shadows(&self) -> bool {
        self.projectors.iter().any(Projector::casts_shadows)
    }
    /// An EnvironmentLight samples a cube map the scene draws.
    pub(crate) fn samples_captures(&self) -> bool {
        self.env
            .iter()
            .any(|l| l.diffuse.target != 0 || l.specular.target != 0)
    }
    pub(crate) fn shadow_lights(&self) -> impl Iterator<Item = (usize, &x3d_light_data)> {
        self.list
            .iter()
            .enumerate()
            .filter(|(_, l)| l.shadows != 0 && l.shadow_intensity > 0.)
    }
    pub(crate) fn casts_shadows(&self) -> bool {
        self.shadow_lights().next().is_some()
    }
    pub fn frame(
        &self,
        g: &Gpu,
        illum: &Illumination,
        uniform: &Buffer,
        lights: &Buffer,
        shadow: &Texture,
        triangles: &Buffer,
    ) -> BindGroup {
        g.group(
            &g.frame,
            &[
                uniform.as_entire_binding(),
                Tex(&level(&self.atlas, 0, 0)),
                Tex(&level(&g.glyphs, 0, 0)),
                illum.env.as_entire_binding(),
                self.env_indices.as_entire_binding(),
                Tex(&array_view(&illum.specular)),
                Tex(&array_view(shadow)),
                lights.as_entire_binding(),
                self.indices.as_entire_binding(),
                triangles.as_entire_binding(),
            ],
        )
    }
    pub fn camera(
        &self,
        cam: Camera,
        r: Rect,
        headlight: bool,
        splat: bool,
        inverse_scale: Option<f32>,
    ) -> [f32; FRAME_BYTES / 4] {
        let mut f = [0.; FRAME_BYTES / 4];
        let view = cam.view;
        put(&mut f, 0, &view.to_cols_array());
        put(&mut f, 16, &cam.projection(r).to_cols_array());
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
            if let Some(scale) = inverse_scale.filter(|_| p.casts_shadows()) {
                put(&mut f, o + 46, &[t.shadow_intensity.min(1.), scale]);
            }
            put(
                &mut f,
                o + 48,
                &if parallel {
                    view.transform_vector3(t.direction.into())
                } else {
                    view.transform_point3(t.location.into())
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
