//! One tab: a running world, its history and what it said.
use crate::{
    engine::{Command, Engine, Link, Picture, Setup},
    input::Input,
    location,
    overlay::Marks,
    panel::{self, Message},
    status,
    store::Place,
    view,
    world::Surface,
};
use eframe::{
    egui::{self, Vec2},
    egui_wgpu::RenderState,
};
use std::{
    cell::LazyCell,
    sync::Arc,
    time::{Duration, Instant},
};
use url::Url;
use x3d::{Node, Pointer};

/// Addresses to go back to. A Script can add them without end.
const HISTORY: usize = 200;
/// Messages kept, the newest.
const MESSAGES: usize = 1000;
/// How long the status row tells of an error.
const ERROR: Duration = Duration::from_secs(10);
/// How long the last picture of a world that has ended takes to fade, in seconds.
const FADE: f32 = 0.2;

struct Shown {
    picture: Picture,
    texture: egui::TextureId,
}

pub struct Tab {
    /// Its place among the tabs there have been.
    pub number: u64,
    /// Made when the tab first comes to the front.
    pub engine: LazyCell<Engine, Box<dyn FnOnce() -> Engine>>,
    pub(crate) started: bool,
    // One texture for each of the engine's pictures.
    shown: Vec<Shown>,
    // The picture asked for last. The next is asked for once it is here.
    awaited: Option<u64>,
    pub(crate) input: Input,
    pub(crate) address: String,
    /// The address the user typed last, if it is none.
    pub(crate) mistyped: Option<String>,
    history: Vec<Url>,
    at: usize,
    // The world and its title at the last look.
    world: Option<(Url, String)>,
    // The address of the world that ran when the user last left one.
    settled: Option<Url>,
    /// What the world printed and what went wrong in it.
    pub messages: Vec<Message>,
    // What the status row tells, and since when.
    error: Option<(String, Instant)>,
    pub(crate) paused: bool,
    /// What the View menu shows beside the world itself.
    pub(crate) show: view::Shown,
    /// The marked line of the source, from 1, and whether it is still to be
    /// scrolled to.
    pub(crate) line: Option<(usize, bool)>,
    /// The next click in the world finds a node.
    pub(crate) finding: bool,
    /// The nodes found that way and shown so far.
    pub(crate) found: u64,
    /// The field the user is typing into, and what is there so far.
    pub(crate) typed: Option<(Node, String, String)>,
    /// What a Script wants to open.
    pub(crate) wanted: Option<Link>,
    /// The user has said no to a Script of this world.
    pub(crate) refused: bool,
    /// When the last page was opened for a Script.
    pub(crate) opened: Option<Instant>,
}

impl Tab {
    /// A tab for an address, or an empty one. Nothing loads before it starts.
    pub fn new(number: u64, engine: Box<dyn FnOnce() -> Engine>, url: Option<Url>) -> Self {
        Self {
            number,
            engine: LazyCell::new(engine),
            started: false,
            shown: Vec::new(),
            awaited: None,
            input: Input::default(),
            address: url.as_ref().map(location::shown).unwrap_or_default(),
            mistyped: None,
            history: url.into_iter().collect(),
            at: 0,
            world: None,
            settled: None,
            messages: Vec::new(),
            error: None,
            paused: false,
            show: view::Shown::default(),
            line: None,
            finding: false,
            found: 0,
            typed: None,
            wanted: None,
            refused: false,
            opened: None,
        }
    }

    pub fn start(&mut self, volume: f32) {
        if !self.started {
            self.started = true;
            self.engine.send(Command::Volume(volume));
            self.reload();
        }
    }

    /// Goes on with a new device.
    pub fn renew(&mut self, setup: &Setup) {
        let setup = setup.clone();
        self.shown.clear();
        self.awaited = None;
        if self.started {
            self.engine.send(Command::Renew(setup));
        } else {
            self.engine = LazyCell::new(Box::new(|| Engine::new(setup)));
        }
    }

    /// Goes to an address, forgetting the ones ahead in the history.
    pub fn open(&mut self, url: Url) {
        self.history.truncate(self.at + 1);
        if self.history.len() == HISTORY {
            self.history.remove(0);
            self.at = self.at.saturating_sub(1);
        }
        self.history.push(url);
        self.go(self.history.len() - 1);
    }
    fn go(&mut self, at: usize) {
        let Some(url) = self.history.get(at) else {
            return;
        };
        let shown = {
            let report = self.engine.report();
            report.world.is_some() && report.loading.is_none() && report.failed.is_none()
        };
        if shown {
            self.settled = self.history.get(self.at).cloned();
        }
        self.at = at;
        self.address = location::shown(url);
        self.wanted = None;
        self.refused = false;
        self.engine.send(Command::Open(url.clone()));
    }
    /// The address of the world, or of the one on its way.
    pub fn url(&self) -> Option<&Url> {
        self.history.get(self.at)
    }
    pub fn back(&mut self) {
        if self.has_past() {
            self.go(self.at - 1);
        }
    }
    pub fn forward(&mut self) {
        self.go(self.at + 1);
    }
    pub fn reload(&mut self) {
        self.go(self.at);
    }
    pub fn has_past(&self) -> bool {
        self.at > 0
    }
    pub fn has_future(&self) -> bool {
        self.at + 1 < self.history.len()
    }

    pub fn open_outside(&mut self, url: &Url) {
        let opened = match url.scheme() {
            "http" | "https" => webbrowser::open(url.as_str()),
            "mailto" => location::open_email(url),
            _ => Err(std::io::Error::other("not a world")),
        };
        if let Err(error) = opened {
            let text = format!("{url}: {error}");
            panel::add(&mut self.messages, Message::problem(&text));
        }
    }

    /// Ends a load. The world before it goes on.
    pub fn stop(&mut self) {
        self.engine.send(Command::Stop);
        self.settle();
    }
    /// Leaves a failed address for the world that is still running.
    pub fn settle(&mut self) {
        let mut report = self.engine.report();
        let Some(url) = self.settled.clone().filter(|_| report.world.is_some()) else {
            return;
        };
        report.failed = None;
        drop(report);
        if self.history.get(self.at) != Some(&url) {
            self.at = match self.history.iter().rposition(|u| *u == url) {
                Some(at) => at,
                None => {
                    self.history.push(url.clone());
                    self.history.len() - 1
                }
            };
        }
        self.address = location::shown(&url);
    }

    fn world_title(&self) -> Option<String> {
        if !self.started {
            return None;
        }
        let report = self.engine.report();
        let world = report.world.as_ref().filter(|_| report.failed.is_none());
        world.map(|w| w.1.clone())
    }
    pub fn title(&self) -> String {
        self.world_title()
            .or_else(|| self.url().map(location::name))
            .unwrap_or_else(|| "New tab".into())
    }

    /// The world that has come up since the last call.
    pub fn arrival(&mut self) -> Option<Place> {
        if !self.started {
            return None;
        }
        let world = self.engine.report().world.clone();
        if world == self.world {
            return None;
        }
        self.world = world;
        let (_, title) = self.world.as_ref()?;
        Place::new(self.url()?, title)
    }

    /// Takes in what the engine reports. The links to follow come back.
    pub fn collect(&mut self) -> Vec<Link> {
        if !self.started {
            return Vec::new();
        }
        let mut report = self.engine.report();
        let problems = std::mem::take(&mut report.messages);
        let printed = std::mem::take(&mut report.printed);
        let links = std::mem::take(&mut report.links);
        if std::mem::take(&mut report.fresh) {
            self.messages.clear();
            self.line = None;
            // The world before asked for that.
            self.wanted = None;
            self.refused = false;
        }
        let since = self
            .error
            .take()
            .filter(|e| Some(&e.0) == report.error.as_ref());
        let since = since.map_or_else(Instant::now, |e| e.1);
        if since.elapsed() >= ERROR {
            report.error = None;
        }
        self.error = report.error.clone().map(|error| (error, since));
        drop(report);
        let problems = problems.iter().map(|text| Message::problem(text));
        for message in problems.chain(printed.iter().map(|text| Message::printed(text))) {
            panel::add(&mut self.messages, message);
        }
        let excess = self.messages.len().saturating_sub(MESSAGES);
        self.messages.drain(..excess);
        links
    }

    /// Lets go of the keys and the pointer: another tab comes to the front.
    pub fn leave(&mut self) {
        if !self.started {
            return;
        }
        self.input.release_all(&self.engine);
        self.input = Input::default();
        self.engine.send(Command::Pointer(Pointer::default()));
    }

    /// Frees the window's textures.
    pub fn close(self, render: &RenderState) {
        let mut renderer = render.renderer.write();
        for shown in &self.shown {
            renderer.free_texture(&shown.texture);
        }
    }

    pub(crate) fn has_picture(&self) -> bool {
        !self.shown.is_empty()
    }

    // The engine's newest picture. It draws into one while another is shown.
    fn picture(&mut self, render: &RenderState) -> Option<(egui::TextureId, Option<Arc<Marks>>)> {
        let picture = self.engine.report().picture.clone()?;
        let marks = picture.marks.clone();
        if self.awaited.is_none_or(|n| picture.number >= n) {
            self.awaited = None;
        }
        if let Some(shown) = (self.shown.iter_mut()).find(|s| s.picture.view == picture.view) {
            shown.picture = picture;
            return Some((shown.texture, marks));
        }
        let mut renderer = render.renderer.write();
        if self.shown.len() == 2 {
            let old = usize::from(self.shown[0].picture.number > self.shown[1].picture.number);
            renderer.free_texture(&self.shown.remove(old).texture);
        }
        let nearest = wgpu::FilterMode::Nearest;
        let texture = renderer.register_native_texture(&render.device, &picture.view, nearest);
        self.shown.push(Shown { picture, texture });
        Some((texture, marks))
    }

    /// Shows the world and gives it the pointer and the keys. `tree` asks for
    /// its nodes too.
    pub fn draw(&mut self, ui: &mut egui::Ui, render: &RenderState, tree: bool) {
        self.finding &= tree;
        let scale = ui.pixels_per_point();
        let room = ui.available_size();
        let limit = render.device.limits().max_texture_dimension_2d;
        let size = [room.x, room.y].map(|n| ((n * scale).round() as u32).clamp(1, limit));
        let picture = self.picture(render);
        let number = self.shown.iter().map(|s| s.picture.number).max();
        if self.engine.report().world.is_some() && self.awaited.is_none() {
            self.awaited = Some(number.unwrap_or(0) + 1);
            // One CSS pixel is 3/4 of a point.
            let scale = scale * 96. / 72.;
            let surface = Surface { size, scale };
            self.engine.send(Command::Draw {
                surface,
                tree,
                shown: self.show,
            });
        }
        let rect = egui::Rect::from_min_size(ui.cursor().min, room);
        let id = ui.scope_id().with(self.number);
        let response = ui.interact(rect, id, egui::Sense::click_and_drag());
        if let Some((texture, marks)) = &picture {
            let whole = egui::Rect::from_min_max(egui::Pos2::ZERO, egui::pos2(1., 1.));
            ui.painter()
                .image(*texture, rect, whole, egui::Color32::WHITE);
            if let Some(marks) = marks {
                marks.paint(&ui.painter().with_clip_rect(rect), rect);
            }
        }
        // What is left of the world before must not pass for the new one.
        let stale = picture.is_some() && self.engine.report().stale;
        let fade = if stale { FADE } else { 0. };
        let faded = ui
            .ctx()
            .animate_bool_with_time(id.with("stale"), stale, fade);
        if stale {
            let veil = ui.visuals().panel_fill.gamma_multiply(0.85 * faded);
            ui.painter().rect_filled(rect, 0., veil);
        }
        let arriving = {
            let report = self.engine.report();
            let arriving = report
                .loading
                .as_ref()
                .or(report.world.as_ref().map(|w| &w.0));
            arriving.map(|url| (location::name(url), status::progress(&report)))
        };
        if (picture.is_none() || faded == 1.)
            && let Some((name, progress)) = arriving
        {
            let middle = egui::Rect::from_center_size(rect.center(), egui::vec2(room.x, 80.));
            ui.scope_builder(egui::UiBuilder::new().max_rect(middle), |ui| {
                ui.vertical_centered(|ui| {
                    ui.add(egui::Spinner::new().size(32.));
                    ui.add_space(8.);
                    let text = egui::RichText::new(format!("Opening {name}")).strong();
                    ui.add(egui::Label::new(text).truncate());
                    ui.weak(progress);
                });
            });
        }
        let info = || egui::WidgetInfo::labeled(egui::Role::Image, true, "World");
        response.widget_info(info);
        let hover = {
            let target = &self.engine.report().target;
            target.anchor || target.sensor
        };
        if self.finding && response.hovered() {
            ui.ctx().set_cursor_icon(egui::CursorIcon::Crosshair);
        } else if hover && response.hovered() {
            ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
        }
        let pixels = Vec2::new(
            size[0] as f32 / room.x.max(1.),
            size[1] as f32 / room.y.max(1.),
        );
        let finding = &mut self.finding;
        (self.input).update(ui, &response, pixels, &self.engine, finding);
        if self.awaited.is_some() {
            // A stuck world does not wake the window that tells of it.
            ui.ctx().request_repaint_after(Duration::from_secs(1));
        }
    }
}
