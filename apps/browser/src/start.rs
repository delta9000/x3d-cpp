//! What an empty tab shows: the bookmarks, the recent and the example worlds.
use crate::{
    app::App,
    location,
    store::{Item, Place},
};
use eframe::egui::{self, Align, Button, Label, Layout, RichText, Ui, vec2};
use url::Url;

enum Choice {
    Example(Url),
    Open(Place),
    Remove(Item, Place),
    Clear,
}

fn list(ui: &mut Ui, item: Item, places: &[Place], choice: &mut Option<Choice>) {
    let row = vec2(ui.available_width(), ui.spacing().interact_size.y);
    for place in places {
        let address = location::shown(&place.url);
        let title = Some(&place.title).filter(|title| !title.is_empty());
        let title = title.unwrap_or(&address);
        ui.allocate_ui_with_layout(row, Layout::right_to_left(Align::Center), |ui| {
            let cross = ui.add(Button::new("×").frame_when_inactive(false));
            let cross = cross.accessible_name(format!("Remove {title}"));
            if cross.on_hover_text("Remove").clicked() {
                *choice = Some(Choice::Remove(item, place.clone()));
            }
            ui.with_layout(Layout::left_to_right(Align::Center), |ui| {
                // Text on the right moves the title to the left.
                let button = Button::new(title).right_text("").truncate();
                let button = ui.add_sized([row.x * 0.4, row.y], button);
                if button.accessible_name(title).clicked() {
                    *choice = Some(Choice::Open(place.clone()));
                }
                // A world chooses its title, but not its address.
                ui.add(Label::new(RichText::new(&address).weak()).truncate());
            });
        });
    }
}

impl App {
    pub(crate) fn start_page(&mut self, ui: &mut Ui) {
        let mut choice = None;
        egui::ScrollArea::vertical()
            .auto_shrink(false)
            .show(ui, |ui| {
                ui.vertical_centered(|ui| {
                    ui.set_max_width(848_f32.min(ui.available_width() - 32.));
                    ui.with_layout(Layout::top_down(Align::Min), |ui| {
                        self.lists(ui, &mut choice);
                    });
                });
            });
        match choice {
            Some(Choice::Example(url)) => self.tab_mut().open(url),
            Some(Choice::Open(place)) => self.tab_mut().open(place.url),
            Some(Choice::Remove(item, place)) => self.change(item, |places| {
                places.retain(|p| *p != place);
                Ok(())
            }),
            Some(Choice::Clear) => self.change(Item::Recent, |places| {
                places.clear();
                Ok(())
            }),
            None => {}
        }
    }

    fn lists(&mut self, ui: &mut Ui, choice: &mut Option<Choice>) {
        ui.add_space(24.);
        ui.label("Open a world, or drop its file here.");
        let keys = "In a world, drag to turn, move with the arrow keys or WASD, and press F1 for every key.";
        ui.label(RichText::new(keys).weak());
        if !self.bookmarks.is_empty() {
            ui.add_space(16.);
            ui.heading("Bookmarks");
            ui.push_id("bookmarks", |ui| {
                list(ui, Item::Bookmarks, &self.bookmarks, choice);
            });
        }
        if !self.recent.is_empty() {
            ui.add_space(16.);
            ui.horizontal(|ui| {
                ui.heading("Recent worlds");
                let clear = ui.button("Clear");
                if clear.accessible_name("Clear the recent worlds").clicked() {
                    *choice = Some(Choice::Clear);
                }
            });
            ui.push_id("recent", |ui| list(ui, Item::Recent, &self.recent, choice));
        }
        if !self.examples.list.is_empty() {
            ui.add_space(16.);
            ui.heading("Example worlds");
            ui.add_space(4.);
            if let Some(url) = self.examples.gallery(ui) {
                *choice = Some(Choice::Example(url));
            }
        }
        ui.add_space(24.);
    }
}
