//! Tabs, their keys and the links that open them.
mod common;

use common::{
    Folder, Window, click, find, keys, open, press, redraw, save_picture, start, title, wait, world,
};
use eframe::egui::{Key, Modifiers, Role};
use egui_kittest::kittest::{NodeT, Queryable};
use x3d_browser::{
    app::TABS,
    store::{Item, Session, Settings},
};

fn tabs(window: &Window) -> Vec<String> {
    let tabs = window.get_all_by_role(Role::Tab);
    tabs.filter_map(|tab| tab.accesskit_node().label())
        .collect()
}
#[test]
fn a_link_opens_a_tab_and_the_keys_reach_it() {
    let mut window = open("door.x3d");
    wait(&mut window, "the world", |r| title(r) == "Door");
    redraw(&mut window);
    let (green, on_link) = find(&mut window, [0, 255, 0]);
    assert!(green > 5000, "{green}");
    click_link(&mut window, on_link);
    wait(&mut window, "the next world", |r| title(r) == "Next room");
    redraw(&mut window);
    assert_eq!(tabs(&window), ["Door", "Next room"]);
    assert!(find(&mut window, [255, 0, 255]).0 > 5000);

    // Each tab has its own world, history and address.
    keys(&mut window, Modifiers::COMMAND, Key::Tab);
    redraw(&mut window);
    assert_eq!(title(&window.state().tab().engine.report()), "Door");
    assert!(!window.state().tab().has_future());
    assert!(find(&mut window, [0, 255, 0]).0 > 5000);
    keys(&mut window, Modifiers::COMMAND | Modifiers::SHIFT, Key::Tab);
    assert_eq!(title(&window.state().tab().engine.report()), "Next room");

    keys(&mut window, Modifiers::COMMAND, Key::T);
    assert_eq!(tabs(&window), ["Door", "Next room", "New tab"]);
    assert!(window.get_by_label("Address").is_focused());
    keys(&mut window, Modifiers::COMMAND, Key::W);
    assert_eq!(tabs(&window), ["Door", "Next room"]);
    press(&mut window, "Close Door");
    assert_eq!(tabs(&window), ["Next room"]);
    redraw(&mut window);
    assert!(find(&mut window, [255, 0, 255]).0 > 5000);
}

// The click ends in another tab, so no picture of the first can be awaited.
fn click_link(window: &mut Window, at: eframe::egui::Pos2) {
    window.hover_at(at);
    redraw(window);
    click(window, at);
}

#[test]
fn tabs_are_counted() {
    let folder = Folder::new("many");
    let store = folder.store();
    let settings = Settings {
        restore_tabs: true,
        ..Default::default()
    };
    let session = Session {
        tabs: vec![world("door.x3d"); 100],
        ..Default::default()
    };
    store.write(Item::Settings, &settings).unwrap();
    store.write(Item::Session, &session).unwrap();
    let mut window = start(Some(world("next.x3d")), store);
    assert_eq!(tabs(&window).len(), TABS);
    keys(&mut window, Modifiers::COMMAND, Key::T);
    assert_eq!(tabs(&window).len(), TABS);
    let report = window.state().tab().engine.report();
    let error = report.error.clone().unwrap_or_default();
    assert!(error.contains("close one"), "{error}");
}

#[test]
fn a_script_gets_a_tab_only_when_the_user_agrees() {
    let mut window = open("asks.x3d");
    wait(&mut window, "the world", |r| title(r) == "Asks");
    let from = std::time::Instant::now();
    while window.query_by_label("Open in a new tab").is_none() {
        assert!(from.elapsed().as_secs() < 20);
        redraw(&mut window);
    }
    save_picture(&mut window, "ask.png");
    assert_eq!(tabs(&window), ["Asks"]);
    press(&mut window, "Open in a new tab");
    wait(&mut window, "the next world", |r| title(r) == "Next room");
    window.step();
    assert_eq!(tabs(&window), ["Asks", "Next room"]);
}
