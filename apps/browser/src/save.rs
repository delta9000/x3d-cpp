//! Saves a world as files of its own.
//!
//! The copy is what the world's author wrote, with what the user changed in the
//! scene panel. It leaves out what else has happened in the world since: its
//! Scripts would do that a second time. Or it is the world as it is now, with all
//! of that.
use crate::{
    fetch::{self, Fetched, Resource, World},
    gather::{self, Files, Search},
    location, shot,
    sites::Sites,
};
use anyhow::{Context, Result, anyhow, bail, ensure};
use eframe::egui;
use flate2::{read::MultiGzDecoder, write::GzEncoder};
use percent_encoding::percent_decode_str;
use std::{
    cell::{Cell, RefCell},
    collections::{HashMap, HashSet},
    fs::{self, OpenOptions},
    io::{ErrorKind, Read, Write},
    path::{Path, PathBuf},
    sync::{Arc, Weak},
};
use url::Url;
use x3d::{Document, Encoding, LoadOptions, NoResolver};

/// The longest document that is read again to change its urls.
const LIMIT: u64 = 256 << 20;
/// The longest list of names in a message.
const NAMES: usize = 3;

/// The running world's file.
#[derive(Clone)]
pub struct Original {
    pub url: Url,
    /// None for a file, which is still where it was.
    pub bytes: Option<Arc<[u8]>>,
    pub world: Weak<World>,
    /// It may read from this machine and its network.
    pub near: bool,
    pub sites: Sites,
    /// A Script has put another world in the place of the file's.
    pub replaced: bool,
    pub format: Format,
    pub changes: Vec<Change>,
}

impl Original {
    /// Only the last value of a field counts.
    pub fn change(&mut self, new: Change) {
        (self.changes).retain(|old| (&old.path, &old.field) != (&new.path, &new.field));
        self.changes.push(new);
    }
    fn address(&self) -> Url {
        let mut url = self.url.clone();
        url.set_fragment(None);
        url
    }
    fn read(&self) -> Result<Arc<[u8]>> {
        match &self.bytes {
            Some(bytes) => Ok(bytes.clone()),
            None => fetch::file(&self.url),
        }
    }
}

/// A value the user gave a field.
#[derive(Clone, Debug)]
pub struct Change {
    /// The node is in an Inline or a PROTO instance.
    pub inside: bool,
    /// The node's place in the world, and its type.
    pub path: String,
    /// How many nodes each list on the way there has.
    pub counts: Vec<usize>,
    pub node_type: String,
    pub field: String,
    pub text: String,
}

/// What a file holds, and whether it is packed.
#[derive(Clone, Debug, PartialEq)]
pub enum Format {
    X3d(Encoding, bool),
    /// Another kind of file, with its extension. It is copied as it is.
    Model(String),
}

/// The encodings a copy can have, with their names and extensions.
pub const ENCODINGS: [(Encoding, &str, &str); 4] = [
    (Encoding::Xml, "X3D (XML)", "x3d"),
    (Encoding::ClassicVrml, "ClassicVRML", "x3dv"),
    (Encoding::Json, "X3D (JSON)", "x3dj"),
    (Encoding::Vrml97, "VRML97", "wrl"),
];

impl Format {
    /// What an address and its bytes are. `model` for what is not X3D.
    pub fn of(url: &Url, bytes: &[u8], model: bool) -> Self {
        let name = location::name(url).to_ascii_lowercase();
        if model {
            let extension = name.rsplit_once('.').map(|(_, e)| e);
            let extension = extension.filter(|e| matches!(*e, "gltf" | "glb" | "spz" | "ply"));
            return Self::Model(extension.unwrap_or("glb").into());
        }
        let packed = is_packed(bytes);
        let start = unpack(bytes, 4096).unwrap_or_default();
        let by_name = Self::named(&name);
        match (encoding(&start), by_name) {
            (Some(encoding), _) => Self::X3d(encoding, packed),
            (None, Some(Self::X3d(encoding, _))) => Self::X3d(encoding, packed),
            _ => Self::X3d(Encoding::Xml, packed),
        }
    }
    /// What a file's name says.
    pub fn named(name: &str) -> Option<Self> {
        let name = name.to_ascii_lowercase();
        let (name, packed) = match name.strip_suffix(".gz") {
            Some(name) => (name, true),
            None => (&*name, false),
        };
        let (_, extension) = name.rsplit_once('.')?;
        Some(match extension {
            "x3d" | "xml" => Self::X3d(Encoding::Xml, packed),
            "x3dv" => Self::X3d(Encoding::ClassicVrml, packed),
            "x3dj" | "json" => Self::X3d(Encoding::Json, packed),
            "wrl" => Self::X3d(Encoding::Vrml97, packed),
            "x3dz" => Self::X3d(Encoding::Xml, true),
            "x3dvz" => Self::X3d(Encoding::ClassicVrml, true),
            "wrz" => Self::X3d(Encoding::Vrml97, true),
            "gltf" | "glb" | "spz" | "ply" => Self::Model(extension.into()),
            _ => return None,
        })
    }
    pub fn extension(&self) -> &str {
        match self {
            Self::X3d(encoding, packed) => match (encoding, packed) {
                (Encoding::ClassicVrml, true) => "x3dvz",
                (Encoding::Json, true) => "x3dj.gz",
                (Encoding::Vrml97, true) => "wrz",
                (_, true) => "x3dz",
                (encoding, false) => {
                    let known = ENCODINGS.iter().find(|(e, ..)| e == encoding);
                    known.map_or("x3d", |(.., extension)| extension)
                }
            },
            Self::Model(extension) => extension,
        }
    }
}

fn is_packed(bytes: &[u8]) -> bool {
    bytes.starts_with(&[0x1f, 0x8b])
}
// The first `limit` bytes of a file, unpacked where it is packed.
fn unpack(bytes: &[u8], limit: u64) -> Result<Vec<u8>> {
    let mut unpacked = Vec::new();
    if is_packed(bytes) {
        let packed = MultiGzDecoder::new(bytes);
        packed.take(limit).read_to_end(&mut unpacked)?;
    } else {
        bytes.take(limit).read_to_end(&mut unpacked)?;
    }
    Ok(unpacked)
}
// None for what is not clearly X3D.
fn encoding(start: &[u8]) -> Option<Encoding> {
    let start = String::from_utf8_lossy(&start[..start.len().min(4096)]);
    let start = start.trim_start_matches('\u{feff}').trim_start();
    if start.starts_with("#VRML V2.0") {
        Some(Encoding::Vrml97)
    } else if start.starts_with("#X3D") {
        Some(Encoding::ClassicVrml)
    } else if start.starts_with('<') && start.contains("<X3D") {
        Some(Encoding::Xml)
    } else if start.starts_with('{') && start.contains("\"X3D\"") {
        Some(Encoding::Json)
    } else {
        None
    }
}

/// The world as it is now, as XML.
pub struct Written {
    pub text: Vec<u8>,
    /// What the text cannot say.
    pub omitted: Vec<String>,
}

/// A file that goes with the copy.
struct Part {
    resource: Resource,
    /// Where it goes, from the copy's folder: plain names between slashes.
    place: String,
}

/// A copy that was made.
pub struct Saved {
    pub path: PathBuf,
    /// What its format has no place for.
    pub omitted: Vec<String>,
}

/// A copy the user is about to make. The files it lists are the ones it gets.
pub struct Copy {
    original: Original,
    title: String,
    /// The files it uses are still being looked for.
    search: Option<Search>,
    parts: Vec<Part>,
    /// The files that could not be read, and why.
    pub missing: Vec<String>,
    /// The bytes of the files the world uses.
    pub size: u64,
    pub format: Format,
    pub with_files: bool,
    /// The world as it is now, and not its file.
    live: bool,
    /// Its text, once it is here, and what that leaves out.
    text: Option<(Arc<[u8]>, Vec<String>)>,
}

impl Copy {
    /// Starts to look for the files that the world uses, or may come to use.
    pub fn new(original: Original, title: String, ctx: &egui::Context) -> Result<Self> {
        let replaced = original.replaced;
        let mut copy = Self {
            title,
            search: Some(Search::start(&original, ctx.clone())?),
            parts: Vec::new(),
            missing: Vec::new(),
            size: 0,
            with_files: true,
            format: original.format.clone(),
            original,
            live: false,
            text: None,
        };
        copy.set_live(replaced);
        Ok(copy)
    }
    /// Whether the files are still being looked for.
    pub fn searching(&mut self) -> bool {
        if let Some(files) = self.search.as_ref().and_then(Search::poll) {
            self.take(files);
        }
        self.search.is_some()
    }
    fn take(&mut self, files: Result<Files>) {
        self.search = None;
        let files = files.unwrap_or_else(|error| Files {
            missing: vec![format!("the files it uses: {error:#}")],
            ..Default::default()
        });
        let (mut taken, mut folders) = (HashSet::new(), HashSet::new());
        for resource in files.found {
            // A file can lead back to the world itself. Of two addresses that
            // lead to one place, the other stays an address.
            if resource.url != self.original.address()
                && let Some(place) = place(&self.original.url, &resource.url)
                && fits(&place.to_lowercase(), &mut taken, &mut folders)
            {
                self.parts.push(Part { resource, place });
            }
        }
        self.missing = files.missing;
        self.size = self.parts.iter().map(|part| part.resource.size).sum();
        self.with_files &= !self.parts.is_empty() || !self.missing.is_empty();
    }
    /// Whether the file is what runs, so there can be a copy of it.
    pub fn has_file(&self) -> bool {
        !self.original.replaced
    }
    pub fn is_live(&self) -> bool {
        self.live
    }
    /// Copies the world as it is now, or its file.
    pub fn set_live(&mut self, live: bool) {
        self.live = live;
        // A model's file has no place for the world, and the world none for the file.
        if let Format::Model(_) = self.original.format {
            self.format = match live {
                true => Format::X3d(Encoding::Xml, false),
                false => self.original.format.clone(),
            };
        }
    }
    /// The world whose text [`Copy::write`] needs, where it is not the file's.
    pub fn wants(&self) -> Option<Weak<World>> {
        self.live.then(|| self.original.world.clone())
    }
    pub fn give(&mut self, written: Written) {
        self.text = Some((written.text.into(), written.omitted));
    }
    /// How many fields the user has changed.
    pub fn changes(&self) -> usize {
        self.original.changes.len()
    }
    /// How many files the world uses.
    pub fn files(&self) -> usize {
        self.parts.len()
    }
    /// A name for the copy: the file's own where it has one.
    pub fn name(&self) -> String {
        let name = location::name(&self.original.url);
        let own = (percent_decode_str(&name).decode_utf8().ok())
            .filter(|name| is_plain(name) && Format::named(name).is_some());
        let own = own.as_deref().map(|name| {
            let name = name.strip_suffix(".gz").unwrap_or(name);
            name.rsplit_once('.').map_or(name, |(stem, _)| stem)
        });
        let stem = own.map_or_else(|| shot::file_name(&self.title), str::to_owned);
        format!("{stem}.{}", self.format.extension())
    }

    /// Writes the copy and returns where it is. Only a file at `path` itself is
    /// replaced: the user has agreed to that.
    pub fn write(&mut self, path: &Path) -> Result<Saved> {
        if let Some(search) = self.search.take_if(|_| self.with_files) {
            self.take(search.wait());
        }
        self.write_all(path).context("no copy was saved")
    }
    fn write_all(&self, path: &Path) -> Result<Saved> {
        let name = path.file_name().context("no file name")?;
        let name = name.to_str().context("the name is not Unicode")?;
        let named = Format::named(name);
        let (path, format) = match (named, &self.format) {
            (Some(Format::Model(_)), Format::X3d(..))
            | (Some(Format::X3d(..)), Format::Model(_)) => {
                bail!(
                    "this world can only be saved as .{}",
                    self.format.extension()
                )
            }
            (Some(Format::Model(named)), Format::Model(own)) if named != *own => {
                bail!("this world can only be saved as .{own}")
            }
            (Some(format), _) => (path.to_owned(), format),
            (None, format) => {
                let path = path.with_file_name(format!("{name}.{}", format.extension()));
                ensure!(!path.exists(), "{} is there already", path.display());
                (path, format.clone())
            }
        };
        let folder = path.parent().context("no folder")?;
        let (bytes, changes, mut left) = if self.live {
            let (text, omitted) = self.text.as_ref().context("the world is gone")?;
            let mut left = unsaid(text, &self.original.changes)?;
            left.extend_from_slice(omitted);
            (text.clone(), &[][..], left)
        } else {
            (self.original.read()?, &*self.original.changes, Vec::new())
        };
        // Beside the original every url leads where it did.
        if self.original.url.to_file_path().is_ok_and(|own| {
            let own = own.parent().and_then(|own| dunce::canonicalize(own).ok());
            own.is_some() && own == dunce::canonicalize(folder).ok()
        }) {
            let (document, omitted) = written(&bytes, &format, changes, |_| None)?;
            replace(&path, &document)?;
            left.extend(omitted);
            return Ok(Saved {
                path,
                omitted: left,
            });
        }

        let name = path
            .file_name()
            .and_then(|name| name.to_str())
            .unwrap_or_default();
        let parts = if self.with_files { &*self.parts } else { &[] };
        let own = self.original.address();
        let places: HashMap<_, _> = (parts.iter())
            .map(|part| (&part.resource.url, &*part.place))
            .chain([(&own, name)])
            .collect();
        let read = |part: &Part| -> Result<Arc<[u8]>> {
            let Fetched { bytes, url: from } = part.resource.read()?;
            let start = unpack(&bytes, 4096).unwrap_or_default();
            let Some(encoding) = encoding(&start) else {
                return Ok(bytes);
            };
            // A document that cannot be read is no better for a change.
            let own = Format::X3d(encoding, is_packed(&bytes));
            let moved = written(&bytes, &own, &[], |url| {
                moved(url, &from, &part.place, &places)
            });
            Ok(moved.map_or(bytes, |(moved, _)| moved))
        };
        let used = RefCell::new(HashSet::new());
        let (document, omitted) = written(&bytes, &format, changes, |url| {
            let target = self.original.url.join(url).ok();
            used.borrow_mut().extend(target.map(|mut target| {
                target.set_fragment(None);
                target
            }));
            moved(url, &self.original.url, name, &places)
        })?;
        left.extend(omitted);
        // The world made of a model has what was in the model's buffers, and one
        // in the place of the file's does not use the file's.
        let model = matches!(self.original.format, Format::Model(_));
        let whole = !(self.live && (model || self.original.replaced));
        let used = used.into_inner();
        let mut missing = Vec::new();
        let mut taken = Vec::new();
        for part in (parts.iter()).filter(|part| whole || used.contains(&part.resource.url)) {
            let to = folder.join(&part.place);
            if part.place.eq_ignore_ascii_case(name) {
                taken.push(to);
            } else if to.symlink_metadata().is_err() {
                missing.push(part);
            } else if !fs::read(&to).is_ok_and(|there| read(part).is_ok_and(|b| *b == *there)) {
                taken.push(to);
            }
        }
        if !taken.is_empty() {
            let names: Vec<_> = (taken.iter().take(NAMES))
                .map(|path| path.display().to_string())
                .collect();
            let more = match taken.len().saturating_sub(NAMES) {
                0 => String::new(),
                more => format!(" and {more} more"),
            };
            bail!("other files are in the way: {}{more}", names.join(", "));
        }
        if self.with_files {
            left.extend(self.missing.iter().map(|m| format!("not in the copy: {m}")));
        }
        for part in missing {
            let to = folder.join(&part.place);
            let bytes = read(part)?;
            let write = || -> Result<()> {
                fs::create_dir_all(to.parent().context("no folder")?)?;
                let mut file = OpenOptions::new().write(true).create_new(true).open(&to)?;
                Ok(file.write_all(&bytes)?)
            };
            write().with_context(|| to.display().to_string())?;
        }
        replace(&path, &document)?;
        Ok(Saved {
            path,
            omitted: left,
        })
    }
}

// Whether there is room for a file: another has its place, or a folder does.
fn fits(place: &str, files: &mut HashSet<String>, folders: &mut HashSet<String>) -> bool {
    let above = place.match_indices('/').map(|(end, _)| &place[..end]);
    if folders.contains(place) || above.clone().any(|folder| files.contains(folder)) {
        return false;
    }
    folders.extend(above.map(str::to_owned));
    files.insert(place.to_owned())
}

/// A size as text.
pub fn bytes(size: u64) -> String {
    match size >> 20 {
        0 => format!("{} KiB", size.div_ceil(1024)),
        _ => format!("{:.1} MiB", size as f64 / f64::from(1 << 20)),
    }
}

// Whether a name from the web is safe as a file's or folder's.
fn is_plain(name: &str) -> bool {
    !name.is_empty()
        && name.len() <= 200
        && !name.starts_with(['.', ' '])
        && !name.ends_with(['.', ' '])
        && !name.contains(['/', '\\', ':', '*', '?', '"', '<', '>', '|'])
        && !name.contains(char::is_control)
        && !is_device(name)
}
// Windows has devices with these names in every folder.
fn is_device(name: &str) -> bool {
    let stem = name.split('.').next().unwrap_or_default();
    let stem = stem.trim_end().to_ascii_lowercase();
    let numbered = ["com", "lpt"].iter().any(|d| {
        let number = stem.strip_prefix(d);
        number.is_some_and(|n| n.chars().count() == 1 && !n.starts_with(char::is_alphabetic))
    });
    numbered || matches!(&*stem, "con" | "prn" | "aux" | "nul" | "conin$" | "conout$")
}

/// Where a resource goes: at its own place below the world's folder, or below
/// a folder with its server's name.
fn place(world: &Url, resource: &Url) -> Option<String> {
    let mut folders: Vec<_> = world.path_segments()?.collect();
    folders.pop();
    let mut names: Vec<_> = resource.path_segments()?.collect();
    let host = resource.host_str().unwrap_or("files");
    let host = match resource.port() {
        Some(port) => format!("{host}_{port}"),
        None => host.to_owned(),
    };
    let host = host.replace(['[', ']', ':'], "_");
    if world.scheme() == "file" && resource.scheme() == "file" {
        // Without the path to the user's files.
        let shared = names.iter().zip(&folders).take_while(|(a, b)| a == b);
        let shared = shared.count();
        names.drain(..shared);
        folders.drain(..shared);
    }
    if (world.origin() == resource.origin()
        || world.scheme() == "file" && resource.scheme() == "file")
        && names.starts_with(&folders)
    {
        names.drain(..folders.len());
    } else {
        names.insert(0, &host);
    }
    let mut plain = Vec::new();
    for name in names {
        let name = percent_decode_str(name).decode_utf8().ok()?;
        plain.push(is_plain(&name).then(|| name.into_owned())?);
    }
    Some(plain.join("/"))
}

/// What to write in place of a url in a document from `document` that goes to
/// `place`. None keeps it.
fn moved(url: &str, document: &Url, place: &str, places: &HashMap<&Url, &str>) -> Option<String> {
    if url.is_empty() || url.starts_with('#') {
        return None;
    }
    let mut target = document.join(url).ok()?;
    let fragment = target.fragment().map(str::to_owned);
    target.set_fragment(None);
    let Some(there) = places.get(&target) else {
        // Script source and data have schemes of their own, and where the
        // user's files are is nothing to write into a copy.
        let whole = document.scheme() == "file" || Url::parse(url).is_ok();
        target.set_fragment(fragment.as_deref());
        return (!whole).then(|| target.into());
    };
    // The copy's folder, at an address that no other url has.
    let address = |place: &str| {
        let mut address = Url::parse("copy://folder").ok()?;
        address.path_segments_mut().ok()?.extend(place.split('/'));
        Some(address)
    };
    let (from, mut to) = (address(place)?, address(there)?);
    let relative = from.make_relative(&to)?;
    to.set_fragment(fragment.as_deref());
    if from.join(url).is_ok_and(|now| now == to) {
        return None;
    }
    Some(match fragment {
        Some(fragment) => format!("{relative}#{fragment}"),
        None => relative,
    })
}

// The panel also shows nodes that are not in the world's own file, or not in
// the same place there.
fn lost(change: &Change) -> String {
    format!(
        "the new {} of a {} is not in the copy: the world's own file does not have the node there",
        change.field, change.node_type
    )
}

// The changes to a world that its text leaves out: an Inline is an address in it,
// and a PROTO instance has only the values of its interface.
fn unsaid(text: &[u8], changes: &[Change]) -> Result<Vec<String>> {
    let mut inside = changes.iter().filter(|change| change.inside).peekable();
    if inside.peek().is_none() {
        return Ok(Vec::new());
    }
    let (mut document, ..) = parsed(text, &[])?;
    let mut left = Vec::new();
    for change in inside {
        let (path, node_type) = (&change.path, &change.node_type);
        // A node in a field of a PROTO instance is in both.
        if (document.set_field_text(path, node_type, &change.field, &change.text)).is_err() {
            left.push(lost(change));
        }
    }
    Ok(left)
}

// A document with other values, its text without them, and the changes it has
// no node for.
fn parsed(bytes: &[u8], changes: &[Change]) -> Result<(Document, Vec<u8>, Vec<String>)> {
    let text = unpack(bytes, LIMIT + 1)?;
    ensure!(text.len() as u64 <= LIMIT, "larger than 256 MiB");
    let options = LoadOptions {
        defer_extern_protos: true,
        ..Default::default()
    };
    let mut document = Document::parse(&text, NoResolver, options)?;
    let mut left = Vec::new();
    for change in changes {
        let (path, node_type) = (&change.path, &change.node_type);
        // Where the world has added or removed nodes, another one is there.
        let moved = document.child_counts(path) != change.counts;
        if moved || (document.set_field_text(path, node_type, &change.field, &change.text)).is_err()
        {
            left.push(lost(change));
        }
    }
    Ok((document, text, left))
}

/// The url lists that the world's own file loads something from.
pub fn urls(original: &Original) -> Result<Vec<Vec<String>>> {
    let bytes = original.read()?;
    Ok(match original.format {
        Format::X3d(..) => parsed(&bytes, &original.changes)?.0.resource_urls()?,
        Format::Model(_) => gather::model_urls(&bytes).unwrap_or_default(),
    })
}
/// The same for another file, where it is an X3D document that can be read.
pub fn document_urls(bytes: &[u8]) -> Option<Vec<Vec<String>>> {
    encoding(&unpack(bytes, 4096).ok()?)?;
    parsed(bytes, &[]).ok()?.0.resource_urls().ok()
}

/// A document in a format, with other values and urls. Where nothing changes, the bytes
/// stay as they are, with their comments and layout. Comes with what the format
/// has no place for.
fn written(
    bytes: &Arc<[u8]>,
    format: &Format,
    changes: &[Change],
    mut map: impl FnMut(&str) -> Option<String>,
) -> Result<(Arc<[u8]>, Vec<String>)> {
    let Format::X3d(encoding, packed) = format else {
        return Ok((bytes.clone(), changes.iter().map(lost).collect()));
    };
    let (document, text, left) = parsed(bytes, changes)?;
    let same = self::encoding(&text) == Some(*encoding);
    let changed = Cell::new(left.len() < changes.len());
    let result = document.write_with(*encoding, |url| {
        let mapped = map(url);
        changed.set(changed.get() || mapped.is_some());
        mapped
    });
    let (text, omitted) = if same && !changed.get() {
        if *packed == is_packed(bytes) {
            return Ok((bytes.clone(), left));
        }
        (text, Vec::new())
    } else {
        let (text, omitted) = result?;
        (text, omitted.into_iter().map(|d| d.message).collect())
    };
    let omitted: Vec<_> = left.into_iter().chain(omitted).collect();
    if !packed {
        return Ok((text.into(), omitted));
    }
    let mut packer = GzEncoder::new(Vec::new(), Default::default());
    packer.write_all(&text)?;
    Ok((packer.finish()?.into(), omitted))
}

// In one step, so a full disk leaves the file that was there.
fn replace(path: &Path, bytes: &[u8]) -> Result<()> {
    let name = path.file_name().unwrap_or_default().to_string_lossy();
    for number in 0..100 {
        let new = path.with_file_name(format!(".{name}.{number}.part"));
        let mut file = match OpenOptions::new().write(true).create_new(true).open(&new) {
            Ok(file) => file,
            Err(error) if error.kind() == ErrorKind::AlreadyExists => continue,
            Err(error) => return Err(anyhow!("{}: {error}", path.display())),
        };
        let done = file.write_all(bytes).and_then(|()| file.sync_all());
        drop(file);
        let done = done.and_then(|()| fs::rename(&new, path));
        if done.is_err() {
            let _ = fs::remove_file(&new);
        }
        return done.with_context(|| path.display().to_string());
    }
    bail!("{}: unfinished copies are in the way", path.display())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn url(text: &str) -> Url {
        Url::parse(text).unwrap()
    }

    #[test]
    fn places_stay_in_the_folder() {
        let world = url("https://a.b/w/world.x3d?v=1");
        let at = |text: &str| place(&world, &url(text));
        let some = |text: &str| Some(text.to_owned());
        assert_eq!(at("https://a.b/w/t/my%20tex.png?v=2"), some("t/my tex.png"));
        assert_eq!(at("https://a.b/up.png"), some("a.b/up.png"));
        assert_eq!(
            at("https://a.b/w/auxiliary/com.png"),
            some("auxiliary/com.png")
        );
        assert_eq!(at("http://a.b/w/x.png"), some("a.b/w/x.png"));
        assert_eq!(at("https://c.d:81/e/f.x3d"), some("c.d_81/e/f.x3d"));
        assert_eq!(at("https://[::1]/f.x3d"), some("___1_/f.x3d"));
        for bad in [
            "https://a.b/w/",
            "https://a.b/w/.bashrc",
            "https://a.b/w/a%2F..%2F..%2Fb",
            "https://a.b/w/..%5Cb",
            "https://a.b/w/c:d",
            "https://a.b/w/a%00b",
            "https://a.b/w/Aux.png",
            "https://a.b/w/com1/b.png",
        ] {
            assert_eq!(at(bad), None, "{bad}");
        }
        let file = url("file:///home/me/w/a.x3d");
        let beside = place(&file, &url("file:///home/me/s/b.png"));
        assert_eq!(beside, some("files/s/b.png"));
        assert_eq!(
            place(&file, &url("file:///home/me/w/t/b.png")),
            some("t/b.png")
        );
    }

    #[test]
    fn a_file_and_a_folder_do_not_share_a_place() {
        let (mut files, mut folders) = Default::default();
        let mut fits = |place| fits(place, &mut files, &mut folders);
        assert!(fits("a") && fits("b/c/d") && fits("b/e"));
        for full in ["a", "a/b", "a/b/c", "b", "b/c", "b/e/f"] {
            assert!(!fits(full), "{full}");
        }
        assert!(fits("b/c/e"));
    }

    #[test]
    fn urls_lead_to_the_copy_or_the_web() {
        let near = url("https://a.b/w/t/my%20tex.png");
        let far = url("https://c.d/lib/tree.x3d");
        let places = HashMap::from([(&near, "t/my tex.png"), (&far, "c.d/lib/tree.x3d")]);
        let from = |text: &str, document: &str, place: &str| {
            let new = moved(text, &url(document), place, &places);
            new.unwrap_or_else(|| "kept".into())
        };
        let world = |text: &str| from(text, "https://a.b/w/world.x3d", "copy.x3d");
        for kept in [
            "",
            "#Top",
            "t/my tex.png",
            "./t/my%20tex.png",
            "data:,a",
            "ecmascript: x",
            "https://e.f/a.html",
        ] {
            assert_eq!(world(kept), "kept", "{kept}");
        }
        assert_eq!(world("https://a.b/w/t/my%20tex.png"), "t/my%20tex.png");
        assert_eq!(world("/w/t/my tex.png"), "t/my%20tex.png");
        assert_eq!(world("//c.d/lib/tree.x3d#Oak"), "c.d/lib/tree.x3d#Oak");
        assert_eq!(world("next.x3d#A"), "https://a.b/w/next.x3d#A");
        assert_eq!(world("../up.png"), "https://a.b/up.png");
        let tree = |text: &str| from(text, "https://c.d/lib/tree.x3d", "c.d/lib/tree.x3d");
        assert_eq!(tree("https://a.b/w/t/my%20tex.png"), "../../t/my%20tex.png");
        assert_eq!(tree("bark.png"), "https://c.d/lib/bark.png");
        let file = |text: &str| from(text, "file:///home/me/a.x3d", "a.x3d");
        assert_eq!(file("bark.png"), "kept");
    }

    #[test]
    fn formats() {
        let x3d = |encoding, packed| Some(Format::X3d(encoding, packed));
        assert_eq!(Format::named("a.X3D"), x3d(Encoding::Xml, false));
        assert_eq!(
            Format::named("a.b.x3dv.gz"),
            x3d(Encoding::ClassicVrml, true)
        );
        assert_eq!(Format::named("a.wrz"), x3d(Encoding::Vrml97, true));
        assert_eq!(Format::named("a"), None);
        let web = url("https://a.b/world.php");
        let vrml = Format::of(&web, b"\n#VRML V2.0 utf8\n", false);
        assert_eq!(vrml.extension(), "wrl");
        assert_eq!(Format::of(&web, b"glTF", true).extension(), "glb");
    }

    #[test]
    fn a_document_changes_only_where_it_must() {
        let text = b"<X3D profile='Immersive'><Scene><!-- mine --><Inline url='\"a.x3d\"'/>\
            <Script url='\"ecmascript: function f() {}\"'/></Scene></X3D>";
        let bytes: Arc<[u8]> = text.as_slice().into();
        let xml = Format::X3d(Encoding::Xml, false);
        assert_eq!(written(&bytes, &xml, &[], |_| None).unwrap().0, bytes);
        let zipped = Format::X3d(Encoding::Xml, true);
        let zipped = written(&bytes, &zipped, &[], |_| None).unwrap().0;
        assert_eq!(unpack(&zipped, LIMIT).unwrap(), text);
        assert_eq!(written(&zipped, &xml, &[], |_| None).unwrap().0, bytes);
        let to = |url: &str| (url == "a.x3d").then(|| "https://a.b/a.x3d".into());
        let moved = written(&bytes, &xml, &[], to).unwrap().0;
        let moved = String::from_utf8(moved.to_vec()).unwrap();
        assert!(
            moved.contains("https://a.b/a.x3d") && moved.contains("function f()"),
            "{moved}"
        );
        let vrml = Format::X3d(Encoding::Vrml97, false);
        let vrml = written(&bytes, &vrml, &[], |_| None).unwrap().0;
        assert!(vrml.starts_with(b"#VRML V2.0 utf8"));
    }

    #[test]
    fn changes_are_written_where_the_file_has_the_node() {
        let world =
            "<X3D version='4.0' profile='Full'><Scene><Group><Shape/></Group></Scene></X3D>";
        let bytes: Arc<[u8]> = world.as_bytes().into();
        let change = |path: &str, text: &str| Change {
            inside: false,
            path: path.into(),
            counts: vec![1; path.matches('/').count() / 2],
            node_type: "Shape".into(),
            field: "visible".into(),
            text: text.into(),
        };
        let mut original = Original {
            url: url("file:///a.x3d"),
            bytes: None,
            world: Weak::new(),
            near: false,
            sites: Sites::default(),
            replaced: false,
            format: Format::X3d(Encoding::Xml, false),
            changes: Vec::new(),
        };
        original.change(change("Room::Lamp", "false"));
        let (text, left) = written(&bytes, &original.format, &original.changes, |_| None).unwrap();
        assert_eq!((text, left.len()), (bytes.clone(), 1));
        for value in ["false", "true", "false"] {
            original.change(change("/roots/0/children/0", value));
        }
        assert_eq!(original.changes.len(), 2);
        let (text, left) = written(&bytes, &original.format, &original.changes, |_| None).unwrap();
        let text = String::from_utf8(text.to_vec()).unwrap();
        assert!(
            text.contains("visible='false'") || text.contains("visible=\"false\""),
            "{text}"
        );
        assert!(left[0].contains("visible of a Shape"), "{left:?}");
    }

    #[test]
    fn a_live_copy_lists_the_changes_its_text_leaves_out() {
        let world =
            "<X3D version='4.0' profile='Full'><Scene><Inline DEF='Room'/><Shape/></Scene></X3D>";
        let change = |path: &str, inside: bool| Change {
            inside,
            counts: Vec::new(),
            path: path.into(),
            node_type: "Shape".into(),
            field: "visible".into(),
            text: "false".into(),
        };
        let left = |path, inside| unsaid(world.as_bytes(), &[change(path, inside)]).unwrap();
        assert_eq!(left("Room::Lamp", true).len(), 1);
        assert!(left("/roots/1", true).is_empty());
        assert!(left("/roots/7", false).is_empty());
    }
}
