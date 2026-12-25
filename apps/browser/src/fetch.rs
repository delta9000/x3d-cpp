//! The bytes a world asks for, fetched away from the thread that runs it.
//!
//! Files are read at once. Web addresses go to a few worker threads, and the
//! world sees them as pending until they arrive.
use crate::{
    exercise::Exercise,
    location,
    microphone::Ear,
    sites::{Sites, site},
    text::WorldFonts,
};
use anyhow::{Context, Result, anyhow, bail, ensure};
use std::{
    collections::HashMap,
    io::{ErrorKind, Read},
    net::{IpAddr, SocketAddr},
    path::{Path, PathBuf},
    sync::{
        Arc, Mutex, MutexGuard, PoisonError,
        atomic::{AtomicBool, AtomicU64, Ordering},
        mpsc,
    },
    thread,
    time::Duration,
};
use ureq::{
    Agent, ResponseExt,
    config::Config,
    http::Uri,
    unversioned::{
        resolver::{DefaultResolver, ResolvedSocketAddrs, Resolver},
        transport::{DefaultConnector, NextTimeout},
    },
};
use url::Url;
use x3d::{Answer, Cancel, ResourceRequest};
use x3d_wgpu::feed::{Asset, Assets};

const LIMIT: u64 = 256 << 20;
const WORKERS: usize = 6;
/// The most addresses that one leads on to.
const REDIRECTS: u32 = 10;
/// The most a world keeps of what it fetched from the web, and the most
/// addresses it can ask for.
const KEPT: u64 = 1 << 30;
const ADDRESSES: usize = 20_000;

/// One world on its way in, and then running. Stopping it ends its fetches, its
/// parsing and its next tick.
pub struct Load {
    pub cancel: Cancel,
    /// Where worlds may load from without a question.
    pub sites: Sites,
    received: AtomicU64,
    expected: AtomicU64,
    // None once stopped.
    agents: Mutex<Option<Vec<Agent>>>,
    /// The servers the document was asked from, and whether every address of
    /// each is on this machine or the local network.
    servers: Arc<Mutex<HashMap<String, bool>>>,
}

impl Load {
    pub fn new(sites: Sites) -> Result<Arc<Self>> {
        Ok(Arc::new(Self {
            sites,
            cancel: Cancel::new()?,
            received: AtomicU64::new(0),
            expected: AtomicU64::new(0),
            agents: Mutex::new(Some(Vec::new())),
            servers: Arc::default(),
        }))
    }
    pub fn stop(&self) {
        self.cancel.request();
        for agent in lock(&self.agents).take().into_iter().flatten() {
            agent.shutdown();
        }
    }
    pub fn stopped(&self) -> bool {
        lock(&self.agents).is_none()
    }
    /// Whether the server that sent the document is on this machine or the
    /// local network. It is not looked up again: its owner could answer with
    /// another address then.
    pub fn is_near(&self, document: &Url) -> bool {
        if !matches!(document.scheme(), "http" | "https") {
            return false;
        }
        let known = document.host_str().and_then(|host| {
            let servers = lock(&self.servers);
            servers.get(&host.to_ascii_lowercase()).copied()
        });
        // A proxy looks up the others.
        known.unwrap_or_else(|| names_local(document))
    }
    /// The bytes the web has sent, and how many the world's own file has where
    /// its server says so.
    pub fn progress(&self) -> (u64, Option<u64>) {
        let expected = self.expected.load(Ordering::Relaxed);
        let received = self.received.load(Ordering::Relaxed);
        (received, (expected > 0).then_some(expected))
    }

    fn agent(&self, resolver: impl Resolver, redirects: u32) -> Result<Agent> {
        let config = Agent::config_builder()
            .timeout_connect(Some(Duration::from_secs(15)))
            .timeout_global(Some(Duration::from_secs(120)))
            .max_redirects(redirects)
            .user_agent(concat!("x3d-browser/", env!("CARGO_PKG_VERSION")))
            .build();
        let agent = Agent::with_parts(config, DefaultConnector::default(), resolver);
        let mut agents = lock(&self.agents);
        agents.as_mut().context("stopped")?.push(agent.clone());
        Ok(agent)
    }

    // The world itself, wherever its server sends the browser.
    fn get(&self, agent: &Agent, url: &Url) -> Result<Fetched> {
        let response = agent.get(url.as_str()).call().map_err(refused)?;
        let url = Url::parse(&response.get_uri().to_string())?;
        let body = response.into_body();
        let expected = body.content_length().unwrap_or(0);
        self.expected.store(expected, Ordering::Relaxed);
        self.read(url, body)
    }
    // A file for a world. `door` says of each address on the way whether the
    // world may load from there.
    fn follow(&self, agent: &Agent, url: &Url, door: impl Fn(&Url) -> Result<Door>) -> Result<Way> {
        let mut url = url.clone();
        for _ in 0..=REDIRECTS {
            if door(&url)? == Door::Waiting {
                return Ok(Way::Waits(site(&url)));
            }
            let response = agent.get(url.as_str()).call().map_err(refused)?;
            let leads = matches!(response.status().as_u16(), 301 | 302 | 303 | 307 | 308);
            let Some(next) = response.headers().get("location").filter(|_| leads) else {
                return self.read(url, response.into_body()).map(Way::Ends);
            };
            url = url.join(std::str::from_utf8(next.as_bytes())?)?;
            url.set_fragment(None);
            ensure!(
                matches!(url.scheme(), "http" | "https"),
                "leads to a {} address",
                url.scheme()
            );
        }
        bail!("leads to more than {REDIRECTS} other addresses")
    }
    fn read(&self, url: Url, body: ureq::Body) -> Result<Fetched> {
        let mut body = body.into_with_config().limit(LIMIT).reader();
        let mut bytes = Vec::new();
        let mut part = vec![0; 1 << 16];
        loop {
            let read = body.read(&mut part)?;
            if read == 0 {
                break;
            }
            bytes.extend_from_slice(&part[..read]);
            self.received.fetch_add(read as u64, Ordering::Relaxed);
        }
        // A body without a length just ends when its connection is shut.
        ensure!(!self.stopped(), "stopped");
        Ok(Fetched {
            bytes: bytes.into(),
            url,
        })
    }
}

/// A document or resource, and the address a redirect led to.
#[derive(Clone)]
pub struct Fetched {
    pub bytes: Arc<[u8]>,
    pub url: Url,
}

// Notes where the servers it finds are.
#[derive(Debug, Default)]
struct Noting {
    resolver: DefaultResolver,
    servers: Arc<Mutex<HashMap<String, bool>>>,
}
impl Resolver for Noting {
    fn resolve(
        &self,
        uri: &Uri,
        config: &Config,
        timeout: NextTimeout,
    ) -> Result<ResolvedSocketAddrs, ureq::Error> {
        let found = self.resolver.resolve(uri, config, timeout)?;
        if let Some(host) = uri.host()
            && config.proxy().is_none_or(|p| p.uri() != uri)
        {
            note(&mut lock(&self.servers), host, &found);
        }
        Ok(found)
    }
}
// One public address is enough: which of them has answered is not known.
fn note(servers: &mut HashMap<String, bool>, host: &str, found: &[SocketAddr]) {
    let near = found.iter().all(|address| !is_public(address.ip()));
    let known = servers.entry(host.to_ascii_lowercase()).or_insert(near);
    *known &= near;
}

// Refuses addresses on this machine or the local network.
#[derive(Debug, Default)]
struct PublicOnly(DefaultResolver);
impl Resolver for PublicOnly {
    fn resolve(
        &self,
        uri: &Uri,
        config: &Config,
        timeout: NextTimeout,
    ) -> Result<ResolvedSocketAddrs, ureq::Error> {
        let found = self.0.resolve(uri, config, timeout)?;
        // Behind a proxy only the proxy is looked up, and it may well be local.
        if config.proxy().is_some_and(|p| p.uri() == uri) {
            return Ok(found);
        }
        let mut public = self.empty();
        for &address in &*found {
            if is_public(address.ip()) {
                public.push(address);
            }
        }
        if public.is_empty() {
            return Err(ureq::Error::HostNotFound);
        }
        Ok(public)
    }
}
fn is_public(ip: IpAddr) -> bool {
    match ip {
        IpAddr::V4(ip) => {
            let [a, b, ..] = ip.octets();
            !(ip.is_private()
                || ip.is_loopback()
                || ip.is_link_local()
                || ip.is_multicast()
                || ip.is_broadcast()
                || a == 0
                || (a == 100 && b & 0xc0 == 64)
                || (a == 198 && b & 0xfe == 18)
                || a >= 240)
        }
        IpAddr::V6(ip) => match ip.to_ipv4_mapped() {
            Some(ip) => is_public(ip.into()),
            None => {
                let first = ip.segments()[0];
                // Global unicast is 2000::/3. 2002::/16 and 64:ff9b::/96 wrap IPv4 addresses.
                first & 0xe000 == 0x2000 && first != 0x2002
            }
        },
    }
}

// Addresses a proxy would otherwise look up for a public world.
fn names_local(url: &Url) -> bool {
    match url.host() {
        Some(url::Host::Ipv4(ip)) => !is_public(ip.into()),
        Some(url::Host::Ipv6(ip)) => !is_public(ip.into()),
        Some(url::Host::Domain(name)) => {
            let name = name.trim_end_matches('.');
            name == "localhost" || name.ends_with(".localhost")
        }
        None => true,
    }
}

fn plainly(error: std::io::Error) -> anyhow::Error {
    match error.kind() {
        ErrorKind::NotFound => anyhow!("there is no such file"),
        ErrorKind::PermissionDenied => anyhow!("this user may not read the file"),
        _ => error.into(),
    }
}
// Why a server gave nothing.
fn refused(error: ureq::Error) -> anyhow::Error {
    match error {
        ureq::Error::StatusCode(404 | 410) => anyhow!("the server has no such file"),
        ureq::Error::StatusCode(401 | 403) => anyhow!("the server does not give out this file"),
        ureq::Error::StatusCode(code) => anyhow!("the server answered with error {code}"),
        ureq::Error::HostNotFound => anyhow!("there is no such server, or no network"),
        ureq::Error::Timeout(_) => anyhow!("the server took too long to answer"),
        ureq::Error::Io(error) => match error.kind() {
            ErrorKind::ConnectionRefused => anyhow!("the server refused the connection"),
            _ => error.into(),
        },
        error => error.into(),
    }
}
// Where a missing file would be: its nearest folder without links, and the rest.
fn nearest(path: &Path) -> PathBuf {
    let real = path.ancestors().skip(1).find_map(|folder| {
        let rest = path.strip_prefix(folder).ok()?;
        Some(dunce::canonicalize(folder).ok()?.join(rest))
    });
    real.unwrap_or_else(|| path.to_owned())
}
fn read(path: &Path) -> Result<Arc<[u8]>> {
    let meta = path.metadata().map_err(plainly)?;
    ensure!(!meta.is_dir(), "this is a folder, not a file");
    ensure!(meta.is_file(), "not a file");
    ensure!(meta.len() <= LIMIT, "larger than 256 MiB");
    let mut bytes = Vec::with_capacity(meta.len() as usize);
    std::fs::File::open(path)?
        .take(LIMIT + 1)
        .read_to_end(&mut bytes)?;
    ensure!(bytes.len() as u64 <= LIMIT, "larger than 256 MiB");
    Ok(bytes.into())
}

/// Reads a file the user opened, or one [`World::used`] tells of.
pub fn file(url: &Url) -> Result<Arc<[u8]>> {
    read(&url.to_file_path().ok().context("not a file address")?)
}

/// Fetches the world itself: whatever address the user chose.
pub fn document(url: &Url, load: &Load) -> Result<Fetched> {
    match url.scheme() {
        "file" => Ok(Fetched {
            bytes: file(url)?,
            url: url.clone(),
        }),
        "http" | "https" => {
            let mut address = url.clone();
            address.set_fragment(None);
            let resolver = Noting {
                servers: load.servers.clone(),
                ..Default::default()
            };
            let mut found = load.get(&load.agent(resolver, REDIRECTS)?, &address)?;
            found.url.set_fragment(url.fragment());
            Ok(found)
        }
        other => bail!("cannot open {other} addresses"),
    }
}

// Whether a world may load from a site: not until the user has agreed.
#[derive(Clone, Copy, Debug, PartialEq)]
enum Door {
    Open,
    Waiting,
}
enum Way {
    Ends(Fetched),
    /// The user has not said yet whether the world may load from this site.
    Waits(String),
}

enum State {
    Ready(Fetched),
    Failed,
}
struct Entry {
    /// `None` until the first answer.
    state: Option<State>,
    /// A request is on its way.
    fetching: bool,
    /// The site it waits to be fetched from, or that it was redirected to.
    waits: Option<String>,
    /// The highest autoRefresh this was fetched for.
    refresh: u64,
}

/// Folders or sites that are not the world's own, and what the user said about
/// them.
#[derive(Clone)]
struct Doors<T> {
    asking: Vec<T>,
    allowed: Vec<T>,
    refused: Vec<T>,
}
impl<T> Default for Doors<T> {
    fn default() -> Self {
        Self {
            asking: Vec::new(),
            allowed: Vec::new(),
            refused: Vec::new(),
        }
    }
}
/// The most folders one world asks for, and the most sites.
const DOORS: usize = 100;

/// A file that a world has read.
pub struct Resource {
    pub url: Url,
    pub size: u64,
    /// None for a file on this machine.
    pub found: Option<Fetched>,
}
impl Resource {
    pub fn read(&self) -> Result<Fetched> {
        match &self.found {
            Some(found) => Ok(found.clone()),
            None => Ok(Fetched {
                bytes: file(&self.url)?,
                url: self.url.clone(),
            }),
        }
    }
}

/// What one world has asked for. It lives as long as the world.
pub struct World {
    entries: Mutex<HashMap<Url, Entry>>,
    // The files that were read, and their sizes.
    files: Mutex<HashMap<Url, u64>>,
    doors: Mutex<Doors<PathBuf>>,
    sites: Mutex<Doors<String>>,
    /// The site of a world from the web.
    site: Option<String>,
    problems: Mutex<Vec<String>>,
    arrived: AtomicU64,
    kept: AtomicU64,
    full: AtomicBool,
    pub load: Arc<Load>,
    pub fonts: WorldFonts,
    pub ear: Ear,
    pub exercise: Exercise,
    /// The directory a world from a file may read without asking.
    folder: Option<PathBuf>,
    /// The computer in the world's file address, on Windows.
    host: Option<String>,
    jobs: mpsc::Sender<Url>,
}

fn lock<T>(mutex: &Mutex<T>) -> MutexGuard<'_, T> {
    mutex.lock().unwrap_or_else(PoisonError::into_inner)
}

impl World {
    /// `url` is where the world came from. A world cannot read from this machine
    /// or its network unless it is `local`, as [`Load::is_near`] tells.
    pub fn new(url: &Url, local: bool, load: Arc<Load>) -> Result<Arc<Self>> {
        let folder = (url.to_file_path().ok())
            .and_then(|path| dunce::canonicalize(path).ok()?.parent().map(Path::to_owned));
        let agent = if local {
            load.agent(DefaultResolver::default(), 0)?
        } else {
            load.agent(PublicOnly::default(), 0)?
        };
        let (jobs, queue) = mpsc::channel::<Url>();
        let queue = Arc::new(Mutex::new(queue));
        let world = Arc::new(Self {
            entries: Mutex::default(),
            files: Mutex::default(),
            doors: Mutex::default(),
            sites: Mutex::default(),
            site: matches!(url.scheme(), "http" | "https").then(|| site(url)),
            problems: Mutex::default(),
            arrived: AtomicU64::new(0),
            kept: AtomicU64::new(0),
            full: AtomicBool::new(false),
            load: load.clone(),
            fonts: WorldFonts::default(),
            ear: Ear::default(),
            exercise: Exercise::default(),
            folder,
            host: url.host_str().map(str::to_owned),
            jobs,
        });
        for _ in 0..WORKERS {
            // A worker ends with the world, whose sender is the only one.
            let (queue, agent, load) = (queue.clone(), agent.clone(), load.clone());
            let world = Arc::downgrade(&world);
            thread::spawn(move || {
                loop {
                    let Ok(url) = lock(&queue).recv() else { return };
                    let found = load.follow(&agent, &url, |url| {
                        ensure!(
                            local || !names_local(url),
                            refused(ureq::Error::HostNotFound)
                        );
                        world.upgrade().context("stopped")?.door(&site(url))
                    });
                    let Some(world) = world.upgrade() else { return };
                    let mut entries = lock(&world.entries);
                    let Some(entry) = entries.get_mut(&url) else {
                        continue;
                    };
                    entry.fetching = false;
                    let old = match &entry.state {
                        Some(State::Ready(old)) => old.bytes.len(),
                        _ => 0,
                    };
                    let state = match found {
                        Ok(Way::Waits(site)) => {
                            entry.waits = Some(site);
                            drop(entries);
                            // The user may have answered already.
                            world.arrived.fetch_add(1, Ordering::Release);
                            continue;
                        }
                        Ok(Way::Ends(found)) if world.keep(found.bytes.len(), old) => {
                            State::Ready(found)
                        }
                        Ok(_) => {
                            world.report(format!("{url}: this world has fetched 1 GiB"));
                            State::Failed
                        }
                        Err(error) => {
                            world.report(format!("{url}: {error:#}"));
                            State::Failed
                        }
                    };
                    // A refresh that fails leaves what there was.
                    if !matches!((&entry.state, &state), (Some(_), State::Failed)) {
                        entry.state = Some(state);
                    }
                    drop(entries);
                    world.arrived.fetch_add(1, Ordering::Release);
                }
            });
        }
        Ok(world)
    }

    // Whether there is room for bytes that take the place of older ones.
    fn keep(&self, bytes: usize, old: usize) -> bool {
        let fits = |kept: u64| {
            let sum = (kept - old as u64).checked_add(bytes as u64);
            sum.filter(|&sum| sum <= KEPT)
        };
        (self.kept)
            .try_update(Ordering::Relaxed, Ordering::Relaxed, fits)
            .is_ok()
    }

    pub fn report(&self, problem: String) {
        let mut problems = lock(&self.problems);
        if problems.len() < 1000 {
            problems.push(problem);
        }
    }
    /// What could not be read since the last call.
    pub fn take_problems(&self) -> Vec<String> {
        std::mem::take(&mut lock(&self.problems))
    }
    /// Grows with every web address that has been answered.
    pub fn arrived(&self) -> u64 {
        self.arrived.load(Ordering::Acquire)
    }
    /// Addresses still on their way.
    pub fn pending(&self) -> usize {
        let entries = lock(&self.entries);
        entries.values().filter(|e| e.fetching).count()
    }

    // None while the user has not said whether the world may read the file.
    fn file(&self, url: &Url) -> Result<Option<Arc<[u8]>>> {
        let folder = self.folder.as_ref();
        let folder = folder.context("a world from the web cannot read files")?;
        // Windows signs in to a computer to look for a file there.
        ensure!(
            url.host_str() == self.host.as_deref(),
            "on another computer"
        );
        let named = url.to_file_path().ok().context("not a file address")?;
        let real = dunce::canonicalize(&named);
        // Whether there is a file is for the user to tell too.
        let path = &real
            .as_ref()
            .map_or_else(|_| nearest(&named), PathBuf::clone);
        if !path.starts_with(folder) {
            let mut doors = lock(&self.doors);
            let within = |folders: &[PathBuf]| folders.iter().any(|f| path.starts_with(f));
            if !within(&doors.allowed) {
                let asked = path.parent().context("not a file")?;
                let full = doors.asking.len() + doors.refused.len() >= DOORS;
                if full || doors.refused.iter().any(|f| f == asked) {
                    bail!("outside the world's folder {}", folder.display());
                }
                if !within(&doors.asking) {
                    doors.asking.push(asked.to_owned());
                }
                return Ok(None);
            }
        }
        read(&real.map_err(plainly)?).map(Some)
    }
    /// A folder the world waits to read.
    pub fn asking(&self) -> Option<PathBuf> {
        lock(&self.doors).asking.first().cloned()
    }
    /// What the user says about a folder and those below it.
    pub fn answer(&self, folder: PathBuf, allow: bool) {
        let mut doors = lock(&self.doors);
        doors.asking.retain(|asked| *asked != folder);
        if allow {
            doors.asking.retain(|asked| !asked.starts_with(&folder));
            doors.allowed.push(folder);
        } else {
            doors.refused.push(folder);
        }
        drop(doors);
        self.arrived.fetch_add(1, Ordering::Release);
    }
    fn door(&self, site: &str) -> Result<Door> {
        if self.site.as_deref() == Some(site) {
            return Ok(Door::Open);
        }
        let mut sites = lock(&self.sites);
        let full = sites.asking.len() + sites.refused.len() >= DOORS;
        let has = |sites: &[String]| sites.iter().any(|known| known == site);
        match self.load.sites.allows(site) {
            Some(true) => Ok(Door::Open),
            None if has(&sites.allowed) => Ok(Door::Open),
            None if has(&sites.asking) => Ok(Door::Waiting),
            None if !full && !has(&sites.refused) => {
                sites.asking.push(site.to_owned());
                Ok(Door::Waiting)
            }
            _ => bail!("this world may not load from {site}"),
        }
    }
    /// A web site the world waits to load from.
    pub fn asking_site(&self) -> Option<String> {
        let mut sites = lock(&self.sites);
        let before = sites.asking.len();
        // The settings may have changed since.
        (sites.asking).retain(|site| self.load.sites.allows(site).is_none());
        if sites.asking.len() < before {
            self.arrived.fetch_add(1, Ordering::Release);
        }
        sites.asking.first().cloned()
    }
    /// What the user says about a site.
    pub fn answer_site(&self, site: String, allow: bool) {
        let mut sites = lock(&self.sites);
        sites.asking.retain(|asked| *asked != site);
        match allow {
            true => sites.allowed.push(site),
            false => sites.refused.push(site),
        }
        drop(sites);
        self.arrived.fetch_add(1, Ordering::Release);
    }
    /// Whether an address waits for the user's answer.
    pub fn waits(&self, url: &Url) -> bool {
        let entries = lock(&self.entries);
        entries.get(url).is_some_and(|entry| entry.waits.is_some())
    }
    /// Takes over what the user said about the same file before it changed.
    pub fn keep_answers(&self, old: &Self) {
        let mut sites = lock(&old.sites).clone();
        sites.asking.clear();
        *lock(&self.sites) = sites;
        let mut doors = lock(&old.doors).clone();
        doors.asking.clear();
        *lock(&self.doors) = doors;
        self.ear.keep_answer(&old.ear);
        self.exercise.keep_answers(&old.exercise);
        self.arrived.fetch_add(1, Ordering::Release);
    }

    pub fn fetch(&self, text: &str, refresh: u64) -> Answer {
        if let Ok(data) = data_url::DataUrl::process(text) {
            return match data.decode_to_vec() {
                Ok((bytes, _)) => Answer::ready(bytes),
                Err(_) => {
                    let start: String = text.chars().take(60).collect();
                    self.report(format!("{start}…: damaged data"));
                    Answer::Failed
                }
            };
        }
        let Ok(mut url) = Url::parse(text) else {
            self.report(format!("{text}: not an address"));
            return Answer::Failed;
        };
        url.set_fragment(None);
        let mut entries = lock(&self.entries);
        if let Some(entry) = entries.get_mut(&url) {
            // A refresh joins a request that is already on its way.
            let stale = refresh > entry.refresh && !entry.fetching;
            entry.refresh = entry.refresh.max(refresh);
            if let Some(waits) = entry.waits.take() {
                match self.door(&waits) {
                    Ok(Door::Waiting) => {
                        entry.waits = Some(waits);
                        return Answer::Pending;
                    }
                    Ok(Door::Open) => {
                        entry.fetching = true;
                        let _ = self.jobs.send(url);
                        return Answer::Pending;
                    }
                    Err(error) => {
                        self.report(format!("{text}: {error:#}"));
                        entry.state.get_or_insert(State::Failed);
                    }
                }
            }
            if !stale {
                return match &entry.state {
                    _ if entry.fetching => Answer::Pending,
                    Some(State::Ready(found)) => Answer::Ready {
                        bytes: found.bytes.clone(),
                        final_url: (found.url != url).then(|| found.url.to_string()),
                    },
                    _ => Answer::Failed,
                };
            }
        }
        if entries.len() >= ADDRESSES && !entries.contains_key(&url) {
            if !self.full.swap(true, Ordering::Relaxed) {
                self.report(format!("this world asks for over {ADDRESSES} addresses"));
            }
            return Answer::Failed;
        }
        let failed = Entry {
            state: Some(State::Failed),
            fetching: false,
            waits: None,
            refresh,
        };
        match url.scheme() {
            "http" | "https" => {
                let entry = entries.entry(url.clone());
                let entry = entry.or_insert(Entry {
                    state: None,
                    ..failed
                });
                entry.fetching = true;
                let _ = self.jobs.send(url);
                Answer::Pending
            }
            "file" => match self.file(&url) {
                Ok(None) => Answer::Pending,
                Ok(Some(bytes)) => {
                    let mut files = lock(&self.files);
                    if files.len() < ADDRESSES || files.contains_key(&url) {
                        files.insert(url, bytes.len() as u64);
                    }
                    Answer::ready(bytes)
                }
                Err(error) => {
                    entries.insert(url, failed);
                    self.report(format!("{text}: {error:#}"));
                    Answer::Failed
                }
            },
            _ => {
                entries.insert(url, failed);
                self.report(format!("{text}: unknown kind of address"));
                Answer::Failed
            }
        }
    }
    /// The files the world has read so far, in the order of their addresses.
    pub fn used(&self) -> Vec<Resource> {
        let entries = lock(&self.entries);
        let web = entries.iter().filter_map(|(url, entry)| {
            let Some(State::Ready(found)) = &entry.state else {
                return None;
            };
            Some(Resource {
                url: url.clone(),
                size: found.bytes.len() as u64,
                found: Some(found.clone()),
            })
        });
        let mut used: Vec<_> = web.collect();
        used.extend(lock(&self.files).iter().map(|(url, &size)| Resource {
            url: url.clone(),
            size,
            found: None,
        }));
        used.sort_by(|a, b| a.url.cmp(&b.url));
        used
    }
    pub fn resolve(&self, request: ResourceRequest) -> Answer {
        self.fetch(request.url, request.refresh)
    }
    /// Lets go of bytes from the web. They are fetched again if asked for.
    pub fn forget(&self, url: &str) {
        let Ok(mut url) = Url::parse(url) else { return };
        url.set_fragment(None);
        let mut entries = lock(&self.entries);
        if let Some(entry) = entries.get(&url)
            && let Some(State::Ready(found)) = &entry.state
            && !entry.fetching
        {
            (self.kept).fetch_sub(found.bytes.len() as u64, Ordering::Relaxed);
            entries.remove(&url);
        }
    }
    // The bytes from before the request that is on its way.
    fn old(&self, url: &Url) -> Option<Vec<u8>> {
        match &lock(&self.entries).get(url)?.state {
            Some(State::Ready(found)) => Some(found.bytes.to_vec()),
            _ => None,
        }
    }
    /// What an address leads to from a directory.
    pub fn relative(&self, base: &str, url: &str, refresh: u64) -> Answer {
        let joined = location::resolve(base, url);
        self.fetch(joined.as_ref().map_or(url, |u| u.as_str()), refresh)
    }
}

impl Drop for World {
    fn drop(&mut self) {
        self.load.stop();
    }
}

impl Assets for World {
    fn read(&self, base: &str, url: &str, refresh: u64) -> Asset {
        match self.relative(base, url, refresh) {
            Answer::Ready { bytes, .. } => Asset::Ready(bytes.to_vec()),
            Answer::Pending => {
                let old = location::resolve(base, url).ok().and_then(|mut url| {
                    url.set_fragment(None);
                    self.old(&url)
                });
                old.map_or(Asset::Pending, Asset::Old)
            }
            Answer::Failed => Asset::Failed,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::sites::Policy;
    use std::{io::Write, net::TcpListener, time::Instant};

    // Serves every request the same reply. The count of requests comes back.
    fn serve(reply: &'static str) -> (Url, Arc<AtomicU64>) {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let url = format!("http://{}/", listener.local_addr().unwrap());
        let count = Arc::new(AtomicU64::new(0));
        let served = count.clone();
        thread::spawn(move || {
            for stream in listener.incoming() {
                let mut stream = stream.unwrap();
                let _ = stream.read(&mut [0; 4096]);
                served.fetch_add(1, Ordering::SeqCst);
                let _ = stream.write_all(reply.as_bytes());
            }
        });
        (Url::parse(&url).unwrap(), count)
    }
    fn open(url: &Url) -> Arc<World> {
        let load = Load::new(Sites::default()).unwrap();
        World::new(url, load.is_near(url), load).unwrap()
    }
    fn settle(world: &World, url: &str) -> Answer {
        let start = Instant::now();
        loop {
            match world.fetch(url, 0) {
                Answer::Pending if start.elapsed() < Duration::from_secs(20) => {
                    thread::sleep(Duration::from_millis(5));
                }
                answer => return answer,
            }
        }
    }

    #[test]
    fn web_resources_arrive_once() {
        let (server, count) =
            serve("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok");
        let world = open(&server.join("world.x3d").unwrap());
        let url = server.join("a.png#part").unwrap();
        assert!(matches!(world.fetch(url.as_str(), 0), Answer::Pending));
        for _ in 0..2 {
            let Answer::Ready { bytes, final_url } = settle(&world, url.as_str()) else {
                panic!("not ready: {:?}", world.take_problems());
            };
            assert_eq!((&bytes[..], final_url), (&b"ok"[..], None));
        }
        assert_eq!((count.load(Ordering::SeqCst), world.pending()), (1, 0));
        assert_eq!(world.arrived(), 1);
        world.forget(url.as_str());
        assert_eq!(world.kept.load(Ordering::Relaxed), 0);
        settle(&world, url.as_str());
        assert_eq!(count.load(Ordering::SeqCst), 2);
    }

    #[test]
    fn a_refresh_fetches_again_and_shows_the_old_image() {
        let (server, count) =
            serve("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok");
        let world = open(&server.join("world.x3d").unwrap());
        let (base, url) = (server.as_str(), server.join("cam.png").unwrap());
        let read = |refresh| Assets::read(&*world, base, "cam.png", refresh);
        assert!(matches!(read(0), Asset::Pending));
        settle(&world, url.as_str());
        assert!(matches!(read(5), Asset::Old(b) if b == b"ok"));
        settle(&world, url.as_str());
        for refresh in [5, 0] {
            assert!(matches!(read(refresh), Asset::Ready(_)));
        }
        assert_eq!(count.load(Ordering::SeqCst), 2);
        assert!(matches!(world.fetch(url.as_str(), 6), Answer::Pending));
        settle(&world, url.as_str());
        assert_eq!(count.load(Ordering::SeqCst), 3);
    }

    #[test]
    fn public_worlds_stay_off_the_local_network() {
        let (server, count) =
            serve("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok");
        let world = open(&Url::parse("https://192.0.2.1/world.x3d").unwrap());
        assert!(matches!(settle(&world, server.as_str()), Answer::Failed));
        assert_eq!(count.load(Ordering::SeqCst), 0);
        assert!(matches!(
            world.fetch("file:///etc/hostname", 0),
            Answer::Failed
        ));
        assert_eq!(world.take_problems().len(), 2);
        for ip in [
            "10.0.0.1",
            "169.254.169.254",
            "100.64.0.1",
            "::1",
            "fd00::1",
            "::ffff:127.0.0.1",
        ] {
            assert!(!is_public(ip.parse().unwrap()), "{ip}");
        }
        assert!(is_public("93.184.216.34".parse().unwrap()));
        assert!(is_public("2606:4700::1111".parse().unwrap()));
    }

    #[test]
    fn other_sites_wait_for_the_user() {
        let ok = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
        let (other, count) = serve(ok);
        let leads = format!(
            "HTTP/1.1 302 Found\r\nLocation: {other}b.png\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"
        );
        let (server, _) = serve(leads.leak());
        let ask = |world: &World, url: &str| {
            let start = Instant::now();
            while world.asking_site().is_none() || world.pending() > 0 {
                assert!(matches!(world.fetch(url, 0), Answer::Pending));
                assert!(
                    start.elapsed() < Duration::from_secs(20),
                    "nothing is asked"
                );
                thread::sleep(Duration::from_millis(5));
            }
            assert!(world.waits(&Url::parse(url).unwrap()));
            assert_eq!(world.asking_site(), Some(site(&other)));
            assert_eq!(count.load(Ordering::SeqCst), 0);
        };
        // An address of its own that leads to another site is asked about too.
        let (own, others) = (server.join("a.png").unwrap(), other.join("a.png").unwrap());
        for url in [&own, &others] {
            let world = open(&server);
            ask(&world, url.as_str());
            world.answer_site(site(&other), false);
            assert!(matches!(settle(&world, url.as_str()), Answer::Failed));
            assert!(world.asking_site().is_none());
            assert_eq!(world.take_problems().len(), 1);
        }
        let world = open(&server);
        ask(&world, own.as_str());
        world.answer_site(site(&other), true);
        let Answer::Ready { bytes, final_url } = settle(&world, own.as_str()) else {
            panic!("not ready: {:?}", world.take_problems());
        };
        let last = other.join("b.png").unwrap();
        assert_eq!((&bytes[..], final_url), (&b"ok"[..], Some(last.into())));
        assert!(matches!(
            settle(&world, others.as_str()),
            Answer::Ready { .. }
        ));
        // Its own server leads to itself for ever.
        let (ring, _) = serve(
            "HTTP/1.1 302 Found\r\nLocation: /\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
        );
        let world = open(&ring);
        assert!(matches!(settle(&world, ring.as_str()), Answer::Failed));
        assert!(world.take_problems()[0].contains("more than 10"));

        // The settings can answer while the question stands.
        count.store(0, Ordering::SeqCst);
        let world = open(&server);
        ask(&world, others.as_str());
        world.load.sites.set(&Policy {
            listed: site(&other),
            ..Default::default()
        });
        assert!(world.asking_site().is_none());
        assert!(matches!(
            settle(&world, others.as_str()),
            Answer::Ready { .. }
        ));
    }

    #[test]
    fn a_server_with_a_public_address_is_not_near() {
        let load = Load::new(Sites::default()).unwrap();
        let near = |text: &str| load.is_near(&Url::parse(text).unwrap());
        let found = |host, addresses: &[&str]| {
            let addresses: Vec<_> = addresses.iter().map(|a| a.parse().unwrap()).collect();
            note(&mut lock(&load.servers), host, &addresses);
        };
        found("Lan.example", &["10.0.0.1:80", "[fd00::1]:80"]);
        found("both.example", &["93.184.216.34:80", "127.0.0.1:80"]);
        found("moved.example", &["93.184.216.34:80"]);
        found("moved.example", &["127.0.0.1:80"]);
        assert!(near("http://lan.example/a.x3d") && near("http://localhost:8000/"));
        assert!(!near("http://both.example/") && !near("https://moved.example/"));
        assert!(!near("http://other.example/") && !near("file:///a.x3d"));

        let (server, _) =
            serve("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok");
        document(&server, &load).unwrap();
        assert!(load.is_near(&server));
    }

    #[test]
    fn file_worlds_stay_in_their_folder() {
        let world = open(&crate::location::file(Path::new("src/main.rs")).unwrap());
        let root = crate::location::file(Path::new("src")).unwrap();
        let read = |name: &str| Assets::read(&*world, root.as_str(), name, 0);
        assert!(matches!(read("fetch.rs"), Asset::Ready(_)));
        // There or not, the world only learns that the user has to agree.
        assert!(matches!(read("../Cargo.toml"), Asset::Pending));
        assert!(matches!(read("../missing"), Asset::Pending));
        let root = dunce::canonicalize(".").unwrap();
        assert_eq!(world.asking().as_ref(), Some(&root));
        world.answer(root.clone(), false);
        assert!(world.asking().is_none());
        assert!(matches!(read("../Cargo.toml"), Asset::Failed));
        assert!(matches!(read("file://a.b/c/d.png"), Asset::Failed));
        assert!(world.take_problems()[1].contains("another computer"));
        assert!(matches!(read("data:,a%20b"), Asset::Ready(b) if b == b"a b"));
    }

    // A server that sends a start and then nothing, until the browser hangs up.
    fn stall(start: &'static str) -> (Url, mpsc::Receiver<()>, mpsc::Receiver<()>) {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let url = format!("http://{}/a.x3d", listener.local_addr().unwrap());
        let (asked, was_asked) = mpsc::channel();
        let (left, was_left) = mpsc::channel();
        thread::spawn(move || {
            let (mut stream, _) = listener.accept().unwrap();
            let _ = stream.read(&mut [0; 4096]);
            stream.write_all(start.as_bytes()).unwrap();
            asked.send(()).unwrap();
            while stream.read(&mut [0; 64]).is_ok_and(|n| n > 0) {}
            let _ = left.send(());
        });
        (Url::parse(&url).unwrap(), was_asked, was_left)
    }
    const SOON: Duration = Duration::from_secs(5);

    #[test]
    fn a_stopped_load_hangs_up() {
        for start in [
            "",
            "HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nok",
            "HTTP/1.1 200 OK\r\nConnection: close\r\n\r\nok",
        ] {
            let (url, asked, _) = stall(start);
            let load = Load::new(Sites::default()).unwrap();
            let (done, result) = mpsc::channel();
            let stopped = load.clone();
            thread::spawn(move || done.send(document(&url, &load).is_err()).unwrap());
            asked.recv_timeout(SOON).unwrap();
            let from = Instant::now();
            while start.ends_with("ok") && stopped.progress().0 < 2 && from.elapsed() < SOON {
                thread::sleep(Duration::from_millis(5));
            }
            let expected = start.contains("Length").then_some(9);
            assert_eq!(stopped.progress().1, expected);
            stopped.stop();
            assert_eq!(result.recv_timeout(SOON), Ok(true), "{start}");
        }
    }

    #[test]
    fn a_dropped_world_hangs_up() {
        let (url, asked, left) = stall("");
        let world = open(&url);
        assert!(matches!(world.fetch(url.as_str(), 0), Answer::Pending));
        asked.recv_timeout(SOON).unwrap();
        drop(world);
        left.recv_timeout(SOON).unwrap();
    }

    #[test]
    fn a_world_keeps_so_much() {
        let world = open(&Url::parse("http://127.0.0.1/a.x3d").unwrap());
        assert!(
            world.keep(1 << 29, 0)
                && world.keep(1 << 29, 0)
                && !world.keep(1, 0)
                && world.keep(2, 2)
        );
        for i in 0..=ADDRESSES {
            world.fetch(&format!("ftp://a.b/{i}"), 0);
        }
        assert_eq!(lock(&world.entries).len(), ADDRESSES);
        let asks = |p: &String| p.contains("asks for over");
        assert!(world.take_problems().len() <= 1000);
        world.fetch("ftp://a.b/more", 0);
        assert!(!world.take_problems().iter().any(asks));
    }
}
