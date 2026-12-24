//! The scene panel: the world's nodes, and the fields of the selected one.
use crate::{
    app::App,
    engine::Command,
    inspect::{Inspect, Tree},
};
use eframe::egui::{
    self, Align, FontSelection, Label, RichText, Role, ScrollArea, TextStyle, Ui, WidgetInfo,
    text::LayoutJob,
};
use x3d::OutlineRow;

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

fn text(ui: &Ui, row: &OutlineRow) -> LayoutJob {
    let [field, kind, def] = parts(row);
    let mut job = LayoutJob::default();
    let mut add = |text: String, color| {
        RichText::new(text)
            .text_style(TextStyle::Body)
            .color(color)
            .append_to(&mut job, ui.style(), FontSelection::Default, Align::Center);
    };
    add(field, ui.visuals().weak_text_color());
    add(kind, ui.visuals().text_color());
    add(def, ui.visuals().strong_text_color());
    job
}

impl App {
    pub(crate) fn scene(&mut self, ui: &mut Ui) {
        let tree = self.tab().engine.report().tree.clone();
        let Some(tree) = tree else {
            ui.label("There is no world here.");
            ui.take_available_space();
            return;
        };
        egui::Panel::right("values")
            .resizable(true)
            .default_size(ui.available_width() / 2.)
            .show(ui, |ui| values(ui, &tree));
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
                    let label = ui.selectable_label(selected, text(ui, row));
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
}

fn values(ui: &mut Ui, tree: &Tree) {
    if tree.selected.is_none() {
        ui.weak("Select a node to see its fields.");
        ui.take_available_space();
        return;
    }
    if let Some(row) = (tree.rows.iter()).find(|row| Some(row.node) == tree.selected) {
        let [_, kind, def] = parts(row);
        ui.strong(kind + &def);
    }
    ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
        let grid = egui::Grid::new("fields").num_columns(2).striped(true);
        grid.show(ui, |ui| {
            for value in &tree.values {
                ui.label(&value.name).on_hover_text(value.field_type);
                ui.add(Label::new(RichText::new(&value.text).monospace()).wrap());
                ui.end_row();
            }
        });
    });
}
