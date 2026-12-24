//! The thread that owns the running world, its GPU resources and its sound.
//!
//! The window sends commands and shows the last finished picture, so a slow
//! world never holds up the controls.
use crate::{
    fetch::World,
    location,
    sound::Sound,
    world::{self, Opened, Surface},
};
use anyhow::Result;
use std::{
    sync::{
        Arc, Mutex, MutexGuard, PoisonError,
        mpsc::{self, Receiver, RecvTimeoutError, Sender},
    },
    thread::{self, JoinHandle},
    time::{Duration, Instant},
};
use url::Url;
use x3d::{
    Event, Key, NavKey, NavMode, Navigation, Pointer, RenderingProperties, Request, StringKey,
    Target, Viewpoint, ViewpointStep,
};
use x3d_wgpu::{
    cave::Mode,
    feed::Session,
    gpu::{self, Gpu},
    world_view::WorldView,
};

pub enum Command {
    Open(Url),
    Opened(u64, Box<Result<Opened>>),
    /// Advance the world to now and draw it.
    Draw(Surface),
    Pointer(Pointer),
    Zoom(f32),
    /// By a distance in pixels, right and down.
    Pan([f32; 2]),
    NavKey(NavKey, bool),
    Key(Key, bool),
    StringKey(StringKey),
    /// Analog turning in [-1, 1] right and up, until the next one.
    Look([f32; 2]),
    Viewpoint(usize),
    /// To the active layer's first, last, next or previous viewpoint.
    ViewpointStep(ViewpointStep),
    Navigation(Option<NavMode>),
    ViewAll,
    ResetView,
    Pause(bool),
    Volume(f32),
    Quit,
}

/// Somewhere a world wants to send the user.
#[derive(Clone, Debug, PartialEq)]
pub struct Link {
    pub url: Url,
    /// A Script asks, not the user's click.
    pub from_script: bool,
}

#[derive(Clone)]
pub struct Picture {
    pub view: wgpu::TextureView,
    /// Its place among the pictures there have been.
    pub number: u64,
}

/// What the window knows about the engine.
#[derive(Default)]
pub struct Report {
    pub picture: Option<Picture>,
    pub loading: Option<Url>,
    pub error: Option<String>,
    /// The address of the running world, and its title or the description a
    /// Script gave it.
    pub world: Option<(Url, String)>,
    pub viewpoints: Vec<Viewpoint>,
    pub navigation: Option<Navigation>,
    pub target: Target,
    /// Resources on their way.
    pub pending: usize,
    /// The loudest sample since the last tick, from 0 to 1.
    pub loudness: f32,
    /// Taken by the window.
    pub messages: Vec<String>,
    pub links: Vec<Link>,
}

pub struct Engine {
    commands: Sender<Command>,
    report: Arc<Mutex<Report>>,
    thread: Option<JoinHandle<()>>,
}

impl Engine {
    /// `wake` runs on the engine's thread when the report has changed.
    pub fn new(device: wgpu::Device, queue: wgpu::Queue, wake: impl Fn() + Send + 'static) -> Self {
        let (commands, inbox) = mpsc::channel();
        let report = Arc::<Mutex<Report>>::default();
        let (sender, shared) = (commands.clone(), report.clone());
        let run = move || {
            let result = Gpu::from_device(device, queue).map(|gpu| {
                let state = State {
                    gpu,
                    commands: sender,
                    report: shared.clone(),
                    wake: &wake,
                    running: None,
                    sound: None,
                    generation: 0,
                    surface: Surface {
                        size: [800, 600],
                        scale: 1.,
                    },
                    paused: false,
                    volume: 1.,
                    pictures: Vec::new(),
                    drawn: 0,
                };
                state.run(&inbox);
            });
            if let Err(error) = result {
                lock(&shared).error = Some(format!("{error:#}"));
                wake();
            }
        };
        let thread = thread::Builder::new().name("world".into()).spawn(run);
        Self {
            commands,
            report,
            thread: thread.ok(),
        }
    }
    pub fn send(&self, command: Command) {
        // The thread only ends early after a failure it has reported.
        let _ = self.commands.send(command);
    }
    pub fn report(&self) -> MutexGuard<'_, Report> {
        lock(&self.report)
    }
}
impl Drop for Engine {
    fn drop(&mut self) {
        self.send(Command::Quit);
        if let Some(thread) = self.thread.take() {
            let _ = thread.join();
        }
    }
}

fn lock(report: &Mutex<Report>) -> MutexGuard<'_, Report> {
    report.lock().unwrap_or_else(PoisonError::into_inner)
}

/// How long the world stands still when no picture is asked for: a hidden
/// window's world keeps its sound.
const HIDDEN: Duration = Duration::from_millis(30);
/// The shortest time between two rebuilds for images that have arrived.
const IMAGES: Duration = Duration::from_millis(500);

struct Running {
    url: Url,
    view: WorldView,
    assets: Arc<World>,
    time: f64,
    last: Instant,
    // Web answers seen by the last look at each.
    arrived_images: u64,
    arrived_bounds: u64,
    images_at: Instant,
    // Without a Viewpoint the whole world is shown until the user moves.
    frame_all: bool,
    listed: Option<Instant>,
}

struct State<'a> {
    gpu: Gpu,
    commands: Sender<Command>,
    report: Arc<Mutex<Report>>,
    wake: &'a dyn Fn(),
    running: Option<Running>,
    sound: Option<Sound>,
    generation: u64,
    surface: Surface,
    paused: bool,
    volume: f32,
    // The window may still show the last one, so two take turns.
    pictures: Vec<wgpu::TextureView>,
    drawn: u64,
}

impl State<'_> {
    fn run(mut self, inbox: &Receiver<Command>) {
        loop {
            let mut draw = false;
            let mut next = match inbox.recv_timeout(HIDDEN) {
                Ok(command) => Some(command),
                Err(RecvTimeoutError::Timeout) => {
                    self.advance(false);
                    continue;
                }
                Err(RecvTimeoutError::Disconnected) => return,
            };
            while let Some(command) = next {
                match command {
                    Command::Quit => return,
                    Command::Draw(surface) => {
                        draw = true;
                        self.surface = surface;
                    }
                    command => {
                        if let Err(error) = self.apply(command) {
                            self.message(format!("{error:#}"));
                        }
                    }
                }
                next = inbox.try_recv().ok();
            }
            if draw {
                self.advance(true);
            }
        }
    }

    fn drawing(&self) -> RenderingProperties {
        let limits = self.gpu.device.limits();
        let side = limits.max_texture_dimension_2d;
        RenderingProperties {
            max_texture_size: [side, side],
            texture_units: limits.max_sampled_textures_per_shader_stage,
            // Rgba8Unorm, four samples a pixel.
            color_depth: 32,
            antialiased: true,
            ..Default::default()
        }
    }

    fn message(&self, text: String) {
        let mut report = lock(&self.report);
        if report.messages.len() < 1000 {
            report.messages.push(text);
        }
    }

    fn apply(&mut self, command: Command) -> Result<()> {
        match command {
            Command::Open(url) => {
                self.generation += 1;
                let (generation, surface, drawn) = (self.generation, self.surface, self.drawing());
                let commands = self.commands.clone();
                let mut report = lock(&self.report);
                report.loading = Some(url.clone());
                report.error = None;
                // A world that is no longer wanted is dropped when it is ready.
                thread::spawn(move || {
                    let opened = Box::new(world::open(&url, surface, drawn));
                    let _ = commands.send(Command::Opened(generation, opened));
                });
                return Ok(());
            }
            Command::Opened(generation, opened) => {
                if generation == self.generation {
                    self.opened(*opened);
                }
                return Ok(());
            }
            Command::Pause(paused) => self.paused = paused,
            Command::Volume(volume) => self.volume = volume,
            _ => {}
        }
        let Some(running) = &mut self.running else {
            return Ok(());
        };
        let mut world = running.view.session().world.borrow_mut();
        if matches!(
            command,
            Command::Zoom(_)
                | Command::Pan(_)
                | Command::NavKey(..)
                | Command::Look(_)
                | Command::ResetView
        ) || matches!(command, Command::Pointer(p) if p.button)
        {
            running.frame_all = false;
        }
        match command {
            Command::Pointer(pointer) => world.set_pointer(pointer)?,
            Command::Zoom(amount) => world.zoom(amount)?,
            Command::Pan(by) => world.pan(by)?,
            Command::NavKey(key, down) => world.nav_key(key, down)?,
            Command::Key(key, down) => world.key(key, down)?,
            Command::StringKey(key) => world.string_key(key)?,
            Command::Viewpoint(index) => {
                world.bind_viewpoint(index)?;
                running.listed = None;
            }
            Command::ViewpointStep(step) => {
                world.change_viewpoint(step, None)?;
                running.listed = None;
            }
            Command::Look([right, up]) => world.look(right, up)?,
            Command::Navigation(mode) => {
                world.set_navigation(mode)?;
                running.listed = None;
            }
            Command::ViewAll => world.view_all()?,
            Command::ResetView => world.reset_view()?,
            _ => {}
        }
        Ok(())
    }

    fn opened(&mut self, opened: Result<Opened>) {
        let mut messages = Vec::new();
        let result = opened.and_then(|opened| {
            messages = opened.problems;
            self.show(opened.session, opened.assets, &opened.url)?;
            Ok((opened.url, opened.title))
        });
        let mut report = lock(&self.report);
        report.loading = None;
        match result {
            Ok(world) => {
                report.world = Some(world);
                report.messages = messages;
            }
            Err(error) => report.error = Some(format!("{error:#}")),
        }
        drop(report);
        (self.wake)();
    }

    fn show(&mut self, world: x3d::Session, assets: Arc<World>, url: &Url) -> Result<()> {
        let frame_all = world.viewpoints()?.is_empty();
        // The old world ends before the new one makes its first sound.
        self.running = None;
        if self.sound.is_none() {
            match Sound::open() {
                Ok(sound) => self.sound = Some(sound),
                Err(error) => self.message(format!("no sound: {error:#}")),
            }
        }
        let now = Instant::now();
        self.running = Some(Running {
            url: url.clone(),
            view: WorldView::new(Session::attach(world, assets.clone()), Mode::Smooth),
            assets,
            time: 0.,
            last: now,
            arrived_images: 0,
            arrived_bounds: u64::MAX,
            images_at: now,
            frame_all,
            listed: None,
        });
        Ok(())
    }

    // One step of the world. A failure ends it, and the window says why.
    fn advance(&mut self, draw: bool) {
        if let Err(error) = self.step(draw) {
            self.running = None;
            let mut report = lock(&self.report);
            report.error = Some(format!("the world stopped: {error:#}"));
            report.world = None;
        }
        if draw {
            (self.wake)();
        }
    }

    fn step(&mut self, draw: bool) -> Result<()> {
        let Some(running) = &mut self.running else {
            return Ok(());
        };
        let elapsed = running.last.elapsed().as_secs_f64();
        running.last = Instant::now();
        let events = {
            let mut world = running.view.session().world.borrow_mut();
            let Surface { size, scale } = self.surface;
            world.set_surface(size, scale)?;
            if !self.paused {
                running.time += elapsed;
            }
            if running.frame_all && running.arrived_bounds != running.assets.arrived() {
                running.arrived_bounds = running.assets.arrived();
                world.view_all()?;
            }
            world.tick(running.time)?;
            let loudness = match &mut self.sound {
                Some(sound) if !self.paused => sound.render(&mut world, self.volume)?,
                _ => 0.,
            };
            let mut messages = running.assets.take_problems();
            let log = world.take_script_log()?;
            messages.extend(log.lines().map(str::to_owned));
            for p in world.take_load_problems()? {
                let place = [p.node_type.as_str(), p.node_def.as_str()].join(" ");
                messages.push(format!("{}: {}: {}", place.trim(), p.url, p.detail));
            }
            let description = world.description()?;
            let mut report = lock(&self.report);
            if !description.is_empty()
                && let Some((_, title)) = &mut report.world
            {
                *title = description;
            }
            report.loudness = loudness;
            report.pending = running.assets.pending();
            report.target = world.target()?;
            if (running.listed).is_none_or(|at| at.elapsed() > Duration::from_millis(250)) {
                running.listed = Some(Instant::now());
                report.viewpoints = world.viewpoints()?;
                report.navigation = Some(world.navigation()?);
            }
            let room = 1000usize.saturating_sub(report.messages.len());
            report.messages.extend(messages.into_iter().take(room));
            world.take_events()
        };
        if draw {
            self.draw()?;
        }
        if let Some(running) = &self.running {
            let session = running.view.session();
            if !draw {
                // The movies of a hidden window are still heard.
                session.update_movies()?;
            }
            for problem in session.take_movie_problems() {
                self.message(problem);
            }
        }
        self.follow(events)
    }

    fn draw(&mut self) -> Result<()> {
        let (gpu, size) = (&self.gpu, self.surface.size);
        let Some(running) = &mut self.running else {
            return Ok(());
        };
        let turn = self.drawn as usize % 2;
        let fits = |view: &wgpu::TextureView| {
            let texture = view.texture();
            [texture.width(), texture.height()] == size
        };
        if !self.pictures.get(turn).is_some_and(fits) {
            let texture = gpu::texture(&gpu.device, [size[0], size[1], 1], gpu::COLOR, 1, 1);
            let picture = gpu::level(&texture, 0, 0);
            if turn < self.pictures.len() {
                self.pictures[turn] = picture;
            } else {
                self.pictures.push(picture);
            }
        }
        let arrived = running.assets.arrived();
        if running.view.session().awaits_images()
            && running.arrived_images != arrived
            && (running.assets.pending() == 0 || running.images_at.elapsed() > IMAGES)
        {
            running.arrived_images = arrived;
            running.images_at = Instant::now();
            running.view.reload_images();
        }
        let color = &self.pictures[turn];
        running.view.draw(gpu, color, &mut Default::default())?;
        self.drawn += 1;
        lock(&self.report).picture = Some(Picture {
            view: color.clone(),
            number: self.drawn,
        });
        Ok(())
    }

    fn follow(&mut self, events: Vec<Event>) -> Result<()> {
        for event in events {
            match event {
                Event::Anchor(request) => self.link(&request, false),
                Event::LoadUrl(request) => self.link(&request, true),
                Event::ReplaceWorld(Err(error)) => {
                    self.message(format!("replaceWorld: {error}"));
                }
                Event::ReplaceWorld(Ok(doc)) => {
                    let Some(running) = &self.running else {
                        continue;
                    };
                    let (url, assets) = (running.url.clone(), running.assets.clone());
                    let world = world::start(doc, &url, self.surface, self.drawing())?;
                    self.show(world, assets, &url)?;
                }
            }
        }
        Ok(())
    }

    // The first address in the list this browser may go to.
    fn link(&self, request: &Request, from_script: bool) {
        let Some(running) = &self.running else {
            return;
        };
        let base = Url::parse(&request.base).unwrap_or_else(|_| running.url.clone());
        let mut found = request.urls.iter().filter_map(|url| base.join(url).ok());
        match found.find(|url| location::may_open(&running.url, url)) {
            Some(url) => lock(&self.report).links.push(Link { url, from_script }),
            None => self.message(format!(
                "cannot follow the link {}",
                request.urls.join(", ")
            )),
        }
    }
}
