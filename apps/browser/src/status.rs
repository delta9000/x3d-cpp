//! The row below the world with its controls, and the bubble over it that tells
//! what happens.
use crate::{
    app::App,
    engine::{Command, Report},
    location,
    microphone::Use,
    panel::{self, Panel},
    view::{self, Controls, Surfaces},
};
use eframe::egui::{
    self, Align, Layout, PopupCloseBehavior, RadioButton, Rect, Slider, Ui,
    containers::menu::{MenuButton, MenuConfig},
};
use std::time::Duration;
use wgpu::Features;
use x3d::{NavMode, Viewpoint, ViewpointStep};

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

pub fn viewpoint_name(i: usize, viewpoint: &Viewpoint) -> String {
    let mut parts = viewpoint.groups.clone();
    parts.retain(|group| !group.is_empty());
    parts.push(match (&*viewpoint.description, &*viewpoint.def) {
        ("", "") => format!("Viewpoint {}", i + 1),
        ("", def) => def.into(),
        (description, _) => description.into(),
    });
    parts.join(" / ")
}

/// The longest text in the bubble, in characters.
const TOLD: usize = 400;

enum News {
    Stuck(u64),
    Busy(String),
    Text(String),
    Error(String),
}

/// How much of the loading world is here.
pub fn progress(report: &Report) -> String {
    let kib = |bytes: u64| bytes.div_ceil(1024);
    match report.progress() {
        Some((here, Some(all))) => format!("{} of {} KiB", kib(here), kib(all)),
        Some((here, None)) if here > 0 => format!("{} KiB", kib(here)),
        _ => String::new(),
    }
}

impl App {
    /// The row below the world.
    pub(crate) fn status(&mut self, ui: &mut Ui) {
        let width = ui.available_width();
        // A narrow window has room for the words, but not for the slider.
        let wide = width > 760.;
        // The controls get rows of their own before they run into the rest.
        let needed = if self.tab().input.mouse_look {
            960.
        } else {
            640.
        };
        let controls = self.has_controls();
        if controls && width < needed {
            ui.horizontal_wrapped(|ui| self.controls(ui));
        }
        ui.horizontal(|ui| {
            if controls && width >= needed {
                self.controls(ui);
            }
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                self.sound(ui, wide);
                self.microphone(ui);
                let served = self.tab().engine.report().remote.is_some();
                let hint = "Other programs can change this world";
                if served && ui.button("Remote").on_hover_text(hint).clicked() {
                    self.show_remote = true;
                }
                let (text, kind) = panel::summary(&self.tab().messages);
                let shown = self.panel == Some(Panel::Messages);
                let mut text = egui::RichText::new(text);
                if let Some(colour) = kind.colour(ui).filter(|_| !shown) {
                    text = text.color(colour);
                }
                let button = egui::Button::selectable(shown, text).truncate();
                if ui.add(button).clicked() {
                    self.toggle_panel(Panel::Messages);
                }
            });
        });
    }

    /// Tells what happens in a corner of the world, while there is something
    /// to tell.
    pub(crate) fn bubble(&mut self, ui: &Ui, world: Rect) {
        let tab = self.tab();
        let Some(news) = self.news(&tab.engine.report(), tab.has_picture()) else {
            return;
        };
        let mut close = false;
        let stuck = matches!(news, News::Stuck(_));
        egui::Area::new(egui::Id::unique("bubble"))
            .fixed_pos(world.left_bottom() + egui::vec2(6., -6.))
            .pivot(egui::Align2::LEFT_BOTTOM)
            // The pointer reaches the world through it.
            .interactable(stuck)
            .show(ui.ctx(), |ui| {
                ui.set_max_width((world.width() - 32.).clamp(100., 560.));
                egui::Frame::popup(ui.style()).show(ui, |ui| {
                    ui.horizontal(|ui| match news {
                        News::Stuck(seconds) => {
                            let text = format!("No response for {seconds} s");
                            ui.colored_label(ui.visuals().warn_fg_color, text);
                            let button = ui.button("Close the world");
                            close = button.on_hover_text("Esc").clicked();
                        }
                        News::Busy(text) => {
                            ui.spinner();
                            ui.add(egui::Label::new(text).truncate());
                        }
                        News::Text(text) => {
                            let text = egui::RichText::new(text).strong();
                            ui.add(egui::Label::new(text).wrap());
                        }
                        News::Error(text) => {
                            let text = egui::RichText::new(text);
                            let text = text.color(ui.visuals().error_fg_color);
                            ui.add(egui::Label::new(text).wrap());
                            // It goes away by itself.
                            ui.ctx().request_repaint_after(Duration::from_secs(1));
                        }
                    });
                });
            });
        if close {
            self.tab_mut().stop();
        }
    }

    fn microphone(&mut self, ui: &mut Ui) {
        let tab = self.tab();
        if !tab.started || tab.engine.report().microphone != Use::On {
            return;
        }
        let text = egui::RichText::new("Microphone on").color(ui.visuals().warn_fg_color);
        let hint = "The world hears you. Click to switch it off";
        if ui.button(text).on_hover_text(hint).clicked() {
            self.mute();
        }
    }

    /// The numbers the View menu can show, in the corner above.
    pub(crate) fn statistics(&self, ui: &Ui, world: Rect) {
        let tab = self.tab();
        if !tab.show.statistics || !tab.has_picture() {
            return;
        }
        let Some(statistics) = tab.engine.report().statistics.clone() else {
            return;
        };
        egui::Area::new(egui::Id::unique("statistics"))
            .fixed_pos(world.left_top() + egui::vec2(6., 6.))
            .interactable(false)
            .show(ui.ctx(), |ui| {
                egui::Frame::popup(ui.style()).show(ui, |ui| {
                    egui::Grid::new("statistics").show(ui, |ui| {
                        for (name, value) in statistics.lines() {
                            ui.label(name);
                            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                                ui.monospace(value);
                            });
                            ui.end_row();
                        }
                    });
                });
            });
    }

    fn news(&self, report: &Report, picture: bool) -> Option<News> {
        let short = |text: &str| text.chars().take(TOLD).collect::<String>();
        if let Some(stuck) = report.unresponsive() {
            return Some(News::Stuck(stuck.as_secs()));
        }
        // Nothing else hides what went wrong, and it goes away by itself.
        if let Some(error) = &report.error {
            return Some(News::Error(short(error)));
        }
        // Without a picture the page itself tells of the load.
        if let Some(url) = report.loading.as_ref().filter(|_| picture) {
            let text = format!("Loading {} {}", location::name(url), progress(report));
            return Some(News::Busy(text));
        }
        if let Some((taken, all)) = report.tour {
            return Some(News::Busy(format!("Picture {} of {all}", taken + 1)));
        }
        if let Some((notice, _)) = &self.notice {
            return Some(News::Text(short(notice)));
        }
        if !report.target.description.is_empty() {
            return Some(News::Text(short(&report.target.description)));
        }
        let files = match report.pending {
            0 => return None,
            1 => "1 file on its way".into(),
            files => format!("{files} files on their way"),
        };
        Some(News::Busy(files))
    }

    fn sound(&mut self, ui: &mut Ui, slider: bool) {
        let settings = &mut self.settings;
        if slider {
            ui.spacing_mut().slider_width = 60.;
            let volume = Slider::new(&mut settings.volume, 0. ..=1.).show_value(false);
            let volume = ui.add_enabled(settings.sound, volume);
            volume.accessible_name("Volume").on_hover_text("Volume");
        }
        let (sign, hint) = match settings.sound {
            true => ("🔊", "Turn the sound off"),
            false => ("🔇", "Turn the sound on"),
        };
        let button = ui.button(sign).on_hover_text(hint);
        if button.accessible_name("Sound").clicked() {
            settings.sound = !settings.sound;
        }
    }

    fn has_controls(&self) -> bool {
        let report = self.tab().engine.report();
        report.world.is_some() && report.failed.is_none()
    }

    fn controls(&mut self, ui: &mut Ui) {
        let features = self.render.device.features();
        let tab = &mut self.tabs[self.front];
        let (viewpoints, navigation, controls, headlight, dashboard, view) = {
            let report = tab.engine.report();
            // A file in the encodings of VRML starts with a comment.
            let classic = report.source.as_ref().is_some_and(|s| s.starts_with('#'));
            let view = report.camera.map(|c| view::viewpoint(&c, classic));
            (
                report.viewpoints.clone(),
                report.navigation.clone(),
                report.controls,
                report.headlight,
                report.dashboard,
                view,
            )
        };
        let (sign, name) = if tab.paused {
            ("▶", "Resume")
        } else {
            ("⏸", "Pause")
        };
        let button = ui.button(sign).on_hover_text(name);
        if button.accessible_name(name).clicked() {
            tab.paused = !tab.paused;
            tab.engine.send(Command::Pause(tab.paused));
        }
        if dashboard && !viewpoints.is_empty() {
            let go = |ui: &mut Ui, sign, name, hint, step| {
                let button = ui.button(sign).on_hover_text(hint);
                if button.accessible_name(name).clicked() {
                    tab.engine.send(Command::ViewpointStep(step));
                }
            };
            go(
                ui,
                "⏴",
                "Previous viewpoint",
                "Previous viewpoint (Page Up)",
                ViewpointStep::Previous,
            );
            let bound = viewpoints.iter().position(|v| v.bound);
            let name = bound.map_or_else(
                || "Viewpoints".into(),
                |i| viewpoint_name(i, &viewpoints[i]),
            );
            egui::ComboBox::from_id_salt("viewpoints")
                .selected_text(name)
                .truncate()
                .show_ui(ui, |ui| {
                    for (i, v) in viewpoints.iter().enumerate().filter(|(_, v)| v.listed) {
                        let name = viewpoint_name(i, v);
                        if ui.selectable_label(bound == Some(i), name).clicked() {
                            // The one in use takes the user back to where it is.
                            tab.engine.send(if bound == Some(i) {
                                Command::ResetView
                            } else {
                                Command::Viewpoint(i)
                            });
                        }
                    }
                })
                .response
                .accessible_name("Viewpoint");
            go(
                ui,
                "⏵",
                "Next viewpoint",
                "Next viewpoint (Page Down)",
                ViewpointStep::Next,
            );
        }
        let head = navigation
            .as_ref()
            .is_some_and(|n| matches!(n.mode, NavMode::Walk | NavMode::Fly));
        if let Some(navigation) = navigation.filter(|_| dashboard) {
            egui::ComboBox::from_id_salt("navigation")
                .selected_text(mode_name(navigation.mode))
                .show_ui(ui, |ui| {
                    for mode in navigation.offered {
                        let chosen = mode == navigation.mode;
                        if ui.selectable_label(chosen, mode_name(mode)).clicked() {
                            let mode = Some(mode);
                            tab.engine
                                .send(Command::Controls(Controls { mode, ..controls }));
                        }
                    }
                })
                .response
                .accessible_name("Navigation type");
        }
        let menu = MenuConfig::new().close_behavior(PopupCloseBehavior::CloseOnClickOutside);
        MenuButton::new("View").config(menu).ui(ui, |ui| {
            let hint = "Undo your moves since the viewpoint";
            let back = ui.button("Back to the viewpoint").on_hover_text(hint);
            if back.clicked() {
                tab.engine.send(Command::ResetView);
                ui.close();
            }
            let hint = "Look at the horizon from where you are";
            if ui.button("Level the view").on_hover_text(hint).clicked() {
                tab.engine.send(Command::Level);
                ui.close();
            }
            ui.separator();
            let hint =
                "In Walk and Fly, click the world, then the mouse turns your head. Esc ends it";
            let look = egui::Checkbox::new(&mut tab.input.mouse_look, "FPS mouse look");
            let look = ui.add_enabled(head, look).on_hover_text(hint);
            let look = look.on_disabled_hover_text("Only in Walk and Fly");
            if look.changed() {
                // The next click is for the world.
                ui.close();
            }
            ui.separator();
            let mut now = controls;
            let mut lit = headlight;
            let hint = "A light that shines where you look";
            if ui
                .checkbox(&mut lit, "Headlight")
                .on_hover_text(hint)
                .changed()
            {
                now.headlight = Some(lit);
            }
            let hint = "Walls stop you when you walk or fly";
            ui.checkbox(&mut now.collision, "Collision")
                .on_hover_text(hint);
            let hint = "Off: a world that names no centre of rotation turns about its origin";
            ui.checkbox(&mut now.orbit_scene, "Turn about the scene")
                .on_hover_text(hint);
            ui.horizontal(|ui| {
                let label = ui.label("Speed");
                let speed = Slider::new(&mut now.speed, 0.1..=10.).logarithmic(true);
                ui.add(speed.max_decimals(1).suffix("×"))
                    .labelled_by(label.id)
                    .on_hover_text("Times the world's own speed");
            });
            if now != controls {
                tab.engine.send(Command::Controls(now));
            }
            let mut lists = dashboard;
            let hint = "The lists of viewpoints and navigation types below the world";
            let lists_box = ui.checkbox(&mut lists, "Navigation lists");
            if lists_box.on_hover_text(hint).changed() {
                tab.engine.send(Command::Dashboard(lists));
            }
            let reset = ui.add_enabled(
                controls
                    != Controls {
                        mode: controls.mode,
                        ..Controls::default()
                    },
                egui::Button::new("Back to the world's own settings"),
            );
            if reset.clicked() {
                let mode = controls.mode;
                let world = Controls {
                    mode,
                    ..Controls::default()
                };
                tab.engine.send(Command::Controls(world));
            }
            ui.separator();
            ui.menu_button("Show", |ui| {
                let shown = &mut tab.show;
                for (surfaces, name, needs) in [
                    (Surfaces::Filled, "Surfaces", Features::empty()),
                    (
                        Surfaces::Wireframe,
                        "Wireframe",
                        Features::POLYGON_MODE_LINE,
                    ),
                    (Surfaces::Points, "Points", Features::empty()),
                ] {
                    let button = RadioButton::new(shown.surfaces == surfaces, name);
                    let button = ui
                        .add_enabled(features.contains(needs), button)
                        .on_disabled_hover_text("The graphics device cannot draw them");
                    if button.clicked() {
                        shown.surfaces = surfaces;
                    }
                }
                ui.separator();
                ui.checkbox(&mut shown.boxes, "Bounding boxes")
                    .on_hover_text("A box around each object");
                ui.checkbox(&mut shown.viewpoints, "Viewpoints")
                    .on_hover_text("A mark where each viewpoint is");
                ui.checkbox(&mut shown.statistics, "Statistics")
                    .on_hover_text("Frame rate and what is drawn");
            });
            let hint = "Copy where you are as a Viewpoint, for the world's file";
            let copy = ui.button("Copy as a Viewpoint").on_hover_text(hint);
            if let Some(view) = view
                && copy.clicked()
            {
                ui.ctx().copy_text(view);
                ui.close();
            }
        });
        if tab.input.mouse_look {
            ui.label("Click the world to look around, Esc to stop");
        }
        let hint = "Show the whole world (double-click beside its objects)";
        if ui.button("View all").on_hover_text(hint).clicked() {
            tab.engine.send(Command::ViewAll);
        }
    }
}
