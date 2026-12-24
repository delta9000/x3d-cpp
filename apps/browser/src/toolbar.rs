//! The rows above the world: the tabs, the address and what a Script asks.
use crate::{
    app::App,
    location,
    panel::Panel,
    remote,
    save::{ENCODINGS, Format, bytes},
};
use eframe::egui::{self, Align, Button, Key, Layout, RichText, Role, Ui, WidgetInfo, vec2};
use x3d::Encoding;

pub fn full_screen(ui: &Ui) {
    let full = ui.input(|i| i.viewport().fullscreen.unwrap_or(false));
    ui.ctx()
        .send_viewport_cmd(egui::ViewportCommand::Fullscreen(!full));
}

fn button(ui: &mut Ui, enabled: bool, text: &str, keys: &str) -> bool {
    let button = ui.add_enabled(enabled, Button::new(text));
    button.on_hover_text(keys).clicked()
}

impl App {
    pub(crate) fn tab_strip(&mut self, ui: &mut Ui) {
        const PLUS: f32 = 40.;
        let room = ui.available_width() - PLUS;
        let width = (room / self.tabs.len() as f32 - 30.).clamp(60., 180.);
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
            if plus.on_hover_text("New tab (Ctrl+T)").clicked() {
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
            if button(ui, tab.has_past(), "Back", "Alt+Left") {
                tab.back();
            }
            if button(ui, tab.has_future(), "Forward", "Alt+Right") {
                tab.forward();
            }
            if button(ui, tab.url().is_some(), "Reload", "Ctrl+R") {
                tab.reload();
            }
            if button(ui, true, "Open…", "Ctrl+O") {
                self.pick_file();
            }
            let size = vec2(ui.available_width(), ui.spacing().interact_size.y);
            ui.allocate_ui_with_layout(size, Layout::right_to_left(Align::Center), |ui| {
                ui.menu_button("Menu", |ui| self.menu(ui));
                let url = self.tab().url();
                let kept = self.bookmarks.iter().any(|p| Some(&p.url) == url);
                let button = Button::selectable(kept, "Bookmark");
                let button = ui.add_enabled(url.is_some(), button);
                if button.on_hover_text("Ctrl+D").clicked() {
                    self.bookmark();
                }
                self.address(ui);
            });
        });
    }

    fn menu(&mut self, ui: &mut Ui) {
        let item = |ui: &mut Ui, enabled, text: &str, keys: &str| {
            let button = Button::new(text).shortcut_text(keys);
            let button = ui.add_enabled(enabled, button);
            button.accessible_name(text).clicked()
        };
        let world = self.tab().engine.report().picture.is_some();
        if item(ui, world, "Save a picture", "F12") {
            self.save_picture();
        }
        if item(ui, self.can_copy(), "Save a copy…", "Ctrl+S") {
            self.start_copy();
        }
        if item(ui, world, "Source", "Ctrl+U") {
            self.toggle_panel(Panel::Source);
        }
        if item(ui, world, "Scene", "Ctrl+I") {
            self.toggle_panel(Panel::Scene);
        }
        if remote::available() && item(ui, world, "Remote control…", "") {
            self.show_remote = true;
        }
        if item(ui, true, "Full screen", "F11") {
            full_screen(ui);
        }
        ui.separator();
        if item(ui, true, "Keys", "F1") {
            self.show_keys = true;
        }
        if ui.button("Settings…").clicked() {
            self.show_settings = true;
        }
    }

    pub(crate) fn settings(&mut self, ctx: &egui::Context) {
        let dialog = egui::Modal::new(egui::Id::unique("settings")).show(ctx, |ui| {
            ui.set_width(300.);
            ui.heading("Settings");
            ui.add_space(8.);
            let settings = &mut self.settings;
            ui.checkbox(&mut settings.sound, "Play sound");
            ui.horizontal(|ui| {
                let name = ui.label("Volume").id;
                let volume = egui::Slider::new(&mut settings.volume, 0. ..=1.).show_value(false);
                ui.add_enabled(settings.sound, volume).labelled_by(name);
            });
            ui.checkbox(&mut settings.restore_tabs, "Open the last tabs at start");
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
            ui.set_width(340.);
            ui.heading("Save a copy");
            ui.add_space(8.);
            let files = copy.files();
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
                0 => "The world uses no other files".into(),
                1 => format!("With the file it uses ({})", bytes(copy.size)),
                _ => format!("With the {files} files it uses ({})", bytes(copy.size)),
            };
            ui.add_enabled(files > 0, egui::Checkbox::new(&mut copy.with_files, with));
            ui.add_space(4.);
            ui.label("The copy is the world as its author wrote it, without what has happened in it since.");
            ui.add_space(8.);
            ui.horizontal(|ui| {
                save = ui.button("Save…").clicked();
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
        let field = egui::TextEdit::singleline(&mut tab.address)
            .id_salt(tab.number)
            .hint_text("Address or file of a world")
            .desired_width(ui.available_width());
        let field = ui.add(field).accessible_name("Address");
        if std::mem::take(&mut self.to_address) {
            field.request_focus();
        }
        if field.lost_focus() && ui.input(|i| i.key_pressed(Key::Enter)) {
            match location::typed(&tab.address) {
                Ok(url) => tab.open(url),
                Err(error) => tab.engine.report().error = Some(format!("{error:#}")),
            }
        }
    }

    /// Asks before a Script opens something outside its own tab.
    pub(crate) fn ask(&mut self, ui: &mut Ui) {
        let Some(link) = self.tab().wanted.clone() else {
            return;
        };
        let world = location::is_world(&link.url);
        let open = if world {
            "Open in a new tab"
        } else {
            "Open in the web browser"
        };
        let size = vec2(ui.available_width(), ui.spacing().interact_size.y);
        let (mut yes, mut no) = (false, false);
        ui.allocate_ui_with_layout(size, Layout::right_to_left(Align::Center), |ui| {
            no = ui.button("No").clicked();
            yes = ui.button(open).clicked();
            ui.with_layout(Layout::left_to_right(Align::Center), |ui| {
                ui.label("This world wants to open");
                ui.add(egui::Label::new(RichText::new(link.url.as_str()).strong()).truncate());
            });
        });
        if yes || no {
            self.tab_mut().wanted = None;
        }
        if yes && world {
            self.open_tab(Some(link.url));
        } else if yes {
            self.tab_mut().open_outside(&link.url);
        }
    }
}
