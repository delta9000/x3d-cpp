// All session calls run on the loading thread. Feed views borrow their
// enclosing C handle. Copy their slices or upload them before dropping it.
use crate::{
    decoding::{Decoder, Job},
    ffi::*,
    gpu::Gpu,
    lighting::{Environment, Lights},
    material::{Material, Requests},
    mesh::Mesh,
    movies::Movies,
    options::Textures,
    splats::{Lod, Splats},
    volume::Volume,
};
use anyhow::{Context, Result, ensure};
use glam::{Mat4, Vec3};
use std::{
    cell::{Cell, RefCell},
    collections::BTreeMap,
    ffi::c_void,
    fs,
    io::Read,
    path::{Path, PathBuf},
    ptr,
    rc::Rc,
    sync::Arc,
};

pub fn check(s: x3d_status) -> Result<()> {
    Ok(x3d::check(s)?)
}
pub fn out<T: Default>(call: impl FnOnce(*mut T) -> x3d_status) -> Result<T> {
    Ok(x3d::out(call)?)
}
/// Reads a struct whose size the call takes after the pointer.
pub fn sized<T: Default>(call: impl FnOnce(*mut T, usize) -> x3d_status) -> Result<T> {
    Ok(x3d::sized(call)?)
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
    // Each 8-texel glyph is in the middle of a 16-texel cell.
    m.u0 = (cp % 16) as f32 / 16. + 1. / 64.;
    m.u1 = m.u0 + 1. / 32.;
    m.v0 = (7 - cp / 16) as f32 / 8. + 1. / 32.;
    m.v1 = m.v0 + 1. / 16.;
    X3D_GLYPH_READY
}
/// Draws Text with the renderer's built-in glyphs and checks author shader
/// programs with naga. Call it on the options of a session made for
/// [`Session::attach`].
pub fn use_builtins(options: &mut x3d_session_options) {
    options.glyph_handler = Some(glyph);
    options.shader_validator = Some(crate::program::validate);
    options.shader_stage_compiler = Some(crate::program::validate_stage);
}

/// The image and movie files a world names, for the renderer to decode. Movies
/// are read on threads of their own.
pub trait Assets: Send + Sync {
    /// `url` is as the world wrote it, relative to `base`. `refresh` is 0, or
    /// larger for each later autoRefresh of the texture that names it.
    fn read(&self, base: &str, url: &str, refresh: u64) -> Asset;
}
pub enum Asset {
    Ready(Vec<u8>),
    /// Still fetching. The renderer draws without the image and
    /// [`Session::awaits_images`] turns true. It asks for a movie again by itself.
    Pending,
    /// The bytes from before a refresh, to show until the new ones arrive.
    /// [`Session::awaits_images`] turns true.
    Old(Vec<u8>),
    Failed,
}

/// Rewrites the bytes of one document before it is parsed. See [`LoadOptions::adapt`].
pub type Adapt = Box<dyn Fn(&str, Vec<u8>) -> Result<Vec<u8>> + Send + Sync>;

// A session can request Inline, EXTERNPROTO, glTF and Script bytes while
// loading or ticking.
#[derive(Default)]
pub struct LoadOptions<'a> {
    /// Defaults to the document directory. Relative URLs always start there.
    pub root: Option<&'a Path>,
    pub strict_urls: bool,
    pub allow_script_resources: bool,
    pub cancel: Option<x3d::Cancel>,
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
impl Assets for Resources {
    fn read(&self, base: &str, url: &str, _: u64) -> Asset {
        Resources::read(self, Path::new(base), url).map_or(Asset::Failed, Asset::Ready)
    }
}
impl Resources {
    fn resolve(&self, url: &str, kind: x3d::ResourceKind) -> x3d::Answer {
        use x3d::{Answer, ResourceKind::*};
        if kind == Script && !self.allow_script_resources {
            return Answer::Failed;
        }
        let Some(bytes) = Resources::read(self, Path::new(""), url) else {
            return Answer::Failed;
        };
        match &self.adapt {
            Some(adapt) if matches!(kind, Inline | ExternProto) => match adapt(url, bytes) {
                Ok(bytes) => Answer::ready(bytes),
                Err(error) => {
                    eprintln!("{url}: {error:#}");
                    Answer::Failed
                }
            },
            _ => Answer::ready(bytes),
        }
    }
}
fn mean(points: impl ExactSizeIterator<Item = Vec3>) -> Vec3 {
    let n = points.len().max(1) as f32;
    points.fold(Vec3::ZERO, |sum, p| sum + p) / n
}
/// A running world and how to draw it.
/// What the material of a shape waits for.
#[derive(Default)]
struct Wait {
    // A file that has not arrived.
    asset: bool,
    jobs: Vec<Arc<Job>>,
}

pub struct Session {
    /// `world`'s handle, for the render feed.
    pub raw: *mut x3d_session,
    pub world: RefCell<x3d::Session>,
    assets: Arc<dyn Assets>,
    // Something other than a shape's material waits for an image.
    awaits_images: Cell<bool>,
    waiting: RefCell<BTreeMap<u32, Wait>>,
    recheck: Cell<bool>,
    pub(crate) decoder: Decoder,
    pub(crate) movies: Movies,
    problems: RefCell<Vec<String>>,
    old_image: Cell<bool>,
    pub fit: Cell<bool>,
    /// Draw every layer through the camera the world gives it, in each of its
    /// viewports' shape. Eyes then give only the size of the image.
    pub own_cameras: Cell<bool>,
    /// Draw Gaussian splats with a level of detail. None draws every splat.
    pub splat_lod: Cell<Option<Lod>>,
    /// Draw triangles with one normal each. Read as items are drawn or kept.
    pub(crate) flat: Cell<bool>,
    /// Read with each material.
    pub(crate) textures: Cell<Textures>,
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
    /// The last delta left the picture as it was.
    pub(crate) still: bool,
    /// Another number after each change but that of a camera. No two scenes share one.
    pub(crate) revision: u64,
    /// [`Movies::epoch`] when the scene was read.
    pub(crate) movies: u64,
}
pub(crate) fn revision() -> u64 {
    static NEXT: std::sync::atomic::AtomicU64 = std::sync::atomic::AtomicU64::new(0);
    NEXT.fetch_add(1, std::sync::atomic::Ordering::Relaxed)
}
/// The first ID of the items that show bounding boxes, above the session's own.
pub(crate) const BOXES: u32 = 1 << 31;
const CORNERS: [Vec3; 8] = [
    Vec3::new(-1., -1., -1.),
    Vec3::new(1., -1., -1.),
    Vec3::new(-1., 1., -1.),
    Vec3::new(1., 1., -1.),
    Vec3::new(-1., -1., 1.),
    Vec3::new(1., -1., 1.),
    Vec3::new(-1., 1., 1.),
    Vec3::new(1., 1., 1.),
];
const EDGES: [u32; 24] = [
    0, 1, 2, 3, 4, 5, 6, 7, 0, 2, 1, 3, 4, 6, 5, 7, 0, 4, 1, 5, 2, 6, 3, 7,
];
/// A box to display. The model places a box of side 1.
pub(crate) struct Bounds {
    pub layer: i32,
    pub target: u64,
    pub model: Mat4,
}
/// The views that see an item, from [`Session::visibility`]. Boxes are not
/// among its items and always count as seen.
pub(crate) fn seen(masks: &[u16], id: u32) -> u16 {
    if id >= BOXES {
        return u16::MAX;
    }
    masks.get(id as usize).copied().unwrap_or(0)
}
impl Session {
    /// Everything there is to draw, whatever the last delta held.
    pub(crate) fn full(&self) -> Result<Owned<x3d_delta>> {
        let delta = out(|p| unsafe { x3d_session_snapshot(self.raw, X3D_VIEW_NONE, p) })?;
        Ok(Owned(delta, x3d_delta_free))
    }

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

    /// Draws a world the host loaded itself.
    pub fn attach(world: x3d::Session, assets: Arc<dyn Assets>) -> Rc<Self> {
        Rc::new(Self {
            raw: world.as_ptr(),
            world: RefCell::new(world),
            movies: Movies::new(assets.clone()),
            assets,
            problems: RefCell::default(),
            awaits_images: Cell::default(),
            waiting: RefCell::default(),
            recheck: Cell::default(),
            decoder: Decoder::default(),
            old_image: Cell::default(),
            fit: Cell::default(),
            own_cameras: Cell::default(),
            splat_lod: Cell::default(),
            flat: Cell::default(),
            textures: Cell::default(),
        })
    }

    pub(crate) fn host_camera(&self, eye: &crate::cave::Eye) -> Option<(Mat4, Mat4)> {
        (!self.own_cameras.get()).then(|| eye.camera())
    }

    pub(crate) fn asset(&self, base: &str, url: &str, refresh: u64) -> Asset {
        let asset = self.assets.read(base, url, refresh);
        if matches!(asset, Asset::Old(_) | Asset::Pending) {
            self.awaits_images.set(true);
        }
        if matches!(asset, Asset::Old(_)) {
            self.old_image.set(true);
        }
        asset
    }
    /// Whether an image read since the last call was [`Asset::Old`].
    pub(crate) fn take_old_image(&self) -> bool {
        self.old_image.take()
    }
    /// The last snapshot or delta wanted an image that has not arrived.
    /// Take a new snapshot when it has arrived, or call
    /// [`WorldView::reload_images`](crate::world_view::WorldView::reload_images).
    pub fn awaits_images(&self) -> bool {
        self.awaits_images.get() || self.waiting.borrow().values().any(|w| w.asset)
    }
    /// Decodes the images of materials on threads of their own from now on, for
    /// a session that draws on one device. A
    /// shape is drawn without its image until that is ready, and the next
    /// [`WorldView::draw`](crate::world_view::WorldView::draw) or
    /// [`cave::update`](crate::cave::update) puts it in.
    pub fn decode_in_background(&self) {
        self.decoder.background.set(true);
    }
    /// The images that are being decoded or not on every shape yet.
    pub fn decoding(&self) -> usize {
        // The first shape takes a decoded image. Others can follow frames later.
        let shapes = (self.waiting.borrow().values()).any(|w| !w.jobs.is_empty());
        self.decoder.pending().max(shapes.into())
    }
    /// Has the next update read the images that had not arrived again. False
    /// if that takes a new snapshot.
    pub(crate) fn recheck_images(&self) -> bool {
        self.recheck.set(!self.awaits_images.get());
        self.recheck.get()
    }
    // Notes what `read` waits for as the item's own.
    fn note_waits<T>(&self, id: u32, read: impl FnOnce() -> T) -> T {
        let before = self.awaits_images.take();
        let value = read();
        let asset = self.awaits_images.replace(before);
        let jobs = self.decoder.take_wanted();
        let mut waiting = self.waiting.borrow_mut();
        if asset || !jobs.is_empty() {
            waiting.insert(id, Wait { asset, jobs });
        } else {
            waiting.remove(&id);
        }
        value
    }
    pub(crate) fn stop_waiting(&self, id: u32) {
        self.waiting.borrow_mut().remove(&id);
    }
    /// The items whose files may have arrived, and those with a decoded image.
    pub(crate) fn due_images(&self) -> [Vec<u32>; 2] {
        let recheck = self.recheck.take();
        let mut due = [Vec::new(), Vec::new()];
        for (&id, wait) in self.waiting.borrow().iter() {
            if recheck && wait.asset {
                due[0].push(id);
            } else if wait.jobs.iter().any(|job| job.done()) {
                due[1].push(id);
            }
        }
        due
    }

    /// Opens the movies of the last tick and gives the world their duration and
    /// sound. Drawing does this too: call it when there is a tick and no frame.
    pub fn update_movies(&self) -> Result<()> {
        self.movies.step(&self.world, false)?;
        Ok(())
    }
    /// The movies that did not open and the shapes that were left out since
    /// the last call, and why.
    pub fn take_problems(&self) -> Vec<String> {
        let mut problems = self.movies.take_problems();
        problems.append(&mut self.problems.borrow_mut());
        problems
    }
    fn left_out(&self, what: &str, error: anyhow::Error) {
        let mut problems = self.problems.borrow_mut();
        if problems.len() < 100 {
            problems.push(format!("{what}: {error:#}"));
        }
    }

    pub fn load(path: &Path, w: u32, h: u32) -> Result<Rc<Self>> {
        Self::load_with_input(path, w, h, false)
    }

    pub fn load_with_input(path: &Path, w: u32, h: u32, interactive: bool) -> Result<Rc<Self>> {
        let options = LoadOptions {
            allow_script_resources: true,
            ..Default::default()
        };
        Document::parse(path, options)?.start(x3d::SessionOptions {
            size: [w, h],
            pixels_per_point: 1.,
            interactive,
            ..Default::default()
        })
    }
}

/// A parsed scene file. Inspect it with the C ABI before starting it.
pub struct Document {
    doc: x3d::Document,
    resources: Arc<Resources>,
    url: String,
    fit: bool,
}

impl Document {
    pub fn parse(path: &Path, options: LoadOptions<'_>) -> Result<Self> {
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
        let utf8 = |path: &Path| {
            path.to_str()
                .map(str::to_owned)
                .context("path is not UTF-8")
        };
        let (base, url) = (utf8(&directory)?, utf8(&path)?);
        let fit = !bytes
            .split(|c| !c.is_ascii_alphanumeric() && *c != b'_')
            .any(|s| s == b"LayerSet");
        let resources = Arc::new(Resources {
            root,
            directory,
            strict_urls: options.strict_urls,
            allow_script_resources: options.allow_script_resources,
            adapt: options.adapt,
        });
        let files = resources.clone();
        let doc = x3d::Document::parse(
            &bytes,
            move |r: x3d::ResourceRequest| files.resolve(r.url, r.kind),
            x3d::LoadOptions {
                base,
                cancel: options.cancel,
                extensions: options.extensions,
                ..Default::default()
            },
        )?;
        Ok(Self {
            doc,
            resources,
            url,
            fit,
        })
    }

    pub fn as_ptr(&self) -> *const x3d_doc {
        self.doc.as_ptr()
    }

    /// Start once, preserving the load resolver and cancel flag. An empty
    /// world URL selects the file's.
    pub fn start(self, options: x3d::SessionOptions) -> Result<Rc<Session>> {
        // SAFETY: nothing is changed.
        unsafe { self.start_with(options, |_| {}) }
    }

    /// As [`Document::start`], after `adjust` has changed the C options.
    ///
    /// # Safety
    /// As [`x3d::Document::start_with`].
    pub unsafe fn start_with(
        self,
        mut options: x3d::SessionOptions,
        adjust: impl FnOnce(&mut x3d_session_options),
    ) -> Result<Rc<Session>> {
        if options.url.is_empty() {
            options.url = self.url;
        }
        let world = unsafe {
            self.doc.start_with(options, |raw| {
                use_builtins(raw);
                adjust(raw);
            })?
        };
        let session = Session::attach(world, self.resources);
        session.fit.set(self.fit);
        Ok(session)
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
    /// What an item draws, if anything. One that cannot be drawn is a problem
    /// of its own and not of the world.
    pub(crate) fn item(&self, g: &Gpu, id: u32) -> Option<Item> {
        let read = self.note_waits(id, || self.read_item(g, id));
        read.unwrap_or_else(|error| {
            self.left_out("a shape is not drawn", error);
            None
        })
    }
    /// A new material, or none if it cannot be read.
    pub(crate) fn material(
        &self,
        g: &Gpu,
        id: u32,
        (mesh, old): &(Mesh, Material),
    ) -> Option<Material> {
        let read = self.note_waits(id, || Material::read(g, self, id, mesh, false, Some(old)));
        read.map_err(|error| self.left_out("a shape keeps its old material", error))
            .ok()
    }
    /// The boxes that bboxDisplay asks for (10.3.1), around their nodes and
    /// aligned with the world. Items from [`BOXES`] on draw them.
    pub(crate) fn boxes(&self) -> Result<Vec<Bounds>> {
        let count = out(|p| unsafe { x3d_session_bbox_display_count(self.raw, p) })?;
        (0..count)
            .map(|i| {
                let b = sized(|p, n| unsafe { x3d_session_bbox_display_at(self.raw, i, p, n) })?;
                let world = Mat4::from_cols_array(&b.world);
                let (center, half) = (Vec3::from(b.center), Vec3::from(b.size) * 0.5);
                let corners = CORNERS.map(|c| world.transform_point3(center + half * c));
                let lo = corners.into_iter().reduce(Vec3::min).unwrap();
                let hi = corners.into_iter().reduce(Vec3::max).unwrap();
                let (size, center) = (hi - lo, (lo + hi) * 0.5);
                Ok(Bounds {
                    layer: b.layer,
                    target: b.target,
                    model: Mat4::from_translation(center) * Mat4::from_scale(size),
                })
            })
            .collect()
    }
    fn box_item(&self, g: &Gpu, id: u32) -> Result<Option<Item>> {
        let Some(bounds) = self.boxes()?.into_iter().nth((id - BOXES) as usize) else {
            return Ok(None);
        };
        let mut info = x3d_item_info {
            kind: X3D_ITEM_KIND_MESH,
            role: X3D_ITEM_ROLE_VISUAL,
            layer: bounds.layer,
            render_target: bounds.target,
            viewport: [0., 1., 0., 1.],
            local_fog: -1,
            ..Default::default()
        };
        for i in 0..out(|p| unsafe { x3d_session_layer_count(self.raw, p) })? {
            let layer = sized(|p, n| unsafe { x3d_session_layer_at(self.raw, i, p, n) })?;
            if bounds.target == 0 && layer.ordinal == bounds.layer {
                info.viewport = layer.viewport;
            }
        }
        info.clip = info.viewport;
        let half = Vec3::splat(0.5);
        Ok(Some(Item {
            id,
            rank: id, // after every item of the session
            info,
            model: bounds.model,
            lo: -half,
            hi: half,
            center: Vec3::ZERO,
            lights: Vec::new(),
            light_start: 0,
            env_range: [0; 2],
            projectors: 0,
            content: Content::Surface(Box::new((
                Mesh::lines(g, &CORNERS.map(|c| c * 0.5), &EDGES),
                Material::white(),
            ))),
        }))
    }
    fn read_item(&self, g: &Gpu, id: u32) -> Result<Option<Item>> {
        if id >= BOXES {
            return self.box_item(g, id);
        }
        let s = self.raw;
        unsafe {
            let info = sized(|p, n| x3d_session_item_info(s, id, p, n))?;
            if info.role != X3D_ITEM_ROLE_VISUAL {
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
                X3D_ITEM_KIND_VOLUME => {
                    let vol = Volume::read(g, self, id)?;
                    let half = Vec3::from(vol.dims) * 0.5;
                    (lo, hi) = (-half, half);
                    (Content::Volume(Box::new(vol)), Vec3::ZERO)
                }
                X3D_ITEM_KIND_SPLATS => {
                    let splats = Splats::read(self, id)?;
                    let center = mean(splats.positions().iter().map(|&p| p.into()));
                    (Content::Splats(splats), center)
                }
                X3D_ITEM_KIND_MESH | X3D_ITEM_KIND_PARTICLES => {
                    let mesh = Mesh::read(g, self, id, None)?;
                    let mat = Material::read(
                        g,
                        self,
                        id,
                        &mesh,
                        info.kind == X3D_ITEM_KIND_PARTICLES,
                        None,
                    )?;
                    if info.kind == X3D_ITEM_KIND_PARTICLES {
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
            if self.movies.settle(&self.world)? {
                check(x3d_session_tick(s, time))?;
                self.movies.settle(&self.world)?;
            }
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
        self.awaits_images.set(false);
        self.recheck.set(false);
        self.waiting.take();
        self.update_movies()?;
        let movies = self.movies.epoch();
        unsafe {
            let changes = sized(|p, n| x3d_delta_view(delta.0, p, n))?;
            ensure!(changes.truncated == 0, "truncated snapshot");
            let ids = changes.added;
            let _pending_frames = crate::mesh::FrameRanges::prepare(
                g,
                self,
                slice(delta, ids.data, ids.count).iter().copied(),
            )?;
            let mut items = Vec::new();
            for &id in slice(delta, ids.data, ids.count) {
                if let Some(item) = self.item(g, id) {
                    items.push(item);
                }
            }
            for i in 0..self.boxes()?.len() {
                items.extend(self.item(g, BOXES + i as u32));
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
            self.decoder.sweep();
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
                still: false,
                revision: revision(),
                movies,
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
    use std::{ffi::CStr, sync::Mutex};

    #[test]
    fn content_root_and_script_policy() -> Result<()> {
        let path = Path::new("tests/host.x3d");
        let options = LoadOptions {
            root: Some(Path::new(".")),
            strict_urls: true,
            ..Default::default()
        };
        let doc = Document::parse(path, options)?;
        let r = &doc.resources;
        let read = |url| Resources::read(r, Path::new(""), url);
        assert!(read("swap-box.x3d#Box").is_some());
        assert!(read("../Cargo.toml").is_some());
        assert!(read("../../web/gen_bindings.py").is_none());
        assert_eq!(read("data:,a%20b").unwrap(), b"a b");
        for url in ["host.x3d?x", "x:y", "x%2ey", "x\\y", "//host.x3d"] {
            assert!(read(url).is_none());
        }
        let default = Session::load(path, 64, 32)?;
        assert!(matches!(
            default.asset("", "../Cargo.toml", 0),
            Asset::Failed
        ));
        let options = LoadOptions {
            root: Some(Path::new("src")),
            ..Default::default()
        };
        assert!(Document::parse(path, options).is_err());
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
                let session = doc.start(x3d::SessionOptions {
                    scripts,
                    ..Default::default()
                });
                if scripts && !x3d::has_feature(X3D_FEATURE_SCRIPT_ENGINE) {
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
        let seen = Arc::new(Mutex::new(Vec::new()));
        let load = |refuse: &'static str| -> Result<Rc<Session>> {
            let seen = seen.clone();
            seen.lock().unwrap().clear();
            let adapt = move |url: &str, bytes: Vec<u8>| {
                let name = url.rsplit('/').next().unwrap().to_owned();
                seen.lock().unwrap().push(name.clone());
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
                    .start(Default::default())?;
                check(x3d_session_tick(session.raw, 0.))?;
                out(|p| x3d_session_find_def(session.raw, c"Added".as_ptr(), p))?;
                Ok(session)
            }
        };
        let bounds = |s: &Session| out(|p| unsafe { x3d_session_visible_bounds(s.raw, p) });
        let all = load("")?;
        assert_eq!(seen.lock().unwrap()[0], "swap.x3d");
        assert!(
            seen.lock()
                .unwrap()
                .iter()
                .any(|name| name == "swap-box.x3d")
        );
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
            if !x3d::has_feature(X3D_FEATURE_EXTENSIONS) {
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
                let s = parse(extensions)?.start(Default::default())?;
                assert_eq!(
                    x3d_session_submit_room_frame(s.raw, &frame) == X3D_OK,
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
            X3D_RESOURCE_STATUS_READY
        }
        unsafe {
            let cancel = x3d::Cancel::new()?;
            let parse = || {
                Document::parse(
                    Path::new("tests/swap-box.x3d"),
                    LoadOptions {
                        cancel: Some(cancel.clone()),
                        ..Default::default()
                    },
                )
            };
            cancel.request();
            assert!(parse().is_err());
            cancel.reset();
            let next = parse()?;
            let mut state = Candidate {
                source: ptr::null_mut(),
                doc: next.as_ptr(),
                status: None,
            };
            let current = Document::parse(Path::new("tests/host.x3d"), Default::default())?;
            let source = current.start_with(Default::default(), |options| {
                options.anchor_handler = Some(accept);
                options.anchor_user = ptr::from_mut(&mut state).cast();
            })?;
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
            let started = next.start(Default::default())?;
            cancel.request();
            assert_eq!(x3d_session_tick(started.raw, 0.), X3D_ERR_CANCELLED);
        }
        Ok(())
    }
}
