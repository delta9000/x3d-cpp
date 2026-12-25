//! The page of keys.
use crate::{app::App, style};
use eframe::egui::{self, Grid, Id, Modal, RichText};

pub(crate) const MAC: bool = cfg!(target_os = "macos");
pub(crate) const BACK: &str = if MAC { "Ctrl+[" } else { "Alt+Left" };
pub(crate) const FORWARD: &str = if MAC { "Ctrl+]" } else { "Alt+Right" };
pub(crate) const FULL_SCREEN: &str = if MAC { "Ctrl+Cmd+F" } else { "F11" };

/// The keys as this system calls them.
pub(crate) fn name(keys: &str) -> String {
    if MAC && !keys.contains("Tab") && !keys.contains("Cmd") {
        return keys.replace("Ctrl+", "Cmd+");
    }
    keys.into()
}

const WORLD: &[(&str, &str)] = &[
    ("Drag", "Move, turn or use what is under the pointer"),
    ("Right drag", "Pan"),
    ("Wheel, pinch", "Zoom"),
    (
        "Double click",
        "Go to an object, or show the whole world beside it",
    ),
    (
        "Shift+click",
        "Go nearer and turn about that point, in Explore",
    ),
    ("Arrows, W A S D", "Move"),
    (
        "Mouse, Esc",
        "Turn your head, and stop, with FPS mouse look on in the View menu",
    ),
    ("Home, End", "First and last viewpoint"),
    ("Page Up, Page Down", "Previous and next viewpoint"),
];
const WINDOW: &[(&str, &str)] = &[
    ("Ctrl+O", "Open a file"),
    ("Ctrl+L", "Go to the address"),
    (BACK, "Back"),
    (FORWARD, "Forward"),
    ("Ctrl+R, F5", "Load again"),
    ("Esc", "Stop a load, or close a stuck world"),
    ("Ctrl+T, Ctrl+W", "Open and close a tab"),
    ("Ctrl+Tab, Ctrl+Shift+Tab", "Next and previous tab"),
    ("Ctrl+D", "Bookmark the world"),
    ("Ctrl+S", "Save a copy of the world"),
    ("Ctrl+U", "Show the world's source"),
    ("Ctrl+I", "Show the world's nodes and their fields"),
    (FULL_SCREEN, "Full screen"),
    ("F12", "Save a picture"),
];

impl App {
    pub(crate) fn keys(&mut self, ctx: &egui::Context) {
        let dialog = Modal::new(Id::unique("keys")).show(ctx, |ui| {
            // A small window scrolls, with the button in sight.
            let room = style::room(ui.ctx());
            ui.set_max_width(room.x);
            egui::ScrollArea::both()
                .max_width(room.x)
                .max_height(room.y)
                .show(ui, |ui| {
                    // Beside the scroll bar.
                    let margin = egui::Margin {
                        right: 12,
                        bottom: 12,
                        ..Default::default()
                    };
                    egui::Frame::new().inner_margin(margin).show(ui, |ui| {
                        Grid::new("keys").num_columns(2).show(ui, |ui| {
                            for (title, keys) in
                                [("In the world", WORLD), ("In the window", WINDOW)]
                            {
                                ui.vertical(|ui| {
                                    ui.add_space(8.);
                                    ui.heading(title);
                                });
                                ui.end_row();
                                for (key, effect) in keys {
                                    ui.label(RichText::new(name(key)).strong());
                                    ui.label(*effect);
                                    ui.end_row();
                                }
                            }
                        });
                    });
                });
            ui.add_space(4.);
            ui.button("Close").clicked()
        });
        if dialog.inner || dialog.should_close() {
            self.show_keys = false;
        }
    }
}
