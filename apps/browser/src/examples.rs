//! The example worlds that come with the browser.
use crate::{app::App, location};
use eframe::egui::{self, Align, Button, Color32, Layout, Rect, RichText, Sense, Ui, pos2, vec2};
use serde::Deserialize;
use std::{
    fs::File,
    path::{Path, PathBuf},
};
use url::Url;

/// The width and the height of a picture on the start page, in points.
const PICTURE: egui::Vec2 = vec2(200., 112.5);

/// An entry of worlds/tour.json.
#[derive(Deserialize)]
pub struct Example {
    /// Its file in the folder.
    pub file: String,
    pub title: String,
    /// What it shows, for the start page.
    pub shows: String,
    /// What there is to do in it, for the row above the world.
    #[serde(rename = "try")]
    pub hint: String,
    #[serde(skip)]
    pub url: Option<Url>,
    #[serde(skip)]
    picture: Option<egui::TextureHandle>,
}

#[derive(Default)]
pub struct Examples {
    folder: PathBuf,
    pub list: Vec<Example>,
    pictures: bool,
}

/// The folder in a package for Linux, in a macOS program, or beside the program.
/// Cargo puts a test somewhere below its `release` folder.
fn folder() -> Option<PathBuf> {
    let program = dunce::canonicalize(std::env::current_exe().ok()?).ok()?;
    let at = program.parent()?;
    let places = [
        "../share/x3d-browser/worlds",
        "../Resources/worlds",
        "worlds",
    ];
    let built = at.ancestors().find(|folder| folder.ends_with("release"));
    let mut places = (places.iter().map(|place| at.join(place)))
        .chain(built.map(|folder| folder.join("worlds")));
    places.find(|place| place.join("tour.json").is_file())
}

fn picture(path: &Path) -> Option<egui::ColorImage> {
    let picture = image::open(path).ok()?.into_rgb8();
    let size = [picture.width() as usize, picture.height() as usize];
    Some(egui::ColorImage::from_rgb(size, &picture))
}

impl Examples {
    /// Reads the list. It is empty where the worlds are not installed.
    pub fn read() -> Self {
        let Some(folder) = folder() else {
            return Self::default();
        };
        let list = File::open(folder.join("tour.json")).ok();
        let list = list.and_then(|file| serde_json::from_reader(file).ok());
        let mut list: Vec<Example> = list.unwrap_or_default();
        for example in &mut list {
            example.url = location::file(&folder.join(&example.file)).ok();
        }
        list.retain(|example| example.url.is_some());
        Self {
            folder,
            list,
            pictures: false,
        }
    }

    /// The place in the list of the world at an address.
    pub fn find(&self, url: Option<&Url>) -> Option<usize> {
        let url = url?;
        (self.list.iter()).position(|example| example.url.as_ref() == Some(url))
    }

    /// Lets go of what a window that is gone has.
    pub fn renew(&mut self) {
        self.pictures = false;
    }

    fn load_pictures(&mut self, ctx: &egui::Context) {
        if std::mem::replace(&mut self.pictures, true) {
            return;
        }
        for example in &mut self.list {
            let path = self.folder.join("pictures").join(&example.file);
            example.picture = picture(&path.with_extension("jpg"))
                .map(|image| ctx.load_texture(&example.file, image, egui::TextureOptions::LINEAR));
        }
    }

    /// The pictures of the worlds. The address of the one clicked comes back.
    pub fn gallery(&mut self, ui: &mut Ui) -> Option<Url> {
        self.load_pictures(ui.ctx());
        let mut chosen = None;
        let gap = 16.;
        let fit = ((ui.available_width() + gap) / (PICTURE.x + gap)).max(1.) as usize;
        for row in self.list.chunks(fit) {
            ui.horizontal_top(|ui| {
                ui.spacing_mut().item_spacing.x = gap;
                for example in row {
                    if card(ui, example) {
                        chosen.clone_from(&example.url);
                    }
                }
            });
            ui.add_space(gap / 2.);
        }
        chosen
    }
}

/// One world of the gallery, and whether it was clicked.
fn card(ui: &mut Ui, example: &Example) -> bool {
    let text = 40.;
    let size = PICTURE + vec2(0., text);
    let (rect, card) = ui.allocate_exact_size(size, Sense::click());
    let card = card.accessible_name(&example.title);
    let picture = Rect::from_min_size(rect.min, PICTURE);
    let visuals = ui.style().interact(&card);
    let painter = ui.painter_at(rect);
    let round = egui::CornerRadius::same(4);
    if let Some(texture) = &example.picture {
        egui::Image::new(texture)
            .corner_radius(round)
            .paint_at(ui, picture);
    } else {
        painter.rect_filled(picture, round, visuals.bg_fill);
    }
    if card.hovered() || card.has_focus() {
        let stroke = egui::Stroke::new(2., ui.visuals().selection.stroke.color);
        painter.rect_stroke(picture, round, stroke, egui::StrokeKind::Inside);
    }
    let line = |y: f32, text: &str, size: f32, colour: Color32| {
        let font = egui::FontId::proportional(size);
        let at = pos2(rect.left(), picture.bottom() + y);
        painter.text(at, egui::Align2::LEFT_TOP, text, font, colour);
    };
    line(4., &example.title, 14., ui.visuals().strong_text_color());
    line(22., &example.shows, 11., ui.visuals().weak_text_color());
    card.clicked()
}

impl App {
    /// The row above an example world: what there is to do in it, and the way
    /// to the others.
    pub(crate) fn example(&mut self, ui: &mut Ui) {
        let Some(at) = self.examples.find(self.tab().url()) else {
            return;
        };
        let (mut go, mut all) = (None, false);
        egui::Panel::top("example").show(ui, |ui| {
            ui.horizontal_top(|ui| {
                let list = &self.examples.list;
                let step = |ui: &mut Ui, sign: &str, to: Option<usize>, what: &str| {
                    let example = to.and_then(|to| list.get(to));
                    let button = ui.add_enabled(example.is_some(), Button::new(sign));
                    let button = button.accessible_name(what);
                    let title = example.map_or("", |example| &example.title);
                    let url = example.and_then(|example| example.url.clone());
                    let clicked = button.on_hover_text(format!("{what}: {title}")).clicked();
                    url.filter(|_| clicked)
                };
                go = step(ui, "⏴", at.checked_sub(1), "Previous example");
                ui.label(format!("{} of {}", at + 1, list.len()));
                go = go
                    .take()
                    .or_else(|| step(ui, "⏵", Some(at + 1), "Next example"));
                ui.with_layout(Layout::right_to_left(Align::Min), |ui| {
                    all = ui.button("All examples").clicked();
                    ui.with_layout(Layout::top_down(Align::Min), |ui| {
                        let example = &self.examples.list[at];
                        ui.label(RichText::new(&example.hint));
                    });
                });
            });
        });
        if let Some(url) = go {
            self.tab_mut().open(url);
        }
        if all {
            self.show_examples();
        }
    }

    /// Goes to a start page.
    pub(crate) fn show_examples(&mut self) {
        match self.tabs.iter().position(|tab| tab.url().is_none()) {
            Some(empty) => self.show(empty),
            None => self.open_tab(None),
        }
        self.to_address = false;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{fetch::Load, world};
    use std::{
        thread,
        time::{Duration, UNIX_EPOCH},
    };

    /// The files that a world and the worlds inside it name.
    fn files(world: &Path, found: &mut Vec<PathBuf>) {
        let text = std::fs::read_to_string(world).unwrap();
        for name in text.split("url='\"").skip(1) {
            let name = name.split(['"', '#']).next().unwrap();
            let path = world.parent().unwrap().join(name);
            assert!(path.is_file(), "{}: no {name}", world.display());
            if name.ends_with(".x3d") && !found.contains(&path) {
                found.push(path.clone());
                files(&path, found);
            }
        }
    }

    #[test]
    fn every_example_is_there_and_runs_without_a_message() {
        let mut examples = Examples::read();
        assert!(examples.list.len() > 10);
        for example in &mut examples.list {
            let name = &example.file;
            let path = examples.folder.join(name);
            files(&path, &mut Vec::new());
            let shot = examples.folder.join("pictures").join(name);
            assert!(picture(&shot.with_extension("jpg")).is_some(), "{name}");

            let surface = world::Surface {
                size: [800, 600],
                scale: 1.,
            };
            let load = Load::new(Default::default()).unwrap();
            let url = example.url.as_ref().unwrap();
            let mut world = world::open(url, surface, Default::default(), load).unwrap();
            let mut problems: Vec<_> = world.problems.drain(..).map(|m| m.text).collect();
            let now = UNIX_EPOCH.elapsed().unwrap().as_secs_f64();
            for i in 0..60 {
                world.session.tick(now + f64::from(i) / 30.).unwrap();
                while world.assets.pending() > 0 {
                    thread::sleep(Duration::from_millis(1));
                }
                problems.extend(world.assets.take_problems());
                let load = world.session.take_load_problems().unwrap();
                problems.extend(load.iter().map(|problem| format!("{problem:?}")));
                let log = world.session.take_script_log().unwrap();
                problems.extend(log.lines().map(str::to_owned));
            }
            assert_eq!(problems, [""; 0], "{name}");
            assert_eq!(world.title, example.title);
        }
    }
}
