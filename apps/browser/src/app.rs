//! The window: address bar, controls and the world.
use crate::{
    engine::{Command, Engine, Link, Picture},
    input::Input,
    location,
    world::Surface,
};
use anyhow::{Context, Result};
use eframe::{
    egui::{self, Align, Key, Layout, Modifiers, RichText, Vec2, ViewportCommand},
    egui_wgpu::{RenderState, WgpuSetup, WgpuSetupCreateNew},
};
use std::{path::PathBuf, sync::Arc, sync::mpsc, thread};
use url::Url;
use x3d::NavMode;
use x3d_wgpu::gpu::Gpu;

/// The window's device, with what the world renderer needs.
pub fn wgpu_setup() -> WgpuSetup {
    let mut setup = WgpuSetupCreateNew::without_display_handle();
    setup.instance_descriptor.backends = wgpu::Backends::VULKAN;
    setup.device_descriptor = Arc::new(|adapter| wgpu::DeviceDescriptor {
        required_features: Gpu::FEATURES,
        required_limits: adapter.limits(),
        ..Default::default()
    });
    WgpuSetup::CreateNew(setup)
}

struct Shown {
    picture: Picture,
    texture: egui::TextureId,
}

pub struct App {
    pub engine: Engine,
    render: RenderState,
    // One texture for each of the engine's pictures.
    shown: Vec<Shown>,
    // The picture asked for last. The next is asked for once it is here.
    awaited: Option<u64>,
    input: Input,
    address: String,
    history: Vec<Url>,
    at: usize,
    title: String,
    /// What the world printed and what went wrong in it.
    pub messages: Vec<String>,
    show_messages: bool,
    paused: bool,
    volume: f32,
    external: Option<Url>,
    picked: (mpsc::Sender<PathBuf>, mpsc::Receiver<PathBuf>),
}

fn mode_name(mode: NavMode) -> &'static str {
    match mode {
        NavMode::None => "None",
        NavMode::Examine => "Examine",
        NavMode::Fly => "Fly",
        NavMode::Walk => "Walk",
        NavMode::LookAt => "Look at",
        NavMode::Explore => "Explore",
    }
}

impl App {
    pub fn new(cc: &eframe::CreationContext<'_>, address: Option<Url>) -> Result<Self> {
        let render = cc.wgpu_render_state.clone().context("no Vulkan device")?;
        let ctx = cc.egui_ctx.clone();
        let (device, queue) = (render.device.clone(), render.queue.clone());
        let mut app = Self {
            engine: Engine::new(device, queue, move || ctx.request_repaint()),
            render,
            shown: Vec::new(),
            awaited: None,
            input: Input::default(),
            address: String::new(),
            history: Vec::new(),
            at: 0,
            title: String::new(),
            messages: Vec::new(),
            show_messages: false,
            paused: false,
            volume: 1.,
            external: None,
            picked: mpsc::channel(),
        };
        if let Some(url) = address {
            app.open(url);
        }
        Ok(app)
    }

    /// Goes to an address, forgetting the ones ahead in the history.
    pub fn open(&mut self, url: Url) {
        self.history.truncate(self.at + 1);
        self.history.push(url);
        self.go(self.history.len() - 1);
    }
    fn go(&mut self, at: usize) {
        let Some(url) = self.history.get(at) else {
            return;
        };
        self.at = at;
        self.address = url.to_file_path().map_or_else(
            |()| url.to_string(),
            |path| path.to_string_lossy().into_owned(),
        );
        self.external = None;
        self.engine.send(Command::Open(url.clone()));
    }
    fn back(&mut self) {
        if self.at > 0 {
            self.go(self.at - 1);
        }
    }

    fn pick_file(&self) {
        // The dialog blocks until the user is done.
        let picked = self.picked.0.clone();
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
            }
        });
    }

    fn follow(&mut self, link: Link) {
        if location::is_world(&link.url) {
            self.open(link.url);
        } else if link.from_script || !matches!(link.url.scheme(), "http" | "https") {
            self.external = Some(link.url);
        } else {
            self.open_outside(&link.url);
        }
    }
    fn open_outside(&mut self, url: &Url) {
        let web = matches!(url.scheme(), "http" | "https");
        if !web {
            self.messages.push(format!("{url}: not a world"));
        } else if let Err(error) = webbrowser::open(url.as_str()) {
            self.messages.push(format!("{url}: {error}"));
        }
    }

    fn shortcuts(&mut self, ui: &mut egui::Ui) -> bool {
        let pressed =
            |ui: &mut egui::Ui, modifiers, key| ui.input_mut(|i| i.consume_key(modifiers, key));
        if pressed(ui, Modifiers::COMMAND, Key::O) {
            self.pick_file();
        }
        if pressed(ui, Modifiers::COMMAND, Key::R) || pressed(ui, Modifiers::NONE, Key::F5) {
            self.go(self.at);
        }
        if pressed(ui, Modifiers::ALT, Key::ArrowLeft) {
            self.back();
        }
        if pressed(ui, Modifiers::ALT, Key::ArrowRight) {
            self.go(self.at + 1);
        }
        if pressed(ui, Modifiers::NONE, Key::F11) {
            let full = ui.input(|i| i.viewport().fullscreen.unwrap_or(false));
            ui.ctx()
                .send_viewport_cmd(ViewportCommand::Fullscreen(!full));
        }
        pressed(ui, Modifiers::COMMAND, Key::L)
    }

    fn toolbar(&mut self, ui: &mut egui::Ui, to_address: bool) {
        ui.horizontal(|ui| {
            let button = |ui: &mut egui::Ui, on, text, hint: &str| {
                let button = ui.add_enabled(on, egui::Button::new(text));
                button.on_hover_text(hint).clicked()
            };
            if button(ui, self.at > 0, "Back", "Alt+Left") {
                self.back();
            }
            let ahead = self.at + 1 < self.history.len();
            if button(ui, ahead, "Forward", "Alt+Right") {
                self.go(self.at + 1);
            }
            if button(ui, !self.history.is_empty(), "Reload", "Ctrl+R") {
                self.go(self.at);
            }
            if button(ui, true, "Open…", "Ctrl+O") {
                self.pick_file();
            }
            let field = egui::TextEdit::singleline(&mut self.address)
                .hint_text("Address or file of a world")
                .desired_width(ui.available_width());
            let field = ui.add(field);
            if to_address {
                field.request_focus();
            }
            let enter = ui.input(|i| i.key_pressed(Key::Enter));
            if field.lost_focus() && enter {
                match location::typed(&self.address) {
                    Ok(url) => self.open(url),
                    Err(error) => self.engine.report().error = Some(format!("{error:#}")),
                }
            }
        });
    }

    fn controls(&mut self, ui: &mut egui::Ui) {
        let (viewpoints, navigation) = {
            let report = self.engine.report();
            (report.viewpoints.clone(), report.navigation.clone())
        };
        let volume = egui::Slider::new(&mut self.volume, 0. ..=1.).show_value(false);
        ui.spacing_mut().slider_width = 60.;
        if ui.add(volume).on_hover_text("Volume").changed() {
            self.engine.send(Command::Volume(self.volume));
        }
        let (text, hint) = if self.paused {
            ("Resume", "Let time go on")
        } else {
            ("Pause", "Stop the world's time")
        };
        if ui.button(text).on_hover_text(hint).clicked() {
            self.paused = !self.paused;
            self.engine.send(Command::Pause(self.paused));
        }
        let hint = "Show the whole world (double-click)";
        if ui.button("View all").on_hover_text(hint).clicked() {
            self.engine.send(Command::ViewAll);
        }
        if let Some(navigation) = navigation {
            egui::ComboBox::from_id_salt("navigation")
                .selected_text(mode_name(navigation.mode))
                .show_ui(ui, |ui| {
                    for mode in navigation.offered {
                        let chosen = mode == navigation.mode;
                        if ui.selectable_label(chosen, mode_name(mode)).clicked() {
                            self.engine.send(Command::Navigation(Some(mode)));
                        }
                    }
                });
        }
        if !viewpoints.is_empty() {
            let name = |i: usize| {
                let v = &viewpoints[i];
                let mut parts: Vec<_> = v.groups.iter().filter(|g| !g.is_empty()).collect();
                let numbered = format!("Viewpoint {}", i + 1);
                parts.push(if v.description.is_empty() {
                    &numbered
                } else {
                    &v.description
                });
                parts.into_iter().cloned().collect::<Vec<_>>().join(" / ")
            };
            let bound = viewpoints.iter().position(|v| v.bound);
            egui::ComboBox::from_id_salt("viewpoints")
                .selected_text(bound.map_or_else(|| "Viewpoints".into(), name))
                .show_ui(ui, |ui| {
                    for (i, _) in viewpoints.iter().enumerate().filter(|(_, v)| v.listed) {
                        if ui.selectable_label(bound == Some(i), name(i)).clicked() {
                            self.engine.send(Command::Viewpoint(i));
                        }
                    }
                });
        }
    }

    fn status(&mut self, ui: &mut egui::Ui) {
        ui.horizontal(|ui| {
            let (loading, pending, error, description) = {
                let r = self.engine.report();
                let target = r.target.description.clone();
                (r.loading.clone(), r.pending, r.error.clone(), target)
            };
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                self.controls(ui);
                if !self.messages.is_empty() {
                    let text = format!("Messages ({})", self.messages.len());
                    ui.toggle_value(&mut self.show_messages, text);
                }
                ui.with_layout(Layout::left_to_right(Align::Center), |ui| {
                    if let Some(url) = loading {
                        ui.spinner();
                        ui.label(format!("Loading {}", location::name(&url)));
                    } else if let Some(error) = error {
                        ui.colored_label(ui.visuals().error_fg_color, error);
                    } else if pending > 0 {
                        ui.spinner();
                        ui.label(format!("{pending} files on their way"));
                    } else {
                        ui.add(egui::Label::new(description).truncate());
                    }
                });
            });
        });
    }

    fn ask(&mut self, ui: &mut egui::Ui) {
        let Some(url) = self.external.clone() else {
            return;
        };
        ui.horizontal(|ui| {
            ui.label("This world wants to open");
            ui.label(RichText::new(url.as_str()).strong());
            let open = ui.button("Open in the web browser").clicked();
            if open {
                self.open_outside(&url);
            }
            if open || ui.button("No").clicked() {
                self.external = None;
            }
        });
    }

    // The engine's newest picture. It draws into one while another is shown.
    fn picture(&mut self) -> Option<egui::TextureId> {
        let picture = self.engine.report().picture.clone()?;
        if self.awaited.is_none_or(|n| picture.number >= n) {
            self.awaited = None;
        }
        if let Some(shown) = (self.shown.iter_mut()).find(|s| s.picture.view == picture.view) {
            shown.picture = picture;
            return Some(shown.texture);
        }
        let mut renderer = self.render.renderer.write();
        if self.shown.len() == 2 {
            let old = usize::from(self.shown[0].picture.number > self.shown[1].picture.number);
            renderer.free_texture(&self.shown.remove(old).texture);
        }
        let nearest = wgpu::FilterMode::Nearest;
        let texture = renderer.register_native_texture(&self.render.device, &picture.view, nearest);
        self.shown.push(Shown { picture, texture });
        Some(texture)
    }

    fn world(&mut self, ui: &mut egui::Ui) {
        let scale = ui.pixels_per_point();
        let room = ui.available_size();
        let limit = self.render.device.limits().max_texture_dimension_2d;
        let size = [room.x, room.y].map(|n| ((n * scale).round() as u32).clamp(1, limit));
        let picture = self.picture();
        let number = self.shown.iter().map(|s| s.picture.number).max();
        if self.engine.report().world.is_some() && self.awaited.is_none() {
            self.awaited = Some(number.unwrap_or(0) + 1);
            // One CSS pixel is 3/4 of a point.
            let scale = scale * 96. / 72.;
            self.engine.send(Command::Draw(Surface { size, scale }));
        }
        let (rect, response) = ui.allocate_exact_size(room, egui::Sense::click_and_drag());
        if let Some(texture) = picture {
            let whole = egui::Rect::from_min_max(egui::Pos2::ZERO, egui::pos2(1., 1.));
            ui.painter()
                .image(texture, rect, whole, egui::Color32::WHITE);
        } else {
            let hint = "Open a world, or drop its file here.";
            ui.put(rect, egui::Label::new(hint));
        }
        let info = || egui::WidgetInfo::labeled(egui::Role::Image, true, "World");
        response.widget_info(info);
        let hover = {
            let target = &self.engine.report().target;
            target.anchor || target.sensor
        };
        if hover && response.hovered() {
            ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
        }
        let pixels = Vec2::new(
            size[0] as f32 / room.x.max(1.),
            size[1] as f32 / room.y.max(1.),
        );
        self.input.update(ui, &response, pixels, &self.engine);
    }
}

impl eframe::App for App {
    fn ui(&mut self, ui: &mut egui::Ui, _: &mut eframe::Frame) {
        let (links, title) = {
            let mut report = self.engine.report();
            let mut news = std::mem::take(&mut report.messages);
            self.messages.append(&mut news);
            let title = report.world.as_ref().map(|(_, title)| title.clone());
            (std::mem::take(&mut report.links), title)
        };
        let excess = self.messages.len().saturating_sub(1000);
        self.messages.drain(..excess);
        for link in links {
            self.follow(link);
        }
        let dropped = ui.input(|i| {
            let first = i.raw.dropped_files.first();
            first.map(|file| file.path().to_owned())
        });
        if let Some(path) = dropped.or_else(|| self.picked.1.try_recv().ok()) {
            match location::file(&path) {
                Ok(url) => self.open(url),
                Err(error) => self.engine.report().error = Some(format!("{error:#}")),
            }
        }
        let title = title.map_or("X3D browser".into(), |t| format!("{t} - X3D browser"));
        if title != self.title {
            ui.ctx()
                .send_viewport_cmd(ViewportCommand::Title(title.clone()));
            self.title = title;
        }

        let to_address = self.shortcuts(ui);
        egui::Panel::top("toolbar").show(ui, |ui| self.toolbar(ui, to_address));
        egui::Panel::bottom("status").show(ui, |ui| self.status(ui));
        if self.external.is_some() {
            egui::Panel::top("ask").show(ui, |ui| self.ask(ui));
        }
        if self.show_messages && !self.messages.is_empty() {
            egui::Panel::bottom("messages")
                .resizable(true)
                .default_size(120.)
                .show(ui, |ui| {
                    if ui.button("Clear").clicked() {
                        self.messages.clear();
                    }
                    let height = ui.text_style_height(&egui::TextStyle::Monospace);
                    egui::ScrollArea::both()
                        .auto_shrink(false)
                        .stick_to_bottom(true)
                        .show_rows(ui, height, self.messages.len(), |ui, rows| {
                            for message in &self.messages[rows] {
                                ui.monospace(message.lines().next().unwrap_or(""));
                            }
                        });
                });
        }
        egui::CentralPanel::default()
            .frame(egui::Frame::NONE)
            .show(ui, |ui| self.world(ui));
    }
}
