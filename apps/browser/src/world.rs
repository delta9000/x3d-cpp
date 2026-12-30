//! Opens an address as a running world.
use crate::{
    fetch::{self, Fetched, Load, World},
    panel::Message,
    save::{Format, Original},
    tiles::{self, Tiles},
    watch::Watch,
};
use anyhow::{Context, Result, bail, ensure};
use std::{
    sync::{
        Arc,
        atomic::{AtomicU64, Ordering},
    },
    thread,
    time::{Duration, UNIX_EPOCH},
};
use url::Url;
use x3d::{
    Document, LoadOptions, RenderingProperties, ResourceRequest, SessionOptions, Severity, Status,
    sys::{X3D_DIAGNOSTIC_CATEGORY_INLINE, X3D_FEATURE_DIS},
};
use x3d_wgpu::feed::use_builtins;

/// The drawing surface: its size in pixels and the pixels in one point.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Surface {
    pub size: [u32; 2],
    pub scale: f32,
}

/// What a world's Scripts can read about the drawing, and the browser options
/// they can change, with the values these start at.
#[derive(Clone, Default)]
pub struct Drawn {
    pub properties: RenderingProperties,
    pub options: Vec<(String, String)>,
}

/// The most time a world's Scripts take from one frame.
const SCRIPTS: Duration = Duration::from_millis(100);

pub struct Opened {
    pub url: Url,
    pub title: String,
    pub session: x3d::Session,
    pub assets: Arc<World>,
    pub tiles: Option<Tiles>,
    /// It was a glTF model or a splat capture, which names no viewer.
    pub model: bool,
    /// The file, where it is text.
    pub source: Option<Arc<str>>,
    pub watch: Option<Watch>,
    /// What a copy is made of. None for a tileset, which loads by the view.
    pub original: Option<Original>,
    /// What the file does wrong. It runs all the same.
    pub problems: Vec<Message>,
}

/// A file that is no world, with its text.
#[derive(Debug)]
pub struct Rejected {
    reason: x3d::Error,
    pub source: Option<Arc<str>>,
}
impl std::fmt::Display for Rejected {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        self.reason.fmt(f)
    }
}
impl std::error::Error for Rejected {}
impl Rejected {
    /// Where the reader stopped, from 1.
    pub fn line(&self) -> Option<usize> {
        self.reason.line.map(|line| line as usize)
    }
}

pub fn open(address: &Url, surface: Surface, drawn: Drawn, load: Arc<Load>) -> Result<Opened> {
    // Before the read, so a later change is seen.
    let watch = Watch::new(address);
    let found = fetch::document(address, &load)?;
    let Fetched { url, bytes } = found.clone();
    let (near, sites) = (load.is_near(&url), load.sites.clone());
    let assets = World::new(&url, near, load.clone())?;
    let base = url.join(".")?;
    let mut name = crate::location::name(&url);
    let mut tiles = None;
    let resolver = |assets: &Arc<World>| {
        let assets = assets.clone();
        move |request: ResourceRequest| assets.resolve(request)
    };
    let is = |extension: &str| url.path().to_ascii_lowercase().ends_with(extension);
    let mut model = true;
    let (doc, notes) = if bytes.starts_with(b"glTF") || is(".gltf") {
        // Its buffers have to be here before it is a world.
        loop {
            match Document::import_gltf(&bytes, &name, base.as_str(), resolver(&assets)) {
                Err(error) if error.status == Status::Pending => {
                    if let Some(folder) = assets.asking() {
                        bail!("it needs files from another folder, {}", folder.display());
                    }
                    if let Some(site) = assets.asking_site() {
                        bail!(
                            "it needs files from another site, {site}, which the settings do not list"
                        );
                    }
                    ensure!(!load.stopped(), "stopped");
                    thread::sleep(Duration::from_millis(10));
                }
                imported => break imported?,
            }
        }
    } else if is(".spz") || is(".ply") {
        Document::import_splats(&bytes, &name)?
    } else {
        model = false;
        ensure!(!bytes.is_empty(), "the file is empty");
        let start = bytes[..bytes.len().min(512)].to_ascii_lowercase();
        if start.windows(5).any(|w| w == b"<html") {
            bail!("a web page, not an X3D world");
        }
        let mut text = bytes.clone();
        if tiles::is_tileset(&bytes) {
            let (set, around) = tiles::open(&found, &assets, surface.size)?;
            tiles = Some(set);
            text = around.into_bytes().into();
            // The file is mostly called tileset.json.
            let folder = base.path_segments().and_then(|s| s.rev().nth(1));
            name = folder.map_or(name, str::to_owned);
        }
        let options = LoadOptions {
            base: base.to_string(),
            defer_extern_protos: true,
            cancel: Some(load.cancel.clone()),
            ..Default::default()
        };
        let doc = Document::parse(&text, resolver(&assets), options);
        let doc = doc.map_err(|mut reason| {
            // Any file can be opened, so this is the user's mistake at times.
            if reason.message.contains("could not determine X3D encoding") {
                reason.message = "neither an X3D nor a VRML world".into();
            }
            reason
        });
        let doc = doc.map_err(|reason| Rejected {
            reason,
            source: crate::source::text(&bytes),
        })?;
        let notes = doc.validate()?;
        (doc, notes)
    };
    let title = doc.meta()?.into_iter().find(|(name, _)| name == "title");
    let title = title.map_or(name, |(_, title)| title);
    // The running world tells what became of its Inlines.
    let notes = (notes.into_iter()).filter(|note| note.category != X3D_DIAGNOSTIC_CATEGORY_INLINE);
    let problems = notes.map(|note| {
        let kind = match note.severity {
            Severity::Warning => "warning",
            Severity::Error => "error",
            Severity::Hint => "hint",
        };
        let line = note.line.map(|line| line as usize);
        Message::problem(&format!("{kind}: {}", note.message)).at(line)
    });
    let problems = problems.collect();
    let original = tiles.is_none().then(|| Original {
        format: Format::of(&url, &bytes, model),
        bytes: (url.scheme() != "file").then(|| bytes.clone()),
        world: Arc::downgrade(&assets),
        near,
        sites,
        replaced: false,
        url: url.clone(),
        changes: Vec::new(),
    });
    let session = start(doc, &url, surface, drawn, &assets)?;
    Ok(Opened {
        url,
        title,
        session,
        assets,
        tiles,
        model,
        source: crate::source::text(&bytes),
        watch,
        original,
        problems,
    })
}

/// The time of day as X3D counts it, in seconds since 1970, so that a clock
/// whose one cycle ended long ago stays still. It never goes back.
pub fn now() -> f64 {
    static LATEST: AtomicU64 = AtomicU64::new(0);
    let now = UNIX_EPOCH.elapsed().unwrap_or_default().as_micros() as u64;
    LATEST.fetch_max(now, Ordering::Relaxed).max(now) as f64 / 1e6
}

pub fn start(
    doc: Document,
    url: &Url,
    surface: Surface,
    drawn: Drawn,
    assets: &World,
) -> Result<x3d::Session> {
    let doc = doc.with_cancel(assets.load.cancel.clone());
    let options = SessionOptions {
        url: url.to_string(),
        size: surface.size,
        pixels_per_point: surface.scale,
        audio: true,
        audio_input: Some(assets.ear.input()),
        dis: x3d::has_feature(X3D_FEATURE_DIS).then(|| assets.exercise.handler()),
        start_time: now(),
        script_tick_budget: Some(SCRIPTS),
        rendering: Some(drawn.properties),
        browser_options: drawn.options,
        ..Default::default()
    };
    // SAFETY: the callbacks for text find their fonts by a number.
    unsafe {
        doc.start_with(options, |options| {
            use_builtins(options);
            assets.fonts.write_for(options);
        })
    }
    .context("the world does not start")
}
