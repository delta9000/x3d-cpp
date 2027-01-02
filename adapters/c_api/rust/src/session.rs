use crate::{
    document::{Cancel, Document, c_string, take_buffer, text, view_text},
    edits::Listeners,
    error::{Result, check, known, out, ptr_out, sized},
    resource::{self, Shared},
    sys::*,
    tiles::TileSelection,
};
use std::{
    ffi::{c_int, c_void},
    ptr,
    sync::{
        Mutex, PoisonError,
        atomic::{AtomicU64, Ordering},
    },
    time::Duration,
};

/// How to run a world.
pub struct SessionOptions {
    /// The world's address. A `#Name` at its end picks the first Viewpoint.
    pub url: String,
    /// The drawing surface in pixels.
    pub size: [u32; 2],
    /// Pixels in one point (1/72 inch), for sizes given in points.
    pub pixels_per_point: f32,
    /// Pointer and key sensors, Anchors and navigation.
    pub interactive: bool,
    /// Run ECMAScript Scripts. Needs `sys::X3D_FEATURE_SCRIPT_ENGINE`.
    pub scripts: bool,
    pub physics: bool,
    /// Keep each tick's rigid-body contacts for [`Session::contacts`].
    pub contacts: bool,
    /// Mix sound for [`Session::render_audio`].
    pub audio: bool,
    /// What microphones and streams sound like. It runs in
    /// [`Session::render_audio`], and without it they are silent.
    pub audio_input: Option<AudioInput>,
    /// Which addresses the DIS nodes may use. Without it they use none. Needs
    /// `sys::X3D_FEATURE_DIS`.
    pub dis: Option<DisHandler>,
    /// The time in seconds at which the world starts, which Scripts read before
    /// the first tick. No tick may be earlier.
    pub start_time: f64,
    /// The time all Scripts together run in one tick, in whole milliseconds.
    /// The rest of their work waits for the next tick. `None` has no limit.
    pub script_tick_budget: Option<Duration>,
    /// The browser options this program honours and their starting values, as
    /// [`Session::set_browser_option`] sets them.
    pub browser_options: Vec<(String, String)>,
    /// What Scripts read about the renderer. `None` tells them nothing.
    pub rendering: Option<RenderingProperties>,
}
impl Default for SessionOptions {
    fn default() -> Self {
        Self {
            url: String::new(),
            size: [800, 600],
            pixels_per_point: 96. / 72.,
            interactive: true,
            scripts: crate::has_feature(X3D_FEATURE_SCRIPT_ENGINE),
            physics: true,
            contacts: false,
            audio: false,
            audio_input: None,
            dis: None,
            start_time: 0.,
            script_tick_budget: None,
            browser_options: Vec::new(),
            rendering: None,
        }
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Shading {
    #[default]
    Phong,
    Gouraud,
    Flat,
    Wireframe,
}

/// Where DIS nodes send and hear PDUs over UDP.
#[derive(Clone, Copy, Debug)]
pub struct DisEndpoint<'a> {
    pub address: &'a str,
    pub port: i32,
    /// Used in place of a multicast address that cannot be joined.
    pub relay: Option<(&'a str, i32)>,
}
/// Tells, inside a tick, whether to open an address. A node that gets no is
/// not asked about again until [`Session::reopen_dis`]. A panic ends the process.
pub type DisHandler = Box<dyn FnMut(DisEndpoint) -> bool + Send>;

/// A microphone or stream that is being heard.
#[derive(Clone, Copy, Debug)]
pub struct AudioRequest<'a> {
    /// A MicrophoneSource, else a StreamAudioSource.
    pub microphone: bool,
    /// The microphone the world names. Empty for the default one.
    pub device: &'a str,
    /// Of the samples each second.
    pub rate: f32,
    /// Tells the sources of a world apart.
    pub source: usize,
}
/// Fills one channel of silence with sound, and tells whether it did. A panic
/// ends the process.
pub type AudioInput = Box<dyn FnMut(AudioRequest, &mut [f32]) -> bool + Send>;

/// What a program draws with, for `Browser.getRenderingProperties` in Scripts.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct RenderingProperties {
    pub shading: Shading,
    /// Width and height in pixels.
    pub max_texture_size: [u32; 2],
    /// Textures one Shape can combine.
    pub texture_units: u32,
    /// Bits per pixel.
    pub color_depth: u32,
    /// Megabytes.
    pub texture_memory: f32,
    pub antialiased: bool,
}
impl RenderingProperties {
    fn raw(&self) -> x3d_rendering_properties {
        let shading = match self.shading {
            Shading::Phong => c"Phong",
            Shading::Gouraud => c"Gouraud",
            Shading::Flat => c"Flat",
            Shading::Wireframe => c"Wireframe",
        };
        x3d_rendering_properties {
            struct_size: size_of::<x3d_rendering_properties>() as _,
            shading: shading.as_ptr(),
            max_texture_width: self.max_texture_size[0],
            max_texture_height: self.max_texture_size[1],
            texture_units: self.texture_units,
            color_depth: self.color_depth,
            texture_memory: self.texture_memory,
            antialiased: self.antialiased.into(),
        }
    }
}

/// Where [`Session::change_viewpoint`] goes in a layer's viewpoint list.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ViewpointStep {
    First,
    Last,
    /// After the last comes the first.
    Next,
    Previous,
}

/// Where an Anchor or a Script wants to go.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Request {
    /// In order of preference, relative to `base`.
    pub urls: Vec<String>,
    /// Such as `target=_blank`.
    pub parameters: Vec<String>,
    pub base: String,
    pub description: String,
}

/// What a tick asked the host to do.
pub enum Event {
    /// The user followed an Anchor.
    Anchor(Request),
    /// A Script called `Browser.loadURL`.
    LoadUrl(Request),
    /// A Script called `Browser.replaceWorld`: the new world, or why it could
    /// not be made. It uses this session's resolver.
    ReplaceWorld(Result<Document>),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum NavMode {
    None,
    Examine,
    Fly,
    Walk,
    LookAt,
    Explore,
}
impl NavMode {
    pub const ALL: [Self; 6] = [
        Self::None,
        Self::Examine,
        Self::Fly,
        Self::Walk,
        Self::LookAt,
        Self::Explore,
    ];
    fn raw(self) -> x3d_nav_mode {
        match self {
            Self::None => X3D_NAV_MODE_NONE,
            Self::Examine => X3D_NAV_MODE_EXAMINE,
            Self::Fly => X3D_NAV_MODE_FLY,
            Self::Walk => X3D_NAV_MODE_WALK,
            Self::LookAt => X3D_NAV_MODE_LOOKAT,
            Self::Explore => X3D_NAV_MODE_EXPLORE,
        }
    }
}
#[derive(Clone, Debug)]
pub struct Navigation {
    pub mode: NavMode,
    /// The modes the world lets the user choose.
    pub offered: Vec<NavMode>,
    pub speed: f32,
    /// Index into [`Session::viewpoints`].
    pub viewpoint: Option<usize>,
}
#[derive(Clone, Debug)]
pub struct Viewpoint {
    pub description: String,
    pub def: String,
    /// Viewpoint to world in column-major order, without the user's moves.
    pub pose: [f32; 16],
    pub bound: bool,
    /// The descriptions of its enclosing ViewpointGroups, outermost first.
    pub groups: Vec<String>,
    /// Belongs in a viewpoint list now.
    pub listed: bool,
}

/// A font a world brings along, for the host to load (X3D 4.1 FontLibrary).
#[derive(Clone, Debug, PartialEq)]
pub struct FontLibrary {
    /// A second name for the file's font.
    pub family: String,
    pub urls: Vec<String>,
    /// The directory the urls start from.
    pub base: String,
    /// Grows when the file is to be read again.
    pub refresh: u64,
    /// The files whose Text can use it, as `x3d_glyph_request.scope` numbers them.
    pub scopes: Vec<u64>,
}

/// A resource a world could not load.
#[derive(Clone, Debug)]
pub struct LoadProblem {
    /// One of `sys::X3D_RESOURCE_REASON_*`: `MALFORMED` for a file that does not
    /// parse, `UNRESOLVED` for one that the resolver has not.
    pub reason: u32,
    /// Empty when the node lists several and none was there.
    pub url: String,
    pub node_type: String,
    pub node_def: String,
    /// The text to show, with the parser's message for a malformed file.
    pub detail: String,
    /// The Inline's line in the world's own file, from 1.
    pub line: Option<u32>,
}

// The callbacks' state. The library runs them on whichever thread is inside a
// session call.
struct Callbacks {
    events: Mutex<Vec<Event>>,
    resolver: Shared,
    audio_input: Mutex<Option<AudioInput>>,
    dis: Mutex<Option<DisHandler>>,
}

/// SAFETY: `count` strings are live for the call.
pub(crate) unsafe fn strings(list: *const x3d_string, count: usize) -> Vec<String> {
    if list.is_null() {
        return Vec::new();
    }
    let list = unsafe { std::slice::from_raw_parts(list, count) };
    list.iter().map(|&s| unsafe { view_text(s) }).collect()
}

fn push(callbacks: &Callbacks, event: Event) {
    let mut events = callbacks
        .events
        .lock()
        .unwrap_or_else(PoisonError::into_inner);
    events.push(event);
}

unsafe extern "C" fn on_anchor(
    user: *mut c_void,
    a: *const x3d_anchor_activation,
    _: usize,
) -> x3d_resource_status {
    // SAFETY: the session keeps its Callbacks until after x3d_session_destroy.
    unsafe {
        let a = &*a;
        // Taking the first candidate hands over the whole list: the host tries
        // the urls in order when it loads them.
        push(
            &*user.cast(),
            Event::Anchor(Request {
                urls: strings(a.urls, a.url_count),
                parameters: strings(a.parameters, a.parameter_count),
                base: text(a.base_url),
                description: text(a.description),
            }),
        );
    }
    X3D_RESOURCE_STATUS_READY
}

unsafe extern "C" fn on_audio_input(
    user: *mut c_void,
    r: *const x3d_audio_input_request,
    _: usize,
    samples: *mut f32,
) -> u32 {
    // SAFETY: as on_anchor, and `samples` has room for two channels.
    let (callbacks, r, samples) = unsafe {
        let r = &*r;
        let samples = std::slice::from_raw_parts_mut(samples, r.frames as usize);
        (&*user.cast::<Callbacks>(), r, samples)
    };
    let device = unsafe { text(r.media_device_id) };
    let request = AudioRequest {
        microphone: r.microphone != 0,
        device: &device,
        rate: r.sample_rate,
        source: r.node.addr(),
    };
    let mut input = (callbacks.audio_input.lock()).unwrap_or_else(PoisonError::into_inner);
    input
        .as_mut()
        .is_some_and(|input| input(request, samples))
        .into()
}

unsafe extern "C" fn on_dis(user: *mut c_void, r: *const x3d_dis_request, _: usize) -> c_int {
    // SAFETY: as on_anchor.
    let (callbacks, r) = unsafe { (&*user.cast::<Callbacks>(), &*r) };
    let (address, relay) = unsafe { (text(r.address), text(r.relay_address)) };
    let endpoint = DisEndpoint {
        address: &address,
        port: r.port,
        relay: (!relay.is_empty()).then_some((&relay, r.relay_port)),
    };
    let mut dis = (callbacks.dis.lock()).unwrap_or_else(PoisonError::into_inner);
    dis.as_mut().is_some_and(|dis| dis(endpoint)).into()
}

unsafe extern "C" fn on_browser(user: *mut c_void, r: *const x3d_browser_request) {
    // SAFETY: as on_anchor.
    unsafe {
        let (callbacks, r) = (&*user.cast::<Callbacks>(), &*r);
        push(
            callbacks,
            match r.kind {
                X3D_BROWSER_LOAD_URL => Event::LoadUrl(Request {
                    urls: strings(r.urls, r.url_count),
                    parameters: strings(r.parameters, r.parameter_count),
                    base: text(r.base_url),
                    description: String::new(),
                }),
                X3D_BROWSER_REPLACE_WORLD => {
                    let doc = ptr_out(|p| x3d_world_document(r.world, p));
                    Event::ReplaceWorld(doc.map(|raw| Document {
                        raw,
                        resolver: callbacks.resolver.clone(),
                        cancel: None,
                    }))
                }
                _ => return,
            },
        );
    }
}

/// A running world. Dropping it runs the Scripts' `shutdown` functions.
pub struct Session {
    raw: *mut x3d_session,
    callbacks: *mut Callbacks,
    _cancel: Option<Cancel>,
    /// Its place among the sessions there have been.
    pub(crate) number: u64,
    pub(crate) size: [u32; 2],
    inline_cursor: usize,
    pub(crate) listeners: Listeners,
}
// SAFETY: any thread may use a session, one at a time, and the resolver and
// events are Send.
unsafe impl Send for Session {}
impl Drop for Session {
    fn drop(&mut self) {
        // SAFETY: no call is in progress. Destroying can still run callbacks.
        unsafe {
            x3d_session_destroy(self.raw);
            drop(Box::from_raw(self.callbacks));
        }
    }
}

static SESSIONS: AtomicU64 = AtomicU64::new(0);

impl Session {
    pub(crate) fn create(
        mut doc: Document,
        options: SessionOptions,
        adjust: impl FnOnce(&mut x3d_session_options),
    ) -> Result<Self> {
        let url = c_string(&options.url)?;
        let given: Vec<_> = (options.browser_options.iter())
            .map(|(name, value)| Ok((c_string(name)?, c_string(value)?)))
            .collect::<Result<_>>()?;
        let offered: Vec<_> = (given.iter())
            .map(|(name, value)| x3d_browser_option {
                name: name.as_ptr(),
                value: value.as_ptr(),
            })
            .collect();
        let rendering = options.rendering.map(|r| r.raw());
        let dis = options.dis.is_some();
        let callbacks = Box::into_raw(Box::new(Callbacks {
            events: Mutex::default(),
            resolver: doc.resolver.clone(),
            audio_input: Mutex::new(options.audio_input),
            dis: Mutex::new(options.dis),
        }));
        let mut raw_options = x3d_session_options {
            struct_size: size_of::<x3d_session_options>() as _,
            interaction: if options.interactive {
                X3D_INTERACTION_ALL
            } else {
                0
            },
            anchor_handler: Some(on_anchor),
            anchor_user: callbacks.cast(),
            resource_handler: Some(resource::resolve),
            resource_user: resource::user(&doc.resolver),
            scripts: options.scripts.into(),
            browser_handler: Some(on_browser),
            browser_user: callbacks.cast(),
            world_url: url.as_ptr(),
            cancel: doc.cancel_ptr(),
            disable_physics: (!options.physics).into(),
            report_contacts: options.contacts.into(),
            enable_audio: options.audio.into(),
            audio_input_handler: Some(on_audio_input),
            audio_input_user: callbacks.cast(),
            dis_handler: if dis { Some(on_dis) } else { None },
            dis_user: callbacks.cast(),
            start_time: options.start_time,
            script_tick_budget_ms: options.script_tick_budget.map_or(0, |t| {
                u32::try_from(t.as_millis()).unwrap_or(u32::MAX).max(1)
            }),
            browser_options: offered.as_ptr(),
            browser_option_count: offered.len(),
            rendering_properties: rendering.as_ref().map_or(ptr::null(), ptr::from_ref),
            ..Default::default()
        };
        adjust(&mut raw_options);
        // SAFETY: the strings and lists outlive the call, and the session keeps the callbacks
        // (which hold the resolver) and the cancel flag.
        let raw = ptr_out(|p| unsafe { x3d_session_create(&mut doc.raw, &raw_options, p) });
        let raw = match raw {
            Ok(raw) => raw,
            Err(error) => {
                drop(doc);
                drop(unsafe { Box::from_raw(callbacks) });
                return Err(error);
            }
        };
        let mut session = Self {
            raw,
            callbacks,
            _cancel: doc.cancel.take(),
            number: SESSIONS.fetch_add(1, Ordering::Relaxed),
            size: options.size,
            inline_cursor: 0,
            listeners: Listeners::default(),
        };
        session.set_surface(options.size, options.pixels_per_point)?;
        Ok(session)
    }

    /// The handle for a `sys` call. Calls that change the world need
    /// `&mut self` semantics: make them only while nothing else uses the session.
    pub fn as_ptr(&self) -> *mut x3d_session {
        self.raw
    }

    /// Advances the world to `seconds`, which never goes back.
    pub fn tick(&mut self, seconds: f64) -> Result<()> {
        check(unsafe { x3d_session_tick(self.raw, seconds) })
    }
    /// Closes what the DIS nodes have open and asks about each address again.
    pub fn reopen_dis(&mut self) -> Result<()> {
        check(unsafe { x3d_session_dis_reopen(self.raw) })
    }
    /// What the ticks since the last call asked for, in order.
    pub fn take_events(&mut self) -> Vec<Event> {
        // SAFETY: owned by the session.
        let mut events = unsafe { &*self.callbacks }
            .events
            .lock()
            .unwrap_or_else(PoisonError::into_inner);
        std::mem::take(&mut events)
    }
    /// What Scripts printed and the errors they raised since the last call, a
    /// line each.
    pub fn take_script_log(&mut self) -> Result<String> {
        let log = take_buffer(|p| unsafe { x3d_session_script_log(self.raw, p) })?;
        Ok(String::from_utf8_lossy(&log).into_owned())
    }
    /// Inline worlds that failed to load since the last call.
    pub fn take_load_problems(&mut self) -> Result<Vec<LoadProblem>> {
        struct List(*mut x3d_resource_diagnostics);
        impl Drop for List {
            fn drop(&mut self) {
                unsafe { x3d_resource_diagnostics_free(self.0) }
            }
        }
        let cursor = &mut self.inline_cursor;
        let list = List(ptr_out(|p| unsafe {
            x3d_session_inline_diagnostics(self.raw, cursor, p)
        })?);
        let count = out(|p| unsafe { x3d_resource_diagnostics_count(list.0, p) })?;
        (0..count)
            .map(|i| unsafe {
                let d = sized::<x3d_resource_diagnostic>(|p, n| {
                    x3d_resource_diagnostics_at(list.0, i, p, n)
                })?;
                Ok(LoadProblem {
                    reason: d.reason,
                    url: view_text(d.url),
                    node_type: view_text(d.node_type),
                    node_def: view_text(d.node_def),
                    detail: view_text(d.detail),
                    line: known(d.line),
                })
            })
            .collect()
    }

    /// Lets programs with a token of this X3DRC policy (JSON) control this world
    /// at `ws://127.0.0.1:<port>/x3drc`, and returns the port. Ticks answer
    /// them. An earlier listener ends. Needs `sys::X3D_FEATURE_X3DRC`.
    pub fn serve(&mut self, policy: &str) -> Result<u16> {
        let policy = c_string(policy)?;
        out(|p| unsafe { x3d_session_x3drc_listen_text(self.raw, policy.as_ptr(), p) })
    }
    /// Closes the listener of [`Session::serve`] and its connections.
    pub fn stop_serving(&mut self) -> Result<()> {
        check(unsafe { x3d_session_x3drc_disconnect(self.raw) })
    }

    /// Makes the children of the grouping node with this DEF name hold the
    /// selected tiles, or no tiles. Other children stay. A tick shows the change.
    pub fn show_tiles(&mut self, group: &str, tiles: Option<&TileSelection>) -> Result<()> {
        let group = c_string(group)?;
        let mut node = ptr::null();
        check(unsafe { x3d_session_find_def(self.raw, group.as_ptr(), &mut node) })?;
        let tiles = tiles.map_or(ptr::null(), |tiles| tiles.0.cast_const());
        check(unsafe { x3d_session_show_tiles(self.raw, node, tiles) })
    }

    /// The world's description, for a window title: the last that a Script
    /// (`Browser.description`) or [`Session::set_description`] set. Empty at first.
    pub fn description(&self) -> Result<String> {
        let mut description = ptr::null();
        check(unsafe { x3d_session_description(self.raw, &mut description) })?;
        Ok(unsafe { text(description) })
    }
    pub fn set_description(&mut self, description: &str) -> Result<()> {
        let description = c_string(description)?;
        check(unsafe { x3d_session_set_description(self.raw, description.as_ptr()) })
    }
    /// Replaces [`SessionOptions::rendering`].
    pub fn set_rendering(&mut self, properties: &RenderingProperties) -> Result<()> {
        check(unsafe { x3d_session_set_rendering_properties(self.raw, &properties.raw()) })
    }
    /// Says that this program honours an option of ISO/IEC 19775-1 Table 9.2,
    /// such as `TextureQuality`, and sets it. `Browser.setBrowserOption` in a
    /// Script then changes it: read it back after a tick.
    pub fn set_browser_option(&mut self, name: &str, value: &str) -> Result<()> {
        let (name, value) = (c_string(name)?, c_string(value)?);
        check(unsafe { x3d_session_set_browser_option(self.raw, name.as_ptr(), value.as_ptr()) })
    }
    /// The value of an option as the table spells it, or
    /// [`Status::NotFound`](crate::Status::NotFound) for one this program has
    /// not set.
    pub fn browser_option(&self, name: &str) -> Result<String> {
        let (name, mut value) = (c_string(name)?, ptr::null());
        check(unsafe { x3d_session_browser_option(self.raw, name.as_ptr(), &mut value) })?;
        Ok(unsafe { text(value) })
    }

    /// The drawing surface in pixels, and the pixels in one point.
    pub fn set_surface(&mut self, size: [u32; 2], pixels_per_point: f32) -> Result<()> {
        check(unsafe { x3d_session_set_surface(self.raw, size[0], size[1], pixels_per_point) })?;
        self.size = size;
        Ok(())
    }
    /// The navigation layer's camera.
    pub fn camera(&self) -> Result<x3d_camera_data> {
        sized(|p, n| unsafe { x3d_session_camera(self.raw, p, n) })
    }

    /// Fills `samples`, interleaved, with the next stretch of sound. The sum is
    /// not limited and can pass 1. Needs [`SessionOptions::audio`].
    pub fn render_audio(
        &mut self,
        samples: &mut [f32],
        channels: u32,
        sample_rate: f32,
    ) -> Result<()> {
        let frames = samples.len() / channels.max(1) as usize;
        let used = frames * channels as usize;
        samples[used..].fill(0.);
        // The library renders at most 16384 frames at once.
        for chunk in samples[..used].chunks_mut(16384 * channels.max(1) as usize) {
            let frames = (chunk.len() / channels as usize) as u32;
            check(unsafe {
                x3d_session_render_audio(
                    self.raw,
                    chunk.as_mut_ptr(),
                    frames,
                    channels,
                    sample_rate,
                )
            })?;
        }
        Ok(())
    }

    pub fn viewpoints(&self) -> Result<Vec<Viewpoint>> {
        let count = out(|p| unsafe { x3d_session_viewpoint_count(self.raw, p) })?;
        (0..count)
            .map(|i| unsafe {
                let v = sized::<x3d_viewpoint_data>(|p, n| {
                    x3d_session_viewpoint_at(self.raw, i, p, n)
                })?;
                let depth = out(|p| x3d_session_viewpoint_group_count(self.raw, i, p))?;
                let (mut groups, mut listed) = (Vec::new(), true);
                for d in 0..depth {
                    let g = sized::<x3d_viewpoint_group_data>(|p, n| {
                        x3d_session_viewpoint_group_at(self.raw, i, d, p, n)
                    })?;
                    groups.push(text(g.description));
                    listed &= g.displayed != 0 && g.in_range != 0;
                }
                Ok(Viewpoint {
                    description: text(v.description),
                    def: view_text(v.def),
                    pose: v.pose,
                    bound: v.bound != 0,
                    groups,
                    listed,
                })
            })
            .collect()
    }
    /// The fonts the world brought along at the last snapshot or delta.
    pub fn font_libraries(&self) -> Result<Vec<FontLibrary>> {
        let count = out(|p| unsafe { x3d_session_font_library_count(self.raw, p) })?;
        (0..count)
            .map(|i| unsafe {
                let f = sized::<x3d_font_library_data>(|p, n| {
                    x3d_session_font_library_at(self.raw, i, p, n)
                })?;
                Ok(FontLibrary {
                    family: view_text(f.family),
                    urls: strings(f.urls, f.url_count),
                    base: view_text(f.base_url),
                    refresh: f.refresh_generation,
                    scopes: std::slice::from_raw_parts(f.scopes, f.scope_count).to_vec(),
                })
            })
            .collect()
    }
    /// The host has other fonts now: every Text is laid out again.
    pub fn invalidate_text(&mut self) -> Result<()> {
        check(unsafe { x3d_session_invalidate_text(self.raw) })
    }
    /// Goes to a viewpoint on the next tick.
    pub fn bind_viewpoint(&mut self, index: usize) -> Result<()> {
        check(unsafe { x3d_session_bind_viewpoint(self.raw, index) })
    }

    /// Goes to a layer's first, last, next or previous usable viewpoint on the
    /// next tick. Steps before one tick add up. `None` is the active layer.
    pub fn change_viewpoint(&mut self, step: ViewpointStep, layer: Option<u32>) -> Result<()> {
        let step = match step {
            ViewpointStep::First => X3D_VIEWPOINT_FIRST,
            ViewpointStep::Last => X3D_VIEWPOINT_LAST,
            ViewpointStep::Next => X3D_VIEWPOINT_NEXT,
            ViewpointStep::Previous => X3D_VIEWPOINT_PREVIOUS,
        };
        let layer = layer.map_or(-1, |n| i32::try_from(n).unwrap_or(i32::MAX));
        check(unsafe { x3d_session_change_viewpoint(self.raw, step, layer) })
    }

    pub fn navigation(&self) -> Result<Navigation> {
        let n =
            sized::<x3d_navigation_data>(|p, n| unsafe { x3d_session_navigation(self.raw, p, n) })?;
        let mode = |raw| NavMode::ALL.into_iter().find(|m| m.raw() == raw);
        Ok(Navigation {
            mode: mode(n.mode).unwrap_or(NavMode::None),
            offered: NavMode::ALL
                .into_iter()
                .filter(|m| n.offered_modes & (1 << m.raw()) != 0)
                .collect(),
            speed: n.speed,
            viewpoint: usize::try_from(n.bound_viewpoint).ok(),
        })
    }
    /// Overrides the world's navigation mode. `None` gives it back. Offer only
    /// the modes in [`Navigation::offered`].
    pub fn set_navigation(&mut self, mode: Option<NavMode>) -> Result<()> {
        let mode = mode.map_or(X3D_NAV_MODE_SCENE, NavMode::raw);
        check(unsafe { x3d_session_set_nav_mode(self.raw, mode) })
    }
    /// Frames the whole world on the next tick.
    pub fn view_all(&mut self) -> Result<()> {
        check(unsafe { x3d_session_nav_view_all(self.raw) })
    }
    /// Gives the user `seconds` beyond the world's time, before the next tick.
    /// Held keys and transitions then go on while [`Session::tick`] holds the
    /// world still.
    pub fn advance_viewer(&mut self, seconds: f64) -> Result<()> {
        check(unsafe { x3d_session_advance_viewer(self.raw, seconds) })
    }
    /// Turns the view to the horizon on the next tick.
    pub fn level_view(&mut self) -> Result<()> {
        check(unsafe { x3d_session_nav_level(self.raw) })
    }
    /// Goes to the object under the pointer on the next tick, or frames the
    /// whole world where there is none.
    pub fn view_object(&mut self) -> Result<()> {
        check(unsafe { x3d_session_nav_view_object(self.raw) })
    }
    /// The user's own factor on the world's navigation speed, 1 by default.
    pub fn set_speed(&mut self, scale: f32) -> Result<()> {
        check(unsafe { x3d_session_set_nav_speed(self.raw, scale) })
    }
    /// Off lets FLY and WALK pass through geometry.
    pub fn set_collision(&mut self, on: bool) -> Result<()> {
        check(unsafe { x3d_session_set_nav_collision(self.raw, on.into()) })
    }
    /// Turns the user about the centre of the scene where the viewpoint leaves
    /// `centerOfRotation` at 0 0 0. Off by default.
    pub fn set_orbit_scene(&mut self, on: bool) -> Result<()> {
        check(unsafe { x3d_session_set_nav_orbit_scene(self.raw, on.into()) })
    }
    /// Returns to the bound viewpoint on the next tick.
    pub fn reset_view(&mut self) -> Result<()> {
        check(unsafe { x3d_session_nav_reset(self.raw) })
    }
    /// The user's offset from the bound viewpoint. Setting it after a reload
    /// keeps the view.
    pub fn view_offset(&self) -> Result<[f32; 16]> {
        let mut matrix = [0.; 16];
        check(unsafe { x3d_session_view_offset(self.raw, matrix.as_mut_ptr()) })?;
        Ok(matrix)
    }
    pub fn set_view_offset(&mut self, matrix: &[f32; 16]) -> Result<()> {
        check(unsafe { x3d_session_set_view_offset(self.raw, matrix.as_ptr()) })
    }
    /// Places the viewer, as a head tracker or a chase camera does, until the next
    /// pose. `None` returns to the bound viewpoint.
    ///
    /// The matrix takes camera coordinates to world coordinates, in metres. The
    /// camera looks along its -Z, with +Y up and +X to the right. The matrix is
    /// column-major: `[0..3]`, `[4..7]` and `[8..11]` are the camera's right, up and
    /// backward directions in the world, `[12..15]` is the eye, and `[3]`, `[7]`,
    /// `[11]` and `[15]` are 0, 0, 0 and 1. That is `glam`'s
    /// `Mat4::from_rotation_translation(turn, eye).to_cols_array()`, and the inverse
    /// of a view matrix. One that scales, mirrors or shears is
    /// [`Status::Argument`](crate::Status::Argument), and the pose stays.
    pub fn set_viewer_pose(&mut self, matrix: Option<&[f32; 16]>) -> Result<()> {
        let matrix = matrix.map_or(ptr::null(), |m| m.as_ptr());
        check(unsafe { x3d_session_set_viewer_pose(self.raw, matrix) })
    }
}
