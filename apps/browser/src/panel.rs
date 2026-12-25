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
    /// The line of the world's file it is about, from 1.
    pub fn line(&self) -> Option<usize> {
        line_in(&self.text).filter(|_| self.kind != Kind::Printed)
    }
    fn new(text: &str, kind: Kind) -> Self {
        Self {
            text: start(text, Self::LONGEST).to_owned(),
            kind,
            count: 1,
        }
    }
}

/// The last line number a text names.
pub fn line_in(text: &str) -> Option<usize> {
    let (_, rest) = text.rsplit_once("line ")?;
    let digits = rest.find(|c: char| !c.is_ascii_digit());
    let digits = &rest[..digits.unwrap_or(rest.len())];
    digits.parse().ok().filter(|&n| n > 0)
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

/// Lines of one height, drawn while they are in sight. `to` scrolls to one.
fn rows(ui: &mut Ui, count: usize, to: Option<usize>, mut line: impl FnMut(&mut Ui, usize)) {
    let height = ui.text_style_height(&TextStyle::Monospace);
    let mut area = egui::ScrollArea::both().auto_shrink(false);
    if let Some(row) = to {
        let step = height + ui.spacing().item_spacing.y;
        let middle = ui.available_height() / 2.;
        area = area.vertical_scroll_offset((row as f32 * step - middle).max(0.));
    }
    area.show_rows(ui, height, count, |ui, rows| {
        ui.spacing_mut().interact_size.y = height;
        for row in rows {
            line(ui, row);
        }
    });
}

// Too long for the window, it scrolls.
fn line(text: egui::RichText) -> egui::Label {
    egui::Label::new(text.monospace()).extend()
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
                let world = self.tree().is_some();
                let finding = &mut self.tab_mut().finding;
                ui.add_enabled_ui(world, |ui| {
                    ui.toggle_value(finding, "Find").on_hover_text(hint)
                });
            } else if ui
                .add_enabled(self.has_text(panel), Button::new("Copy"))
                .clicked()
            {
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
            Panel::Messages => self.messages(ui),
            Panel::Source => self.source(ui),
            Panel::Scene => self.scene(ui),
        });
    }

    fn messages(&mut self, ui: &mut Ui) {
        let source = self.tab().engine.report().text().is_some();
        let messages: Vec<_> = self.listed().collect();
        let mut to = None;
        egui::ScrollArea::vertical()
            .auto_shrink(false)
            .stick_to_bottom(true)
            .show(ui, |ui| {
                if messages.is_empty() {
                    ui.weak("There are no messages.");
                }
                for message in messages {
                    let mut text = start(&message.text, LINE).to_owned();
                    if message.count > 1 {
                        text += &format!("  ({} times)", message.count);
                    }
                    let mut text = egui::RichText::new(text).monospace();
                    if let Some(colour) = message.kind.colour(ui) {
                        text = text.color(colour);
                    }
                    let label = egui::Label::new(text).wrap();
                    match message.line().filter(|_| source) {
                        Some(line) => {
                            let label = ui.add(label.sense(egui::Sense::click()));
                            let label = label.on_hover_cursor(egui::CursorIcon::PointingHand);
                            if label.on_hover_text(format!("Show line {line}")).clicked() {
                                to = Some(line);
                            }
                        }
                        None => _ = ui.add(label),
                    }
                }
            });
        if let Some(line) = to {
            self.panel = Some(Panel::Source);
            self.tab_mut().line = Some((line, true));
        }
    }

    fn listed(&self) -> impl Iterator<Item = &Message> {
        let messages = self.tab().messages.iter();
        messages.filter(|m| m.kind != Kind::Printed || !self.problems_only)
    }

    // Whether there is something to copy.
    fn has_text(&self, panel: Panel) -> bool {
        match panel {
            Panel::Messages => self.listed().next().is_some(),
            Panel::Source => self.tab().engine.report().text().is_some(),
            Panel::Scene => false,
        }
    }

    fn copy(&self, ctx: &egui::Context, panel: Panel) {
        let text = match panel {
            Panel::Messages => self.listed().map(|m| m.text.clone() + "\n").collect(),
            Panel::Source => {
                let report = self.tab().engine.report();
                report
                    .text()
                    .map_or_else(String::new, |text| text.to_string())
            }
            Panel::Scene => return,
        };
        ctx.copy_text(text);
    }

    fn source(&mut self, ui: &mut Ui) {
        let (text, world) = {
            let report = self.tab().engine.report();
            (
                report.text().cloned(),
                report.world.is_some() || report.failed.is_some(),
            )
        };
        let Some(text) = text else {
            let reason = if world {
                "There is no text to show."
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
        // Asked for by a message, and scrolled to once.
        let marked = self.tab().line.map(|(line, _)| line - 1);
        let to = (self.tab_mut().line.as_mut()).is_some_and(|line| std::mem::take(&mut line.1));
        let to = marked.filter(|_| to).map(|row| row.min(source.lines.len()));
        let digits = source.lines.len().to_string().len();
        rows(ui, source.lines.len(), to, |ui, i| {
            let text = start(&source.text[source.lines[i].clone()], LINE);
            let mut text = egui::RichText::new(text);
            if marked == Some(i) {
                text = text.background_color(ui.visuals().selection.bg_fill);
            }
            ui.horizontal(|ui| {
                ui.add(line(
                    egui::RichText::new(format!("{:digits$}", i + 1)).weak(),
                ));
                ui.add(line(text));
            });
        });
        self.source = Some(source);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_problem_names_its_line() {
        let line = |text| Message::problem(text).line();
        assert_eq!(
            line("warning: XML: no field x at line 12, column 3"),
            Some(12)
        );
        assert_eq!(line("file:///a/gone.x3d: not found (line 7)"), Some(7));
        assert_eq!(line("file:///a/gone.x3d: not found"), None);
        assert_eq!(line("a line of text"), None);
        assert_eq!(Message::printed("line 3").line(), None);
    }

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
