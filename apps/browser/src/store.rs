//! What the browser keeps between runs, as JSON in the XDG base directories.
//!
//! Lists are read again before they change, so two windows can share them.
use anyhow::{Context, Result, ensure};
use serde::{Deserialize, Serialize, de::DeserializeOwned};
use std::{
    fs::{self, DirBuilder, File, OpenOptions},
    io::{Read, Write},
    os::unix::fs::{DirBuilderExt, OpenOptionsExt},
    path::{Path, PathBuf},
};
use url::Url;

const NAME: &str = "x3d-browser";
/// The largest file that is read back.
const LIMIT: u64 = 4 << 20;
pub const BOOKMARKS: usize = 500;
pub const RECENT: usize = 20;

/// A world to come back to.
#[derive(Clone, Debug, Deserialize, PartialEq, Serialize)]
pub struct Place {
    pub url: Url,
    pub title: String,
}
impl Place {
    /// None for an address too long to keep.
    pub fn new(url: &Url, title: &str) -> Option<Self> {
        let title = title.chars().filter(|c| !c.is_control()).take(100);
        (url.as_str().len() <= 2000).then(|| Self {
            url: url.clone(),
            title: title.collect(),
        })
    }
}

#[derive(Clone, Debug, Deserialize, PartialEq, Serialize)]
#[serde(default)]
pub struct Settings {
    pub sound: bool,
    pub volume: f32,
    /// Open the tabs of the last run at start.
    pub restore_tabs: bool,
}
impl Default for Settings {
    fn default() -> Self {
        Self {
            sound: true,
            volume: 1.,
            restore_tabs: false,
        }
    }
}
impl Settings {
    pub fn loudness(&self) -> f32 {
        if self.sound {
            self.volume.clamp(0., 1.)
        } else {
            0.
        }
    }
}

/// The window as it was left.
#[derive(Clone, Debug, Default, Deserialize, PartialEq, Serialize)]
#[serde(default)]
pub struct Session {
    pub size: Option<[f32; 2]>,
    pub tabs: Vec<Url>,
    pub front: usize,
}
impl Session {
    /// The size to open the window with, in points.
    pub fn window(&self) -> [f32; 2] {
        let [width, height] = self.size.unwrap_or([1280., 800.]);
        [width.clamp(400., 16384.), height.clamp(300., 16384.)]
    }
}

#[derive(Clone, Copy)]
pub enum Item {
    Settings,
    Bookmarks,
    Recent,
    Session,
    Permissions,
}

/// The folders. The default store keeps nothing.
#[derive(Clone, Default)]
pub struct Store(Option<Folders>);

#[derive(Clone)]
struct Folders {
    config: PathBuf,
    data: PathBuf,
    state: PathBuf,
    pictures: PathBuf,
}

impl Store {
    /// The user's folders, by the XDG base directory specification.
    pub fn user() -> Self {
        // A relative path counts as none.
        let folder = |name| {
            let path = std::env::var_os(name).map(PathBuf::from);
            path.filter(|path| path.is_absolute())
        };
        let Some(home) = folder("HOME") else {
            return Self(None);
        };
        let base = |name, usual: &str| folder(name).unwrap_or_else(|| home.join(usual));
        let config = base("XDG_CONFIG_HOME", ".config");
        let names = fs::read_to_string(config.join("user-dirs.dirs")).unwrap_or_default();
        Self(Some(Folders {
            pictures: pictures(&names, &home).unwrap_or_else(|| home.join("Pictures")),
            config: config.join(NAME),
            data: base("XDG_DATA_HOME", ".local/share").join(NAME),
            state: base("XDG_STATE_HOME", ".local/state").join(NAME),
        }))
    }
    /// Everything below one folder.
    pub fn within(folder: &Path) -> Self {
        Self(Some(Folders {
            config: folder.join("config"),
            data: folder.join("data"),
            state: folder.join("state"),
            pictures: folder.join("pictures"),
        }))
    }

    pub fn pictures(&self) -> Option<&Path> {
        self.0.as_ref().map(|folders| &*folders.pictures)
    }
    fn path(&self, item: Item) -> Option<PathBuf> {
        let folders = self.0.as_ref()?;
        Some(match item {
            Item::Settings => folders.config.join("settings.json"),
            Item::Permissions => folders.config.join("permissions.json"),
            Item::Bookmarks => folders.data.join("bookmarks.json"),
            Item::Recent => folders.state.join("recent.json"),
            Item::Session => folders.state.join("session.json"),
        })
    }

    /// None where there is nothing to read. A damaged file is set aside.
    pub fn read<T: DeserializeOwned>(&self, item: Item) -> Option<T> {
        let path = self.path(item)?;
        let mut bytes = Vec::new();
        let file = File::open(&path).ok()?;
        file.take(LIMIT + 1).read_to_end(&mut bytes).ok()?;
        let whole = bytes.len() as u64 <= LIMIT;
        let value = serde_json::from_slice(&bytes).ok().filter(|_| whole);
        if value.is_none() {
            let _ = fs::rename(&path, path.with_extension("json.damaged"));
        }
        value
    }

    /// Replaces the file in one step, so a crash leaves the old or the new one.
    pub fn write<T: Serialize>(&self, item: Item, value: &T) -> Result<()> {
        let Some(path) = self.path(item) else {
            return Ok(());
        };
        let write = || -> Result<()> {
            let folder = path.parent().context("no folder")?;
            DirBuilder::new()
                .recursive(true)
                .mode(0o700)
                .create(folder)?;
            let new = path.with_extension(format!("json.{}", std::process::id()));
            let mut file = OpenOptions::new()
                .write(true)
                .create(true)
                .truncate(true)
                .mode(0o600)
                .open(&new)?;
            file.write_all(&serde_json::to_vec_pretty(value)?)?;
            file.sync_all()?;
            Ok(fs::rename(&new, &path)?)
        };
        write().with_context(|| format!("cannot write {}", path.display()))
    }

    /// Changes a list that another window may have changed too.
    pub fn update<T: Serialize + DeserializeOwned>(
        &self,
        item: Item,
        list: &mut Vec<T>,
        change: impl FnOnce(&mut Vec<T>) -> Result<()>,
    ) -> Result<()> {
        if let Some(latest) = self.read(item) {
            *list = latest;
        }
        change(list)?;
        self.write(item, list)
    }
}

/// Puts a world at the head of the recent ones.
pub fn visit(places: &mut Vec<Place>, place: Place) {
    places.retain(|p| p.url != place.url);
    places.insert(0, place);
    places.truncate(RECENT);
}

/// Adds a bookmark, or takes it away.
pub fn toggle(places: &mut Vec<Place>, place: Place) -> Result<()> {
    let count = places.len();
    places.retain(|p| p.url != place.url);
    if places.len() == count {
        ensure!(count < BOOKMARKS, "there are {count} bookmarks already");
        places.push(place);
    }
    Ok(())
}

// The folder in xdg-user-dirs' file, which holds shell assignments.
fn pictures(names: &str, home: &Path) -> Option<PathBuf> {
    let value = (names.lines()).find_map(|l| l.trim().strip_prefix("XDG_PICTURES_DIR="))?;
    let value = value.trim_matches('"');
    let path = match value.strip_prefix("$HOME") {
        Some(rest) => home.join(rest.trim_start_matches('/')),
        None => PathBuf::from(value),
    };
    path.is_absolute().then_some(path)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn place(url: &str) -> Place {
        Place::new(&Url::parse(url).unwrap(), "A\nworld").unwrap()
    }
    fn folder(name: &str) -> PathBuf {
        let folder = std::env::temp_dir().join(format!("{NAME}-{name}-{}", std::process::id()));
        let _ = fs::remove_dir_all(&folder);
        folder
    }

    #[test]
    fn a_damaged_file_is_set_aside() {
        let folder = folder("damaged");
        let store = Store::within(&folder);
        assert!(store.read::<Settings>(Item::Settings).is_none());
        let settings = Settings {
            volume: 0.25,
            ..Default::default()
        };
        store.write(Item::Settings, &settings).unwrap();
        assert_eq!(store.read(Item::Settings), Some(settings));

        // A field this version does not know, and one that is missing.
        let path = folder.join("config/settings.json");
        fs::write(&path, r#"{"sound": false, "smell": 1}"#).unwrap();
        let read: Settings = store.read(Item::Settings).unwrap();
        assert!(!read.sound && read.volume == 1. && read.loudness() == 0.);

        for bad in [&b"{\"sound\""[..], b"", b"\xff\xfe", b"[1, 2]"] {
            fs::write(&path, bad).unwrap();
            assert!(store.read::<Settings>(Item::Settings).is_none());
            let aside = fs::read(folder.join("config/settings.json.damaged"));
            assert_eq!(aside.unwrap(), bad);
        }
        let left = fs::read_dir(folder.join("config")).unwrap().count();
        assert_eq!(left, 1);
        fs::remove_dir_all(folder).unwrap();
    }

    #[test]
    fn two_windows_share_the_lists() {
        let folder = folder("shared");
        let (one, two) = (Store::within(&folder), Store::within(&folder));
        let (mut ones, mut twos) = (Vec::new(), Vec::new());
        let (a, b) = (place("https://a.b/a.x3d"), place("https://a.b/b.x3d"));
        assert_eq!(a.title, "Aworld");
        one.update(Item::Bookmarks, &mut ones, |l| toggle(l, a.clone()))
            .unwrap();
        two.update(Item::Bookmarks, &mut twos, |l| toggle(l, b.clone()))
            .unwrap();
        assert_eq!(twos, [a.clone(), b.clone()]);
        one.update(Item::Bookmarks, &mut ones, |l| toggle(l, a))
            .unwrap();
        assert_eq!(ones, [b]);
        fs::remove_dir_all(folder).unwrap();
    }

    #[test]
    fn lists_stay_short() {
        let mut places = Vec::new();
        for i in 0..RECENT + 5 {
            visit(&mut places, place(&format!("https://a.b/{i}")));
        }
        visit(&mut places, place("https://a.b/20"));
        assert_eq!(places.len(), RECENT);
        assert_eq!(places[0].url.path(), "/20");
        assert_eq!(places.iter().filter(|p| p.url.path() == "/20").count(), 1);
        let long = format!("https://a.b/{}", "x".repeat(3000));
        assert!(Place::new(&Url::parse(&long).unwrap(), "").is_none());

        let mut full = vec![place("https://a.b/"); BOOKMARKS];
        assert!(toggle(&mut full, place("https://a.b/new")).is_err());
        assert_eq!(full.len(), BOOKMARKS);
    }

    #[test]
    fn the_folder_for_pictures() {
        let home = Path::new("/home/me");
        let find = |text| pictures(text, home);
        let text = "# x\nXDG_MUSIC_DIR=\"$HOME/M\"\nXDG_PICTURES_DIR=\"$HOME/Bilder\"\n";
        assert_eq!(find(text), Some("/home/me/Bilder".into()));
        assert_eq!(find("XDG_PICTURES_DIR=\"/p\""), Some("/p".into()));
        assert_eq!(find("XDG_PICTURES_DIR=\"p\""), None);
    }
}
