//! The scene panel: the world's nodes, and the fields of the selected one.
use crate::{
    app::App,
    engine::Command,
    inspect::{Inspect, Tree, Value},
};
use eframe::egui::{
    self, Align, FontSelection, Key, Label, RichText, Role, ScrollArea, TextStyle, Ui, WidgetInfo,
    text::LayoutJob,
};
use std::sync::Arc;
use x3d::{Node, OutlineRow};

/// What a row says, in the parts drawn faint, plain and strong.
fn parts(row: &OutlineRow) -> [String; 3] {
    let field = match row.field.as_str() {
        "" | "children" => String::new(),
        field => format!("{field} "),
    };
    let kind = match row.proto_name.as_str() {
        "" => row.node_type.clone(),
        name => format!("{name} ({})", row.node_type),
    };
    let def = match row.def.as_str() {
        "" => String::new(),
        def => format!(" {def}"),
    };
    [field, kind, def]
}

fn text(ui: &Ui, row: &OutlineRow, hidden: bool) -> LayoutJob {
    let [field, kind, def] = parts(row);
    let mut job = LayoutJob::default();
    let mut add = |text: String, color| {
        let mut text = RichText::new(text);
        if hidden {
            text = text.strikethrough();
        }
        text.text_style(TextStyle::Body).color(color).append_to(
            &mut job,
            ui.style(),
            FontSelection::Default,
            Align::Center,
        );
    };
    add(field, ui.visuals().weak_text_color());
    add(kind, ui.visuals().text_color());
    add(def, ui.visuals().strong_text_color());
    job
}

impl App {
    /// The nodes of the world that is shown.
    pub(crate) fn tree(&self) -> Option<Arc<Tree>> {
        let report = self.tab().engine.report();
        // Behind a world that did not open the one before it still runs.
        report.tree.clone().filter(|_| report.failed.is_none())
    }

    pub(crate) fn scene(&mut self, ui: &mut Ui) {
        let Some(tree) = self.tree() else {
            ui.label("There is no world here.");
            ui.take_available_space();
            return;
        };
        egui::Panel::right("values")
            .resizable(true)
            .default_size(ui.available_width() / 2.)
            .show(ui, |ui| self.values(ui, &tree));
        self.rows(ui, &tree);
    }

    fn rows(&mut self, ui: &mut Ui, tree: &Tree) {
        let height = ui.spacing().interact_size.y;
        let mut area = ScrollArea::both().auto_shrink(false);
        let tab = self.tab_mut();
        if tree.found != tab.found {
            tab.found = tree.found;
            let row = (tree.rows.iter()).position(|row| Some(row.node) == tree.selected);
            let step = height + ui.spacing().item_spacing.y;
            // With what is above it in sight.
            let top = (row.unwrap_or(0) as f32 + 1.5) * step - ui.available_height() / 2.;
            area = area.vertical_scroll_offset(top.max(0.));
        }
        let send = |command| tab.engine.send(Command::Inspect(command));
        let count = tree.rows.len() + usize::from(tree.truncated);
        area.show_rows(ui, height, count, |ui, shown| {
            for i in shown {
                let Some(row) = tree.rows.get(i) else {
                    let text = format!("Only the first {} rows are shown.", tree.rows.len());
                    ui.label(text);
                    continue;
                };
                ui.horizontal(|ui| {
                    let indent = ui.spacing().indent;
                    ui.add_space(row.depth.min(100) as f32 * indent);
                    if row.has_children {
                        let open = tree.open.contains(&row.node);
                        let size = egui::vec2(indent, height);
                        let button = ui.allocate_response(size, egui::Sense::click());
                        let (_, icon) = ui.spacing().icon_rectangles(button.rect);
                        let icon = icon.translate(button.rect.center() - icon.center());
                        let icon = button.clone().with_new_rect(icon);
                        let openness = if open { 1. } else { 0. };
                        egui::collapsing_header::paint_default_icon(ui, openness, &icon);
                        let verb = if open { "Close" } else { "Open" };
                        let name = format!("{verb} {}", parts(row).concat());
                        button.widget_info(|| WidgetInfo::labeled(Role::Button, true, &name));
                        if button.clicked() {
                            send(Inspect::Open(row.node, !open));
                        }
                    } else {
                        ui.add_space(indent + ui.spacing().item_spacing.x);
                    }
                    let selected = tree.selected == Some(row.node);
                    let label = ui
                        .selectable_label(selected, text(ui, row, tree.hidden.contains(&row.node)));
                    if label.clicked() {
                        send(Inspect::Select(row.node));
                    }
                    if label.double_clicked() && row.has_children {
                        send(Inspect::Open(row.node, !tree.open.contains(&row.node)));
                    }
                });
            }
        });
    }

    fn values(&mut self, ui: &mut Ui, tree: &Tree) {
        let Some(node) = tree.selected else {
            ui.weak("Select a node to see its fields.");
            ui.take_available_space();
            return;
        };
        if let Some(row) = tree.rows.iter().find(|row| row.node == node) {
            let [_, kind, def] = parts(row);
            ui.strong(kind + &def);
        }
        ui.horizontal(|ui| {
            let send = |command| self.tab().engine.send(Command::Inspect(command));
            let value = |v: &&Value| v.name == "visible";
            let hidden = match tree.values.iter().find(value) {
                Some(value) => value.text == "false",
                None => !tree.hidden.is_empty(),
            };
            let button = |ui: &mut Ui, enabled, name, hint| {
                let button = ui.add_enabled(enabled, egui::Button::new(name));
                button.on_hover_text(hint).clicked()
            };
            if hidden {
                if button(ui, tree.hideable, "Show", "Show it again") {
                    send(Inspect::Show(node));
                }
            } else if button(ui, tree.hideable, "Hide", "Hide it and what is below it") {
                send(Inspect::Hide(node));
            }
            if button(ui, true, "Show only", "Hide everything beside it") {
                send(Inspect::ShowOnly(node));
            }
            let any = !tree.hidden.is_empty();
            if button(ui, any, "Show all", "Show what you have hidden") {
                send(Inspect::ShowAll);
            }
        });
        if let Some(refused) = &tree.refused {
            ui.colored_label(ui.visuals().error_fg_color, refused);
        }
        let tab = self.tab_mut();
        ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
            let grid = egui::Grid::new(node).num_columns(2).striped(true);
            grid.show(ui, |ui| {
                for value in &tree.values {
                    let name = ui.label(&value.name).on_hover_text(value.field_type).id;
                    if let Some(text) = change(ui, node, value, &mut tab.typed, name) {
                        let field = value.name.clone();
                        let command = Inspect::Set { node, field, text };
                        tab.engine.send(Command::Inspect(command));
                    }
                    ui.end_row();
                }
            });
        });
    }
}

/// Shows a value, and returns the one the user wants instead.
fn change(
    ui: &mut Ui,
    node: Node,
    value: &Value,
    typed: &mut Option<(Node, String, String)>,
    name: egui::Id,
) -> Option<String> {
    if !value.editable {
        ui.add(Label::new(RichText::new(&value.text).monospace()).wrap());
        return None;
    }
    if value.field_type == "SFBool" {
        let mut on = value.text == "true";
        let mark = ui.checkbox(&mut on, "").labelled_by(name);
        return mark.changed().then(|| on.to_string());
    }
    let here = typed
        .as_ref()
        .is_some_and(|(at, field, _)| *at == node && *field == value.name);
    // The world's changes show until the user types.
    let mut text = match typed {
        Some((_, _, text)) if here => text.clone(),
        _ => value.text.clone(),
    };
    let field = egui::TextEdit::singleline(&mut text)
        .id_salt(&value.name)
        .font(TextStyle::Monospace)
        .desired_width(ui.available_width());
    let field = ui.add(field).labelled_by(name);
    if field.changed() {
        *typed = Some((node, value.name.clone(), text));
    } else if field.lost_focus() && here {
        *typed = None;
        return ui.input(|i| i.key_pressed(Key::Enter)).then_some(text);
    }
    None
}
