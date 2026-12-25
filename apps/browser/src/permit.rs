//! What a world asks the user for, and what the user has allowed for good.
use crate::{
    app::App,
    engine::{Answer, Command, Link},
    location,
    microphone::Use,
    panel::{self, Message},
    sites::Reach,
    store::Item,
};
use anyhow::{Result, ensure};
use eframe::egui::{self, Align, Label, Layout, RichText, ScrollArea, TextEdit, Ui, vec2};
use serde::{Deserialize, Serialize};
use std::{
    path::PathBuf,
    time::{Duration, Instant},
};
use url::Url;

/// The most answers that are kept.
const GRANTS: usize = 200;
/// The longest list of sites.
const LISTED: usize = 10_000;
/// A world that opens pages faster than this is asked about again.
const PACE: Duration = Duration::from_secs(2);
/// How long a question stands before the user can say yes to it, so that a
/// click meant for something else does not.
const STANDS: Duration = Duration::from_millis(500);

/// The most of a site's name that a question shows.
const SHOWN: usize = 50;

#[derive(Clone, Debug, Deserialize, PartialEq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum What {
    /// Its Scripts open web pages and tabs.
    Pages,
    Email,
    Microphone,
    /// It exchanges DIS messages at this address.
    Exercise(String),
    /// It loads files from this other web site.
    Site(String),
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
    /// Whether this answers the other one too.
    fn covers(&self, other: &Self) -> bool {
        let what = match (&self.what, &other.what) {
            (What::Files(folder), What::Files(asked)) => asked.starts_with(folder),
            (what, asked) => what == asked,
        };
        what && self.who == other.who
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
            What::Site(site) => format!("{who} loads files from {site}"),
            What::Files(folder) => format!("{who} reads files in {}", folder.display()),
        }
    }
}

/// The question in the row above the world, and since when it is there.
pub(crate) struct Asked {
    /// The tab's number and the world's.
    by: (u64, u64),
    wish: Wish,
    since: Instant,
}

/// A wish of the world with this number and address.
struct Request {
    number: u64,
    world: Option<Url>,
    wish: Wish,
}

/// Something the user has to agree to.
#[derive(Clone, PartialEq)]
enum Wish {
    Link(Link),
    Files(PathBuf),
    Site(String),
    Microphone,
    Exercise(String),
}
impl Wish {
    fn what(&self) -> What {
        match self {
            Self::Link(link) if link.url.scheme() == "mailto" => What::Email,
            Self::Link(_) => What::Pages,
            Self::Files(folder) => What::Files(folder.clone()),
            Self::Site(site) => What::Site(site.clone()),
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
                location::destination(&link.url),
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
            Self::Site(site) => ("This world wants to load files from", ending(site), "Allow"),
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

// The end of a site's name, which tells whose it is.
fn ending(site: &str) -> String {
    match site.char_indices().rev().nth(SHOWN) {
        Some((at, _)) => format!("…{}", &site[at..]),
        None => site.to_owned(),
    }
}

impl App {
    fn granted(&self, world: Option<&Url>, what: What) -> bool {
        let grant = world.map(|world| Grant::new(world, what));
        grant.is_some_and(|grant| self.grants.iter().any(|kept| kept.covers(&grant)))
    }
    fn change_grants(&mut self, change: impl FnOnce(&mut Vec<Grant>) -> Result<()>) {
        let result = (self.store).update(Item::Permissions, &mut self.grants, change);
        self.tell(result);
    }

    /// A link that needs the user's agreement: opened if that was given.
    pub(crate) fn request(&mut self, at: usize, link: Link) {
        let what = Wish::Link(link.clone()).what();
        let tab = &self.tabs[at];
        let soon = tab.opened.is_some_and(|t| t.elapsed() < PACE);
        // The user is reading what the Script asked for first.
        let late = tab.refused || tab.wanted.is_some();
        let world = tab.engine.report().world.clone().map(|(url, _)| url);
        if !soon && self.granted(world.as_ref(), what) {
            self.agree(at, link);
        } else if link.from_script && late {
            if self.tabs[at].wanted.as_ref() != Some(&link) {
                let text = format!("warning: not opened: {}", link.url);
                panel::add(&mut self.tabs[at].messages, Message::problem(&text));
            }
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
    fn wish(&self) -> Option<Request> {
        let tab = self.tab();
        if !tab.started {
            return None;
        }
        let (number, world, wishes) = {
            let report = tab.engine.report();
            let microphone = report.microphone == Use::Asking;
            let wishes = [
                tab.wanted.clone().map(Wish::Link),
                microphone.then_some(Wish::Microphone),
                report.exercise.clone().map(Wish::Exercise),
                report.asking.clone().map(Wish::Files),
                report.site.clone().map(Wish::Site),
            ];
            let world = report.world.as_ref().map(|(url, _)| url.clone());
            (report.number, world, wishes)
        };
        for wish in wishes.into_iter().flatten() {
            let link = matches!(wish, Wish::Link(_));
            if link || !self.granted(world.as_ref(), wish.what()) {
                return Some(Request {
                    number,
                    world,
                    wish,
                });
            }
            self.answer(number, wish, true);
        }
        None
    }
    // Tells the world with this number, unless another one has come.
    fn answer(&self, number: u64, wish: Wish, allow: bool) {
        let engine = &self.tab().engine;
        let mut report = engine.report();
        if report.number != number {
            return;
        }
        let answer = match wish {
            Wish::Link(_) => return,
            Wish::Microphone => {
                report.microphone = Use::None;
                Answer::Microphone(allow)
            }
            Wish::Exercise(address) => {
                report.exercise = None;
                Answer::Exercise(address, allow)
            }
            Wish::Site(site) => {
                report.site = None;
                Answer::Site(site, allow)
            }
            Wish::Files(folder) => {
                report.asking = None;
                Answer::Files(folder, allow)
            }
        };
        drop(report);
        engine.send(Command::Answer(number, answer));
    }
    /// Closes the microphone of the world in front.
    pub(crate) fn mute(&self) {
        let number = self.tab().engine.report().number;
        self.answer(number, Wish::Microphone, false);
    }

    /// The row above the world with what it asks for.
    pub(crate) fn ask(&mut self, ui: &mut Ui) {
        let Some(Request {
            number,
            world,
            wish,
        }) = self.wish()
        else {
            self.asked = None;
            return;
        };
        let by = (self.tab().number, number);
        let same = |asked: &Asked| asked.by == by && asked.wish == wish;
        let asked = self.asked.take().filter(same);
        let since = asked.map_or_else(Instant::now, |asked| asked.since);
        let left = STANDS.saturating_sub(since.elapsed());
        if !left.is_zero() {
            ui.ctx().request_repaint_after(left);
        }
        self.asked = Some(Asked {
            by,
            wish: wish.clone(),
            since,
        });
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
                let button = |ui: &mut Ui, name: &str| {
                    ui.add_enabled(left.is_zero(), egui::Button::new(name))
                };
                always = button(ui, "Always").on_hover_text(hint).clicked();
                if button(ui, yes).clicked() || always {
                    answer = Some(true);
                }
                ui.with_layout(Layout::left_to_right(Align::Center), |ui| {
                    ui.label(wants);
                    let object = RichText::new(&object).strong();
                    ui.add(Label::new(object).truncate());
                });
            });
            let Some(yes) = answer else { return };
            if always && let Some(world) = &world {
                let grant = Grant::new(world, wish.what());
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
                wish => self.answer(number, wish, yes),
            }
        });
    }

    /// Which other sites every world may load from.
    pub(crate) fn sites(&mut self, ui: &mut Ui) {
        ui.add_space(8.);
        let name = ui.label(RichText::new("Files from other web sites").strong());
        let policy = &mut self.settings.sites;
        for (reach, text) in [
            (Reach::Ask, "Ask"),
            (Reach::Listed, "Only from the sites below"),
            (Reach::All, "Allow all"),
        ] {
            ui.radio_value(&mut policy.reach, reach, text);
        }
        ui.add_enabled_ui(policy.reach != Reach::All, |ui| {
            let list = TextEdit::multiline(&mut policy.listed)
                .desired_rows(2)
                .desired_width(f32::INFINITY)
                .char_limit(LISTED)
                .hint_text("Sites that no world asks about: example.com, *.example.com");
            ui.add(list).labelled_by(name.id);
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

    #[test]
    fn a_folder_answers_for_the_ones_below() {
        let files = |world: &str, folder: &str| {
            Grant::new(&Url::parse(world).unwrap(), What::Files(folder.into()))
        };
        let kept = files("file:///w/a.x3d", "/parts");
        assert!(kept.covers(&files("file:///w/a.x3d", "/parts/images")));
        assert!(!kept.covers(&files("file:///w/b.x3d", "/parts/images")));
        for other in ["/", "/parts-too"] {
            assert!(!kept.covers(&files("file:///w/a.x3d", other)), "{other}");
        }
    }
}
