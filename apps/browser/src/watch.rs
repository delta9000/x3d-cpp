//! Sees when the file of a world changes.
use std::{
    path::PathBuf,
    time::{Duration, Instant, SystemTime},
};
use url::Url;

const EVERY: Duration = Duration::from_millis(250);

type Stamp = (SystemTime, u64);

pub struct Watch {
    path: PathBuf,
    known: Stamp,
    // A new stamp, which counts once two looks agree: the writer is done.
    new: Option<Stamp>,
    at: Instant,
}

impl Watch {
    /// None for a web address or a file that is not there.
    pub fn new(url: &Url) -> Option<Self> {
        let path = url.to_file_path().ok()?;
        let known = stamp(&path)?;
        Some(Self {
            path,
            known,
            new: None,
            at: Instant::now(),
        })
    }

    /// True once for each change. Between looks it costs nothing.
    pub fn changed(&mut self) -> bool {
        if self.at.elapsed() < EVERY {
            return false;
        }
        self.at = Instant::now();
        // Some editors replace the file, so for a moment there is none.
        let now = stamp(&self.path).filter(|&now| now != self.known);
        let settled = now.filter(|_| now == self.new);
        self.new = now;
        if let Some(settled) = settled {
            self.known = settled;
        }
        settled.is_some()
    }
}

fn stamp(path: &std::path::Path) -> Option<Stamp> {
    let meta = path.metadata().ok()?;
    Some((meta.modified().ok()?, meta.len()))
}
