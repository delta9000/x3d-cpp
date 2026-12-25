//! The rows above the world: the tabs, the address and what a Script asks.
use crate::{
    app::App,
    keys::{self, name},
    location,
    panel::Panel,
    remote,
    save::{ENCODINGS, Format, bytes},
    style,
};
use eframe::egui::{
    self, Align, Button, Key, Layout, Role, Ui, WidgetInfo,
    text::{CCursor, CCursorRange},
    text_edit::TextEditState,
    vec2,
};
use x3d::Encoding;

pub fn full_screen(ui: &Ui) {
    let full = ui.input(|i| i.viewport().fullscreen.unwrap_or(false));
    ui.ctx()
        .send_viewport_cmd(egui::ViewportCommand::Fullscreen(!full));
}

fn button(ui: &mut Ui, enabled: bool, sign: &str, what: &str, keys: &str) -> bool {
    let button = ui.add_enabled(enabled, Button::new(sign));
    let button = button.on_hover_text(format!("{what} ({})", name(keys)));
    button.accessible_name(what).clicked()
}

impl App {
    pub(crate) fn tab_strip(&mut self, ui: &mut Ui) {
        const PLUS: f32 = 40.;
        let room = ui.available_width() - PLUS;
        let width = (room / self.tabs.len() as f32 - 30.).clamp(76., 180.);
        let (mut show, mut close) = (None, None);
        let strip = egui::ScrollArea::horizontal().max_width(room);
        ui.horizontal(|ui| {
            strip.show(ui, |ui| {
                for (i, tab) in self.tabs.iter().enumerate() {
                    ui.push_id(tab.number, |ui| {
                        ui.spacing_mut().item_spacing.x = 0.;
                        let (front, title) = (i == self.front, tab.title());
                        let button = Button::selectable(front, &title).truncate();
                        let button = ui.add_sized([width, ui.spacing().interact_size.y], button);
                        button.widget_info(|| WidgetInfo::selected(Role::Tab, true, front, &title));
                        if front && self.reveal {
                            button.scroll_to_me(None);
                        }
                        let button = match tab.url().map(location::shown) {
                            Some(address) => button.on_hover_text(format!("{title}\n{address}")),
                            None => button,
                        };
                        if button.clicked() {
                            show = Some(i);
                        }
                        let cross = Button::new("×").frame_when_inactive(false);
                        let cross = ui.add(cross).accessible_name(format!("Close {title}"));
                        if cross.clicked() || button.middle_clicked() {
                            close = Some(i);
                        }
                    });
                }
            });
            self.reveal = false;
            let plus = ui.button("+").accessible_name("New tab");
            if plus.on_hover_text(name("New tab (Ctrl+T)")).clicked() {
                self.open_tab(None);
            }
        });
        if let Some(i) = show {
            self.show(i);
        }
        if let Some(i) = close {
            self.close(ui.ctx(), i);
        }
    }

    pub(crate) fn toolbar(&mut self, ui: &mut Ui) {
        ui.horizontal(|ui| {
            let tab = &mut self.tabs[self.front];
            if button(ui, tab.has_past(), "⬅", "Back", keys::BACK) {
                tab.back();
            }
            if button(ui, tab.has_future(), "➡", "Forward", keys::FORWARD) {
                tab.forward();
            }
            let loading = tab.started && tab.engine.report().loading.is_some();
            if loading {
                if button(ui, true, "✖", "Stop", "Esc") {
                    tab.stop();
                }
            } else if button(ui, tab.url().is_some(), "⟲", "Reload", "Ctrl+R") {
                tab.reload();
            }
            if button(ui, true, "Open…", "Open a file", "Ctrl+O") {
                self.pick_file();
            }
            let size = vec2(ui.available_width(), ui.spacing().interact_size.y);
            ui.allocate_ui_with_layout(size, Layout::right_to_left(Align::Center), |ui| {
                let menu = ui.menu_button("☰", |ui| self.menu(ui)).response;
                menu.on_hover_text("Menu").accessible_name("Menu");
                let url = self.tab().url();
                let kept = self.bookmarks.iter().any(|p| Some(&p.url) == url);
                let (sign, what) = if kept {
                    ("★", "Remove the bookmark")
                } else {
                    ("☆", "Bookmark")
                };
                if button(ui, url.is_some(), sign, what, "Ctrl+D") {
                    self.bookmark();
                }
                self.address(ui);
            });
        });
    }

    fn menu(&mut self, ui: &mut Ui) {
        // With a mark on what is open already.
        let toggle = |ui: &mut Ui, enabled, on, text: &str, keys: &str| {
            let button = Button::selectable(on, text).shortcut_text(name(keys));
            let button = ui.add_enabled(enabled, button);
            button.accessible_name(text).clicked()
        };
        let item =
            |ui: &mut Ui, enabled, text: &str, keys: &str| toggle(ui, enabled, false, text, keys);
        let world = self.tab().engine.report().picture.is_some();
        if item(ui, world, "Save a picture", "F12") {
            self.save_picture();
        }
        let viewpoints = (self.tab().engine.report().viewpoints.iter()).any(|v| v.listed);
        if item(
            ui,
            world && viewpoints,
            "Save a picture from each viewpoint",
            "",
        ) {
            self.save_viewpoints();
        }
        if item(ui, self.can_copy(), "Save a copy…", "Ctrl+S") {
            self.start_copy();
        }
        ui.separator();
        let source = self.tab().engine.report().text().is_some();
        let shown = self.panel == Some(Panel::Source);
        if toggle(ui, source, shown, "Source", "Ctrl+U") {
            self.toggle_panel(Panel::Source);
        }
        let shown = self.panel == Some(Panel::Scene);
        if toggle(ui, world, shown, "Scene", "Ctrl+I") {
            self.toggle_panel(Panel::Scene);
        }
        if remote::available() && item(ui, world, "Remote control…", "") {
            self.show_remote = true;
        }
        if item(ui, true, "Full screen", keys::FULL_SCREEN) {
            full_screen(ui);
        }
        ui.separator();
        if !self.examples.list.is_empty() && item(ui, true, "Example worlds", "") {
            self.show_examples();
        }
        if item(ui, true, "Keys", "F1") {
            self.show_keys = true;
        }
        if ui.button("Settings…").clicked() {
            self.show_settings = true;
        }
        ui.separator();
        let help = ui.button("Help").on_hover_text("Opens in your web browser");
        if help.clicked() {
            self.help();
        }
        if ui.button("About").clicked() {
            self.show_about = true;
        }
    }

    pub(crate) fn settings(&mut self, ctx: &egui::Context) {
        let dialog = egui::Modal::new(egui::Id::unique("settings")).show(ctx, |ui| {
            style::set_width(ui, 400.);
            // A small window scrolls, with the button in sight.
            let room = style::room(ui.ctx()).y;
            egui::ScrollArea::vertical()
                .max_height(room)
                .show(ui, |ui| {
                    ui.heading("Settings");
                    ui.add_space(8.);
                    let settings = &mut self.settings;
                    ui.checkbox(&mut settings.sound, "Play sound");
                    ui.horizontal(|ui| {
                        let name = ui.label("Volume").id;
                        let volume =
                            egui::Slider::new(&mut settings.volume, 0. ..=1.).show_value(false);
                        ui.add_enabled(settings.sound, volume).labelled_by(name);
                    });
                    ui.checkbox(&mut settings.restore_tabs, "Open the last tabs at start");
                    self.sites(ui);
                    self.permissions(ui);
                });
            ui.add_space(8.);
            ui.button("Close").clicked()
        });
        if dialog.inner || dialog.should_close() {
            self.show_settings = false;
        }
    }

    pub(crate) fn ask_copy(&mut self, ctx: &egui::Context) {
        let Some(copy) = &mut self.copy else { return };
        let (mut save, mut cancel) = (false, false);
        let dialog = egui::Modal::new(egui::Id::unique("copy")).show(ctx, |ui| {
            style::set_width(ui, 340.);
            ui.heading("Save a copy");
            ui.add_space(8.);
            let searching = copy.searching();
            let files = copy.files();
            let mut live = copy.is_live();
            let file = match copy.changes() {
                0 => "The world's file",
                _ => "The world's file, with your changes in the scene panel",
            };
            if copy.has_file() {
                ui.radio_value(&mut live, false, file);
                ui.radio_value(&mut live, true, "The world as it is now");
            }
            if live != copy.is_live() {
                copy.set_live(live);
            }
            ui.weak(match live {
                false => "The copy is the world as its author wrote it, without what else has happened in it since.",
                true => "The copy has what has happened in the world since it opened. Its Scripts start again when the copy opens. Comments and layout are lost.",
            });
            ui.add_space(8.);
            match &mut copy.format {
                Format::X3d(encoding, _) => {
                    let name = |encoding| {
                        let known = ENCODINGS.iter().find(|(e, ..)| *e == encoding);
                        known.map_or("", |(_, name, _)| name)
                    };
                    ui.horizontal(|ui| {
                        let label = ui.label("Format").id;
                        egui::ComboBox::from_id_salt("format")
                            .selected_text(name(*encoding))
                            .show_ui(ui, |ui| {
                                for (choice, name, _) in ENCODINGS {
                                    ui.selectable_value(encoding, choice, name);
                                }
                            })
                            .response
                            .labelled_by(label);
                    });
                    if *encoding == Encoding::Vrml97 {
                        ui.label("VRML97 has no place for much of X3D. The messages will list what is left out.");
                    }
                }
                Format::Model(extension) => {
                    ui.label(format!("Format: .{extension}"));
                }
            }
            let with = match files {
                _ if searching => "With the files it uses".into(),
                0 if !copy.missing.is_empty() => "None of the files it uses could be read".into(),
                0 => "The world uses no other files".into(),
                1 => format!("With the file it uses ({})", bytes(copy.size)),
                _ => format!("With the {files} files it uses ({})", bytes(copy.size)),
            };
            let any = searching || files > 0;
            ui.add_enabled(any, egui::Checkbox::new(&mut copy.with_files, with));
            // One row all the time: the dialog would move under a click that the
            // end of the search falls into.
            ui.horizontal(|ui| {
                ui.set_min_height(ui.spacing().interact_size.y);
                let told = match copy.missing.len() {
                    _ if !copy.with_files => return,
                    _ if searching => {
                        ui.spinner();
                        "Looking for the files it uses…".into()
                    }
                    0 => return,
                    1 => format!("One file is not in the copy: {}", copy.missing[0]),
                    more => format!("{more} files could not be read. Messages will list them."),
                };
                ui.add(egui::Label::new(told).truncate());
            });
            ui.add_space(8.);
            ui.horizontal(|ui| {
                let ready = !searching || !copy.with_files;
                save = ui.add_enabled(ready, egui::Button::new("Save…")).clicked();
                cancel = ui.button("Cancel").clicked();
            });
        });
        if save {
            self.pick_copy();
        } else if cancel || dialog.should_close() {
            self.copy = None;
        }
    }

    fn address(&mut self, ui: &mut Ui) {
        let tab = &mut self.tabs[self.front];
        let wrong = tab.mistyped.as_ref() == Some(&tab.address);
        let colour = wrong.then_some(ui.visuals().error_fg_color);
        let field = egui::TextEdit::singleline(&mut tab.address)
            .text_color_opt(colour)
            .id_salt(tab.number)
            .hint_text("Address or file of a world")
            .desired_width(ui.available_width());
        let field = ui.add(field).accessible_name("Address");
        if std::mem::take(&mut self.to_address) {
            field.request_focus();
        }
        // The whole address is taken up, unless the pointer marks a part of it.
        self.new_focus |= field.gained_focus();
        if self.new_focus && !ui.input(|i| i.pointer.any_down()) {
            self.new_focus = false;
            let marked = TextEditState::load(ui.ctx(), field.id);
            let mut state = marked.unwrap_or_default();
            let part = (state.cursor.char_range()).is_some_and(|range| !range.is_empty());
            if !(part && ui.input(|i| i.pointer.any_released())) {
                let all =
                    CCursorRange::two(CCursor::new(0), CCursor::new(tab.address.chars().count()));
                state.cursor.set_char_range(Some(all));
                state.store(ui.ctx(), field.id);
            }
        }
        if field.lost_focus() && ui.input(|i| i.key_pressed(Key::Escape)) {
            tab.address = tab.url().map(location::shown).unwrap_or_default();
        }
        if field.lost_focus() && ui.input(|i| i.key_pressed(Key::Enter)) {
            match location::typed(&tab.address) {
                Ok(url) => tab.open(url),
                Err(error) => {
                    // It stays to be put right, and Esc brings the old one back.
                    tab.mistyped = Some(tab.address.clone());
                    self.to_address = true;
                    tab.engine.report().error = Some(format!("{error:#}"));
                }
            }
        }
    }
}
