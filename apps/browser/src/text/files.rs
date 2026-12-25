//! The fonts a world brings along (X3D 4.1 FontLibrary).
use super::{
    WORLDS,
    fonts::{Fonts, Own},
    glyph, line, lock,
};
use crate::fetch::World;
use anyhow::{Context, Result, ensure};
use fontique::Blob;
use std::{
    ptr,
    sync::{
        Arc, Mutex,
        atomic::{AtomicUsize, Ordering},
    },
};
use x3d::{Answer, FontLibrary, Session, sys::x3d_session_options};

/// Fonts of its own that a world can have.
const MOST: usize = 64;
/// Bytes of a font once unpacked.
const LARGEST: usize = 64 << 20;

enum State {
    Loading,
    Ready(Blob<u8>),
    Failed,
}
struct File {
    library: FontLibrary,
    state: State,
}

/// The fonts of one world.
pub struct WorldFonts {
    number: usize,
    fonts: Arc<Mutex<Fonts>>,
    files: Mutex<Vec<File>>,
}
impl Default for WorldFonts {
    fn default() -> Self {
        static NEXT: AtomicUsize = AtomicUsize::new(1);
        let number = NEXT.fetch_add(1, Ordering::Relaxed);
        let fonts = Arc::new(Mutex::new(Fonts::new(true)));
        lock(&WORLDS).insert(number, Arc::downgrade(&fonts));
        Self {
            number,
            fonts,
            files: Mutex::default(),
        }
    }
}
impl Drop for WorldFonts {
    fn drop(&mut self) {
        lock(&WORLDS).remove(&self.number);
    }
}

impl WorldFonts {
    /// Draws a session's Text in these fonts.
    pub fn write_for(&self, options: &mut x3d_session_options) {
        options.glyph_handler = Some(glyph);
        options.glyph_user = ptr::without_provenance_mut(self.number);
        options.text_handler = Some(line);
        options.text_user = options.glyph_user;
    }
    /// Puts the glyphs, now and later, into a renderer's texture.
    pub fn draw_on(&self, queue: &wgpu::Queue, texture: &wgpu::Texture) {
        lock(&self.fonts).atlas.draw_on(queue, texture);
    }

    /// Loads the fonts that the session names. Call it after each delta.
    pub fn load(&self, session: &mut Session, world: &World) -> Result<()> {
        let mut wanted = session.font_libraries()?;
        let mut files = lock(&self.files);
        if wanted.len() > MOST {
            if files.len() < MOST {
                world.report(format!("this world has over {MOST} fonts"));
            }
            wanted.truncate(MOST);
        }
        let same = |(file, library): (&File, &FontLibrary)| file.library == *library;
        let mut changed = files.len() != wanted.len() || !files.iter().zip(&wanted).all(same);
        if changed {
            let mut old = std::mem::take(&mut *files);
            files.extend(wanted.into_iter().map(|library| {
                match old.iter().position(|file| file.library == library) {
                    Some(i) => old.swap_remove(i),
                    None => File {
                        library,
                        state: State::Loading,
                    },
                }
            }));
        }
        for file in files.iter_mut() {
            if matches!(file.state, State::Loading) {
                file.state = read(&file.library, world);
                changed |= !matches!(file.state, State::Loading);
            }
        }
        if !changed {
            return Ok(());
        }
        let mut ready = Vec::new();
        let mut fonts = lock(&self.fonts);
        for File { library, state } in files.iter() {
            if let State::Ready(file) = state {
                ready.push(Own {
                    family: library.family.clone(),
                    file: file.clone(),
                    scopes: library.scopes.clone(),
                });
            }
        }
        fonts.bring(&ready);
        for File { library, state } in files.iter() {
            if matches!(state, State::Loading) {
                fonts.expect(&library.family, &library.scopes);
            }
        }
        drop(fonts);
        Ok(session.invalidate_text()?)
    }
}

// The first of the addresses that leads to a font.
fn read(library: &FontLibrary, world: &World) -> State {
    for url in &library.urls {
        let bytes = match world.relative(&library.base, url, 0) {
            Answer::Ready { bytes, .. } => bytes,
            Answer::Pending => return State::Loading,
            Answer::Failed => continue,
        };
        match unpack(&bytes) {
            Ok(font) => return State::Ready(Blob::new(Arc::new(font))),
            Err(error) => {
                let start: String = url.chars().take(200).collect();
                world.report(format!("{start}: {error:#}"));
            }
        }
    }
    State::Failed
}

/// A TrueType or OpenType font, which a web font holds compressed.
pub fn unpack(bytes: &[u8]) -> Result<Vec<u8>> {
    let font = match bytes.get(..4) {
        Some(b"wOF2") => {
            wuff::decompress_woff2(bytes).map_err(|_| anyhow::anyhow!("not a readable web font"))?
        }
        Some(b"wOFF") => {
            let sizes = unpacked(bytes).context("not a readable web font")?;
            ensure!(sizes <= LARGEST, "a font larger than 64 MiB");
            wuff::decompress_woff1(bytes).map_err(|_| anyhow::anyhow!("not a readable web font"))?
        }
        _ => {
            ensure!(bytes.len() <= LARGEST, "a font larger than 64 MiB");
            bytes.to_vec()
        }
    };
    ensure!(font.len() <= LARGEST, "a font larger than 64 MiB");
    ensure!(skrifa::raw::FileRef::new(&font).is_ok(), "not a font");
    Ok(font)
}
// What the tables of a WOFF 1.0 file add up to, since each may claim any size.
fn unpacked(bytes: &[u8]) -> Option<usize> {
    let count = u16::from_be_bytes(bytes.get(12..14)?.try_into().ok()?);
    let entries = bytes.get(44..44 + 20 * count as usize)?;
    entries
        .as_chunks::<20>()
        .0
        .iter()
        .try_fold(0usize, |sum, entry| {
            let size = u32::from_be_bytes(entry[12..16].try_into().ok()?);
            sum.checked_add(size as usize)
        })
}
