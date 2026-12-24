//! The panel below the world: its messages, the text of its file or its nodes.
use crate::{app::App, source::Source};
use eframe::egui::{self, Align, Button, Layout, TextStyle, Ui};
use std::sync::Arc;

/// The longest part of a line that is laid out.
const LINE: usize = 2000;

#[derive(Clone, Copy, Debug, PartialEq, Hash)]
pub enum Panel {
    Messages,
    Source,
    Scene,
}

/// Something a world printed or did wrong.
#[derive(Debug)]
pub struct Message {
    pub text: String,
    pub error: bool,
    /// How often it came in a row.
    pub count: usize,
}
impl Message {
    // A Script can print without end.
    const LONGEST: usize = 4000;

    /// What a Script printed. The runtime puts its errors in the same log.
    pub fn printed(text: &str) -> Self {
        let error = text.contains(" error: ");
        Self::new(text, error)
    }
    /// What the browser found.
    pub fn problem(text: &str) -> Self {
        Self::new(text, !text.starts_with("warning: "))
    }
    fn new(text: &str, error: bool) -> Self {
        Self {
            text: start(text, Self::LONGEST).to_owned(),
            error,
            count: 1,
        }
    }
}

// At most this many bytes, in whole characters.
fn start(text: &str, bytes: usize) -> &str {
    &text[..text.floor_char_boundary(bytes)]
}

fn rows(ui: &mut Ui, end: bool, count: usize, line: impl Fn(usize) -> (String, bool)) {
    let height = ui.text_style_height(&TextStyle::Monospace);
    egui::ScrollArea::both()
        .auto_shrink(false)
        .stick_to_bottom(end)
        .show_rows(ui, height, count, |ui, rows| {
            for row in rows {
                let (text, error) = line(row);
                let mut text = egui::RichText::new(text).monospace();
                if error {
                    text = text.color(ui.visuals().error_fg_color);
                }
                ui.add(egui::Label::new(text).extend());
            }
        });
}

impl App {
    pub(crate) fn panel(&mut self, ui: &mut Ui, panel: Panel) {
        ui.horizontal(|ui| {
            ui.selectable_value(&mut self.panel, Some(Panel::Messages), "Messages");
            ui.selectable_value(&mut self.panel, Some(Panel::Source), "Source");
            ui.selectable_value(&mut self.panel, Some(Panel::Scene), "Scene");
            ui.separator();
            if panel == Panel::Scene {
                let hint = "Click an object in the world to find its node";
                ui.toggle_value(&mut self.tab_mut().finding, "Find")
                    .on_hover_text(hint);
            } else if ui.button("Copy").clicked() {
                self.copy(ui.ctx(), panel);
            }
            if panel == Panel::Messages {
                if ui.button("Clear").clicked() {
                    self.tab_mut().messages.clear();
                }
                ui.checkbox(&mut self.errors_only, "Errors only");
            }
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                let cross = Button::new("×").frame_when_inactive(false);
                if ui.add(cross).accessible_name("Close the panel").clicked() {
                    self.panel = None;
                }
            });
        });
        // Each tab keeps its place.
        ui.push_id((self.tab().number, panel), |ui| match panel {
            Panel::Messages => {
                let messages: Vec<_> = self.listed().collect();
                rows(ui, true, messages.len(), |i| {
                    let message = messages[i];
                    let mut text =
                        start(message.text.lines().next().unwrap_or(""), LINE).to_owned();
                    if message.count > 1 {
                        text += &format!("  ({} times)", message.count);
                    }
                    (text, message.error)
                });
            }
            Panel::Source => self.source(ui),
            Panel::Scene => self.scene(ui),
        });
    }

    fn listed(&self) -> impl Iterator<Item = &Message> {
        let messages = self.tab().messages.iter();
        messages.filter(|m| m.error || !self.errors_only)
    }

    fn copy(&self, ctx: &egui::Context, panel: Panel) {
        let text = match panel {
            Panel::Messages => self.listed().map(|m| m.text.clone() + "\n").collect(),
            Panel::Source => {
                let source = &self.tab().engine.report().source;
                source.as_deref().unwrap_or_default().to_owned()
            }
            Panel::Scene => return,
        };
        ctx.copy_text(text);
    }

    fn source(&mut self, ui: &mut Ui) {
        let (text, world) = {
            let report = self.tab().engine.report();
            (report.source.clone(), report.world.is_some())
        };
        let Some(text) = text else {
            let reason = if world {
                "This world's file is not text."
            } else {
                "There is no world here."
            };
            ui.label(reason);
            ui.take_available_space();
            return;
        };
        let source = match self.source.take() {
            Some(source) if Arc::ptr_eq(&source.text, &text) => source,
            _ => Source::new(text),
        };
        rows(ui, false, source.lines.len(), |i| {
            let line = &source.text[source.lines[i].clone()];
            (start(line, LINE).to_owned(), false)
        });
        self.source = Some(source);
    }
}
