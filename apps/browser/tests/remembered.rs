//! What the browser keeps between runs, and the page and dialog that show it.
mod common;

use common::{Folder, Window, keys, press, save_picture, start, title, wait, world};
use eframe::egui::{Key, Modifiers, Role};
use egui_kittest::kittest::{NodeT, Queryable};
use std::time::{Duration, Instant};
use x3d_browser::store::{Item, Session, Settings};

fn leave(mut window: Window) {
    eframe::App::on_exit(window.state_mut());
}

#[test]
fn an_empty_tab_offers_bookmarks_and_recent_worlds() {
    let folder = Folder::new("start");
    let mut window = start(Some(world("door.x3d")), folder.store());
    wait(&mut window, "the world", |r| title(r) == "Door");
    window.step();
    keys(&mut window, Modifiers::COMMAND, Key::D);
    window.state_mut().tab_mut().open(world("next.x3d"));
    wait(&mut window, "the next world", |r| title(r) == "Next room");
    window.step();
    leave(window);

    let mut window = start(None, folder.store());
    window.step();
    assert!(window.get_by_label("Address").is_focused());
    let titles = |places: &[x3d_browser::store::Place]| -> Vec<String> {
        places.iter().map(|p| p.title.clone()).collect()
    };
    assert_eq!(titles(&window.state().bookmarks), ["Door"]);
    assert_eq!(titles(&window.state().recent), ["Next room", "Door"]);
    save_picture(&mut window, "start.png");
    press(&mut window, "Clear the recent worlds");
    assert!(window.query_by_label("Next room").is_none());
    press(&mut window, "Door");
    wait(&mut window, "the bookmark", |r| title(r) == "Door");

    // The button takes the bookmark away again.
    window.step();
    press(&mut window, "Remove the bookmark");
    leave(window);
    let window = start(None, folder.store());
    assert!(window.state().bookmarks.is_empty());
    assert_eq!(titles(&window.state().recent), ["Door"]);
}

#[test]
fn settings_and_tabs_come_back() {
    let folder = Folder::new("settings");
    let mut window = start(Some(world("room.x3d")), folder.store());
    if std::env::var_os("X3D_BROWSER_SOUND").is_some() {
        wait(&mut window, "sound", |r| r.loudness > 0.05);
    }
    press(&mut window, "Menu");
    press(&mut window, "Settings…");
    save_picture(&mut window, "settings.png");
    window.get_by_label("Play sound").click();
    window.get_by_label("Open the last tabs at start").click();
    window.run_steps(3);
    keys(&mut window, Modifiers::NONE, Key::Escape);
    assert!(window.query_by_label("Play sound").is_none());
    wait(&mut window, "silence", |r| {
        r.world.is_some() && r.loudness == 0.
    });
    // Written at once, for a run that does not end well.
    let kept: Settings = folder.store().read(Item::Settings).unwrap();
    assert!(!kept.sound && kept.restore_tabs);

    window.state_mut().open_tab(Some(world("door.x3d")));
    keys(&mut window, Modifiers::COMMAND, Key::T);
    keys(&mut window, Modifiers::CTRL | Modifiers::SHIFT, Key::Tab);
    // The tabs are kept while the browser runs.
    let from = Instant::now();
    while folder
        .store()
        .read::<Session>(Item::Session)
        .is_none_or(|s| s.tabs.len() < 2)
    {
        assert!(from.elapsed() < Duration::from_secs(20));
        std::thread::sleep(Duration::from_millis(50));
        window.step();
    }
    leave(window);

    let mut window = start(None, folder.store());
    let tabs = window.get_all_by_role(Role::Tab);
    let names: Vec<_> = tabs.filter_map(|t| t.accesskit_node().label()).collect();
    // The one behind has not loaded, so it has no title yet.
    assert_eq!(names[0], "room.x3d");
    assert_eq!(names.len(), 2);
    wait(&mut window, "the tab in front", |r| title(r) == "Door");
    keys(&mut window, Modifiers::CTRL, Key::Tab);
    wait(&mut window, "the tab behind", |r| title(r) == "Test room");
    for _ in 0..20 {
        std::thread::sleep(Duration::from_millis(20));
        window.step();
        assert_eq!(window.state().tab().engine.report().loudness, 0.);
    }
}

#[test]
fn damaged_files_do_not_stop_the_start() {
    let folder = Folder::new("damaged-start");
    for name in [
        "config/settings",
        "data/bookmarks",
        "state/recent",
        "state/session",
    ] {
        let path = folder.0.join(name).with_extension("json");
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(path, "{\"tabs\": [").unwrap();
    }
    let window = start(None, folder.store());
    window.get_by_label("Open a world, or drop its file here.");
    assert_eq!(window.state().settings, Settings::default());
}
