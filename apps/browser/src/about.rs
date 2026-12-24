//! Which build this is, and where to read about it or report a problem.
use crate::app::App;
use eframe::egui::{self, Grid, Id, Label, Modal, RichText};
use url::Url;

const PAGES: &str = "https://delta9000.github.io/x3d-cpp/";
const ISSUES: &str = "https://github.com/delta9000/x3d-cpp/issues";

/// A page of the documentation.
pub fn page(path: &str) -> Url {
    Url::parse(PAGES).unwrap().join(path).unwrap()
}

/// The version, with the day and the commit that package.sh gives a package.
pub fn version() -> String {
    let build = option_env!("X3D_BROWSER_BUILD").unwrap_or("built from source");
    format!("{} ({build})", env!("CARGO_PKG_VERSION"))
}

impl App {
    pub(crate) fn help(&mut self) {
        let url = page("how-to/use-the-desktop-browser/");
        self.tab_mut().open_outside(&url);
    }

    pub(crate) fn about(&mut self, ctx: &egui::Context) {
        let device = self.render.adapter.get_info();
        let facts = [
            ("Version", version()),
            (
                "System",
                format!("{} {}", std::env::consts::OS, std::env::consts::ARCH),
            ),
            ("Graphics", format!("{} ({})", device.name, device.backend)),
            (
                "Driver",
                format!("{} {}", device.driver, device.driver_info),
            ),
        ];
        let mut report = false;
        let dialog = Modal::new(Id::unique("about")).show(ctx, |ui| {
            ui.set_width(420.);
            ui.heading("X3D Browser");
            ui.add_space(8.);
            Grid::new("about").num_columns(2).show(ui, |ui| {
                for (name, value) in &facts {
                    ui.label(RichText::new(*name).strong());
                    ui.add(Label::new(value.trim()).wrap());
                    ui.end_row();
                }
            });
            ui.add_space(8.);
            ui.horizontal(|ui| {
                let hint = "For the report of a problem";
                if ui.button("Copy").on_hover_text(hint).clicked() {
                    let lines = facts
                        .iter()
                        .map(|(name, value)| format!("{name}: {value}\n"));
                    ui.ctx().copy_text(lines.collect());
                }
                report = ui.button("Report a problem").clicked();
                ui.button("Close").clicked()
            })
            .inner
        });
        if report {
            self.tab_mut().open_outside(&Url::parse(ISSUES).unwrap());
        }
        if dialog.inner || dialog.should_close() {
            self.show_about = false;
        }
    }
}
