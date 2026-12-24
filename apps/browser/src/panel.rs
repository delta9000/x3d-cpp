//! The panel below the world: its messages, the text of its file or its nodes.
use crate::{app::App, source::Source};
use eframe::egui::{self, Align, Button, Color32, Layout, TextStyle, Ui};
use std::sync::Arc;

/// The longest part of a line that is laid out.
const LINE: usize = 2000;

#[derive(Clone, Copy, Debug, PartialEq, Hash)]
pub enum Panel {
    Messages,
    Source,
    Scene,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Kind {
    Printed,
    Warning,
    Error,
}
impl Kind {
    pub fn colour(self, ui: &Ui) -> Option<Color32> {
        match self {
            Self::Printed => None,
            Self::Warning => Some(ui.visuals().warn_fg_color),
            Self::Error => Some(ui.visuals().error_fg_color),
        }
    }
}

/// Something a world printed or did wrong.
#[derive(Debug)]
pub struct Message {
    pub text: String,
    pub kind: Kind,
    /// How often it came: a problem at any time, a printed line in a row.
    pub count: usize,
}
impl Message {
    // A Script can print without end.
    const LONGEST: usize = 4000;

    /// What a Script printed. The runtime puts its errors in the same log.
    pub fn printed(text: &str) -> Self {
        let error = text.contains(" error: ");
        Self::new(text, if error { Kind::Error } else { Kind::Printed })
    }
    /// What the browser found.
    pub fn problem(text: &str) -> Self {
        let warning = text.starts_with("warning: ");
        Self::new(text, if warning { Kind::Warning } else { Kind::Error })
    }
    fn new(text: &str, kind: Kind) -> Self {
        Self {
            text: start(text, Self::LONGEST).to_owned(),
            kind,
            count: 1,
        }
    }
}

/// Adds a message to the ones there are, or counts it again.
pub fn add(messages: &mut Vec<Message>, message: Message) {
    let same = |old: &&mut Message| old.kind == message.kind && old.text == message.text;
    let old = match message.kind {
        Kind::Printed => messages.last_mut().filter(same),
        _ => messages.iter_mut().find(same),
    };
    match old {
        Some(old) => old.count += 1,
        None => messages.push(message),
    }
}

/// What the button for the messages says.
pub fn summary(messages: &[Message]) -> (String, Kind) {
    let count = |kind| messages.iter().filter(|m| m.kind == kind).count();
    let told = |count: usize, what| match count {
        0 => None,
        1 => Some(format!("1 {what}")),
        _ => Some(format!("{count} {what}s")),
    };
    let (errors, warnings) = (count(Kind::Error), count(Kind::Warning));
    let kind = match (errors, warnings) {
        (0, 0) => return (format!("Messages ({})", messages.len()), Kind::Printed),
        (0, _) => Kind::Warning,
        _ => Kind::Error,
    };
    let parts = [told(errors, "error"), told(warnings, "warning")];
    let parts: Vec<_> = parts.into_iter().flatten().collect();
    (format!("Messages: {}", parts.join(", ")), kind)
}

// At most this many bytes, in whole characters.
fn start(text: &str, bytes: usize) -> &str {
    &text[..text.floor_char_boundary(bytes)]
}

fn rows(ui: &mut Ui, end: bool, count: usize, line: impl Fn(usize) -> (String, Kind)) {
    let height = ui.text_style_height(&TextStyle::Monospace);
    egui::ScrollArea::both()
        .auto_shrink(false)
        .stick_to_bottom(end)
        .show_rows(ui, height, count, |ui, rows| {
            for row in rows {
                let (text, kind) = line(row);
                let mut text = egui::RichText::new(text).monospace();
                if let Some(colour) = kind.colour(ui) {
                    text = text.color(colour);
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
                ui.checkbox(&mut self.problems_only, "Problems only")
                    .on_hover_text("Leave out what the world's Scripts print");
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
                    (text, message.kind)
                });
            }
            Panel::Source => self.source(ui),
            Panel::Scene => self.scene(ui),
        });
    }

    fn listed(&self) -> impl Iterator<Item = &Message> {
        let messages = self.tab().messages.iter();
        messages.filter(|m| m.kind != Kind::Printed || !self.problems_only)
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
            (start(line, LINE).to_owned(), Kind::Printed)
        });
        self.source = Some(source);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn problems_are_told_once_and_apart_from_what_is_printed() {
        let mut messages = Vec::new();
        assert_eq!(summary(&messages), ("Messages (0)".into(), Kind::Printed));
        for text in ["a", "a", "b", "a"] {
            add(&mut messages, Message::printed(text));
        }
        let counts = |messages: &[Message]| messages.iter().map(|m| m.count).collect::<Vec<_>>();
        assert_eq!(counts(&messages), [2, 1, 1]);
        assert_eq!(summary(&messages), ("Messages (3)".into(), Kind::Printed));
        add(&mut messages, Message::problem("warning: c"));
        let warned = ("Messages: 1 warning".into(), Kind::Warning);
        assert_eq!(summary(&messages), warned);
        for text in ["d", "e", "warning: c", "d"] {
            add(&mut messages, Message::problem(text));
        }
        assert_eq!(counts(&messages), [2, 1, 1, 2, 2, 1]);
        let failed = ("Messages: 2 errors, 1 warning".into(), Kind::Error);
        assert_eq!(summary(&messages), failed);
    }
}
