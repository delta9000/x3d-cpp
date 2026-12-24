//! What a tab shows where a world should be, when there is none.
use crate::{location, panel::line_in, tab::Tab};
use eframe::egui::{self, Label, RichText, Ui};

impl Tab {
    /// True when the user wants to see the file.
    pub(crate) fn failure(&mut self, ui: &mut Ui, reason: &str) -> bool {
        let (mut again, mut back, mut look) = (false, false, false);
        let (world, text) = {
            let report = self.engine.report();
            let world = report.world.as_ref().map(|w| w.1.clone());
            (world, report.text().is_some())
        };
        let line = line_in(reason);
        let address = self.url().map(location::shown).unwrap_or_default();
        egui::ScrollArea::vertical()
            .auto_shrink(false)
            .show(ui, |ui| {
                ui.add_space(ui.available_height() * 0.25);
                ui.vertical_centered(|ui| {
                    ui.set_max_width(560_f32.min(ui.available_width() - 32.));
                    ui.heading("This world did not open");
                    ui.add_space(8.);
                    ui.add(Label::new(RichText::new(address).weak()).wrap());
                    ui.add_space(8.);
                    ui.add(Label::new(reason).wrap());
                    ui.add_space(16.);
                    if text {
                        let name = line.map_or("Show the source".into(), |line| {
                            format!("Show line {line} of the source")
                        });
                        look = ui.button(name).clicked();
                        ui.add_space(4.);
                    }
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
        if look {
            self.line = line.map(|line| (line, true));
        }
        look
    }
}
