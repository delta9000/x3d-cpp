//! The row below the world: what happens, and the world's controls.
use crate::{
    app::App,
    engine::Command,
    location,
    microphone::Use,
    panel::{self, Panel},
    view::{self, Controls},
};
use eframe::egui::{
    self, Align, Layout, PopupCloseBehavior, Slider, Ui,
    containers::menu::{MenuButton, MenuConfig},
};
use std::time::Duration;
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

fn viewpoint_name(i: usize, viewpoint: &Viewpoint) -> String {
    let mut parts = viewpoint.groups.clone();
    parts.retain(|group| !group.is_empty());
    parts.push(if viewpoint.description.is_empty() {
        format!("Viewpoint {}", i + 1)
    } else {
        viewpoint.description.clone()
    });
    parts.join(" / ")
}

impl App {
    pub(crate) fn status(&mut self, ui: &mut Ui) {
        ui.horizontal(|ui| {
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                self.sound(ui);
                self.microphone(ui);
                self.controls(ui);
                let (text, kind) = panel::summary(&self.tab().messages);
                let shown = self.panel == Some(Panel::Messages);
                let mut text = egui::RichText::new(text);
                if let Some(colour) = kind.colour(ui).filter(|_| !shown) {
                    text = text.color(colour);
                }
                if ui.selectable_label(shown, text).clicked() {
                    self.toggle_panel(Panel::Messages);
                }
                let served = self.tab().engine.report().remote.is_some();
                let hint = "Other programs can change this world";
                if served && ui.button("Remote").on_hover_text(hint).clicked() {
                    self.show_remote = true;
                }
                ui.with_layout(Layout::left_to_right(Align::Center), |ui| self.state(ui));
            });
        });
    }

    fn state(&mut self, ui: &mut Ui) {
        let report = self.tab().engine.report();
        let (stuck, progress) = (report.unresponsive(), report.progress());
        let mut stop = false;
        if let Some(stuck) = stuck {
            let text = format!("No response for {} s", stuck.as_secs());
            ui.colored_label(ui.visuals().warn_fg_color, text);
            stop = ui.button("Close the world").on_hover_text("Esc").clicked();
        } else if let Some(url) = &report.loading {
            ui.spinner();
            stop = ui.button("Stop").on_hover_text("Esc").clicked();
            let kib = |bytes: u64| bytes.div_ceil(1024);
            let progress = match progress {
                Some((here, Some(all))) => format!("{} of {} KiB", kib(here), kib(all)),
                Some((here, None)) if here > 0 => format!("{} KiB", kib(here)),
                _ => String::new(),
            };
            ui.label(format!("Loading {} {progress}", location::name(url)));
        } else if let Some((notice, _)) = &self.notice {
            ui.add(egui::Label::new(notice).truncate());
        } else if !report.target.description.is_empty() {
            ui.add(egui::Label::new(&report.target.description).truncate());
        } else if let Some(error) = &report.error {
            let error = egui::RichText::new(error).color(ui.visuals().error_fg_color);
            ui.add(egui::Label::new(error).truncate());
            // It goes away by itself.
            ui.ctx().request_repaint_after(Duration::from_secs(1));
        } else if report.pending > 0 {
            ui.spinner();
            ui.label(format!("{} files on their way", report.pending));
        }
        drop(report);
        if stop {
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
            self.answer_microphone(false);
        }
    }

    fn sound(&mut self, ui: &mut Ui) {
        let settings = &mut self.settings;
        ui.spacing_mut().slider_width = 60.;
        let volume = egui::Slider::new(&mut settings.volume, 0. ..=1.).show_value(false);
        let volume = ui.add_enabled(settings.sound, volume);
        volume.accessible_name("Volume").on_hover_text("Volume");
        ui.toggle_value(&mut settings.sound, "Sound");
    }

    fn controls(&mut self, ui: &mut Ui) {
        let tab = &mut self.tabs[self.front];
        let (viewpoints, navigation, controls, headlight, view) = {
            let report = tab.engine.report();
            if report.world.is_none() || report.failed.is_some() {
                return;
            }
            // A file in the encodings of VRML starts with a comment.
            let classic = report.source.as_ref().is_some_and(|s| s.starts_with('#'));
            let view = report.camera.map(|c| view::viewpoint(&c, classic));
            (
                report.viewpoints.clone(),
                report.navigation.clone(),
                report.controls,
                report.headlight,
                view,
            )
        };
        let (text, hint) = if tab.paused {
            ("Resume", "Let time go on")
        } else {
            ("Pause", "Stop the world's time")
        };
        if ui.button(text).on_hover_text(hint).clicked() {
            tab.paused = !tab.paused;
            tab.engine.send(Command::Pause(tab.paused));
        }
        let hint = "Show the whole world (double-click beside its objects)";
        if ui.button("View all").on_hover_text(hint).clicked() {
            tab.engine.send(Command::ViewAll);
        }
        let menu = MenuConfig::new().close_behavior(PopupCloseBehavior::CloseOnClickOutside);
        MenuButton::new("View").config(menu).ui(ui, |ui| {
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
            let reset = ui.add_enabled(
                controls
                    != Controls {
                        mode: controls.mode,
                        ..Controls::default()
                    },
                egui::Button::new("Reset to the world's"),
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
            let hint = "Copy where you are as a Viewpoint, for the world's file";
            let copy = ui.button("Copy as a Viewpoint").on_hover_text(hint);
            if let Some(view) = view
                && copy.clicked()
            {
                ui.ctx().copy_text(view);
                ui.close();
            }
        });
        if let Some(navigation) = navigation {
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
        if !viewpoints.is_empty() {
            let go = |ui: &mut Ui, sign, name, hint, step| {
                let button = ui.button(sign).on_hover_text(hint);
                if button.accessible_name(name).clicked() {
                    tab.engine.send(Command::ViewpointStep(step));
                }
            };
            // From right to left.
            go(
                ui,
                ">",
                "Next viewpoint",
                "Next viewpoint (Page Down)",
                ViewpointStep::Next,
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
                "<",
                "Previous viewpoint",
                "Previous viewpoint (Page Up)",
                ViewpointStep::Previous,
            );
        }
    }
}
