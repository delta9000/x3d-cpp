//! What a tab shows where a world should be, when there is none.
use crate::tab::Tab;
use eframe::egui::{self, Label, RichText, Ui};

impl Tab {
    pub(crate) fn failure(&mut self, ui: &mut Ui, reason: &str) {
        let (mut again, mut back) = (false, false);
        let world = self.engine.report().world.as_ref().map(|w| w.1.clone());
        egui::ScrollArea::vertical()
            .auto_shrink(false)
            .show(ui, |ui| {
                ui.add_space(ui.available_height() * 0.25);
                ui.vertical_centered(|ui| {
                    ui.set_max_width(560_f32.min(ui.available_width() - 32.));
                    ui.heading("This world did not open");
                    ui.add_space(8.);
                    ui.add(Label::new(RichText::new(&self.address).weak()).wrap());
                    ui.add_space(8.);
                    ui.add(Label::new(reason).wrap());
                    ui.add_space(16.);
                    again = ui.button("Try again").clicked();
                    if let Some(world) = world {
                        ui.add_space(4.);
                        back = ui.button(format!("Go back to {world}")).clicked();
                    }
                });
            });
        if again {
            self.reload();
        } else if back {
            self.settle();
        }
    }
}
