//! Finds every file a world can load, for a copy of it.
//!
//! The world has loaded some. The others are named in documents, and in the
//! documents those lead to: Inlines that are not loaded yet, for instance. They
//! are fetched under the world's own rules, apart from the running world.
use crate::{
    fetch::{Fetched, Load, Resource, World},
    save::{self, Original},
};
use anyhow::{Context, Result, ensure};
use eframe::egui;
use serde_json::Value;
use std::{
    collections::{BTreeMap, BTreeSet, HashMap, HashSet},
    sync::{
        Arc,
        mpsc::{self, Receiver, TryRecvError},
    },
    thread,
    time::Duration,
};
use url::Url;
use x3d::Answer;

/// The files of a world.
#[derive(Default)]
pub struct Files {
    pub found: Vec<Resource>,
    /// What could not be read, and why.
    pub missing: Vec<String>,
}

/// A search under way. It stops when it is dropped.
pub struct Search {
    load: Arc<Load>,
    files: Receiver<Result<Files>>,
}
impl Search {
    pub fn start(original: &Original, ctx: egui::Context) -> Result<Self> {
        let load = Load::new(original.sites.clone())?;
        let (done, files) = mpsc::channel();
        let (original, stop) = (original.clone(), load.clone());
        thread::Builder::new().spawn(move || {
            let _ = done.send(gather(&original, stop));
            ctx.request_repaint();
        })?;
        Ok(Self { load, files })
    }
    /// The files, once: None while the search goes on.
    pub fn poll(&self) -> Option<Result<Files>> {
        match self.files.try_recv() {
            Ok(files) => Some(files),
            Err(TryRecvError::Empty) => None,
            Err(TryRecvError::Disconnected) => Some(Err(anyhow::anyhow!("the search has ended"))),
        }
    }
    pub fn wait(&self) -> Result<Files> {
        self.files.recv().context("the search has ended")?
    }
}
impl Drop for Search {
    fn drop(&mut self) {
        self.load.stop();
    }
}

/// What a url list leads to.
#[derive(Clone, PartialEq, Eq, Hash)]
struct Wanted {
    /// Of which the first that answers is used.
    addresses: Vec<Url>,
    /// Whether the list has the content itself, after these.
    inside: bool,
}

/// The url lists that were found, each once: every use of a PROTO has its own.
#[derive(Default)]
struct Lists {
    seen: HashSet<Wanted>,
    new: Vec<Wanted>,
}
impl Lists {
    /// Takes the lists of a file from an address.
    fn add(&mut self, from: &Url, lists: Vec<Vec<String>>) {
        for list in lists {
            let wanted = wanted(from, &list);
            if !wanted.addresses.is_empty() && self.seen.insert(wanted.clone()) {
                self.new.push(wanted);
            }
        }
    }
}

fn gather(original: &Original, load: Arc<Load>) -> Result<Files> {
    let fetcher = World::new(&original.url, original.near, load.clone())?;
    let mut found = BTreeMap::new();
    if let Some(world) = original.world.upgrade() {
        fetcher.keep_answers(&world);
        let used = world.used().into_iter();
        found.extend(used.map(|resource| (resource.url.clone(), resource)));
    }
    let mut lists = Lists::default();
    if !original.replaced {
        lists.add(&original.url, save::urls(original)?);
    }
    for resource in found.values() {
        ensure!(!load.stopped(), "stopped");
        // A file may have gone since the world read it. Writing the copy tells.
        if let Ok(Fetched { bytes, url }) = resource.read() {
            lists.add(&url, named(&bytes));
        }
    }

    let mut waiting: Vec<(Wanted, usize)> = Vec::new();
    let mut failed = Vec::new();
    let mut reasons = HashMap::new();
    loop {
        waiting.extend(lists.new.drain(..).map(|wanted| (wanted, 0)));
        let mut left = Vec::new();
        for (wanted, mut at) in std::mem::take(&mut waiting) {
            ensure!(!load.stopped(), "stopped");
            if wanted.addresses.iter().any(|url| found.contains_key(url)) {
                continue;
            }
            loop {
                let Some(url) = wanted.addresses.get(at) else {
                    if !wanted.inside {
                        failed.push(wanted);
                    }
                    break;
                };
                let web = url.scheme() != "file";
                match fetcher.fetch(url.as_str(), 0) {
                    Answer::Ready { bytes, final_url } => {
                        let from = final_url.and_then(|url| Url::parse(&url).ok());
                        let from = from.unwrap_or_else(|| url.clone());
                        lists.add(&from, named(&bytes));
                        let resource = Resource {
                            url: url.clone(),
                            size: bytes.len() as u64,
                            found: web.then_some(Fetched { bytes, url: from }),
                        };
                        found.insert(url.clone(), resource);
                        break;
                    }
                    // It waits for the user, whom only the running world asks.
                    Answer::Pending if web && fetcher.waits(url) => {
                        let reason = "on a site that the world has not been allowed to load from";
                        reasons.insert(url.to_string(), reason.to_owned());
                    }
                    Answer::Pending if web => {
                        left.push((wanted, at));
                        break;
                    }
                    Answer::Pending => {
                        reasons.insert(url.to_string(), "outside the world's folder".to_owned());
                    }
                    Answer::Failed => {}
                }
                at += 1;
            }
        }
        for problem in fetcher.take_problems() {
            if let Some((url, reason)) = problem.split_once(": ") {
                reasons.insert(url.to_owned(), reason.to_owned());
            }
        }
        waiting = left;
        if lists.new.is_empty() {
            if waiting.is_empty() {
                break;
            }
            thread::sleep(Duration::from_millis(10));
        }
    }
    let missing: BTreeSet<_> = (failed.iter())
        .map(|wanted| {
            let url = wanted.addresses[0].as_str();
            let reason = reasons.get(url).map_or("could not be read", |r| r);
            format!("{url}: {reason}")
        })
        .collect();
    Ok(Files {
        found: found.into_values().collect(),
        missing: missing.into_iter().collect(),
    })
}

fn wanted(from: &Url, list: &[String]) -> Wanted {
    let mut addresses = Vec::new();
    let mut inside = false;
    for entry in list {
        let Ok(mut url) = from.join(entry) else {
            continue;
        };
        match url.scheme() {
            _ if entry.starts_with('#') => inside = true,
            "data" | "ecmascript" | "javascript" | "vrmlscript" => inside = true,
            "http" | "https" | "file" => {
                url.set_fragment(None);
                addresses.push(url);
            }
            _ => {}
        }
        if inside {
            break;
        }
    }
    Wanted { addresses, inside }
}

// The url lists in a file, if it is one that has any. What cannot be read
// leads nowhere for the world either.
fn named(bytes: &[u8]) -> Vec<Vec<String>> {
    save::document_urls(bytes)
        .or_else(|| model_urls(bytes))
        .unwrap_or_default()
}

// The buffers and pictures of a glTF model.
pub fn model_urls(bytes: &[u8]) -> Option<Vec<Vec<String>>> {
    let json = match bytes.strip_prefix(b"glTF") {
        // The version and the length of the file, then the first part's length and kind.
        Some(rest) => {
            let length = u32::from_le_bytes(rest.get(8..12)?.try_into().ok()?);
            rest.get(16..)?.get(..length as usize)?
        }
        None if bytes.trim_ascii_start().starts_with(b"{") => bytes,
        None => return None,
    };
    let model: Value = serde_json::from_slice(json).ok()?;
    model.get("asset")?;
    let parts = ["buffers", "images"].into_iter();
    let parts = parts
        .filter_map(|name| model.get(name)?.as_array())
        .flatten();
    let uris = parts.filter_map(|part| Some(vec![part.get("uri")?.as_str()?.to_owned()]));
    Some(uris.collect())
}
