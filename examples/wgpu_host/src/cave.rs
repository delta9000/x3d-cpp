//! Shared room feed, retained drawing and the twelve-view Linux benchmark.
pub(crate) mod cache;
#[cfg(test)]
mod host;
use crate::{
    camera::inverse,
    feed::*,
    ffi::*,
    gpu::{COLOR, Gpu},
    material::Captures,
};
use anyhow::{Result, ensure};
pub use cache::Cache;
pub use cache::Mode;
#[cfg(test)]
pub(crate) use cache::live_error;
use glam::{Mat4, Vec3};
use std::{
    collections::{BTreeSet, HashMap},
    path::Path,
    sync::Arc,
    time::{Duration, Instant},
};

#[derive(Clone, Copy, Default)]
pub struct Times {
    pub groups: f64,
    pub visible: f64,
    pub submit: f64,
    pub prepared: usize,
    pub drawn: usize,
    pub pipelines: usize,
    pub bindings: usize,
    pub calls: usize,
}

/// The time this thread has run, in milliseconds. Windows does not count it.
pub fn cpu() -> f64 {
    #[cfg(unix)]
    unsafe {
        let mut ts = std::mem::zeroed();
        assert_eq!(
            libc::clock_gettime(libc::CLOCK_THREAD_CPUTIME_ID, &mut ts),
            0
        );
        ts.tv_sec as f64 * 1000. + ts.tv_nsec as f64 / 1e6
    }
    #[cfg(not(unix))]
    0.
}

pub const SIDE: u32 = 1024;

// Match tools/cave_bench.cpp. Align a cube diagonal with the grid normal
// so even a planar grid crosses every wall. Only deep6x5 lies in XY.
fn bench_room(path: &Path, authored: Mat4) -> Mat4 {
    use std::f32::consts::{FRAC_PI_2, FRAC_PI_4};
    let name = path.file_stem().and_then(|s| s.to_str());
    let center = match name {
        Some("city100") => [99., 1.5, -99.],
        Some("cad300") => [119., 0., -79.],
        Some("animated50" | "b10") => [49., 1., -49.],
        Some("lodfield60") => [88.5, 0.5, -88.5],
        Some("deep6x5") => [1.5, 1.5, 0.],
        Some("inline80") => [67.5, 1.5, -52.5],
        _ => return authored,
    };
    let mut room = Mat4::from_translation(center.into());
    if name == Some("deep6x5") {
        room *= Mat4::from_rotation_x(FRAC_PI_2);
    }
    room * Mat4::from_rotation_z(0.615_479_7) * Mat4::from_rotation_x(FRAC_PI_4)
}

// Track the same head for LOD and interaction in the bound viewpoint's frame.
fn track(s: &Session, view: Mat4, head: Mat4) -> Result<()> {
    let offset = (view * head).to_cols_array();
    unsafe { check(x3d_session_set_view_offset(s.raw, offset.as_ptr())) }
}

// One view of the room: off-axis camera, viewport and the eye that LOD and
// Billboard use. A room's eyes share one index space for visibility.
#[derive(Clone, Copy)]
pub struct Eye {
    pub view: Mat4,
    pub projection: Mat4,
    pub size: [u32; 2],
    pub eye: x3d_view_eye,
}
impl Eye {
    /// World-to-eye view and reverse-Z projection with depth in [0, 1].
    pub fn new(view: Mat4, projection: Mat4, size: [u32; 2]) -> Result<Self> {
        let pose = inverse(view);
        ensure!(
            pose.is_finite()
                && (projection * view).is_finite()
                && size.iter().all(|&n| n > 0 && n <= i32::MAX as u32),
            "invalid eye camera or extent"
        );
        Ok(Self {
            view,
            projection,
            size,
            eye: x3d_view_eye {
                position: pose.w_axis.truncate().to_array(),
                up: pose.y_axis.truncate().normalize().to_array(),
            },
        })
    }

    pub fn camera(&self) -> (Mat4, Mat4) {
        (self.view, self.projection)
    }
}

// tools/cave_bench.cpp, default walk=0: a tracked head that sways and yaws.
pub fn tracked(room: Mat4, t: f64) -> Mat4 {
    room * (Mat4::from_translation(Vec3::new(
        0.03 * (t * 1.7).sin() as f32 + 0.002 * (t * 97.).sin() as f32,
        0.02 * (t * 1.1).sin() as f32,
        0.002 * (t * 83.).cos() as f32,
    )) * Mat4::from_rotation_y(0.4 * (t * 0.5).sin() as f32))
}

// Two eyes per wall, 64 mm apart along the head's x axis. Each wall is
// (lower left, right, up corners) of a 2 m room. The wall cameras follow
// the eye positions only; the head's orientation is separate.
pub fn walls(room: Mat4, head: Mat4, sides: &[u32; 12]) -> Result<Vec<Eye>> {
    let walls = [
        [[-1, -1, -1], [1, -1, -1], [-1, 1, -1]],
        [[1, -1, 1], [-1, -1, 1], [1, 1, 1]],
        [[-1, -1, 1], [-1, -1, -1], [-1, 1, 1]],
        [[1, -1, -1], [1, -1, 1], [1, 1, -1]],
        [[-1, 1, -1], [1, 1, -1], [-1, 1, 1]],
        [[-1, -1, 1], [1, -1, 1], [-1, -1, -1]],
    ];
    let mut eyes = Vec::new();
    for wall in walls {
        let [ll, lr, ul] = wall.map(|p| {
            room.transform_point3(Vec3::from(p.map(|x| x as f32)))
                .to_array()
        });
        for offset in [-0.032, 0.032] {
            let position = head.transform_point3(Vec3::X * offset).to_array();
            let (mut p, mut v) = ([0.; 16], [0.; 16]);
            unsafe {
                check(x3d_off_axis_projection(
                    position.as_ptr(),
                    ll.as_ptr(),
                    lr.as_ptr(),
                    ul.as_ptr(),
                    0.05,
                    1000.,
                    1,
                    1,
                    p.as_mut_ptr(),
                    v.as_mut_ptr(),
                ))?;
            }
            eyes.push(Eye {
                view: Mat4::from_cols_array(&v),
                projection: Mat4::from_cols_array(&p),
                size: [sides[eyes.len()]; 2],
                eye: x3d_view_eye {
                    position,
                    up: [v[1], v[5], v[9]],
                },
            });
        }
    }
    Ok(eyes)
}
// Register every current eye and its pixel size before the tick.
pub fn set_views(s: &Session, eyes: &[Eye]) -> Result<()> {
    ensure!(eyes.len() <= 16, "the session accepts at most 16 eyes");
    let views: Vec<_> = eyes
        .iter()
        .map(|e| x3d_view {
            struct_size: size_of::<x3d_view>() as _,
            clip_depth: X3D_CLIP_ZERO_TO_ONE,
            world_to_clip: (e.projection * e.view).to_cols_array(),
            has_eye: 1,
            eye: e.eye,
            width: e.size[0],
            height: e.size[1],
        })
        .collect();
    unsafe {
        check(x3d_session_set_views(
            s.raw,
            views.as_ptr(),
            views.len() as _,
        ))
    }
}

// Potential visibility of the last extraction for every eye of the room,
// queried once per viewport size. Bit e % 16 of chunk e / 16 is eye e.
type ViewMasks = HashMap<(u32, u32), Vec<Vec<u16>>>;

#[derive(Clone, Default)]
pub struct Visibility {
    masks: Arc<ViewMasks>,
    casters: Arc<HashMap<usize, Vec<u16>>>,
}
impl Visibility {
    fn same_frame(&self, other: &Self) -> bool {
        Arc::ptr_eq(&self.masks, &other.masks)
    }

    /// Query once after all devices have applied the same extraction. Supply
    /// one replica and the union of the targets from every device. A cache
    /// whose first layer is not active finds what that layer shows itself.
    pub fn query<'a>(
        scene: &Scene,
        eyes: &[Eye],
        targets: impl IntoIterator<Item = &'a Target>,
    ) -> Result<Self> {
        let s = &scene.session;
        let caches: Vec<_> = targets
            .into_iter()
            .filter_map(|t| t.cache.as_ref())
            .collect();
        let sizes = caches.iter().flat_map(|c| c.sizes());
        let clips: Vec<_> = eyes.iter().map(|e| e.projection * e.view).collect();
        let mut masks = HashMap::new();
        for size in sizes {
            if let std::collections::hash_map::Entry::Vacant(entry) = masks.entry(size) {
                let mut chunks = Vec::new();
                for chunk in clips.chunks(16) {
                    chunks.push(s.visibility(chunk, size.0, size.1)?);
                }
                entry.insert(chunks);
            }
        }
        let casters = if caches.is_empty() {
            HashMap::new()
        } else {
            scene.lights.positional_masks(s)?
        };
        Ok(Self {
            masks: Arc::new(masks),
            casters: Arc::new(casters),
        })
    }
    // The masks and bit for one room eye at one viewport size.
    pub fn eye(&self, size: (u32, u32), eye: usize) -> (&[u16], u16) {
        (&self.masks[&size][eye / 16], 1 << (eye % 16))
    }
}

/// The part of a device replica a scoped recording worker can borrow.
/// The session and all C handles stay on the feed thread.
#[derive(Clone, Copy)]
pub struct Retained<'a> {
    items: &'a [Item],
    layer: &'a Layer,
    lights: &'a crate::lighting::Lights,
    revision: u64,
}
impl<'a> From<&'a Scene> for Retained<'a> {
    fn from(scene: &'a Scene) -> Self {
        Self {
            items: &scene.items,
            layer: &scene.layers[0],
            lights: &scene.lights,
            revision: scene.revision,
        }
    }
}

/// What [`Cache::draw_into`] draws from. A `Scene` draws everything. The
/// parts of a `Retained` draw only kept surfaces (see `Cache::needs_scene`).
pub trait Source<'a> {
    fn parts(self) -> (Retained<'a>, Option<&'a Scene>);
}
impl<'a> Source<'a> for &'a Scene {
    fn parts(self) -> (Retained<'a>, Option<&'a Scene>) {
        (self.into(), Some(self))
    }
}
impl<'a> Source<'a> for Retained<'a> {
    fn parts(self) -> (Retained<'a>, Option<&'a Scene>) {
        (self, None)
    }
}

// A drawing target: a retained cache for a subset of the room's eyes.
// Without a cache, every eye uses the full renderer.
pub struct Target {
    pub size: [u32; 2],
    // Rgba8Unorm or Bgra8Unorm: the byte format the cache writes.
    pub format: wgpu::TextureFormat,
    pub eyes: std::ops::Range<usize>,
    pub cache: Option<Cache>,
}

// One room frame: one tick and one delta for the whole room. Set all eyes
// before ticking, apply the delta to every target, then refresh the layer
// and the tracked head. Only the drawing that follows is free of session
// calls, so a host may record targets in parallel after this returns.
pub fn frame(
    g: &Gpu,
    scene: &mut Scene,
    targets: &mut [Target],
    images: &Captures,
    eyes: &[Eye],
    head: Mat4,
    t: f64,
    mode: Mode,
    times: &mut Times,
) -> Result<Visibility> {
    set_views(&scene.session, eyes)?;
    unsafe { check(x3d_session_tick(scene.session.raw, t))? };
    update(g, scene, targets, images, mode)?;
    scene.lights.head = Some(head.transform_vector3(Vec3::NEG_Z));
    let start = cpu();
    let visibility = Visibility::query(scene, eyes, targets.iter())?;
    times.visible += cpu() - start;
    Ok(visibility)
}

/// Bring one replica and all its targets up to the last tick.
pub(crate) fn update(
    g: &Gpu,
    scene: &mut Scene,
    targets: &mut [Target],
    images: &Captures,
    mode: Mode,
) -> Result<()> {
    g.splats.borrow_mut().begin_frame();
    let delta = out(|p| unsafe { x3d_session_delta(scene.session.raw, X3D_VIEW_NONE, p) })?;
    let delta = Owned(delta, x3d_delta_free);
    if apply_delta(g, scene, targets, images, &delta, mode)? == Apply::SnapshotRequired {
        let full = scene.session.full()?;
        replace(g, scene, targets, images, &full, mode)?;
    }
    Ok(())
}

/// Replace one replica and all its targets after `Apply::SnapshotRequired`.
/// `full` is a snapshot of the current tick. Images drawn earlier are kept.
pub fn replace(
    g: &Gpu,
    scene: &mut Scene,
    targets: &mut [Target],
    images: &Captures,
    full: &Owned<x3d_delta>,
    mode: Mode,
) -> Result<()> {
    *scene = scene.session.snapshot(g, full)?;
    read_captures(g, scene, targets)?;
    rebuild(g, scene, targets, images, mode)
}

// Read the capture passes due now or still wanted by a target.
fn read_captures(g: &Gpu, scene: &mut Scene, targets: &mut [Target]) -> Result<()> {
    let caches = || targets.iter().filter_map(|t| t.cache.as_ref());
    let pending = caches().flat_map(|c| c.requested()).copied().collect();
    (scene.rendered, scene.cubes, scene.has_captures) = scene.session.captures(g, &pending)?;
    for c in targets.iter_mut().filter_map(|t| t.cache.as_mut()) {
        c.request(scene);
    }
    Ok(())
}

fn rebuild(
    g: &Gpu,
    scene: &Scene,
    targets: &mut [Target],
    images: &Captures,
    mode: Mode,
) -> Result<()> {
    for target in targets {
        // A target with update NONE keeps its last captured image, which an
        // EnvironmentLight may sample.
        let mut images = images.clone();
        let requested = target.cache.take().map(|cache| {
            let (captured, requested) = cache.into_captures();
            images.extend(captured);
            requested
        });
        target.cache = Cache::new(g, scene, &images, mode, target.size, target.format)?;
        if let (Some(cache), Some(requested)) = (&mut target.cache, requested) {
            cache.keep_requests(requested);
        }
    }
    Ok(())
}

#[derive(Debug, PartialEq, Eq)]
#[must_use]
pub enum Apply {
    Applied,
    /// The layer environments and their bindings were replaced in place.
    BackgroundRefreshed,
    /// Take one new snapshot without ticking and replace every replica.
    SnapshotRequired,
}

fn same_view(a: &x3d_camera_data, b: &x3d_camera_data) -> bool {
    let view = |c: &x3d_camera_data| {
        let far = if c.far_limited != 0 { c.far_plane } else { 0. };
        (
            c.view,
            c.field_of_view,
            c.near_plane,
            far,
            c.ortho,
            c.ortho_extent,
        )
    };
    view(a) == view(b)
}

// How long one update puts decoded images in. The next one goes on. The tests
// put one in at a time.
const IMAGES: Duration = Duration::from_millis(if cfg!(test) { 0 } else { 8 });

/// Apply the host's current delta to one replica and all its targets.
/// A missing cache means draw the updated scene in full. On error discard
/// all replicas together, since some updates may already have been applied.
pub fn apply_delta(
    g: &Gpu,
    scene: &mut Scene,
    targets: &mut [Target],
    images: &Captures,
    delta: &Owned<x3d_delta>,
    mode: Mode,
) -> Result<Apply> {
    let s = scene.session.raw;
    scene.session.update_movies()?;
    scene.session.movies.paint(g);
    unsafe {
        let d = sized(|p, n| x3d_delta_view(delta.0, p, n))?;
        // A movie on screen has opened.
        let opened = scene.movies != scene.session.movies.epoch();
        if opened
            || d.truncated != 0
            || out(|p| x3d_session_layer_count(s, p))? != scene.layers.len()
        {
            return Ok(Apply::SnapshotRequired);
        }
        // Cameras move and a ROUTE can toggle NavigationInfo.headlight without
        // a lighting change. A change of the layer set itself replaces it.
        let mut layers = Vec::with_capacity(scene.layers.len());
        for (i, previous) in scene.layers.iter().enumerate() {
            let layer = sized(|p, n| x3d_session_layer_at(s, i, p, n))?;
            if layer.active != previous.data.active
                || layer.ordinal != previous.data.ordinal
                || layer.viewport != previous.data.viewport
            {
                return Ok(Apply::SnapshotRequired);
            }
            layers.push((layer, scene.session.layer_camera(i)?));
        }
        let _pending_frames = crate::mesh::FrameRanges::prepare(
            g,
            &scene.session,
            [
                d.added,
                d.updated_geometry,
                d.updated_material,
                d.updated_skin_pose,
            ]
            .into_iter()
            .flat_map(|list| slice(delta, list.data, list.count).iter().copied()),
        )?;
        let lists = [
            d.added,
            d.removed,
            d.updated_geometry,
            d.updated_skin_pose,
            d.updated_material,
        ];
        let mut still = lists.iter().all(|list| list.count == 0)
            && [d.background_changed, d.fog_changed, d.lights_changed]
                .iter()
                .all(|&changed| changed == 0);
        // A camera changes the picture and not the shadow maps.
        let mut same_eye = d.camera_changed == 0;
        for (layer, (data, camera)) in scene.layers.iter_mut().zip(layers) {
            same_eye &= data.headlight == layer.data.headlight && same_view(&camera, &layer.camera);
            layer.data = data;
            layer.camera = camera;
        }
        // Items read below take their fog from here.
        let mut fog = d.fog_changed != 0;
        let mut background = d.background_changed != 0;
        if fog {
            scene.fogs = scene.session.local_fogs()?;
            if d.background_changed == 0 {
                for (i, layer) in scene.layers.iter_mut().enumerate() {
                    let env = out(|p| x3d_session_layer_environment(s, i, p))?;
                    layer.env.refresh_fog(Owned(env, x3d_environment_free))?;
                }
            }
        }
        // The flags cover the active layer only.
        if !background {
            for (i, layer) in scene.layers.iter_mut().enumerate() {
                if layer.data.active == 0 {
                    let env = Owned(
                        out(|p| x3d_session_layer_environment(s, i, p))?,
                        x3d_environment_free,
                    );
                    let old = layer.env.fog;
                    background |= layer.env.refresh(g, &scene.session, env)?;
                    let new = layer.env.fog;
                    fog |= (old.color, old.fog_type, old.visibility_range)
                        != (new.color, new.fog_type, new.visibility_range);
                }
            }
        }
        let ids = |list: x3d_item_ids| slice(delta, list.data, list.count);
        let mut removed: BTreeSet<u32> = ids(d.removed).iter().copied().collect();
        let mut changed = BTreeSet::new();
        // No delta lists the boxes to display. They mostly move.
        let boxes = scene.session.boxes()?;
        let shown = &scene.items[scene.items.partition_point(|it| it.id < BOXES)..];
        if shown.len() != boxes.len()
            || (shown.iter().zip(&boxes))
                .any(|(it, b)| (it.info.layer, it.info.render_target) != (b.layer, b.target))
        {
            still = false;
            removed.extend(shown.iter().map(|it| it.id));
            changed.extend((BOXES..).take(boxes.len()));
        }
        for list in [d.added, d.updated_geometry] {
            changed.extend(ids(list).iter().copied());
        }
        // A new pose of a GPU-skinned mesh rewrites its own vertex buffer in
        // place. Every other pose change re-reads the placement.
        for &id in ids(d.updated_skin_pose) {
            if changed.contains(&id) || removed.contains(&id) {
                continue;
            }
            if let Ok(i) = scene.items.binary_search_by_key(&id, |it| it.id)
                && let Item {
                    content: Content::Surface(surface),
                    lo,
                    hi,
                    ..
                } = &mut scene.items[i]
                && surface.0.skin.is_some()
            {
                surface.0.pose(g, &scene.session, id)?;
                let info = sized(|p, n| x3d_session_item_info(s, id, p, n))?;
                (*lo, *hi) = (info.bounds.min.into(), info.bounds.max.into());
            } else {
                changed.insert(id);
            }
        }
        // Removals first: an addition in the same delta may reuse the ID.
        let mut discard = changed.clone();
        discard.extend(&removed);
        // The packed light ranges are read-only. Even a delta replacing all
        // IDs can reuse them by membership. Projector masks and environment
        // indices are per placement and need a fresh pack.
        let mut stale = !scene.lights.reusable_offsets() && !changed.is_empty();
        let mut offsets = HashMap::new();
        // Keep the images of replaced items until their successors are read.
        let held: Vec<_> = scene
            .items
            .iter()
            .filter(|it| changed.contains(&it.id))
            .filter_map(|it| match &it.content {
                Content::Surface(surface) => Some(surface.1.images()),
                _ => None,
            })
            .flatten()
            .collect();
        if !discard.is_empty() {
            scene.items.retain_mut(|it| {
                if !discard.contains(&it.id) {
                    return true;
                }
                scene.session.stop_waiting(it.id);
                if !stale && scene.lights.scoped() && !changed.is_empty() {
                    let key = (
                        std::mem::take(&mut it.lights),
                        it.info.layer,
                        it.info.render_target,
                    );
                    offsets.insert(key, it.light_start);
                }
                for c in targets.iter_mut().filter_map(|t| t.cache.as_mut()) {
                    c.remove(it.id);
                }
                false
            });
        }
        for &id in &changed {
            if let Some(mut item) = scene.session.item(g, id) {
                if !stale && scene.lights.scoped() {
                    let key = (item.lights, item.info.layer, item.info.render_target);
                    if let Some(&start) = offsets.get(&key) {
                        item.light_start = start;
                    } else if let Some(peer) = scene.items.iter().find(|it| {
                        it.info.layer == key.1
                            && it.info.render_target == key.2
                            && it.lights == key.0
                    }) {
                        item.light_start = peer.light_start;
                    } else {
                        stale = true;
                    }
                    item.lights = key.0;
                }
                for target in targets.iter_mut() {
                    if let Some(c) = target.cache.as_mut() {
                        if c.insert(g, scene, &item, images) {
                            c.transform(g, &item);
                        } else {
                            target.cache = None;
                        }
                    }
                }
                scene.items.push(item);
            }
        }
        drop(held);
        if !discard.is_empty() {
            scene.items.sort_unstable_by_key(|it| it.id);
            if !changed.is_empty() {
                scene.session.rank(&mut scene.items)?;
            }
            for c in targets.iter_mut().filter_map(|t| t.cache.as_mut()) {
                c.reindex();
            }
        }
        // A material-only update keeps the mesh and item binding. Changed
        // and removed IDs were handled above.
        let mut materials: BTreeSet<u32> = ids(d.updated_material).iter().copied().collect();
        let [arrived, decoded] = scene.session.due_images();
        still &= arrived.is_empty() && decoded.is_empty();
        materials.extend(arrived);
        let started = Instant::now();
        let decoded = decoded.into_iter().filter(|id| !materials.contains(id));
        let decoded =
            (decoded.enumerate()).take_while(|&(n, _)| n == 0 || started.elapsed() < IMAGES);
        let decoded = decoded.map(|(_, id)| id);
        for id in materials.iter().copied().chain(decoded) {
            if changed.contains(&id) || removed.contains(&id) {
                continue;
            }
            let Ok(i) = scene.items.binary_search_by_key(&id, |it| it.id) else {
                scene.session.stop_waiting(id);
                continue;
            };
            if let Content::Surface(surface) = &mut scene.items[i].content {
                if let Some(material) = scene.session.material(g, id, surface) {
                    surface.0.refresh_frames(g, &scene.session, id)?;
                    surface.1 = material;
                }
            } else {
                // Volumes and splats are never retained. Reread the item.
                if let Some(item) = scene.session.item(g, id) {
                    scene.items[i] = item;
                }
                continue;
            }
            for target in targets.iter_mut() {
                if let Some(c) = target.cache.as_mut()
                    && !c.material(g, scene, &scene.items[i], images)
                {
                    target.cache = None;
                }
            }
        }
        scene.session.decoder.sweep();
        // An EnvironmentLight can bring its cubes with no change to an item.
        let had_captures = scene.has_captures;
        read_captures(g, scene, targets)?;
        let retry = targets.iter().any(|t| t.cache.is_none()) && !discard.is_empty();
        let repack =
            d.lights_changed != 0 && !scene.lights.refresh(&scene.session, &mut scene.items)?;
        let mut relight = repack || (stale && scene.lights.scoped());
        if !relight {
            match scene.lights.refresh_projected(&scene.session)? {
                None => relight = true,
                Some(false) => {}
                Some(true) => {
                    still = false;
                    for c in targets.iter_mut().filter_map(|t| t.cache.as_mut()) {
                        c.refresh_illumination(g, &scene.lights);
                    }
                }
            }
        }
        if relight {
            let head = scene.lights.head;
            scene.lights = crate::lighting::Lights::read(g, &scene.session, &mut scene.items)?;
            scene.lights.head = head;
        }
        if d.background_changed != 0 {
            for (i, layer) in scene.layers.iter_mut().enumerate() {
                let env = Owned(
                    out(|p| x3d_session_layer_environment(s, i, p))?,
                    x3d_environment_free,
                );
                layer.env = crate::lighting::Environment::read(g, &scene.session, env, false)?;
            }
        }
        let recapture = scene.has_captures != had_captures;
        if retry || relight || background || recapture {
            rebuild(g, scene, targets, images, mode)?;
        }
        for &id in ids(d.updated_transform) {
            if changed.contains(&id) {
                continue;
            }
            // IDs are dense until removals leave gaps. Reindexing above keeps
            // every cache in the same order as the scene even after ID reuse.
            let i = if scene.items.get(id as usize).is_some_and(|it| it.id == id) {
                id as usize
            } else if let Ok(i) = scene.items.binary_search_by_key(&id, |it| it.id) {
                i
            } else {
                continue;
            };
            let mut m = [0.; 16];
            check(x3d_session_item_transform(s, id, m.as_mut_ptr()))?;
            let (it, model) = (&mut scene.items[i], Mat4::from_cols_array(&m));
            // While the time is held, a clock sends the same one each tick.
            if model == it.model {
                continue;
            }
            still = false;
            it.model = model;
            for c in targets.iter_mut().filter_map(|t| t.cache.as_mut()) {
                c.transform_at(g, i, it);
            }
        }
        let first = scene.items.partition_point(|it| it.id < BOXES);
        for (i, (it, b)) in (first..).zip(scene.items[first..].iter_mut().zip(&boxes)) {
            if it.model != b.model {
                still = false;
                it.model = b.model;
                for c in targets.iter_mut().filter_map(|t| t.cache.as_mut()) {
                    c.transform_at(g, i, it);
                }
            }
        }
        if fog {
            for c in targets.iter_mut().filter_map(|t| t.cache.as_mut()) {
                c.fog(g, scene);
            }
        }
        // These can change without a word in the delta.
        still &= !(relight || background || fog || scene.has_captures)
            && scene.session.movies.is_empty()
            && scene.items.iter().all(|it| match &it.content {
                Content::Surface(surface) => surface.1.program.is_none(),
                Content::Volume(_) => true,
                Content::Splats(_) => false,
            });
        scene.still = still && same_eye;
        if !still {
            scene.revision = crate::feed::revision();
        }
        Ok(if background {
            Apply::BackgroundRefreshed
        } else {
            Apply::Applied
        })
    }
}

pub fn run(g: &Gpu, path: &Path, frames: u32, mode: Mode) -> Result<()> {
    ensure!(
        cfg!(target_os = "linux") && (1..=u32::MAX - 2).contains(&frames),
        "--cave needs Linux and a positive frame count"
    );
    let session = Session::load_with_input(path, SIDE, SIDE, true)?;
    // All cameras are explicit. Skip the initial auto-fit viewpoint scan.
    session.fit.set(false);
    let view = Mat4::from_cols_array(&session.layer_camera(session.active_layer()?)?.view);
    let room = bench_room(path, inverse(view));
    let head = tracked(room, 0.);
    track(&session, view, head)?;
    set_views(&session, &walls(room, head, &[SIDE; 12])?)?;
    let mut scene = session.tick(g, 0., false)?;
    ensure!(
        scene.items.windows(2).all(|w| w[0].id < w[1].id),
        "expected ordered items"
    );
    let mut images = Captures::new();
    let mut targets = [Target {
        size: [SIDE; 2],
        eyes: 0..12,
        format: COLOR,
        cache: Cache::new(g, &scene, &images, mode, [SIDE; 2], COLOR)?,
    }];
    println!(
        "feed,visible,groups,encode,submit,total,prepared,drawn,objects,writes,pipelines,bindings,calls"
    );
    let mut samples: [Vec<_>; 12] = std::array::from_fn(|_| Vec::new());
    for f in 1..=frames + 2 {
        let initial_writes = cache::writes();
        let before = crate::gpu::created();
        let t = f as f64 / 90.;
        let start = cpu();
        let head = tracked(room, t);
        track(&scene.session, view, head)?;
        let eyes = walls(room, head, &[SIDE; 12])?;
        let mut times = Times::default();
        let visibility = frame(
            g,
            &mut scene,
            &mut targets,
            &images,
            &eyes,
            head,
            t,
            mode,
            &mut times,
        )?;
        let mut total = cpu() - start;
        let feed = total - times.visible;
        if f == 1 {
            let full;
            let masks = match visibility.masks.get(&(SIDE, SIDE)) {
                Some(chunks) => &chunks[0],
                None => {
                    let clips: Vec<_> = eyes.iter().map(|e| e.projection * e.view).collect();
                    full = scene.session.visibility(&clips, SIDE, SIDE)?;
                    &full
                }
            };
            let counts: Vec<_> = (0..eyes.len())
                .map(|i| masks.iter().filter(|&&mask| mask & (1 << i) != 0).count())
                .collect();
            eprintln!("visible_items: {counts:?}");
        }
        for target in &mut targets {
            for e in target.eyes.clone() {
                let prev = times;
                let begin = cpu();
                if let Some(c) = target.cache.as_mut() {
                    c.draw(g, &scene, e, &eyes[e], &visibility, &mut times)?;
                } else {
                    scene.pixels(
                        g,
                        target.size[0],
                        target.size[1],
                        1,
                        Some(eyes[e].camera()),
                        &mut images,
                        Some(&mut times),
                    )?;
                }
                let elapsed = cpu() - begin;
                total += elapsed;
                if f > 2 {
                    let groups = times.groups - prev.groups;
                    let submit = times.submit - prev.submit;
                    let visible = times.visible - prev.visible;
                    let encode = elapsed - groups - submit - visible;
                    samples[e].push([
                        elapsed,
                        groups,
                        encode,
                        submit,
                        (times.drawn - prev.drawn) as f64,
                        (times.calls - prev.calls) as f64,
                    ]);
                }
                g.device.poll(wgpu::PollType::wait_indefinitely())?;
            }
        }
        if f > 2 {
            let writes = cache::writes() - initial_writes;
            let objects = crate::gpu::created() - before;
            let Times {
                visible,
                groups,
                submit,
                prepared,
                drawn,
                pipelines,
                bindings,
                calls,
            } = times;
            let encode = total - feed - visible - groups - submit;
            println!(
                "{feed:.4},{visible:.4},{groups:.4},{encode:.4},{submit:.4},{total:.4},{prepared},{drawn},{objects},{writes},{pipelines},{bindings},{calls}"
            );
        }
    }
    // Leave the frame CSV on stdout. Retained visibility and feed are shared.
    eprintln!("view p50/p99 (thread CPU ms, then counts): total groups encode submit drawn calls");
    for (eye, mut rows) in samples.into_iter().enumerate() {
        if rows.is_empty() {
            continue;
        }
        eprint!("view {eye}:");
        for col in 0..rows[0].len() {
            rows.sort_unstable_by(|a, b| a[col].total_cmp(&b[col]));
            let pct = |p: usize| rows[((rows.len() - 1) * p + 50) / 100][col];
            eprint!(" {:.4}/{:.4}", pct(50), pct(99));
        }
        eprintln!();
    }
    Ok(())
}
