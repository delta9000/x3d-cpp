// All session calls run on the loading thread. Feed views borrow their
// enclosing C handle. Copy their slices or upload them before dropping it.
use crate::{
    ffi::*,
    gpu::Gpu,
    lighting::{Environment, Lights},
    material::{Material, Requests},
    mesh::Mesh,
    splats::{Lod, Splats},
    volume::Volume,
};
use anyhow::{Result, ensure};
use glam::{Mat4, Vec3};
use std::{
    cell::Cell,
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
/// Reads a struct whose size the call takes after the pointer.
pub fn sized<T: Default>(call: impl FnOnce(*mut T, usize) -> x3d_status) -> Result<T> {
    out(|p| call(p, size_of::<T>()))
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
/// Rewrites the bytes of one document before it is parsed. See [`LoadOptions::adapt`].
pub type Adapt = Box<dyn Fn(&str, Vec<u8>) -> Result<Vec<u8>>>;

// A session can request Inline, EXTERNPROTO, glTF and Script bytes while
// loading or ticking.
#[derive(Default)]
pub struct LoadOptions<'a> {
    /// Defaults to the document directory. Relative URLs always start there.
    pub root: Option<&'a Path>,
    pub strict_urls: bool,
    pub allow_script_resources: bool,
    pub cancel: *const x3d_cancel,
    /// Load the SDK's extension nodes: ExternalGeometry and the room and
    /// device sensors. The library must have X3D_FEATURE_EXTENSIONS.
    pub extensions: bool,
    /// Called with each document's path or URL and bytes: the scene file, then
    /// every Inline (glTF included) and EXTERNPROTO file, during the load and
    /// later ticks. Return bytes it does not handle unchanged. An error fails
    /// that document. It must not call into the session.
    pub adapt: Option<Adapt>,
}

const LIMIT: u64 = 256 << 20;
fn read_file(path: &Path) -> Result<Vec<u8>> {
    let meta = path.metadata()?;
    ensure!(
        meta.is_file() && meta.len() <= LIMIT,
        "expected a regular file up to 256 MiB"
    );
    let mut bytes = Vec::new();
    fs::File::open(path)?
        .take(LIMIT + 1)
        .read_to_end(&mut bytes)?;
    ensure!(bytes.len() as u64 <= LIMIT, "file exceeds 256 MiB");
    Ok(bytes)
}

pub struct Resources {
    root: PathBuf,
    directory: PathBuf,
    strict_urls: bool,
    allow_script_resources: bool,
    adapt: Option<Adapt>,
}
impl Resources {
    pub fn read(&self, base: &Path, url: &str) -> Option<Vec<u8>> {
        if url.len() as u64 > LIMIT {
            return None;
        }
        if let Ok(data) = data_url::DataUrl::process(url) {
            return data.decode_to_vec().ok().map(|(bytes, _)| bytes);
        }
        let name = url.split('#').next()?;
        if self.strict_urls
            && (name.is_empty() || name.starts_with("//") || name.contains([':', '?', '%', '\\']))
        {
            return None;
        }
        let path =
            fs::canonicalize(self.directory.join(base).join(name.split('?').next()?)).ok()?;
        if !path.starts_with(&self.root) {
            return None;
        }
        read_file(&path).ok()
    }
}
unsafe extern "C" fn resource(
    user: *mut c_void,
    url: *const std::ffi::c_char,
    kind: u32,
    reply: *mut x3d_resource_reply,
) -> u32 {
    let resources = unsafe { &*user.cast::<Resources>() };
    if kind == X3D_RESOURCE_SCRIPT && !resources.allow_script_resources {
        return X3D_RESOURCE_FAILED;
    }
    let Ok(url) = unsafe { CStr::from_ptr(url) }.to_str() else {
        return X3D_RESOURCE_FAILED;
    };
    let Some(mut bytes) = resources.read(Path::new(""), url) else {
        return X3D_RESOURCE_FAILED;
    };
    if let Some(adapt) = &resources.adapt
        && matches!(kind, X3D_RESOURCE_INLINE | X3D_RESOURCE_EXTERNPROTO)
    {
        bytes = match adapt(url, bytes) {
            Ok(bytes) => bytes,
            Err(error) => {
                eprintln!("{url}: {error:#}");
                return X3D_RESOURCE_FAILED;
            }
        };
    }
    // The reply copies the bytes.
    if unsafe { x3d_resource_reply_data(reply, bytes.as_ptr(), bytes.len()) } != 0 {
        return X3D_RESOURCE_FAILED;
    }
    X3D_RESOURCE_READY
}
fn mean(points: impl ExactSizeIterator<Item = Vec3>) -> Vec3 {
    let n = points.len().max(1) as f32;
    points.fold(Vec3::ZERO, |sum, p| sum + p) / n
}
pub fn has_feature(feature: impl Into<x3d_feature>) -> Result<bool> {
    let info = sized(|p, n| unsafe { x3d_get_build_info(p, n) })?;
    Ok(info.features & feature.into() != 0)
}
pub struct Session {
    pub raw: *mut x3d_session,
    pub resources: Box<Resources>,
    pub fit: Cell<bool>,
    /// Draw Gaussian splats with a level of detail. None draws every splat.
    pub splat_lod: Cell<Option<Lod>>,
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
    Splats(std::sync::Arc<Splats>),
}
pub struct Item {
    pub id: u32,
    /// Place in the scene order, which every draw list follows.
    pub rank: u32,
    pub info: x3d_item_info,
    pub model: Mat4,
    pub lo: Vec3,
    pub hi: Vec3,
    pub center: Vec3,
    pub lights: Vec<u32>,
    pub light_start: u32,
    pub projectors: u32,
    pub env_range: [u32; 2],
    pub content: Content,
}
/// Draw-time override. Ambient supplies the host's fill intensity.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum Headlight {
    #[default]
    Scene,
    Off,
    On,
    Ambient(f32),
}
pub struct Layer {
    pub lighting: Headlight,
    pub data: x3d_layer_data,
    pub camera: x3d_camera_data,
    pub env: Environment,
}
impl Layer {
    /// World-space forward of the layer camera, for hosts that want the
    /// same light on every wall but have no separate tracked head pose.
    pub fn forward(&self) -> Vec3 {
        crate::camera::dir(
            crate::camera::inverse(Mat4::from_cols_array(&self.camera.view)),
            Vec3::NEG_Z,
        )
    }

    pub(crate) fn headlight(
        &self,
        camera: crate::camera::Camera,
        head: Option<Vec3>,
        capture: bool,
    ) -> Option<x3d_light_data> {
        let mode = if capture {
            Headlight::Scene
        } else {
            self.lighting
        };
        let (intensity, ambient_intensity) = match mode {
            Headlight::Off => return None,
            Headlight::Scene if self.data.headlight == 0 => return None,
            Headlight::Ambient(fill) => (0., fill),
            Headlight::On | Headlight::Scene => (1., 0.),
        };
        let direction = head
            .filter(|_| !capture && camera.host_projection.is_some())
            .map_or(Vec3::NEG_Z, |forward| {
                crate::camera::dir(camera.view, forward).normalize_or(Vec3::NEG_Z)
            });
        Some(x3d_light_data {
            type_: X3D_LIGHT_DIRECTIONAL,
            direction: direction.to_array(),
            color: [1.; 3],
            intensity,
            ambient_intensity,
            attenuation: [1., 0., 0.],
            ..Default::default()
        })
    }
}
pub struct Rendered {
    pub target: u64,
    /// The runtime asks for the image in this tick.
    pub due: bool,
    pub size: [u32; 2],
    pub channels: u32,
    pub layer: Layer,
}
pub struct Cube {
    pub target: u64,
    /// The runtime asks for the image in this tick.
    pub due: bool,
    pub side: u32,
    pub origin: Vec3,
    pub users: Vec<u32>,
}
pub struct Scene {
    pub session: Rc<Session>,
    /// Ordered by ID. Draw in the order of [`Item::rank`].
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
        let views: Vec<_> = views
            .iter()
            .map(|world_to_clip| x3d_view {
                struct_size: size_of::<x3d_view>() as _,
                clip_depth: X3D_CLIP_ZERO_TO_ONE,
                world_to_clip: world_to_clip.to_cols_array(),
                width: w,
                height: h,
                ..Default::default()
            })
            .collect();
        let mut masks = Vec::new();
        loop {
            let count = out(|count| unsafe {
                x3d_session_visible_items(
                    self.raw,
                    views.as_ptr(),
                    views.len() as _,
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
        Self::load_with_input(path, w, h, 0)
    }

    pub fn load_with_input(
        path: &Path,
        w: u32,
        h: u32,
        interaction: x3d_interaction,
    ) -> Result<Rc<Self>> {
        unsafe {
            let doc = Document::parse(
                path,
                LoadOptions {
                    allow_script_resources: true,
                    ..Default::default()
                },
            )?;
            let options = x3d_session_options {
                interaction,
                scripts: has_feature(X3D_FEATURE_SCRIPT_ENGINE)?.into(),
                ..Default::default()
            };
            doc.start([w, h], options)
        }
    }
}

/// Parsed candidate. Inspect it with the C ABI before consuming it or dropping it.
pub struct Document {
    raw: Owned<x3d_doc>,
    resources: Box<Resources>,
    url: CString,
    cancel: *const x3d_cancel,
    fit: bool,
}

impl Document {
    /// # Safety
    /// A non-null cancel token must remain live through the document and
    /// the last reference to the session started from it.
    pub unsafe fn parse(path: &Path, options: LoadOptions<'_>) -> Result<Self> {
        let path = fs::canonicalize(path)?;
        let directory = path
            .parent()
            .ok_or_else(|| anyhow::anyhow!("expected a scene file"))?
            .to_owned();
        let root = fs::canonicalize(options.root.unwrap_or(&directory))?;
        ensure!(
            root.is_dir() && path.starts_with(&root),
            "scene outside content root"
        );
        let mut bytes = read_file(&path)?;
        if let Some(adapt) = &options.adapt {
            bytes = adapt(&path.to_string_lossy(), bytes)?;
        }
        let base = CString::new(directory.as_os_str().as_encoded_bytes())?;
        let url = CString::new(path.as_os_str().as_encoded_bytes())?;
        let fit = !bytes
            .split(|c| !c.is_ascii_alphanumeric() && *c != b'_')
            .any(|s| s == b"LayerSet");
        let resources = Box::new(Resources {
            root,
            directory,
            strict_urls: options.strict_urls,
            allow_script_resources: options.allow_script_resources,
            adapt: options.adapt,
        });
        unsafe {
            ensure!(
                x3d_abi_version() == X3D_C_API_VERSION,
                "C ABI version mismatch"
            );
            let load = x3d_load_options {
                struct_size: size_of::<x3d_load_options>() as _,
                encoding: X3D_ENCODING_AUTO,
                base_dir: base.as_ptr(),
                resource_handler: Some(resource),
                resource_user: ptr::from_ref(&*resources).cast_mut().cast(),
                cancel: options.cancel,
                extensions: options.extensions.into(),
                ..Default::default()
            };
            let doc = out(|p| x3d_doc_load_memory(bytes.as_ptr(), bytes.len(), &load, p))?;
            Ok(Self {
                raw: Owned(doc, x3d_doc_free),
                resources,
                url,
                cancel: options.cancel,
                fit,
            })
        }
    }

    pub fn as_ptr(&self) -> *const x3d_doc {
        self.raw.0
    }

    /// Start once, preserving the load resolver and cancel token. A null
    /// world URL, glyph callback or shader check selects the file URL, the
    /// built-in glyphs or naga.
    ///
    /// # Safety
    /// Follow the C ABI lifetime and callback contracts for all pointers in
    /// options. Callback state must outlive the last session reference.
    pub unsafe fn start(
        mut self,
        [w, h]: [u32; 2],
        mut options: x3d_session_options,
    ) -> Result<Rc<Session>> {
        options.struct_size = size_of::<x3d_session_options>() as _;
        options.resource_handler = Some(resource);
        options.resource_user = ptr::from_ref(&*self.resources).cast_mut().cast();
        options.cancel = self.cancel;
        if options.world_url.is_null() {
            options.world_url = self.url.as_ptr();
        }
        if options.glyph_handler.is_none() {
            options.glyph_handler = Some(glyph);
        }
        if options.shader_validator.is_none() {
            options.shader_validator = Some(crate::program::validate);
        }
        if options.shader_stage_compiler.is_none() {
            options.shader_stage_compiler = Some(crate::program::validate_stage);
        }
        unsafe {
            let this = Session {
                raw: out(|p| x3d_session_create(&mut self.raw.0, &options, p))?,
                resources: self.resources,
                fit: Cell::new(self.fit),
                splat_lod: Cell::default(),
            };
            check(x3d_session_set_surface(this.raw, w, h, 1.))?;
            Ok(Rc::new(this))
        }
    }
}

impl Session {
    pub fn layer_camera(&self, index: usize) -> Result<x3d_camera_data> {
        sized(|p, n| unsafe { x3d_session_layer_camera(self.raw, index, p, n) })
    }
    /// Index of the layer that takes the host cameras.
    pub fn active_layer(&self) -> Result<usize> {
        for i in 0..unsafe { out(|p| x3d_session_layer_count(self.raw, p))? } {
            if sized(|p, n| unsafe { x3d_session_layer_at(self.raw, i, p, n) })?.active != 0 {
                return Ok(i);
            }
        }
        anyhow::bail!("the scene has no active layer")
    }
    pub fn read_item(&self, g: &Gpu, id: u32) -> Result<Option<Item>> {
        let s = self.raw;
        unsafe {
            let info = sized(|p, n| x3d_session_item_info(s, id, p, n))?;
            if info.role != X3D_ITEM_VISUAL {
                return Ok(None);
            }
            let mut matrix = [0.; 16];
            check(x3d_session_item_transform(s, id, matrix.as_mut_ptr()))?;
            let model = Mat4::from_cols_array(&matrix);
            let lights = indices(|p, n, c| x3d_session_item_lights(s, id, p, n, c))?;
            let (mut lo, mut hi) = if info.bounds.empty != 0 {
                (Vec3::INFINITY, Vec3::NEG_INFINITY)
            } else {
                (info.bounds.min.into(), info.bounds.max.into())
            };
            let (content, center) = match info.kind {
                X3D_ITEM_VOLUME => {
                    let vol = Volume::read(g, self, id)?;
                    let half = Vec3::from(vol.dims) * 0.5;
                    (lo, hi) = (-half, half);
                    (Content::Volume(Box::new(vol)), Vec3::ZERO)
                }
                X3D_ITEM_SPLATS => {
                    let splats = Splats::read(self, id)?;
                    let center = mean(splats.positions().iter().map(|&p| p.into()));
                    (Content::Splats(splats), center)
                }
                X3D_ITEM_MESH | X3D_ITEM_PARTICLES => {
                    let mesh = Mesh::read(g, self, id, None)?;
                    let mat = Material::read(g, self, id, &mesh, info.kind == X3D_ITEM_PARTICLES)?;
                    if info.kind == X3D_ITEM_PARTICLES {
                        // Like sceneWorldBounds: a fitted camera frames the
                        // template, not the live particles.
                        (lo, hi) = mesh.bounds;
                    }
                    let center = mean(mesh.vertices.iter().map(|v| Vec3::from_slice(v)));
                    (Content::Surface(Box::new((mesh, mat))), center)
                }
                _ => return Ok(None),
            };
            Ok(Some(Item {
                id,
                rank: 0,
                info,
                model,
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
        g.splats.borrow_mut().begin_frame();
        unsafe {
            check(x3d_session_tick(s, time))?;
            let delta = Owned(
                out(|p| {
                    let view = if indexed { 0 } else { X3D_VIEW_NONE };
                    x3d_session_snapshot(s, view, p)
                })?,
                x3d_delta_free,
            );
            self.snapshot(g, &delta)
        }
    }

    /// Set every item's rank from the current extraction. Items are ordered by ID.
    pub(crate) fn rank(&self, items: &mut [Item]) -> Result<()> {
        let order = indices(|p, n, c| unsafe { x3d_session_item_order(self.raw, p, n, c) })?;
        for (rank, id) in order.into_iter().enumerate() {
            if let Ok(i) = items.binary_search_by_key(&id, |it| it.id) {
                items[i].rank = rank as u32;
            }
        }
        Ok(())
    }

    /// Import the current full extraction on one device, without ticking or
    /// consuming the session feed. Share the same snapshot across devices.
    pub fn snapshot(self: &Rc<Self>, g: &Gpu, delta: &Owned<x3d_delta>) -> Result<Scene> {
        let s = self.raw;
        unsafe {
            let changes = sized(|p, n| x3d_delta_view(delta.0, p, n))?;
            ensure!(changes.truncated == 0, "truncated snapshot");
            let ids = changes.added;
            let mut items = Vec::new();
            for &id in slice(delta, ids.data, ids.count) {
                if let Some(item) = self.read_item(g, id)? {
                    items.push(item);
                }
            }
            items.sort_unstable_by_key(|it| it.id);
            self.rank(&mut items)?;
            let lights = Lights::read(g, self, &mut items)?;
            let fogs = self.local_fogs()?;
            let mut fit = self.fit.get();
            if fit {
                for i in 0..out(|p| x3d_session_viewpoint_count(s, p))? {
                    fit &= sized(|p, n| x3d_session_viewpoint_at(s, i, p, n))?.bound == 0;
                }
            }
            let mut layers = Vec::new();
            for i in 0..out(|p| x3d_session_layer_count(s, p))? {
                let data = sized(|p, n| x3d_session_layer_at(s, i, p, n))?;
                let e = Owned(
                    out(|p| x3d_session_layer_environment(s, i, p))?,
                    x3d_environment_free,
                );
                layers.push(Layer {
                    lighting: Headlight::Scene,
                    data,
                    camera: self.layer_camera(i)?,
                    env: Environment::read(g, self, e, false)?,
                });
            }
            let (rendered, cubes, has_captures) = self.captures(g, &Requests::new())?;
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

    pub(crate) fn local_fogs(&self) -> Result<Vec<x3d_local_fog_data>> {
        let s = self.raw;
        unsafe {
            (0..out(|p| x3d_session_local_fog_count(s, p))?)
                .map(|i| sized(|p, n| x3d_session_local_fog_at(s, i, p, n)))
                .collect()
        }
    }

    // The passes that are due, or that `pending` still waits for. Capture
    // cameras, origins and render flags belong to the last extraction.
    pub(crate) fn captures(
        &self,
        g: &Gpu,
        pending: &Requests,
    ) -> Result<(Vec<Rendered>, Vec<Cube>, bool)> {
        let s = self.raw;
        unsafe {
            let mut rendered = Vec::new();
            let count = out(|p| x3d_session_rendered_texture_count(s, p))?;
            for i in 0..count {
                let t = sized(|p, n| x3d_session_rendered_texture_at(s, i, p, n))?;
                if t.render == 0 && !pending.contains(&t.target) {
                    continue;
                }
                let e = Owned(
                    out(|p| x3d_session_rendered_texture_environment(s, i, p))?,
                    x3d_environment_free,
                );
                let camera = sized(|p, n| x3d_session_rendered_texture_camera(s, i, p, n))?;
                let data = x3d_layer_data {
                    headlight: t.headlight,
                    ..Default::default()
                };
                rendered.push(Rendered {
                    target: t.target,
                    due: t.render != 0,
                    size: [t.width, t.height].map(|x| x.clamp(1, 4096)),
                    channels: if t.depth_map != 0 { 0 } else { t.color_depth },
                    layer: Layer {
                        lighting: Headlight::Scene,
                        data,
                        camera,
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
                let t = sized(|p, n| x3d_generated_cube_maps_at(maps.0, i, p, n))?;
                if t.render == 0 && !pending.contains(&t.target) {
                    continue;
                }
                let users = indices(|p, n, c| x3d_generated_cube_maps_users(maps.0, i, p, n, c))?;
                cubes.push(Cube {
                    target: t.target,
                    due: t.render != 0,
                    side: t.size.clamp(1, 4096),
                    origin: t.origin.into(),
                    users,
                });
            }
            Ok((rendered, cubes, count != 0 || maps_count != 0))
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::cell::RefCell;

    #[test]
    fn content_root_and_script_policy() -> Result<()> {
        let path = Path::new("tests/host.x3d");
        let options = LoadOptions {
            root: Some(Path::new(".")),
            strict_urls: true,
            ..Default::default()
        };
        let doc = unsafe { Document::parse(path, options)? };
        let r = &doc.resources;
        let read = |url| r.read(Path::new(""), url);
        assert!(read("swap-box.x3d#Box").is_some());
        assert!(read("../Cargo.toml").is_some());
        assert!(read("../../web/gen_bindings.py").is_none());
        assert_eq!(read("data:,a%20b").unwrap(), b"a b");
        for url in ["host.x3d?x", "x:y", "x%2ey", "x\\y", "//host.x3d"] {
            assert!(read(url).is_none());
        }
        let default = Session::load(path, 64, 32)?;
        assert!(
            default
                .resources
                .read(Path::new(""), "../Cargo.toml")
                .is_none()
        );
        let options = LoadOptions {
            root: Some(Path::new("src")),
            ..Default::default()
        };
        assert!(unsafe { Document::parse(path, options) }.is_err());
        Ok(())
    }

    #[test]
    fn inline_and_external_scripts_are_independent() -> Result<()> {
        let path = Path::new("../web/web/worlds/scripts.x3d");
        unsafe {
            for (scripts, external) in [(false, true), (true, false), (true, true)] {
                let doc = Document::parse(
                    path,
                    LoadOptions {
                        allow_script_resources: external,
                        ..Default::default()
                    },
                )?;
                let session = doc.start(
                    [64, 32],
                    x3d_session_options {
                        scripts: scripts.into(),
                        ..Default::default()
                    },
                );
                if scripts && !has_feature(X3D_FEATURE_SCRIPT_ENGINE)? {
                    assert!(session.is_err());
                    continue;
                }
                let s = session?;
                check(x3d_session_tick(s.raw, 0.))?;
                check(x3d_session_tick(s.raw, 1.))?;
                let read = |name: &CStr, field: &CStr| -> Result<[f32; 3]> {
                    let node = out(|p| x3d_session_find_def(s.raw, name.as_ptr(), p))?;
                    let value = Owned(
                        out(|p| x3d_session_get_field(s.raw, node, field.as_ptr(), p))?,
                        x3d_field_value_free,
                    );
                    let v = out(|p| x3d_field_value_view(value.0, p))?;
                    assert!(matches!(v.type_, X3D_SFCOLOR | X3D_SFVEC3F) && v.count == 1);
                    Ok(*v.data.cast::<[f32; 3]>())
                };
                assert_eq!(
                    read(c"HubMat", c"diffuseColor")? != [0.8, 0.3, 0.2],
                    scripts
                );
                assert_eq!(
                    read(c"MoonA", c"translation")? != [0.; 3],
                    scripts && external
                );
            }
        }
        Ok(())
    }

    #[test]
    fn adapts_every_document() -> Result<()> {
        let seen = Rc::new(RefCell::new(Vec::new()));
        let load = |refuse: &'static str| -> Result<Rc<Session>> {
            let seen = seen.clone();
            seen.borrow_mut().clear();
            let adapt = move |url: &str, bytes: Vec<u8>| {
                let name = url.rsplit('/').next().unwrap().to_owned();
                seen.borrow_mut().push(name.clone());
                ensure!(name != refuse, "refused");
                Ok(String::from_utf8(bytes)?
                    .replace("<Scene>", "<Scene><Group DEF='Added'/>")
                    .into_bytes())
            };
            let options = LoadOptions {
                adapt: Some(Box::new(adapt)),
                ..Default::default()
            };
            unsafe {
                let session = Document::parse(Path::new("tests/swap.x3d"), options)?
                    .start([64, 32], Default::default())?;
                check(x3d_session_tick(session.raw, 0.))?;
                out(|p| x3d_session_find_def(session.raw, c"Added".as_ptr(), p))?;
                Ok(session)
            }
        };
        let bounds = |s: &Session| out(|p| unsafe { x3d_session_visible_bounds(s.raw, p) });
        let all = load("")?;
        assert_eq!(seen.borrow()[0], "swap.x3d");
        assert!(seen.borrow().iter().any(|name| name == "swap-box.x3d"));
        assert_eq!(bounds(&all)?.min[0], -1.);
        // A refused Inline is a failed load, not a failed scene: the cone stays.
        assert_eq!(bounds(&*load("swap-box.x3d")?)?.min[0], 0.5);
        assert!(load("swap.x3d").is_err());
        Ok(())
    }

    #[test]
    fn extensions_take_room_frames() -> Result<()> {
        unsafe {
            let parse = |extensions| {
                Document::parse(
                    Path::new("tests/swap-box.x3d"),
                    LoadOptions {
                        extensions,
                        ..Default::default()
                    },
                )
            };
            if !has_feature(X3D_FEATURE_EXTENSIONS)? {
                assert!(parse(true).is_err());
                return Ok(());
            }
            let head = x3d_room_device {
                struct_size: size_of::<x3d_room_device>() as _,
                name: c"HEAD".as_ptr(),
                valid: 1,
                ..Default::default()
            };
            let frame = x3d_room_frame {
                struct_size: size_of::<x3d_room_frame>() as _,
                valid: 1,
                room_from_world: Mat4::IDENTITY.to_cols_array(),
                devices: &head,
                device_count: 1,
            };
            for extensions in [false, true] {
                let s = parse(extensions)?.start([64, 32], Default::default())?;
                assert_eq!(
                    x3d_session_submit_room_frame(s.raw, &frame) == X3D_OK as x3d_status,
                    extensions
                );
            }
        }
        Ok(())
    }

    #[test]
    fn parse_and_check_anchor_before_start() -> Result<()> {
        struct Candidate {
            source: *mut x3d_session,
            doc: *const x3d_doc,
            status: Option<x3d_status>,
        }
        unsafe extern "C" fn accept(
            user: *mut c_void,
            _: *const x3d_anchor_activation,
            _: usize,
        ) -> u32 {
            let state = unsafe { &mut *user.cast::<Candidate>() };
            state.status = Some(unsafe { x3d_session_check_anchor_world(state.source, state.doc) });
            X3D_RESOURCE_READY
        }
        unsafe {
            let cancel = Owned(out(|p| x3d_cancel_create(p))?, x3d_cancel_free);
            let parse = || {
                Document::parse(
                    Path::new("tests/swap-box.x3d"),
                    LoadOptions {
                        cancel: cancel.0,
                        ..Default::default()
                    },
                )
            };
            x3d_cancel_request(cancel.0);
            assert!(parse().is_err());
            x3d_cancel_reset(cancel.0);
            let next = parse()?;
            let mut state = Candidate {
                source: ptr::null_mut(),
                doc: next.as_ptr(),
                status: None,
            };
            let current = Document::parse(Path::new("tests/host.x3d"), Default::default())?;
            let source = current.start(
                [64, 32],
                x3d_session_options {
                    interaction: X3D_INTERACTION_ALL,
                    anchor_handler: Some(accept),
                    anchor_user: ptr::from_mut(&mut state).cast(),
                    ..Default::default()
                },
            )?;
            state.source = source.raw;
            check(x3d_session_tick(source.raw, 0.))?;
            for (t, button) in [(0.1, 1), (0.2, 0)] {
                let pointer = x3d_pointer {
                    struct_size: size_of::<x3d_pointer>() as _,
                    ray_origin: [0., 0., 5.],
                    ray_direction: [0., 0., -1.],
                    present: 1,
                    button,
                    ..Default::default()
                };
                check(x3d_session_set_pointer(source.raw, &pointer))?;
                check(x3d_session_tick(source.raw, t))?;
            }
            assert_eq!(state.status, Some(0));
            drop(source);
            let started = next.start([64, 32], Default::default())?;
            x3d_cancel_request(cancel.0);
            assert_eq!(
                x3d_session_tick(started.raw, 0.),
                X3D_ERR_CANCELLED as x3d_status
            );
        }
        Ok(())
    }
}
