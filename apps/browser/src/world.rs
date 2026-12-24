//! Opens an address as a running world.
use crate::{
    fetch::{self, Load, World},
    watch::Watch,
};
use anyhow::{Context, Result, bail};
use std::sync::Arc;
use url::Url;
use x3d::{Document, LoadOptions, SessionOptions, Severity};
use x3d_wgpu::feed::use_builtins;

/// The drawing surface: its size in pixels and the pixels in one point.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Surface {
    pub size: [u32; 2],
    pub scale: f32,
}

pub struct Opened {
    pub url: Url,
    pub title: String,
    pub session: x3d::Session,
    pub assets: Arc<World>,
    /// The file, where it is text.
    pub source: Option<Arc<str>>,
    pub watch: Option<Watch>,
    /// What the file does wrong. It runs all the same.
    pub problems: Vec<String>,
}

pub fn open(address: &Url, surface: Surface, load: Arc<Load>) -> Result<Opened> {
    // Before the read, so a later change is seen.
    let watch = Watch::new(address);
    let found = fetch::document(address, &load)?;
    let (url, bytes) = (found.url, found.bytes);
    let assets = World::new(&url, load.clone())?;
    let base = url.join(".")?;
    let name = crate::location::name(&url);
    let resolver = |assets: &Arc<World>| {
        let assets = assets.clone();
        move |url: &str, kind| assets.resolve(url, kind)
    };
    let is = |extension: &str| url.path().to_ascii_lowercase().ends_with(extension);
    let (doc, notes) = if bytes.starts_with(b"glTF") || is(".gltf") {
        Document::import_gltf(&bytes, &name, base.as_str(), resolver(&assets))?
    } else if is(".spz") || is(".ply") {
        Document::import_splats(&bytes, &name)?
    } else {
        let start = bytes[..bytes.len().min(512)].to_ascii_lowercase();
        if start.windows(5).any(|w| w == b"<html") {
            bail!("a web page, not an X3D world");
        }
        let options = LoadOptions {
            base: base.to_string(),
            defer_extern_protos: true,
            cancel: Some(load.cancel.clone()),
            ..Default::default()
        };
        let doc = Document::parse(&bytes, resolver(&assets), options)?;
        let notes = doc.validate()?;
        (doc, notes)
    };
    let title = doc.meta()?.into_iter().find(|(name, _)| name == "title");
    let title = title.map_or(name, |(_, title)| title);
    let problems = notes.into_iter().map(|note| {
        let kind = match note.severity {
            Severity::Warning => "warning",
            Severity::Error => "error",
        };
        format!("{kind}: {}", note.message)
    });
    let problems = problems.collect();
    let session = start(doc, &url, surface, &load)?;
    Ok(Opened {
        url,
        title,
        session,
        assets,
        source: crate::source::text(&bytes),
        watch,
        problems,
    })
}

pub fn start(doc: Document, url: &Url, surface: Surface, load: &Load) -> Result<x3d::Session> {
    let doc = doc.with_cancel(load.cancel.clone());
    let options = SessionOptions {
        url: url.to_string(),
        size: surface.size,
        pixels_per_point: surface.scale,
        audio: true,
        ..Default::default()
    };
    // SAFETY: the renderer's glyph callback holds no state.
    unsafe { doc.start_with(options, use_builtins) }.context("the world does not start")
}
