//! The window: its tabs, its keys and what fills it.
use crate::{
    engine::{Command, Engine, Link, Setup},
    examples::Examples,
    input, keys, location,
    pad::Pad,
    panel::{self, Message, Panel},
    permit::{Asked, Grant},
    save::{Copy, ENCODINGS, Format, Saved},
    shot,
    sites::Sites,
    source::Source,
    status,
    store::{self, Item, Place, Session, Settings, Store},
    style,
    tab::Tab,
    toolbar::full_screen,
};
use anyhow::{Context, Result};
use eframe::{
    egui::{self, Key, Modifiers, ViewportCommand},
    egui_wgpu::{RenderState, WgpuSetup, WgpuSetupCreateNew},
};
use std::{
    path::PathBuf,
    sync::{Arc, atomic::Ordering, mpsc},
    thread,
    time::{Duration, Instant},
};
use url::Url;
use x3d_wgpu::gpu::{self, Gpu};

/// Each tab has a thread and its share of the graphics memory.
pub const TABS: usize = 32;

/// How often the size and the tabs are written while they change.
const SAVE: Duration = Duration::from_secs(2);

/// How long the status row tells of a saved file.
const NOTICE: Duration = Duration::from_secs(6);

const NO_PICTURES: &str = "this system has no folder for pictures";

/// The window's device, with what the world renderer needs.
pub fn wgpu_setup() -> WgpuSetup {
    let mut setup = WgpuSetupCreateNew::without_display_handle();
    setup.instance_descriptor.backends = gpu::BACKENDS;
    setup.device_descriptor = Arc::new(|adapter| wgpu::DeviceDescriptor {
        required_features: Gpu::FEATURES | (Gpu::OUTLINES & adapter.features()),
        required_limits: adapter.limits(),
        ..Default::default()
    });
    WgpuSetup::CreateNew(setup)
}

fn setup(render: &RenderState, ctx: &egui::Context, sites: &Sites) -> Setup {
    let ctx = ctx.clone();
    let (device, queue) = (render.device.clone(), render.queue.clone());
    Setup {
        sites: sites.clone(),
        ..Setup::new(device, queue, move || ctx.request_repaint())
    }
}

/// What a thread of the window has written.
enum Done {
    File(Saved),
    Pictures(usize, PathBuf),
}

pub struct App {
    // Never empty.
    pub(crate) tabs: Vec<Tab>,
    pub(crate) front: usize,
    opened: u64,
    ctx: egui::Context,
    pub render: RenderState,
    // All tabs draw on the window's device.
    setup: Setup,
    pad: Pad,
    title: String,
    // The front world has the mouse.
    captured: bool,
    // Brings the front tab's button and the address field into play.
    pub(crate) reveal: bool,
    pub(crate) to_address: bool,
    // The address field has just taken the keys.
    pub(crate) new_focus: bool,
    pub(crate) panel: Option<Panel>,
    pub(crate) problems_only: bool,
    // The text in the panel, split into lines.
    pub(crate) source: Option<Source>,
    pub(crate) notice: Option<(String, Instant)>,
    saved: (mpsc::Sender<Result<Done>>, mpsc::Receiver<Result<Done>>),
    /// The copy the user is asked about.
    pub(crate) copy: Option<Copy>,
    pub(crate) show_settings: bool,
    pub(crate) show_keys: bool,
    pub(crate) show_remote: bool,
    pub(crate) show_about: bool,
    // What the tabs play at.
    volume: f32,
    pub(crate) store: Store,
    pub settings: Settings,
    saved_settings: Settings,
    pub bookmarks: Vec<Place>,
    pub recent: Vec<Place>,
    pub(crate) grants: Vec<Grant>,
    pub(crate) examples: Examples,
    pub(crate) asked: Option<Asked>,
    session: Session,
    saved_session: Session,
    saved_at: Instant,
    picked: (mpsc::Sender<PathBuf>, mpsc::Receiver<PathBuf>),
}

impl App {
    /// A browser that keeps nothing between runs.
    pub fn new(cc: &eframe::CreationContext<'_>, address: Option<Url>) -> Result<Self> {
        Self::with_store(cc, address, Store::default())
    }

    pub fn with_store(
        cc: &eframe::CreationContext<'_>,
        address: Option<Url>,
        store: Store,
    ) -> Result<Self> {
        style::apply(&cc.egui_ctx);
        let settings: Settings = store.read(Item::Settings).unwrap_or_default();
        let session: Session = store.read(Item::Session).unwrap_or_default();
        let read = |item| store.read(item).unwrap_or_default();
        let render = cc.wgpu_render_state.clone().context("no graphics device")?;
        let sites = Sites::default();
        sites.set(&settings.sites);
        let mut app = Self {
            tabs: Vec::new(),
            front: 0,
            opened: 0,
            ctx: cc.egui_ctx.clone(),
            setup: setup(&render, &cc.egui_ctx, &sites),
            render,
            pad: Pad::default(),
            title: String::new(),
            captured: false,
            reveal: false,
            to_address: false,
            new_focus: false,
            panel: None,
            problems_only: false,
            source: None,
            notice: None,
            saved: mpsc::channel(),
            copy: None,
            show_settings: false,
            show_keys: false,
            show_remote: false,
            show_about: false,
            volume: settings.loudness(),
            bookmarks: read(Item::Bookmarks),
            recent: read(Item::Recent),
            grants: store.read(Item::Permissions).unwrap_or_default(),
            examples: Examples::read(),
            asked: None,
            store,
            saved_settings: settings.clone(),
            settings,
            saved_session: session.clone(),
            session,
            saved_at: Instant::now(),
            picked: mpsc::channel(),
        };
        if app.settings.restore_tabs {
            for url in app.session.tabs.clone().into_iter().take(TABS - 1) {
                app.add_tab(Some(url));
            }
        }
        if app.tabs.is_empty() || address.is_some() {
            app.add_tab(address);
            app.show(app.tabs.len() - 1);
        } else {
            app.show(app.session.front.min(app.tabs.len() - 1));
        }
        app.to_address = app.tab().url().is_none();
        Ok(app)
    }

    /// The window's device is gone.
    pub fn lost(&self) -> bool {
        self.setup.lost.load(Ordering::Relaxed)
    }
    /// Goes on in a new window, on a new device.
    pub fn renew(&mut self, cc: &eframe::CreationContext<'_>) -> Result<()> {
        style::apply(&cc.egui_ctx);
        self.ctx = cc.egui_ctx.clone();
        self.render = cc.wgpu_render_state.clone().context("no graphics device")?;
        self.setup = setup(&self.render, &cc.egui_ctx, &self.setup.sites);
        self.title.clear();
        self.examples.renew();
        for tab in &mut self.tabs {
            tab.renew(&self.setup);
        }
        let text = "the graphics device was lost and is replaced";
        panel::add(&mut self.tab_mut().messages, Message::problem(text));
        Ok(())
    }

    /// The tab in front.
    pub fn tab(&self) -> &Tab {
        &self.tabs[self.front]
    }
    pub fn tab_mut(&mut self) -> &mut Tab {
        &mut self.tabs[self.front]
    }

    fn add_tab(&mut self, url: Option<Url>) {
        let setup = self.setup.clone();
        self.opened += 1;
        let engine = Box::new(|| Engine::new(setup));
        self.tabs.push(Tab::new(self.opened, engine, url));
    }
    /// Opens a tab in front, unless there are too many.
    pub fn open_tab(&mut self, url: Option<Url>) {
        if self.tabs.len() >= TABS {
            let full = format!("there are {TABS} tabs, close one first");
            self.tab().engine.report().error = Some(full);
            return;
        }
        self.to_address = url.is_none();
        self.add_tab(url);
        self.show(self.tabs.len() - 1);
    }
    pub(crate) fn show(&mut self, at: usize) {
        if at != self.front {
            self.tab_mut().leave();
            self.front = at;
        }
        let volume = self.settings.loudness();
        self.tab_mut().start(volume);
        self.reveal = true;
    }
    /// Closes a tab, and the window with the last one.
    pub(crate) fn close(&mut self, ctx: &egui::Context, at: usize) {
        if self.tabs.len() == 1 {
            ctx.send_viewport_cmd(ViewportCommand::Close);
            return;
        }
        self.tabs.remove(at).close(&self.render);
        if self.front > at || self.front == self.tabs.len() {
            self.front -= 1;
        }
        self.show(self.front);
    }

    /// Changes the bookmarks or the recent worlds, here and in the file.
    pub(crate) fn change(
        &mut self,
        item: Item,
        change: impl FnOnce(&mut Vec<Place>) -> Result<()>,
    ) {
        let places = match item {
            Item::Bookmarks => &mut self.bookmarks,
            _ => &mut self.recent,
        };
        let result = self.store.update(item, places, change);
        self.tell(result);
    }
    pub(crate) fn tell(&self, result: Result<()>) {
        if let Err(error) = result {
            self.tab().engine.report().error = Some(format!("{error:#}"));
        }
    }
    pub(crate) fn bookmark(&mut self) {
        let tab = self.tab();
        let Some(url) = tab.url() else { return };
        match Place::new(url, &tab.title()) {
            Some(place) => self.change(Item::Bookmarks, |places| store::toggle(places, place)),
            None => self.tell(Err(anyhow::anyhow!("the address is too long to keep"))),
        }
    }

    // Applies and writes what has changed since the last call.
    fn keep(&mut self, ui: &egui::Ui) {
        let volume = self.settings.loudness();
        if volume != self.volume {
            self.volume = volume;
            for tab in self.tabs.iter().filter(|tab| tab.started) {
                tab.engine.send(Command::Volume(volume));
            }
        }
        self.setup.sites.set(&self.settings.sites);
        let (size, held) = ui.input(|i| {
            let v = i.viewport();
            let usual = v.fullscreen != Some(true) && v.maximized != Some(true);
            let rect = v.inner_rect.filter(|_| usual);
            (rect.map(|r| r.size()), i.pointer.any_down())
        });
        if let Some(size) = size {
            self.session.size = Some((size * ui.ctx().zoom_factor()).into());
        }
        let restore = self.settings.restore_tabs;
        let kept = |tabs: &[Tab]| -> Vec<Url> {
            let urls = tabs.iter().filter_map(|tab| tab.url().cloned());
            urls.filter(|_| restore).collect()
        };
        self.session.tabs = kept(&self.tabs);
        self.session.front = kept(&self.tabs[..self.front]).len();
        let late = self.saved_at.elapsed() > SAVE && self.session != self.saved_session;
        if late || (!held && self.settings != self.saved_settings) {
            self.save();
        }
    }
    fn save(&mut self) {
        self.saved_at = Instant::now();
        if self.settings != self.saved_settings {
            self.saved_settings = self.settings.clone();
            self.tell(self.store.write(Item::Settings, &self.settings));
        }
        if self.session != self.saved_session {
            self.saved_session = self.session.clone();
            self.tell(self.store.write(Item::Session, &self.session));
        }
    }

    pub(crate) fn pick_file(&self) {
        // The dialog blocks until the user is done.
        let (picked, ctx) = (self.picked.0.clone(), self.ctx.clone());
        thread::spawn(move || {
            let dialog = rfd::FileDialog::new()
                .add_filter(
                    "Worlds",
                    &[
                        "x3d", "x3dv", "x3dj", "json", "x3dz", "x3dvz", "wrl", "wrz", "gz", "gltf",
                        "glb", "spz", "ply",
                    ],
                )
                .add_filter("All files", &["*"]);
            if let Some(path) = dialog.pick_file() {
                let _ = picked.send(path);
                ctx.request_repaint();
            }
        });
    }

    fn follow(&mut self, at: usize, link: Link) {
        let world = location::is_world(&link.url);
        let tab = &mut self.tabs[at];
        if world && !link.new_tab {
            tab.open(link.url);
        } else if link.from_script || link.url.scheme() == "mailto" {
            self.request(at, link);
        } else if world {
            self.open_tab(Some(link.url));
        } else {
            tab.open_outside(&link.url);
        }
    }

    fn shortcuts(&mut self, ui: &mut egui::Ui) {
        const CTRL: Modifiers = Modifiers::COMMAND;
        let pressed = |modifiers, key| ui.input_mut(|i| i.consume_key(modifiers, key));
        if pressed(CTRL, Key::T) {
            self.open_tab(None);
        }
        if pressed(CTRL, Key::W) {
            self.close(ui.ctx(), self.front);
        }
        let count = self.tabs.len();
        // Ctrl+Tab takes the one with Shift too, so that comes first. macOS
        // switches programs with Cmd+Tab.
        if pressed(Modifiers::CTRL | Modifiers::SHIFT, Key::Tab) {
            self.show((self.front + count - 1) % count);
        }
        if pressed(Modifiers::CTRL, Key::Tab) {
            self.show((self.front + 1) % count);
        }
        if pressed(CTRL, Key::D) {
            self.bookmark();
        }
        if pressed(CTRL, Key::L) {
            self.to_address = true;
        }
        if pressed(CTRL, Key::O) {
            self.pick_file();
        }
        if pressed(CTRL, Key::S) {
            self.start_copy();
        }
        if pressed(CTRL, Key::U) {
            self.toggle_panel(Panel::Source);
        }
        if pressed(CTRL, Key::I) {
            self.toggle_panel(Panel::Scene);
        }
        if self.tab().finding && pressed(Modifiers::NONE, Key::Escape) {
            self.tab_mut().finding = false;
        }
        if pressed(Modifiers::NONE, Key::F1) {
            self.show_keys = true;
        }
        if pressed(Modifiers::NONE, Key::F12) {
            self.save_picture();
        }
        if pressed(CTRL, Key::R) || pressed(Modifiers::NONE, Key::F5) {
            self.tab_mut().reload();
        }
        // Option with an arrow goes to the next word on macOS.
        let (back, forward) = if keys::MAC {
            ((CTRL, Key::OpenBracket), (CTRL, Key::CloseBracket))
        } else {
            (
                (Modifiers::ALT, Key::ArrowLeft),
                (Modifiers::ALT, Key::ArrowRight),
            )
        };
        if pressed(back.0, back.1) {
            self.tab_mut().back();
        }
        if pressed(forward.0, forward.1) {
            self.tab_mut().forward();
        }
        let stoppable = {
            let report = self.tab().engine.report();
            report.loading.is_some() || report.unresponsive().is_some()
        };
        if stoppable && pressed(Modifiers::NONE, Key::Escape) {
            self.tab_mut().stop();
        }
        let mac = Modifiers::MAC_CMD | Modifiers::CTRL;
        if pressed(Modifiers::NONE, Key::F11) || keys::MAC && pressed(mac, Key::F) {
            full_screen(ui);
        }
    }

    pub(crate) fn toggle_panel(&mut self, panel: Panel) {
        self.panel = Some(panel).filter(|p| self.panel != Some(*p));
    }

    // The next keys are for the world, and not for a field that had them before.
    fn leave_field(ctx: &egui::Context) {
        ctx.memory_mut(|memory| {
            if let Some(field) = memory.focused() {
                memory.surrender_focus(field);
            }
        });
    }

    fn receive_file(&mut self, ui: &egui::Ui) {
        let dropped = ui.input(|i| {
            let first = i.raw.dropped_files.first();
            first.map(|file| file.path().to_owned())
        });
        if let Some(path) = dropped.or_else(|| self.picked.1.try_recv().ok()) {
            match location::file(&path) {
                Ok(url) => {
                    Self::leave_field(ui.ctx());
                    self.tab_mut().open(url);
                }
                Err(error) => self.tab().engine.report().error = Some(format!("{error:#}")),
            }
        }
    }

    /// Saves the world as it is shown.
    pub(crate) fn save_picture(&mut self) {
        let picture = self.tab().engine.report().picture.clone();
        let Some(picture) = picture else { return };
        let Some(folder) = self.store.pictures() else {
            self.tell(Err(anyhow::anyhow!(NO_PICTURES)));
            return;
        };
        let (device, queue) = (&self.render.device, &self.render.queue);
        let write = shot::take(device, queue, &picture.view);
        let (folder, title) = (folder.to_owned(), self.tab().title());
        let (saved, ctx) = (self.saved.0.clone(), self.ctx.clone());
        thread::spawn(move || {
            let picture = write(&folder, &title).map(|path| {
                Done::File(Saved {
                    path,
                    omitted: Vec::new(),
                })
            });
            let _ = saved.send(picture.context("no picture was saved"));
            ctx.request_repaint();
        });
    }
    /// Goes through the viewpoints and saves the world from each.
    pub(crate) fn save_viewpoints(&mut self) {
        let Some(folder) = self.store.pictures().map(ToOwned::to_owned) else {
            self.tell(Err(anyhow::anyhow!(NO_PICTURES)));
            return;
        };
        // A file name has room for a part of each.
        let title: String = self.tab().title().chars().take(30).collect();
        let viewpoints = self.tab().engine.report().viewpoints.clone();
        let (device, queue) = (self.render.device.clone(), self.render.queue.clone());
        let (saved, ctx) = (self.saved.0.clone(), self.ctx.clone());
        // It ends when the engine lets go of the sender.
        let (sender, taken) = mpsc::channel::<Box<dyn FnOnce() -> Result<PathBuf> + Send>>();
        let to = folder.clone();
        let take = move |picture: &wgpu::TextureView, i: usize| {
            let write = shot::take(&device, &queue, picture);
            let name = viewpoints
                .get(i)
                .map_or_else(|| (i + 1).to_string(), |v| status::viewpoint_name(i, v));
            let (to, title) = (to.clone(), format!("{title} {name}"));
            let _ = sender.send(Box::new(move || write(&to, &title)));
        };
        self.tab().engine.send(Command::Tour(Box::new(take)));
        thread::spawn(move || {
            let written = (taken.iter()).try_fold(0, |n, write| write().map(|_| n + 1));
            if !matches!(written, Ok(0)) {
                let written = written.context("no picture was saved");
                let _ = saved.send(written.map(|n| Done::Pictures(n, folder)));
            }
            ctx.request_repaint();
        });
    }

    pub(crate) fn can_copy(&self) -> bool {
        let report = self.tab().engine.report();
        report.world.is_some() && report.original.is_some()
    }
    /// Asks how to save a copy of the world.
    pub(crate) fn start_copy(&mut self) {
        let title = self.tab().title();
        let original = self.tab().engine.report().original.clone();
        let Some(original) = original.filter(|_| self.can_copy()) else {
            return;
        };
        match Copy::new(original, title, &self.ctx) {
            Ok(copy) => self.copy = Some(copy),
            Err(error) => self.tell(Err(error)),
        }
    }
    /// Asks where the copy goes, and writes it there.
    pub(crate) fn pick_copy(&mut self) {
        let Some(copy) = self.copy.take() else { return };
        let dialog = rfd::FileDialog::new().set_file_name(copy.name());
        let extension = copy.format.extension().to_owned();
        let dialog = match &copy.format {
            Format::Model(_) => dialog.add_filter("Model", &[&*extension]),
            Format::X3d(chosen, _) => {
                let chosen = ENCODINGS.iter().find(|(encoding, ..)| encoding == chosen);
                dialog.add_filter(chosen.map_or("X3D", |(_, name, _)| name), &[&*extension])
            }
        };
        self.write_copy(copy, move || dialog.save_file());
    }
    /// Writes the copy the user is asked about, without a file dialog.
    pub fn copy_to(&mut self, path: PathBuf) {
        if let Some(copy) = self.copy.take() {
            self.write_copy(copy, || Some(path));
        }
    }
    fn write_copy(&self, mut copy: Copy, path: impl FnOnce() -> Option<PathBuf> + Send + 'static) {
        let (saved, ctx) = (self.saved.0.clone(), self.ctx.clone());
        // The world as it is at this moment, however long the file dialog is open.
        let text = copy.wants().map(|world| {
            let (answer, text) = mpsc::channel();
            self.tab().engine.send(Command::Write(world, answer));
            text
        });
        thread::spawn(move || {
            let Some(path) = path() else { return };
            // The engine drops the answer when another world runs.
            let done = match text.map(|text| text.recv()) {
                Some(Ok(Err(error))) => Err(error).context("no copy was saved"),
                Some(Ok(Ok(text))) => {
                    copy.give(text);
                    copy.write(&path)
                }
                _ => copy.write(&path),
            };
            let _ = saved.send(done.map(Done::File));
            ctx.request_repaint();
        });
    }

    fn receive_saved(&mut self) {
        match self.saved.1.try_recv() {
            Ok(Ok(Done::Pictures(count, folder))) => {
                let many = if count == 1 { "" } else { "s" };
                let text = format!("Saved {count} picture{many} in {}", folder.display());
                self.notice = Some((text, Instant::now()));
                self.ctx.request_repaint_after(NOTICE);
            }
            Ok(Ok(Done::File(Saved { path, omitted }))) => {
                let mut text = format!("Saved {}", path.display());
                if !omitted.is_empty() {
                    text.push_str(", but not all of the world: see Messages");
                    let name = path.file_name().unwrap_or_default().display().to_string();
                    let omitted = omitted.iter().map(|o| format!("warning: {name}: {o}"));
                    for text in omitted {
                        panel::add(&mut self.tab_mut().messages, Message::problem(&text));
                    }
                }
                self.notice = Some((text, Instant::now()));
                self.ctx.request_repaint_after(NOTICE);
            }
            Ok(Err(error)) => self.tell(Err(error)),
            Err(_) => {}
        }
        if (self.notice.as_ref()).is_some_and(|(_, at)| at.elapsed() >= NOTICE) {
            self.notice = None;
        }
    }
}

impl eframe::App for App {
    fn ui(&mut self, ui: &mut egui::Ui, _: &mut eframe::Frame) {
        if self.lost() {
            // Nothing drawn, nothing for egui to put on the lost device.
            ui.ctx().send_viewport_cmd(ViewportCommand::Close);
            return;
        }
        for at in 0..self.tabs.len() {
            if let Some(place) = self.tabs[at].arrival() {
                self.change(Item::Recent, |places| {
                    store::visit(places, place);
                    Ok(())
                });
            }
            for link in self.tabs[at].collect() {
                self.follow(at, link);
            }
        }
        self.receive_file(ui);
        self.receive_saved();
        #[cfg(target_os = "macos")]
        for url in crate::finder::opened(ui.ctx()) {
            Self::leave_field(ui.ctx());
            match self.tab().url() {
                None => self.tab_mut().open(url),
                Some(_) => self.open_tab(Some(url)),
            }
        }
        if self.show_settings {
            self.settings(ui.ctx());
        } else if self.copy.is_some() {
            self.ask_copy(ui.ctx());
        } else if self.show_keys {
            self.keys(ui.ctx());
        } else if self.show_remote {
            self.remote(ui.ctx());
        } else if self.show_about {
            self.about(ui.ctx());
        } else {
            self.shortcuts(ui);
        }
        let title = format!("{} - X3D Browser", self.tab().title());
        if title != self.title {
            ui.ctx()
                .send_viewport_cmd(ViewportCommand::Title(title.clone()));
            self.title = title;
        }

        egui::Panel::top("tabs").show(ui, |ui| self.tab_strip(ui));
        egui::Panel::top("toolbar").show(ui, |ui| self.toolbar(ui));
        self.example(ui);
        egui::Panel::bottom("status").show(ui, |ui| self.status(ui));
        self.ask(ui);
        if let Some(panel) = self.panel {
            // The tree needs more room, and both keep the user's size.
            let (id, height) = match panel {
                Panel::Scene => ("scene", 240.),
                _ => ("panel", 160.),
            };
            egui::Panel::bottom(id)
                .resizable(true)
                .default_size(height)
                .min_size(60.)
                // Some of the world stays in sight.
                .max_size((ui.available_height() - 80.).max(60.))
                .show(ui, |ui| self.panel(ui, panel));
        }
        egui::CentralPanel::default()
            .frame(egui::Frame::NONE.fill(ui.visuals().panel_fill))
            .show(ui, |ui| {
                let world = ui.max_rect();
                let tab = &mut self.tabs[self.front];
                let failed = tab.engine.report().failed.clone();
                if let Some(reason) = failed {
                    if tab.failure(ui, &reason) {
                        self.panel = Some(Panel::Source);
                    }
                } else if tab.url().is_some() {
                    tab.draw(ui, &self.render, self.panel == Some(Panel::Scene));
                    self.pad.update(ui, &tab.engine);
                } else {
                    self.start_page(ui);
                }
                self.statistics(ui, world);
                self.bubble(ui, world);
            });
        let tab = &mut self.tabs[self.front];
        let captured = tab.input.captures(&tab.engine);
        if captured != self.captured {
            input::capture(ui.ctx(), captured);
            self.captured = captured;
        }
        self.keep(ui);
    }

    fn on_exit(&mut self) {
        self.save();
    }
}
