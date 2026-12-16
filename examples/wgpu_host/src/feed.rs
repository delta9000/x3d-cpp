// All session calls run on the loading thread. Feed views borrow their
// enclosing C handle. Copy their slices or upload them before dropping it.
use crate::{
    ffi::*,
    gpu::Gpu,
    lighting::{Environment, Lights},
    material::Material,
    mesh::Mesh,
    splats::Splats,
    volume::Volume,
};
use anyhow::{Result, ensure};
use glam::{Mat4, Vec3};
use std::{
    cell::{Cell, RefCell},
    ffi::{CStr, CString, c_void},
    fs,
    io::Read,
    path::{Path, PathBuf},
    ptr,
    rc::Rc,
};

pub fn check(s: x3d_status) -> Result<()> {
    ensure!(
        s == 0,
        "x3d ({s}): {}",
        unsafe { CStr::from_ptr(x3d_last_error()) }.to_string_lossy()
    );
    Ok(())
}
pub fn out<T: Default>(call: impl FnOnce(*mut T) -> x3d_status) -> Result<T> {
    let mut value = T::default();
    check(call(&mut value))?;
    Ok(value)
}
pub struct Owned<T>(pub *mut T, pub unsafe extern "C" fn(*mut T));
impl<T> Drop for Owned<T> {
    fn drop(&mut self) {
        unsafe { (self.1)(self.0) }
    }
}
pub fn indices(
    mut call: impl FnMut(*mut u32, usize, *mut usize) -> x3d_status,
) -> Result<Vec<u32>> {
    let n = out(|n| call(ptr::null_mut(), 0, n))?;
    ensure!(n <= 1 << 24, "oversized index list");
    let mut ids = vec![0; n];
    if n > 0 {
        ensure!(
            out(|count| call(ids.as_mut_ptr(), n, count))? == n,
            "feed changed during read"
        );
    }
    Ok(ids)
}
// SAFETY: p is a field in a live C view with the corresponding count.
// Tie the borrow to its owner, including for optional (null) streams.
pub unsafe fn slice<T, H>(_: &H, p: *const T, count: usize) -> &[T] {
    if p.is_null() || count == 0 {
        &[]
    } else {
        unsafe { std::slice::from_raw_parts(p, count) }
    }
}

unsafe extern "C" fn glyph(
    _: *mut c_void,
    req: *const x3d_glyph_request,
    m: *mut x3d_glyph_metrics,
) -> u32 {
    let cp = unsafe { (*req).codepoint };
    let cp = if cp < 128 { cp } else { 63 };
    let m = unsafe { &mut *m };
    m.advance_em = 0.6;
    m.has_atlas_uv = 1;
    m.atlas = 1;
    m.u0 = (cp % 16) as f32 / 16.;
    m.u1 = m.u0 + 1. / 16.;
    m.v0 = (7 - cp / 16) as f32 / 8.;
    m.v1 = m.v0 + 1. / 8.;
    X3D_GLYPH_READY
}
// A session can request Inline, EXTERNPROTO, glTF and Script bytes while
// loading or ticking. It copies the returned buffer before the next call.
pub struct Resources {
    root: PathBuf,
    last: RefCell<Vec<u8>>,
}
impl Resources {
    pub fn read(&self, base: &Path, url: &str) -> Option<Vec<u8>> {
        if let Ok(data) = data_url::DataUrl::process(url) {
            return data.decode_to_vec().ok().map(|(bytes, _)| bytes);
        }
        let path = base.join(url.split(['?', '#']).next()?);
        let path = fs::canonicalize(self.root.join(path)).ok()?;
        let meta = path.metadata().ok()?;
        const LIMIT: u64 = 256 << 20;
        if !path.starts_with(&self.root) || !meta.is_file() || meta.len() > LIMIT {
            return None;
        }
        let mut bytes = Vec::new();
        fs::File::open(path)
            .ok()?
            .take(LIMIT + 1)
            .read_to_end(&mut bytes)
            .ok()?;
        (bytes.len() as u64 <= LIMIT).then_some(bytes)
    }
}
unsafe extern "C" fn resource(
    user: *mut c_void,
    url: *const std::ffi::c_char,
    _: u32,
    data: *mut *const u8,
    size: *mut usize,
) -> u32 {
    let resources = unsafe { &*user.cast::<Resources>() };
    let Ok(url) = unsafe { CStr::from_ptr(url) }.to_str() else {
        return X3D_RESOURCE_FAILED;
    };
    let Some(bytes) = resources.read(Path::new(""), url) else {
        return X3D_RESOURCE_FAILED;
    };
    let mut last = resources.last.borrow_mut();
    *last = bytes;
    unsafe {
        *data = last.as_ptr();
        *size = last.len();
    }
    X3D_RESOURCE_READY
}
pub struct Session {
    pub raw: *mut x3d_session,
    pub resources: Box<Resources>,
    pub fit: Cell<bool>,
}
impl Drop for Session {
    fn drop(&mut self) {
        unsafe {
            x3d_session_destroy(self.raw);
        }
    }
}

pub enum Content {
    Surface(Box<(Mesh, Material)>),
    Volume(Box<Volume>),
    Splats(Splats),
}
pub struct Item {
    pub id: u32,
    pub info: x3d_item_info,
    pub model: Mat4,
    pub clip: [f32; 4],
    pub target: u64,
    pub lo: Vec3,
    pub hi: Vec3,
    pub center: Vec3,
    pub lights: Vec<u32>,
    pub light_start: u32,
    pub projectors: u32,
    pub env_range: [u32; 2],
    pub content: Content,
}
pub struct Layer {
    pub data: x3d_layer_data,
    pub env: Environment,
}
pub struct Rendered {
    pub target: u64,
    pub size: [u32; 2],
    pub channels: u32,
    pub layer: Layer,
}
pub struct Cube {
    pub target: u64,
    pub side: u32,
    pub origin: Vec3,
    pub users: Vec<u32>,
}
pub struct Scene {
    pub session: Rc<Session>,
    pub items: Vec<Item>,
    pub layers: Vec<Layer>,
    pub lights: Lights,
    pub fogs: Vec<x3d_local_fog_data>,
    pub fit: bool,
    pub rendered: Vec<Rendered>,
    pub cubes: Vec<Cube>,
    pub(crate) has_captures: bool,
}
impl Session {
    pub fn visibility(&self, views: &[Mat4], w: u32, h: u32) -> Result<Vec<u16>> {
        let matrices: Vec<_> = views.iter().map(Mat4::to_cols_array).collect();
        let mut masks = Vec::new();
        loop {
            let count = out(|count| unsafe {
                x3d_session_visible_items(
                    self.raw,
                    matrices.as_ptr().cast(),
                    views.len() as _,
                    0,
                    w,
                    h,
                    masks.as_mut_ptr(),
                    masks.len(),
                    count,
                )
            })?;
            if count <= masks.len() {
                return Ok(masks);
            }
            masks.resize(count, 0);
        }
    }

    pub fn load(path: &Path, w: u32, h: u32) -> Result<Rc<Self>> {
        Self::load_with_input(path, w, h, false)
    }

    pub fn load_with_input(path: &Path, w: u32, h: u32, interactive: bool) -> Result<Rc<Self>> {
        let path = fs::canonicalize(path)?;
        ensure!(
            fs::metadata(&path)?.len() <= 256 << 20,
            "scene exceeds 256 MiB"
        );
        let bytes = fs::read(&path)?;
        let root = path.parent().unwrap().to_owned();
        let base = CString::new(root.as_os_str().as_encoded_bytes())?;
        let url = CString::new(path.as_os_str().as_encoded_bytes())?;
        let fit = !bytes
            .split(|c| !c.is_ascii_alphanumeric() && *c != b'_')
            .any(|s| s == b"LayerSet");
        let resources = Box::new(Resources {
            root,
            last: Default::default(),
        });
        let user = ptr::from_ref(&*resources).cast_mut().cast();
        unsafe {
            ensure!(
                x3d_abi_version() == X3D_C_API_VERSION,
                "C ABI version mismatch"
            );
            let mut doc = out(|p| {
                x3d_doc_load_memory_with_resources(
                    bytes.as_ptr().cast(),
                    bytes.len(),
                    X3D_ENCODING_AUTO,
                    base.as_ptr(),
                    Some(resource),
                    user,
                    p,
                )
            })?;
            let opt = x3d_session_options {
                interactive: interactive.into(),
                struct_size: size_of::<x3d_session_options>() as _,
                scripts: u8::from(!x3d_script_engine().is_null()),
                resource_handler: Some(resource),
                resource_user: user,
                world_url: url.as_ptr(),
                glyph_handler: Some(glyph),
                ..Default::default()
            };
            let session = out(|p| x3d_session_create_with_options(&mut doc, &opt, p));
            if !doc.is_null() {
                x3d_doc_free(doc);
            }
            let this = Self {
                raw: session?,
                resources,
                fit: Cell::new(fit),
            };
            check(x3d_session_set_surface(this.raw, w, h, 1.))?;
            Ok(Rc::new(this))
        }
    }
    pub fn read_item(&self, g: &Gpu, id: u32) -> Result<Option<Item>> {
        let s = self.raw;
        unsafe {
            let info = out(|p| x3d_session_item_info(s, id, p))?;
            if info.role != X3D_ITEM_VISUAL {
                return Ok(None);
            }
            let mut matrix = [0.; 16];
            check(x3d_session_item_transform(s, id, matrix.as_mut_ptr()))?;
            let model = Mat4::from_cols_array(&matrix);
            let target = out(|p| x3d_session_item_render_target(s, id, p))?;
            let mut clip = [0.; 4];
            check(x3d_session_item_clip(s, id, clip.as_mut_ptr()))?;
            let lights = indices(|p, n, c| x3d_session_item_lights(s, id, p, n, c))?;
            let (content, lo, hi, center) = match info.kind {
                X3D_ITEM_VOLUME => {
                    let vol = Volume::read(g, self, id)?;
                    let half = Vec3::from(vol.dims) * 0.5;
                    (Content::Volume(Box::new(vol)), -half, half, Vec3::ZERO)
                }
                X3D_ITEM_SPLATS | X3D_ITEM_MESH | X3D_ITEM_PARTICLES => {
                    let base = Owned(out(|p| x3d_session_item_mesh(s, id, p))?, x3d_mesh_free);
                    let data = out(|p| x3d_mesh_view(base.0, p))?;
                    let positions =
                        slice(&base, data.positions.cast::<[f32; 3]>(), data.vertex_count);
                    let (mut lo, mut hi, mut sum) =
                        (Vec3::INFINITY, Vec3::NEG_INFINITY, glam::DVec3::ZERO);
                    for &xyz in positions {
                        let p = Vec3::from(xyz);
                        lo = lo.min(p);
                        hi = hi.max(p);
                        sum += p.as_dvec3();
                    }
                    let content = if info.kind == X3D_ITEM_SPLATS {
                        Content::Splats(Splats::read(self, id, positions)?)
                    } else {
                        let mesh = Mesh::read(g, self, id, None)?;
                        let mat =
                            Material::read(g, self, id, &mesh, info.kind == X3D_ITEM_PARTICLES)?;
                        Content::Surface(Box::new((mesh, mat)))
                    };
                    (
                        content,
                        lo,
                        hi,
                        (sum / positions.len().max(1) as f64).as_vec3(),
                    )
                }
                _ => return Ok(None),
            };
            Ok(Some(Item {
                id,
                info,
                model,
                clip,
                target,
                lo,
                hi,
                center,
                lights,
                light_start: 0,
                env_range: [0; 2],
                projectors: 0,
                content,
            }))
        }
    }
    pub fn tick(self: &Rc<Self>, g: &Gpu, time: f64, indexed: bool) -> Result<Scene> {
        let s = self.raw;
        unsafe {
            check(x3d_session_tick(s, time))?;
            let delta = Owned(
                out(|p| {
                    if indexed {
                        x3d_session_snapshot_view(s, 0, p)
                    } else {
                        x3d_session_snapshot(s, p)
                    }
                })?,
                x3d_delta_free,
            );
            self.snapshot(g, &delta)
        }
    }

    /// Import the current full extraction on one device, without ticking or
    /// consuming the session feed. Share the same snapshot across devices.
    pub fn snapshot(self: &Rc<Self>, g: &Gpu, delta: &Owned<x3d_delta>) -> Result<Scene> {
        let s = self.raw;
        unsafe {
            ensure!(
                out(|p| x3d_delta_truncated(delta.0, p))? == 0,
                "truncated snapshot"
            );
            let ids = out(|p| x3d_delta_view(delta.0, p))?.added;
            let mut items = Vec::new();
            for &id in slice(delta, ids.data, ids.count) {
                if let Some(item) = self.read_item(g, id)? {
                    items.push(item);
                }
            }
            let lights = Lights::read(g, self, &mut items)?;
            let mut fogs = Vec::new();
            for i in 0..out(|p| x3d_session_local_fog_count(s, p))? {
                fogs.push(out(|p| x3d_session_local_fog(s, i, p))?);
            }
            let mut fit = self.fit.get();
            if fit {
                for i in 0..out(|p| x3d_session_viewpoint_count(s, p))? {
                    fit &= out(|p| x3d_session_viewpoint(s, i, p))?.bound == 0;
                }
            }
            let mut layers = Vec::new();
            for i in 0..out(|p| x3d_session_layer_count(s, p))? {
                let data = out(|p| x3d_session_layer(s, i, p))?;
                let e = Owned(
                    out(|p| x3d_session_layer_environment(s, i, p))?,
                    x3d_environment_free,
                );
                layers.push(Layer {
                    data,
                    env: Environment::read(g, self, e, false)?,
                });
            }
            let (rendered, cubes, has_captures) = self.captures(g)?;
            Ok(Scene {
                session: self.clone(),
                items,
                layers,
                lights,
                fogs,
                fit,
                rendered,
                cubes,
                has_captures,
            })
        }
    }

    // Capture cameras, origins and render flags belong to the last extraction.
    pub(crate) fn captures(&self, g: &Gpu) -> Result<(Vec<Rendered>, Vec<Cube>, bool)> {
        let s = self.raw;
        unsafe {
            let mut rendered = Vec::new();
            let count = out(|p| x3d_session_rendered_texture_count(s, p))?;
            for i in 0..count {
                let t = out(|p| x3d_session_rendered_texture(s, i, p))?;
                if t.render == 0 {
                    continue;
                }
                let e = Owned(
                    out(|p| x3d_session_rendered_texture_environment(s, i, p))?,
                    x3d_environment_free,
                );
                let data = x3d_layer_data {
                    camera: t.camera,
                    headlight: t.headlight,
                    ..Default::default()
                };
                rendered.push(Rendered {
                    target: t.target,
                    size: [t.width, t.height].map(|x| x.clamp(1, 4096)),
                    channels: if t.depth_map != 0 { 0 } else { t.color_depth },
                    layer: Layer {
                        data,
                        env: Environment::read(g, self, e, true)?,
                    },
                });
            }
            let mut cubes = Vec::new();
            let maps = Owned(
                out(|p| x3d_session_generated_cube_maps(s, p))?,
                x3d_generated_cube_maps_free,
            );
            let maps_count = out(|p| x3d_generated_cube_maps_count(maps.0, p))?;
            for i in 0..maps_count {
                let t = out(|p| x3d_generated_cube_maps_get(maps.0, i, p))?;
                if t.render == 0 {
                    continue;
                }
                let users = indices(|p, n, c| x3d_generated_cube_maps_users(maps.0, i, p, n, c))?;
                cubes.push(Cube {
                    target: t.target,
                    side: t.size.clamp(1, 4096),
                    origin: t.origin.into(),
                    users,
                });
            }
            Ok((rendered, cubes, count != 0 || maps_count != 0))
        }
    }
}
