//! What a world asks the user for, and what the user has allowed for good.
use crate::{
    app::App,
    engine::{Command, Link},
    location,
    microphone::Use,
    panel::{self, Message},
    store::Item,
};
use anyhow::{Result, ensure};
use eframe::egui::{self, Align, Label, Layout, RichText, ScrollArea, Ui, vec2};
use serde::{Deserialize, Serialize};
use std::{
    path::PathBuf,
    time::{Duration, Instant},
};
use url::Url;

/// The most answers that are kept.
const GRANTS: usize = 200;
/// A world that opens pages faster than this is asked about again.
const PACE: Duration = Duration::from_secs(2);

#[derive(Clone, Debug, Deserialize, PartialEq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum What {
    /// Its Scripts open web pages and tabs.
    Pages,
    Email,
    Microphone,
    /// It exchanges DIS messages at this address.
    Exercise(String),
    /// It reads this folder and the ones below.
    Files(PathBuf),
}

/// An answer that holds from now on.
#[derive(Clone, Debug, Deserialize, PartialEq, Serialize)]
pub struct Grant {
    /// The site of a world from the web, or the address of a world's file.
    pub who: String,
    pub what: What,
}
impl Grant {
    fn new(world: &Url, what: What) -> Self {
        let who = if world.scheme() == "file" {
            let mut file = world.clone();
            file.set_fragment(None);
            file.set_query(None);
            file.into()
        } else {
            world.origin().ascii_serialization()
        };
        Self { who, what }
    }
    fn text(&self) -> String {
        let who = Url::parse(&self.who).ok();
        let file = who.filter(|url| url.scheme() == "file");
        let who = file.map_or_else(|| self.who.clone(), |url| location::shown(&url));
        match &self.what {
            What::Pages => format!("{who} opens web pages and tabs"),
            What::Email => format!("{who} starts emails"),
            What::Microphone => format!("{who} hears the microphone"),
            What::Exercise(address) => format!("{who} exchanges DIS messages at {address}"),
            What::Files(folder) => format!("{who} reads files in {}", folder.display()),
        }
    }
}

/// Something the user has to agree to.
#[derive(Clone)]
enum Wish {
    Link(Link),
    Files(PathBuf),
    Microphone,
    Exercise(String),
}
impl Wish {
    fn what(&self) -> What {
        match self {
            Self::Link(link) if link.url.scheme() == "mailto" => What::Email,
            Self::Link(_) => What::Pages,
            Self::Files(folder) => What::Files(folder.clone()),
            Self::Microphone => What::Microphone,
            Self::Exercise(address) => What::Exercise(address.clone()),
        }
    }
    // What the world wants, with which it wants it, and the button for yes.
    fn words(&self) -> (&'static str, String, &'static str) {
        match self {
            Self::Link(link) if link.url.scheme() == "mailto" => (
                "This world wants to start an email to",
                location::recipient(&link.url),
                "Open the email program",
            ),
            Self::Link(link) => (
                "This world wants to open",
                link.url.to_string(),
                if location::is_world(&link.url) {
                    "Open in a new tab"
                } else {
                    "Open in the web browser"
                },
            ),
            Self::Files(folder) => (
                "This world wants to read the files in and below",
                folder.display().to_string(),
                "Allow",
            ),
            Self::Microphone => (
                "This world wants to hear",
                "your microphone".into(),
                "Allow",
            ),
            Self::Exercise(address) => (
                "This world wants to send and receive DIS messages at",
                address.clone(),
                "Allow",
            ),
        }
    }
}

impl App {
    fn grant(&self, at: usize, what: What) -> Option<Grant> {
        let report = self.tabs[at].engine.report();
        report.world.as_ref().map(|(url, _)| Grant::new(url, what))
    }
    fn granted(&self, at: usize, what: What) -> bool {
        let grant = self.grant(at, what);
        grant.is_some_and(|grant| self.grants.contains(&grant))
    }
    fn change_grants(&mut self, change: impl FnOnce(&mut Vec<Grant>) -> Result<()>) {
        let result = (self.store).update(Item::Permissions, &mut self.grants, change);
        self.tell(result);
    }

    /// A link that needs the user's agreement: opened if that was given.
    pub(crate) fn request(&mut self, at: usize, link: Link) {
        let what = Wish::Link(link.clone()).what();
        let soon = self.tabs[at].opened.is_some_and(|t| t.elapsed() < PACE);
        if !soon && self.granted(at, what) {
            self.agree(at, link);
        } else if link.from_script && self.tabs[at].refused {
            let text = format!("warning: not opened: {}", link.url);
            panel::add(&mut self.tabs[at].messages, Message::problem(&text));
        } else {
            self.tabs[at].wanted = Some(link);
        }
    }
    fn agree(&mut self, at: usize, link: Link) {
        self.tabs[at].opened = Some(Instant::now());
        if location::is_world(&link.url) {
            self.open_tab(Some(link.url));
        } else {
            self.tabs[at].open_outside(&link.url);
        }
    }

    // What the tab in front asks for, unless it was allowed for good.
    fn wish(&mut self) -> Option<Wish> {
        if let Some(link) = self.tab().wanted.clone() {
            return Some(Wish::Link(link));
        }
        if !self.tab().started {
            return None;
        }
        let (asking, microphone, exercise) = {
            let report = self.tab().engine.report();
            (
                report.asking.clone(),
                report.microphone,
                report.exercise.clone(),
            )
        };
        if microphone == Use::Asking {
            if !self.granted(self.front, What::Microphone) {
                return Some(Wish::Microphone);
            }
            self.answer_microphone(true);
        }
        if let Some(address) = exercise {
            if !self.granted(self.front, What::Exercise(address.clone())) {
                return Some(Wish::Exercise(address));
            }
            self.answer_exercise(address, true);
        }
        let folder = asking?;
        if self.granted(self.front, What::Files(folder.clone())) {
            self.answer_files(folder, true);
            return None;
        }
        Some(Wish::Files(folder))
    }
    pub(crate) fn answer_microphone(&self, allow: bool) {
        let engine = &self.tab().engine;
        engine.report().microphone = Use::None;
        engine.send(Command::Microphone(allow));
    }
    fn answer_exercise(&self, address: String, allow: bool) {
        let engine = &self.tab().engine;
        engine.report().exercise = None;
        engine.send(Command::Exercise(address, allow));
    }
    fn answer_files(&mut self, folder: PathBuf, allow: bool) {
        let engine = &self.tab().engine;
        engine.report().asking = None;
        engine.send(Command::Files(folder, allow));
    }

    /// The row above the world with what it asks for.
    pub(crate) fn ask(&mut self, ui: &mut Ui) {
        let Some(wish) = self.wish() else { return };
        egui::Panel::top("ask").show(ui, |ui| {
            let (wants, object, yes) = wish.words();
            let size = vec2(ui.available_width(), ui.spacing().interact_size.y);
            let mut answer = None;
            let mut always = false;
            ui.allocate_ui_with_layout(size, Layout::right_to_left(Align::Center), |ui| {
                if ui.button("No").clicked() {
                    answer = Some(false);
                }
                let hint = "Do not ask again for this world. The settings can take it back";
                always = ui.button("Always").on_hover_text(hint).clicked();
                if ui.button(yes).clicked() || always {
                    answer = Some(true);
                }
                ui.with_layout(Layout::left_to_right(Align::Center), |ui| {
                    ui.label(wants);
                    let object = RichText::new(&object).strong();
                    ui.add(Label::new(object).truncate());
                });
            });
            let Some(yes) = answer else { return };
            if always && let Some(grant) = self.grant(self.front, wish.what()) {
                self.change_grants(|grants| {
                    ensure!(
                        grants.len() < GRANTS,
                        "{GRANTS} permissions are kept already"
                    );
                    if !grants.contains(&grant) {
                        grants.push(grant);
                    }
                    Ok(())
                });
            }
            match wish {
                Wish::Link(link) => {
                    let tab = self.tab_mut();
                    tab.wanted = None;
                    tab.refused = !yes && link.from_script;
                    if yes {
                        self.agree(self.front, link);
                    }
                }
                Wish::Files(folder) => self.answer_files(folder, yes),
                Wish::Microphone => self.answer_microphone(yes),
                Wish::Exercise(address) => self.answer_exercise(address, yes),
            }
        });
    }

    /// The answers that are kept, to take back.
    pub(crate) fn permissions(&mut self, ui: &mut Ui) {
        if self.grants.is_empty() {
            return;
        }
        ui.add_space(8.);
        ui.label(RichText::new("What worlds may do without asking").strong());
        let mut removed = None;
        ScrollArea::vertical().max_height(160.).show(ui, |ui| {
            for grant in &self.grants {
                ui.horizontal(|ui| {
                    let text = grant.text();
                    let remove = ui.button("Remove");
                    if remove.accessible_name(format!("Remove: {text}")).clicked() {
                        removed = Some(grant.clone());
                    }
                    ui.add(Label::new(text).wrap());
                });
            }
        });
        if let Some(removed) = removed {
            self.change_grants(|grants| {
                grants.retain(|grant| *grant != removed);
                Ok(())
            });
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_site_or_a_file_is_allowed() {
        let who = |url: &str| Grant::new(&Url::parse(url).unwrap(), What::Pages).who;
        assert_eq!(who("https://a.b/c/d.x3d#Top"), "https://a.b");
        assert_eq!(who("http://a.b:81/c.x3d"), "http://a.b:81");
        assert_eq!(who("file:///a/b.x3d#Top"), "file:///a/b.x3d");
    }
}
