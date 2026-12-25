//! The thread that owns the running world, its GPU resources and its sound.
//!
//! The window sends commands and shows the last finished picture, so a slow
//! world never holds up the controls. A world that does not come back from a
//! step is left to a thread of its own, and a new thread takes over.
use crate::{
    fetch::{Load, World},
    inspect::{Inspect, Inspector, Tree},
    location,
    microphone::{Microphone, Use},
    overlay::{Counting, Marks, Statistics},
    panel::Message,
    remote::Remote,
    save::{Original, Written},
    sites::Sites,
    sound::Sound,
    source, text,
    tiles::Tiles,
    tour::{Take, Tour},
    view::{Controls, Shown, Surfaces, View},
    watch::Watch,
    world::{self, Drawn, Opened, Rejected, Surface},
};
use anyhow::{Result, anyhow, ensure};
use std::{
    cell::RefCell,
    panic::{AssertUnwindSafe, catch_unwind},
    path::PathBuf,
    sync::{
        Arc, Mutex, MutexGuard, PoisonError, Weak,
        atomic::{AtomicBool, Ordering},
        mpsc::{self, Receiver, RecvTimeoutError, Sender},
    },
    thread::{self, JoinHandle},
    time::{Duration, Instant},
};
use url::Url;
use x3d::{
    Encoding, Event, Key, NavKey, Navigation, Pointer, RenderingProperties, Request, StringKey,
    Target, Viewpoint, ViewpointStep,
    sys::{X3D_RESOURCE_REASON_UNRESOLVED, x3d_camera_data},
};
use x3d_wgpu::{
    cave::{Mode, Times},
    feed::{Headlight, Session},
    gpu::{self, Gpu, Polygons, Shaders},
    options::{self, Drawing},
    world_view::WorldView,
};

pub enum Command {
    Open(Url),
    /// Ends the load under way, and leaves a world that does not respond.
    Stop,
    /// What a load came to. Only the engine sends it.
    Opened(u64, Box<Result<Opened>>),
    /// Advance the world to now and draw it. With `tree`, keep
    /// [`Report::tree`] up to date.
    Draw {
        surface: Surface,
        tree: bool,
        shown: Shown,
    },
    Inspect(Inspect),
    /// Answers with the world as XML, as it is now. Without an answer it is
    /// not the world that runs.
    Write(Weak<World>, Sender<x3d::Result<Written>>),
    /// Lets other programs control the world, or no longer.
    Serve(bool),
    Pointer(Pointer),
    Zoom(f32),
    /// By a distance in pixels, right and down.
    Pan([f32; 2]),
    /// Forward, right and up, from -1 to 1. It lasts a moment, so repeat it.
    Travel([f32; 3]),
    /// Turns the head right and up, from -1 to 1. It lasts a moment too.
    Look([f32; 2]),
    /// One-shot view turn in radians, right and up.
    LookDelta([f32; 2]),
    NavKey(NavKey, bool),
    Key(Key, bool),
    StringKey(StringKey),
    Viewpoint(usize),
    /// To the active layer's first, last, next or previous viewpoint.
    ViewpointStep(ViewpointStep),
    Controls(Controls),
    /// Sets the world's browser option of that name: whether the window has the
    /// lists of viewpoints and navigation types.
    Dashboard(bool),
    ViewAll,
    /// Goes to the object under the pointer, or shows the whole world.
    ViewObject,
    ResetView,
    /// What the user says to the world with this [`Report::number`]. Another
    /// one that has come since does not get the answer.
    Answer(u64, Answer),
    /// Turns to the horizon.
    Level,
    /// Hands out a picture from each viewpoint, then goes back. The user's own
    /// moves end it.
    Tour(Take),
    Pause(bool),
    Volume(f32),
    /// Draws on another device from now on.
    Renew(Setup),
    /// Does not respond for so long. Only tests send it.
    Hang(Duration),
    Quit,
}

pub enum Answer {
    /// Whether the world may read a folder it asked for.
    Files(PathBuf, bool),
    /// Whether it may load from another web site.
    Site(String, bool),
    /// Whether it may hear the user.
    Microphone(bool),
    /// Whether it may exchange DIS messages at an address.
    Exercise(String, bool),
}

/// Where the engine draws, and what it calls on its thread when the report has
/// changed.
#[derive(Clone)]
pub struct Setup {
    pub device: wgpu::Device,
    pub queue: wgpu::Queue,
    pub wake: Arc<dyn Fn() + Send + Sync>,
    /// Which sites the worlds may load from without a question.
    pub(crate) sites: Sites,
    /// The device is gone, and the engine waits for a [`Command::Renew`].
    pub lost: Arc<AtomicBool>,
    pub(crate) shaders: Arc<Shaders>,
    pub(crate) _warming: Arc<Warming>,
}

/// Makes the shaders most worlds need before there is a world. The thread ends
/// with the last user of the device: a process must not end while a driver
/// compiles.
pub(crate) struct Warming {
    stop: Arc<AtomicBool>,
    thread: Option<JoinHandle<()>>,
}
impl Warming {
    fn start(device: &wgpu::Device, queue: &wgpu::Queue, shaders: &Arc<Shaders>) -> Self {
        let stop = Arc::<AtomicBool>::default();
        let (device, queue) = (device.clone(), queue.clone());
        let (shaders, stopped) = (shaders.clone(), stop.clone());
        let run = move || {
            text::find_fonts();
            // wgpu panics when the device goes away.
            let _ = catch_unwind(AssertUnwindSafe(|| {
                if let Ok(gpu) = Gpu::with_shaders(device, queue, shaders) {
                    gpu.warm_up(Mode::Smooth.samples(), gpu::COLOR, &stopped);
                }
            }));
        };
        let thread = thread::Builder::new().name("shaders".into()).spawn(run);
        Self {
            stop,
            thread: thread.ok(),
        }
    }
}
impl Drop for Warming {
    fn drop(&mut self) {
        self.stop.store(true, Ordering::Relaxed);
        if let Some(thread) = self.thread.take() {
            let _ = thread.join();
        }
    }
}

impl Setup {
    fn gpu(&self) -> Result<Gpu> {
        let mut gpu = Gpu::with_shaders(
            self.device.clone(),
            self.queue.clone(),
            self.shaders.clone(),
        )?;
        gpu.glyphs = text::texture(&self.device);
        Ok(gpu)
    }
    /// A device tells one listener of its loss, so all engines on it share a
    /// setup.
    pub fn new(
        device: wgpu::Device,
        queue: wgpu::Queue,
        wake: impl Fn() + Send + Sync + 'static,
    ) -> Self {
        let wake: Arc<dyn Fn() + Send + Sync> = Arc::new(wake);
        let lost = Arc::<AtomicBool>::default();
        let (noted, tell) = (lost.clone(), wake.clone());
        device.set_device_lost_callback(move |_, _| {
            noted.store(true, Ordering::Relaxed);
            tell();
        });
        let shaders = Arc::default();
        let warming = Warming::start(&device, &queue, &shaders);
        Self {
            device,
            queue,
            wake,
            sites: Sites::default(),
            lost,
            shaders,
            _warming: Arc::new(warming),
        }
    }
}

/// Somewhere a world wants to send the user.
#[derive(Clone, Debug, PartialEq)]
pub struct Link {
    pub url: Url,
    /// A Script asks, not the user's click.
    pub from_script: bool,
    /// The world stays, and the link gets a tab of its own.
    pub new_tab: bool,
}

#[derive(Clone)]
pub struct Picture {
    pub view: wgpu::TextureView,
    /// Its place among the pictures there have been.
    pub number: u64,
    /// What to draw over it.
    pub marks: Option<Arc<Marks>>,
}

/// What the window knows about the engine.
#[derive(Default)]
pub struct Report {
    pub picture: Option<Picture>,
    // The pictures there have been.
    drawn: u64,
    /// The picture is still one of the world before this one.
    pub stale: bool,
    pub loading: Option<Url>,
    load: Option<Arc<Load>>,
    /// What went wrong while the world went on.
    pub error: Option<String>,
    /// Why there is no world at the address opened last.
    pub failed: Option<String>,
    /// The line of its file where the reader stopped, from 1.
    pub failed_line: Option<usize>,
    /// Which of the worlds there have been is running.
    pub number: u64,
    /// The address of the running world, and its title or the description a
    /// Script gave it.
    pub world: Option<(Url, String)>,
    /// The world's file, where it is text.
    pub source: Option<Arc<str>>,
    /// What a copy of the world is made of.
    pub(crate) original: Option<Original>,
    /// The file that did not open, where it is text.
    pub rejected: Option<Arc<str>>,
    pub viewpoints: Vec<Viewpoint>,
    pub navigation: Option<Navigation>,
    pub controls: Controls,
    /// Whether the world is drawn with a headlight.
    pub headlight: bool,
    /// The world's browser option, TRUE unless a Script or the user changed it.
    pub dashboard: bool,
    pub camera: Option<x3d_camera_data>,
    pub target: Target,
    /// While it is asked for with each [`Command::Draw`].
    pub tree: Option<Arc<Tree>>,
    /// While other programs may control the world.
    pub remote: Option<Remote>,
    /// While they are asked for with each [`Command::Draw`].
    pub statistics: Option<Statistics>,
    /// The viewpoints a [`Command::Tour`] has a picture from, and all of them.
    pub tour: Option<(usize, usize)>,
    /// Resources on their way.
    pub pending: usize,
    /// The loudest sample since the last tick, from 0 to 1.
    pub loudness: f32,
    /// Another world is here since the window last looked. What was said before
    /// is not about it.
    pub fresh: bool,
    /// Taken by the window.
    pub messages: Vec<Message>,
    /// What the world's Scripts printed. Taken by the window too.
    pub printed: Vec<String>,
    pub links: Vec<Link>,
    /// A folder outside its own that the world waits to read.
    pub asking: Option<PathBuf>,
    /// Another web site the world waits to load from.
    pub site: Option<String>,
    pub(crate) microphone: Use,
    /// Where the world wants to exchange DIS messages.
    pub exercise: Option<String>,
    /// Since when the engine has been at one step, and how long that may take.
    busy: Option<(Instant, Duration)>,
    running: Option<Arc<Load>>,
}

impl Report {
    /// The text of the file that the window is about.
    pub fn text(&self) -> Option<&Arc<str>> {
        match self.failed {
            Some(_) => self.rejected.as_ref(),
            None => self.source.as_ref(),
        }
    }
    /// For how long the world has not responded, once that is worth telling.
    pub fn unresponsive(&self) -> Option<Duration> {
        let (since, patience) = self.busy?;
        let busy = since.elapsed();
        (busy >= patience).then_some(busy)
    }
    /// The bytes of the loading world that are here, and how many there are
    /// where the server says so.
    pub fn progress(&self) -> Option<(u64, Option<u64>)> {
        self.load.as_ref().map(|load| load.progress())
    }
}

const STEP: Duration = Duration::from_secs(3);
/// The first picture of a world waits for the driver's shader compiler.
const DRAWING: Duration = Duration::from_secs(30);
/// How long closing waits for a world's last step.
const FAREWELL: Duration = Duration::from_millis(500);

pub struct Engine {
    report: Arc<Mutex<Report>>,
    worker: RefCell<Worker>,
}

/// The engine's thread, as the window sees it.
struct Worker {
    setup: Setup,
    commands: Sender<Command>,
    thread: Option<JoinHandle<()>>,
    abandoned: Arc<AtomicBool>,
    paused: bool,
    volume: f32,
}

impl Engine {
    pub fn new(setup: Setup) -> Self {
        let report = Arc::default();
        Self {
            worker: RefCell::new(Worker::start(setup, &report, false, 1.)),
            report,
        }
    }
    pub fn send(&self, command: Command) {
        let mut worker = self.worker.borrow_mut();
        match &command {
            Command::Open(_) | Command::Stop => {
                let mut report = lock(&self.report);
                report.loading = match &command {
                    Command::Open(url) => Some(url.clone()),
                    _ => None,
                };
                if let Some(load) = report.load.take() {
                    load.stop();
                }
                let ended = worker.thread.as_ref().is_none_or(JoinHandle::is_finished);
                if ended || report.unresponsive().is_some() {
                    worker.abandon(&mut report);
                    drop(report);
                    let (setup, paused, volume) =
                        (worker.setup.clone(), worker.paused, worker.volume);
                    *worker = Worker::start(setup, &self.report, paused, volume);
                }
            }
            Command::Pause(paused) => worker.paused = *paused,
            Command::Volume(volume) => worker.volume = *volume,
            Command::Renew(setup) => worker.setup = setup.clone(),
            _ => {}
        }
        // The thread only ends early after a failure it has reported.
        let _ = worker.commands.send(command);
    }
    pub fn report(&self) -> MutexGuard<'_, Report> {
        lock(&self.report)
    }
}
impl Drop for Engine {
    fn drop(&mut self) {
        let worker = self.worker.get_mut();
        let mut report = lock(&self.report);
        if let Some(load) = report.load.take() {
            load.stop();
        }
        let stuck = report.unresponsive().is_some();
        worker.abandon(&mut report);
        drop(report);
        let _ = worker.commands.send(Command::Quit);
        let from = Instant::now();
        while let Some(thread) = &worker.thread
            && !stuck
            && !thread.is_finished()
            && from.elapsed() < FAREWELL
        {
            thread::sleep(Duration::from_millis(2));
        }
    }
}

impl Worker {
    fn start(setup: Setup, report: &Arc<Mutex<Report>>, paused: bool, volume: f32) -> Self {
        let (commands, inbox) = mpsc::channel();
        let abandoned = Arc::<AtomicBool>::default();
        let outlet = Outlet {
            report: report.clone(),
            abandoned: abandoned.clone(),
            nowhere: Mutex::default(),
        };
        let (sender, on) = (commands.clone(), setup.clone());
        let run = move || {
            let gpu = on.gpu();
            let (wake, lost, sites) = (on.wake, on.lost, on.sites);
            match gpu {
                Ok(gpu) => {
                    let (drawn, number) = {
                        let report = outlet.report();
                        (report.drawn, report.number)
                    };
                    let state = State {
                        gpu,
                        commands: sender,
                        drawn,
                        outlet,
                        wake,
                        lost,
                        sites,
                        running: None,
                        sound: None,
                        sound_at: None,
                        silent: None,
                        opening: None,
                        generation: 0,
                        number,
                        surface: Surface {
                            size: [800, 600],
                            scale: 1.,
                        },
                        shown: Shown::default(),
                        wanted: None,
                        stirred: false,
                        painted: None,
                        paused,
                        volume,
                        pictures: [None, None],
                        renewed: None,
                    };
                    state.run(&inbox);
                }
                Err(error) => {
                    outlet.report().failed = Some(format!("{error:#}"));
                    wake();
                }
            }
        };
        let thread = thread::Builder::new().name("world".into()).spawn(run);
        Self {
            setup,
            commands,
            thread: thread.ok(),
            abandoned,
            paused,
            volume,
        }
    }

    // The thread cannot be killed. It goes on until the world lets go of it,
    // and what it reports then is lost.
    fn abandon(&self, report: &mut Report) {
        self.abandoned.store(true, Ordering::Relaxed);
        if let Some(running) = &report.running {
            running.stop();
        }
        *report = Report {
            drawn: report.drawn,
            number: report.number,
            messages: std::mem::take(&mut report.messages),
            failed: Some("The world did not respond and was closed.".into()),
            ..Default::default()
        };
        let _ = self.commands.send(Command::Quit);
    }
}

/// The report as the engine's thread sees it.
struct Outlet {
    report: Arc<Mutex<Report>>,
    // Set under the report's lock.
    abandoned: Arc<AtomicBool>,
    nowhere: Mutex<Report>,
}
impl Outlet {
    fn report(&self) -> MutexGuard<'_, Report> {
        let report = lock(&self.report);
        if self.abandoned.load(Ordering::Relaxed) {
            drop(report);
            return lock(&self.nowhere);
        }
        report
    }
}

fn lock(report: &Mutex<Report>) -> MutexGuard<'_, Report> {
    report.lock().unwrap_or_else(PoisonError::into_inner)
}

/// How long the world stands still when no picture is asked for: a hidden
/// window's world keeps its sound.
const HIDDEN: Duration = Duration::from_millis(30);
/// How often a world that stands still is looked at for a change, and drawn
/// without one.
const LOOK: Duration = Duration::from_millis(16);
const REST: Duration = Duration::from_millis(250);
/// A window that shows the world asks for the next picture sooner than this,
/// which is also less than [`STEERED`].
const SEEN: Duration = Duration::from_millis(250);
/// The shortest time between two looks for images that have arrived.
const IMAGES: Duration = Duration::from_millis(500);
/// How long a Travel or a Look lasts.
const STEERED: Duration = Duration::from_millis(300);
/// The time between two tries to open the sound device.
const SOUND: Duration = Duration::from_secs(5);
/// A device lost again within this time after a new one was made is taken for
/// the world's doing.
const LOST_AGAIN: Duration = Duration::from_secs(30);
/// Links the window has not looked at.
const LINKS: usize = 16;

struct Running {
    url: Url,
    view: WorldView,
    assets: Arc<World>,
    tiles: Option<Tiles>,
    watch: Option<Watch>,
    time: f64, // `world::now`, less the time spent paused
    last: Instant,
    // Web answers seen by the last look at each.
    arrived_images: u64,
    arrived_bounds: u64,
    images_at: Instant,
    /// How long the last draw that looked for them took.
    images_took: Duration,
    // Shows all of a model that came without a camera until the user moves.
    frame_all: bool,
    listed: Option<Instant>,
    controls: Controls,
    /// The last Travel or Look.
    steered: Option<Instant>,
    inspector: Inspector,
    microphone: Microphone,
    counting: Counting,
    tour: Option<Tour>,
    /// What the Scripts were last told of the drawing.
    told: Drawing,
}

// A load under way.
struct Opening {
    load: Arc<Load>,
    // Reloads the running world's file, so the view stays.
    again: bool,
}

struct State {
    gpu: Gpu,
    commands: Sender<Command>,
    outlet: Outlet,
    wake: Arc<dyn Fn() + Send + Sync>,
    lost: Arc<AtomicBool>,
    sites: Sites,
    running: Option<Running>,
    sound: Option<Sound>,
    sound_at: Option<Instant>,
    /// Why there is no sound, until a world is heard to need it.
    silent: Option<String>,
    opening: Option<Opening>,
    generation: u64,
    number: u64,
    surface: Surface,
    shown: Shown,
    // The window waits for a picture, with the nodes or without.
    wanted: Option<bool>,
    // Something happened that the next picture may show, or the report.
    stirred: bool,
    painted: Option<Instant>,
    paused: bool,
    volume: f32,
    // The window may still show the last one, so two take turns.
    pictures: [Option<wgpu::TextureView>; 2],
    drawn: u64,
    renewed: Option<Instant>,
}

// What Scripts read about the renderer.
fn properties(gpu: &Gpu, drawing: Drawing) -> RenderingProperties {
    let limits = gpu.device.limits();
    let side = limits.max_texture_dimension_2d;
    RenderingProperties {
        max_texture_size: [side, side],
        texture_units: limits.max_sampled_textures_per_shader_stage,
        // Rgba8Unorm.
        color_depth: 32,
        antialiased: drawing.antialiased,
        shading: drawing.shading,
        ..Default::default()
    }
}

impl State {
    fn run(mut self, inbox: &Receiver<Command>) {
        let mut advanced = Instant::now();
        loop {
            self.outlet.report().busy = None;
            let pause = if self.wanted.is_some() { LOOK } else { HIDDEN };
            let next = inbox.recv_timeout(pause.saturating_sub(advanced.elapsed()));
            self.outlet.report().busy = Some((Instant::now(), STEP));
            let mut next = match next {
                Ok(command) => Some(command),
                Err(RecvTimeoutError::Timeout) => None,
                Err(RecvTimeoutError::Disconnected) => return,
            };
            while let Some(command) = next {
                match command {
                    Command::Quit => return,
                    Command::Draw {
                        surface,
                        tree,
                        shown,
                    } => {
                        self.wanted = Some(tree);
                        self.stirred |= surface != self.surface || shown != self.shown;
                        self.surface = surface;
                        self.shown = shown;
                    }
                    command => {
                        self.stirred = true;
                        if let Err(error) = self.apply(command) {
                            self.message(format!("{error:#}"));
                        }
                    }
                }
                next = inbox.try_recv().ok();
            }
            // Input alone does not hold up a world nobody draws.
            if let Some(tree) = self.wanted {
                advanced = Instant::now();
                self.advance(true, tree);
            } else if advanced.elapsed() >= HIDDEN {
                advanced = Instant::now();
                match self.painted.is_some_and(|at| at.elapsed() < SEEN) {
                    true => self.sound_on(),
                    false => self.advance(false, false),
                }
            }
        }
    }

    fn offer(&self) -> Drawn {
        let mut options = options::offered(&self.gpu.device);
        options.push(("Dashboard".into(), "TRUE".into()));
        Drawn {
            properties: properties(&self.gpu, Drawing::default()),
            options,
        }
    }

    fn message(&self, text: String) {
        let mut report = self.outlet.report();
        if report.messages.len() < 1000 {
            report.messages.push(Message::problem(&text));
        }
    }

    fn apply(&mut self, command: Command) -> Result<()> {
        match command {
            Command::Open(url) => return self.open(url, false),
            Command::Stop => {
                self.stop();
                return Ok(());
            }
            Command::Opened(generation, opened) => {
                // The window may have stopped it after it was sent.
                let wanted = self.outlet.report().load.is_some();
                if generation == self.generation && wanted {
                    self.opened(*opened);
                }
                return Ok(());
            }
            Command::Renew(setup) => return self.renew(setup),
            Command::Hang(time) => thread::sleep(time),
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
                | Command::Travel(_)
                | Command::Look(_)
                | Command::LookDelta(_)
                | Command::NavKey(..)
                | Command::ResetView
                | Command::Level
        ) || matches!(command, Command::Pointer(p) if p.button)
        {
            running.frame_all = false;
            running.tour = None;
        }
        match command {
            Command::Pointer(pointer) => world.set_pointer(pointer)?,
            Command::Zoom(amount) => world.zoom(amount)?,
            Command::Pan(by) => world.pan(by)?,
            Command::Travel([forward, right, up]) => {
                world.travel(forward, right, up)?;
                running.steered = Some(Instant::now());
            }
            Command::LookDelta([right, up]) => world.look_delta(right, up)?,
            Command::Look([right, up]) => {
                world.look(right, up)?;
                running.steered = Some(Instant::now());
            }
            Command::NavKey(key, down) => world.nav_key(key, down)?,
            Command::Key(key, down) => world.key(key, down)?,
            Command::StringKey(key) => world.string_key(key)?,
            Command::Viewpoint(index) => {
                running.tour = None;
                world.bind_viewpoint(index)?;
                running.listed = None;
            }
            Command::ViewpointStep(step) => {
                running.tour = None;
                world.change_viewpoint(step, None)?;
                running.listed = None;
            }
            Command::Controls(controls) => {
                controls.apply(&mut world)?;
                running.controls = controls;
                running.listed = None;
            }
            Command::Dashboard(on) => {
                world.set_browser_option("Dashboard", if on { "TRUE" } else { "FALSE" })?;
            }
            Command::ViewAll => world.view_all()?,
            Command::ViewObject => world.view_object()?,
            Command::ResetView => world.reset_view()?,
            Command::Answer(number, answer) if number == self.number => match answer {
                Answer::Microphone(allow) => running.assets.ear.allow(allow),
                Answer::Exercise(address, allow) => {
                    running.assets.exercise.answer(address, allow);
                    world.reopen_dis()?;
                }
                Answer::Files(folder, allow) => running.assets.answer(folder, allow),
                Answer::Site(site, allow) => running.assets.answer_site(site, allow),
            },
            Command::Serve(on) => {
                self.outlet.report().remote = match on {
                    true => Some(Remote::start(&mut world, None)?),
                    false => {
                        world.stop_serving()?;
                        None
                    }
                };
            }
            Command::Tour(take) => {
                let home = View::of(&world, running.frame_all, running.controls)?;
                running.tour = Tour::start(&mut world, home, take)?;
            }
            Command::Write(wanted, answer) if wanted.as_ptr() == Arc::as_ptr(&running.assets) => {
                let text = world.write(None, Encoding::Xml);
                let _ = answer.send(text.map(|(text, omitted)| Written {
                    text,
                    omitted: omitted.into_iter().map(|d| d.message).collect(),
                }));
            }
            Command::Level => world.level_view()?,
            Command::Inspect(command) => {
                let change = running.inspector.apply(&mut world, command)?;
                if let Some(change) = change
                    && let Some(original) = &mut self.outlet.report().original
                {
                    original.change(change);
                }
            }
            _ => {}
        }
        Ok(())
    }

    // Whatever was loading is no longer wanted, and dropped if it still comes.
    fn stop(&mut self) {
        self.generation += 1;
        if let Some(opening) = self.opening.take() {
            opening.load.stop();
            let mut report = self.outlet.report();
            report.loading = None;
            report.load = None;
        }
    }

    fn open(&mut self, url: Url, again: bool) -> Result<()> {
        self.stop();
        let load = Load::new(self.sites.clone())?;
        self.opening = Some(Opening {
            load: load.clone(),
            again,
        });
        let mut report = self.outlet.report();
        report.loading = Some(url.clone());
        report.load = Some(load.clone());
        report.error = None;
        report.rejected = None;
        report.failed = None;
        report.failed_line = None;
        let (generation, surface, drawn) = (self.generation, self.surface, self.offer());
        let commands = self.commands.clone();
        thread::spawn(move || {
            let opened = Box::new(world::open(&url, surface, drawn, load));
            let _ = commands.send(Command::Opened(generation, opened));
        });
        Ok(())
    }

    fn opened(&mut self, opened: Result<Opened>) {
        let again = self.opening.take().is_some_and(|o| o.again);
        let (mut messages, mut source, mut original) = (Vec::new(), None, None);
        let result = opened.and_then(|opened| {
            (messages, source, original) = (opened.problems, opened.source, opened.original);
            let (mut view, mut inspected, mut remote) = (None, None, None);
            if let Some(running) = &self.running
                && again
            {
                opened.assets.keep_answers(&running.assets);
                let world = running.view.session().world.borrow();
                view = Some(View::of(&world, running.frame_all, running.controls)?);
                inspected = Some(running.inspector.paths(&world));
                remote = self.outlet.report().remote.clone();
            }
            let model = opened.model;
            self.show(opened.session, opened.assets, &opened.url, view, model)?;
            self.number += 1;
            if let Some(running) = &mut self.running {
                running.watch = opened.watch;
                running.tiles = opened.tiles;
                if let Some(inspected) = inspected {
                    let world = running.view.session().world.borrow();
                    running.inspector = Inspector::at(&world, inspected);
                }
                if let Some(remote) = remote {
                    let mut world = running.view.session().world.borrow_mut();
                    match Remote::start(&mut world, Some(remote.token)) {
                        Ok(remote) => self.outlet.report().remote = Some(remote),
                        Err(error) => {
                            let text = format!("no remote control: {error:#}");
                            messages.push(Message::problem(&text));
                        }
                    }
                }
            }
            Ok((opened.url, opened.title))
        });
        let mut report = self.outlet.report();
        report.loading = None;
        report.load = None;
        match result {
            Ok(world) => {
                report.world = Some(world);
                report.number = self.number;
                report.source = source;
                report.original = original;
                report.tree = None;
                report.messages = messages;
                report.printed.clear();
                report.links.clear();
                report.fresh = true;
                report.stale = !again && report.picture.is_some();
                report.asking = None;
                report.site = None;
                report.microphone = Use::None;
                report.exercise = None;
                drop(report);
                // The window may still wait for a picture of a world that ended.
                self.advance(true, false);
            }
            Err(error) => {
                let rejected = error.downcast_ref::<Rejected>();
                let line = rejected.and_then(|r| r.line());
                let rejected = rejected.and_then(|r| r.source.clone());
                let error = Some(format!("{error:#}"));
                if again {
                    // The lines in the message are those of the file as it is.
                    if rejected.is_some() {
                        report.source = rejected;
                    }
                    let message = error.as_deref().map(Message::problem);
                    report.messages.extend(message.map(|m| m.at(line)));
                    report.error = error;
                } else {
                    report.failed = error;
                    report.failed_line = line;
                    report.rejected = rejected;
                }
                drop(report);
                (self.wake)();
            }
        }
    }

    fn show(
        &mut self,
        mut world: x3d::Session,
        assets: Arc<World>,
        url: &Url,
        view: Option<View>,
        model: bool,
    ) -> Result<()> {
        // A world without a Viewpoint starts at the default one (7.2.2).
        let mut frame_all = model && world.viewpoints()?.is_empty();
        let mut controls = Controls::default();
        if let Some(view) = view {
            view.apply(&mut world)?;
            frame_all &= view.frame_all;
            controls = view.controls;
        }
        // The old world ends before the new one makes its first sound.
        self.running = None;
        {
            let mut report = self.outlet.report();
            report.running = Some(assets.load.clone());
            report.remote = None;
        }
        self.sound_at = None;
        assets.fonts.draw_on(&self.gpu.queue, &self.gpu.glyphs);
        let session = Session::attach(world, assets.clone());
        session.decode_in_background();
        let now = Instant::now();
        self.running = Some(Running {
            url: url.clone(),
            view: WorldView::new(session, Mode::Smooth),
            assets,
            tiles: None,
            watch: None,
            time: world::now(),
            last: now,
            arrived_images: 0,
            arrived_bounds: u64::MAX,
            images_at: now,
            images_took: Duration::ZERO,
            frame_all,
            listed: None,
            controls,
            steered: None,
            inspector: Inspector::default(),
            microphone: Microphone::default(),
            counting: Counting::default(),
            tour: None,
            told: Drawing::default(),
        });
        Ok(())
    }

    // The world and its time go on. Everything on the old device is made again.
    fn renew(&mut self, setup: Setup) -> Result<()> {
        let gpu = setup.gpu();
        self.wake = setup.wake;
        self.lost = setup.lost;
        self.pictures = [None, None];
        let mut report = self.outlet.report();
        (report.picture, report.stale) = (None, false);
        drop(report);
        self.gpu = gpu?;
        let again = self.renewed.replace(Instant::now());
        if again.is_some_and(|at| at.elapsed() < LOST_AGAIN) {
            self.end("the graphics device was lost twice, so the world is closed".into());
        } else if let Some(running) = &mut self.running {
            (running.assets.fonts).draw_on(&self.gpu.queue, &self.gpu.glyphs);
            running.view = WorldView::new(running.view.session().clone(), Mode::Smooth);
            self.advance(true, false);
        }
        Ok(())
    }

    fn end(&mut self, error: String) {
        self.running = None;
        let mut report = self.outlet.report();
        report.failed = Some(error);
        report.world = None;
        report.running = None;
        report.tree = None;
        report.remote = None;
        report.tour = None;
    }

    // A device that goes away, or was never there, is tried again now and then.
    fn listen(&mut self) {
        if self.sound.as_ref().is_some_and(Sound::ended) {
            self.sound = None;
            self.message("the sound device is gone".into());
        }
        if self.sound.is_some() || self.sound_at.is_some_and(|at| at.elapsed() < SOUND) {
            return;
        }
        let first = self.sound_at.replace(Instant::now()).is_none();
        match Sound::open() {
            Ok(sound) => (self.sound, self.silent) = (Some(sound), None),
            Err(error) if first => self.silent = Some(format!("no sound: {error:#}")),
            Err(_) => {}
        }
    }

    // One step of the world. A failure ends it, and the window says why.
    fn advance(&mut self, draw: bool, tree: bool) {
        let told = self.step(draw, tree).unwrap_or_else(|error| {
            self.end(format!("the world stopped: {error:#}"));
            draw
        });
        if told {
            self.wanted = None;
            self.stirred = false;
            (self.wake)();
        }
    }

    // Between two pictures only the sound goes on. The renderer would miss what a
    // tick changes, and read the whole world again for the next picture.
    fn sound_on(&mut self) {
        self.listen();
        let (Some(running), Some(sound), false) = (&mut self.running, &mut self.sound, self.paused)
        else {
            return;
        };
        let session = running.view.session();
        let result = session.update_movies().and_then(|()| {
            let mut world = session.world.borrow_mut();
            let (microphone, ear) = (&mut running.microphone, &running.assets.ear);
            sound.render(&mut world, self.volume, microphone, ear)
        });
        if let Err(error) = result {
            self.end(format!("the world stopped: {error:#}"));
            (self.wake)();
        }
    }

    /// True when there is a new picture, or none to be had. A world that stands
    /// still keeps the window waiting for a while.
    fn step(&mut self, draw: bool, inspect: bool) -> Result<bool> {
        if self.running.is_none() {
            return Ok(draw);
        }
        self.listen();
        let Some(running) = &mut self.running else {
            return Ok(draw);
        };
        let changed = running.watch.as_mut().is_some_and(Watch::changed);
        let changed = changed.then(|| running.url.clone());
        let elapsed = running.last.elapsed().as_secs_f64();
        running.last = Instant::now();
        let from = Instant::now();
        let events = {
            let mut world = running.view.session().world.borrow_mut();
            let Surface { size, scale } = self.surface;
            world.set_surface(size, scale)?;
            // The user goes on moving in a paused world.
            match self.paused {
                true => world.advance_viewer(elapsed)?,
                false => running.time += elapsed,
            }
            if running.frame_all && running.arrived_bounds != running.assets.arrived() {
                running.arrived_bounds = running.assets.arrived();
                world.view_all()?;
            }
            if running.steered.is_some_and(|at| at.elapsed() > STEERED) {
                running.steered = None;
                world.travel(0., 0., 0.)?;
                world.look(0., 0.)?;
            }
            let mut failures = Vec::new();
            if draw && let Some(tiles) = &mut running.tiles {
                failures = tiles.update(&mut world, size, &running.assets)?;
            }
            world.tick(running.time)?;
            ensure!(!running.assets.load.stopped(), "stopped");
            let loudness = match &mut self.sound {
                Some(sound) if !self.paused => {
                    let microphone = &mut running.microphone;
                    sound.render(&mut world, self.volume, microphone, &running.assets.ear)?
                }
                _ => 0.,
            };
            let mut messages = running.assets.take_problems();
            if self.silent.is_some() && !self.paused {
                let mut unheard = vec![0.; (elapsed.min(0.1) * 48000.) as usize];
                world.render_audio(&mut unheard, 1, 48000.)?;
                if unheard.iter().any(|&sample| sample != 0.) {
                    messages.extend(self.silent.take());
                }
            }
            let (microphone, problem) = running.microphone.follow(&running.assets.ear);
            messages.extend(problem);
            let messages = messages.iter().map(|text| Message::problem(text));
            let mut messages: Vec<_> = messages.collect();
            if !messages.is_empty()
                && let Some(source) = self.outlet.report().source.clone()
            {
                // Each looks through the whole text.
                for message in messages.iter_mut().take(32) {
                    message.line = source::locate(&source, &mut message.text);
                }
            }
            messages.extend(failures.iter().map(|text| Message::problem(text)));
            let log = world.take_script_log()?;
            for p in world.take_load_problems()? {
                // The fetch that failed has told why.
                let told = p.detail.starts_with("could not load '");
                if p.reason != X3D_RESOURCE_REASON_UNRESOLVED || !told {
                    let place = [p.node_type.as_str(), p.node_def.as_str()].join(" ");
                    let parts = [place.trim(), &p.url, &p.detail];
                    let parts: Vec<_> = parts.into_iter().filter(|p| !p.is_empty()).collect();
                    let line = p.line.map(|line| line as usize);
                    messages.push(Message::problem(&parts.join(": ")).at(line));
                }
            }
            let tree = match inspect {
                true => running.inspector.look(&world)?,
                false => None,
            };
            let description = world.description()?;
            let mut report = self.outlet.report();
            if !description.is_empty()
                && let Some((_, title)) = &mut report.world
            {
                *title = description;
            }
            report.loudness = loudness;
            let decoding = running.tiles.as_ref().is_some_and(|tiles| tiles.pending);
            report.microphone = microphone;
            report.exercise = running.assets.exercise.asking();
            report.asking = running.assets.asking();
            report.site = running.assets.asking_site();
            report.pending =
                (running.assets.pending() + running.view.session().decoding()).max(decoding.into());
            let target = world.target()?;
            self.stirred |= target != report.target || !messages.is_empty() || !log.is_empty();
            report.target = target;
            report.camera = Some(world.camera()?);
            if tree.is_some() {
                report.tree = tree;
            }
            report.controls = running.controls;
            report.headlight = running.view.headlight();
            report.dashboard = world.browser_option("Dashboard")? == "TRUE";
            if (running.listed).is_none_or(|at| at.elapsed() > Duration::from_millis(250)) {
                running.listed = Some(Instant::now());
                report.viewpoints = world.viewpoints()?;
                report.navigation = Some(world.navigation()?);
            }
            let room = 1000usize.saturating_sub(report.messages.len());
            report.messages.extend(messages.into_iter().take(room));
            let room = 1000usize.saturating_sub(report.printed.len());
            (report.printed).extend(log.lines().take(room).map(str::to_owned));
            world.take_events()
        };
        running.counting.stepped(from.elapsed());
        let mut drawn = Ok(false);
        if draw {
            self.outlet.report().busy = Some((Instant::now(), DRAWING));
            // wgpu panics where it cannot return an error, as when the device
            // goes away between two calls.
            drawn = catch_unwind(AssertUnwindSafe(|| self.draw()))
                .unwrap_or_else(|_| Err(anyhow!("the renderer failed")));
            self.outlet.report().busy = Some((Instant::now(), STEP));
        }
        let told = *drawn.as_ref().unwrap_or(&true);
        if let Err(error) = drawn {
            // The device tells of its loss when it is polled.
            let _ = self.gpu.device.poll(wgpu::PollType::Poll);
            if !self.lost.load(Ordering::Relaxed) {
                return Err(error);
            }
        }
        if let Some(running) = &self.running {
            let session = running.view.session();
            if !draw {
                // The movies of a hidden window are still heard.
                session.update_movies()?;
            }
            for problem in session.take_problems() {
                self.message(problem);
            }
        }
        self.follow(events)?;
        if let Some(url) = changed
            && self.opening.is_none()
        {
            self.open(url, true)?;
        }
        Ok(told)
    }

    /// False without a new picture: the last one still shows the world.
    fn draw(&mut self) -> Result<bool> {
        let (gpu, size) = (&self.gpu, self.surface.size);
        let Some(running) = &mut self.running else {
            return Ok(true);
        };
        let turn = self.drawn as usize % 2;
        let fits = |view: &wgpu::TextureView| {
            let texture = view.texture();
            [texture.width(), texture.height()] == size
        };
        let kept = self.pictures[turn].take().filter(fits);
        let color = &*self.pictures[turn].insert(kept.unwrap_or_else(|| {
            let texture = gpu::texture(&gpu.device, [size[0], size[1], 1], gpu::COLOR, 1, 1);
            gpu::level(&texture, 0, 0)
        }));
        let arrived = running.assets.arrived();
        // In a large world a look can take long. Most frames go without one.
        let pause = IMAGES.max(running.images_took * 4);
        let look = running.view.session().awaits_images()
            && running.arrived_images != arrived
            && (running.assets.pending() == 0 || running.images_at.elapsed() > pause);
        if look {
            running.arrived_images = arrived;
            running.images_at = Instant::now();
            running.view.reload_images();
        }
        running
            .view
            .set_headlight(match running.controls.headlight {
                None => Headlight::Scene,
                Some(true) => Headlight::On,
                Some(false) => Headlight::Off,
            });
        running.view.set_polygons(match self.shown.surfaces {
            Surfaces::Filled => Polygons::Filled,
            Surfaces::Wireframe => Polygons::Lines,
            // 3 pixels of a display without scaling.
            Surfaces::Points => {
                Polygons::Points((3. * self.surface.scale * 72. / 96.).round().max(1.) as u32)
            }
        });
        let from = Instant::now();
        let mut times = Times::default();
        running.view.update(gpu)?;
        // The numbers count frames, and a viewpoint's mark can move by itself.
        let measured = self.shown.statistics || self.shown.viewpoints;
        let rested = self.painted.is_none_or(|at| at.elapsed() >= REST);
        if running.view.still() && !(self.stirred || rested || measured || running.tour.is_some()) {
            let mut world = running.view.session().world.borrow_mut();
            running.assets.fonts.load(&mut world, &running.assets)?;
            return Ok(false);
        }
        running.view.draw_updated(gpu, color, &mut times)?;
        if look {
            running.images_took = running.images_at.elapsed();
        }
        let statistics = match self.shown.statistics {
            true => (running.counting).drawn(from.elapsed(), &times, &running.view),
            false => {
                running.counting = Counting::default();
                None
            }
        };
        let marks = Marks::of(&running.view, size, self.shown)?;
        let mut world = running.view.session().world.borrow_mut();
        running.assets.fonts.load(&mut world, &running.assets)?;
        let drawing = running.view.drawing();
        if std::mem::replace(&mut running.told, drawing) != drawing {
            world.set_rendering(&properties(gpu, drawing))?;
        }
        if let Some(tour) = &mut running.tour {
            let session = running.view.session();
            let pending =
                running.assets.pending() + session.decoding() > 0 || running.view.moving();
            if !tour.look(&mut world, color, pending)? {
                running.tour = None;
            }
        }
        let tour = running.tour.as_ref().map(Tour::progress);
        drop(world);
        self.drawn += 1;
        let mut report = self.outlet.report();
        report.drawn = self.drawn;
        report.stale = false;
        report.picture = Some(Picture {
            view: color.clone(),
            number: self.drawn,
            marks: marks.map(Arc::new),
        });
        report.statistics = statistics;
        report.tour = tour;
        drop(report);
        self.painted = Some(Instant::now());
        Ok(true)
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
                    let Some(running) = &mut self.running else {
                        continue;
                    };
                    let (url, assets) = (running.url.clone(), running.assets.clone());
                    let watch = running.watch.take();
                    let world = world::start(doc, &url, self.surface, self.offer(), &assets)?;
                    self.show(world, assets, &url, None, false)?;
                    if let Some(running) = &mut self.running {
                        running.watch = watch;
                    }
                    let mut report = self.outlet.report();
                    report.tree = None;
                    if let Some(original) = &mut report.original {
                        original.replaced = true;
                        original.changes.clear();
                    }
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
        let base = match Url::parse(&request.base) {
            Ok(_) => &request.base,
            Err(_) => running.url.as_str(),
        };
        let mut found = (request.urls.iter()).filter_map(|url| location::resolve(base, url).ok());
        match found.find(|url| location::may_open(&running.url, url)) {
            Some(url) => {
                let mut report = self.outlet.report();
                if report.links.len() < LINKS {
                    report.links.push(Link {
                        url,
                        from_script,
                        new_tab: location::new_tab(&request.parameters),
                    });
                }
            }
            None => self.message(format!(
                "cannot follow the link {}",
                request.urls.join(", ")
            )),
        }
    }
}
