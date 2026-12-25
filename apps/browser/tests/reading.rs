//! The messages, the source, the saved picture and the way there by keyboard.
mod common;

use common::{Folder, Window, keys, open, press, redraw, save_picture, start, title, wait, world};
use eframe::egui::{Key, Modifiers, OutputCommand, Role};
use egui_kittest::kittest::{NodeT, Queryable};
use std::{
    collections::BTreeSet,
    time::{Duration, Instant},
};
use x3d_browser::{
    about,
    engine::{Command, Report},
    store::Store,
};

fn copied(window: &mut Window) -> String {
    window.get_by_label("Copy").click();
    for _ in 0..3 {
        window.step();
        for command in &window.output().platform_output.commands {
            if let OutputCommand::CopyText(text) = command {
                return text.clone();
            }
        }
    }
    panic!("nothing was copied");
}

#[test]
fn messages_are_filtered_copied_and_cleared() {
    let mut window = open("talk.x3d");
    wait(&mut window, "the world", |r| title(r) == "Talk");
    let from = Instant::now();
    while window.state().tab().messages.len() < 3 {
        assert!(from.elapsed() < Duration::from_secs(20));
        redraw(&mut window);
    }
    assert!(window.query_by_label("Problems only").is_none());
    window.get_by_label_contains("Messages: ").click();
    window.run_steps(3);
    let all = copied(&mut window);
    assert!(
        all.contains("Talker: hello") && all.contains("missing.x3d"),
        "{all}"
    );

    press(&mut window, "Problems only");
    save_picture(&mut window, "messages.png");
    assert!(window.query_by_label_contains("Talker: hello").is_none());
    let errors = copied(&mut window);
    assert!(
        !errors.contains("hello") && errors.contains("missing.x3d"),
        "{errors}"
    );
    assert!(errors.contains("nothing_here"), "{errors}");

    press(&mut window, "Clear");
    assert!(window.state().tab().messages.is_empty());
    press(&mut window, "Close the panel");
    assert!(window.query_by_label("Copy").is_none());
}

#[test]
fn problems_are_counted_for_the_world_that_has_them() {
    let mut window = open("mistakes.x3d");
    // Before its first picture.
    window.get_by_label("Opening mistakes.x3d");
    save_picture(&mut window, "opening.png");
    wait(&mut window, "the world", |r| title(r) == "Mistakes");
    let from = Instant::now();
    while window
        .query_by_label("Messages: 1 error, 2 warnings")
        .is_none()
    {
        let messages = &window.state().tab().messages;
        assert!(from.elapsed().as_secs() < 20, "{messages:?}");
        redraw(&mut window);
    }
    // The messages can come before the first picture.
    redraw(&mut window);
    assert!(window.query_by_label("Opening mistakes.x3d").is_none());
    save_picture(&mut window, "problems.png");

    // A message leads to its line.
    press(&mut window, "Messages: 1 error, 2 warnings");
    save_picture(&mut window, "messages.png");
    let message = (window.query_all_by_label_contains("(line 7)")).next();
    message.unwrap().click();
    window.run_steps(3);
    window.get_by_label_contains("<Shape><Appearance><Material");
    assert!(window.query_by_label("Clear").is_none());
    save_picture(&mut window, "line.png");
    press(&mut window, "Close the panel");

    window.state_mut().tab_mut().open(world("fly.x3d"));
    wait(&mut window, "the next world", |r| title(r) == "Fly room");
    window.run_steps(3);
    let messages = &window.state().tab().messages;
    assert!(messages.is_empty(), "{messages:?}");
}

#[test]
fn a_message_leads_only_to_lines_of_the_open_file() {
    let mut window = open("lines.x3d");
    wait(&mut window, "the world", |r| title(r) == "Lines");
    let from = Instant::now();
    let line = |window: &Window, what: &str| {
        let messages = &window.state().tab().messages;
        let message = messages.iter().find(|m| m.text.contains(what));
        message.map(|m| m.line)
    };
    while line(&window, "line 5").is_none() || line(&window, "nothing_here").is_none() {
        let messages = &window.state().tab().messages;
        assert!(from.elapsed().as_secs() < 20, "{messages:?}");
        redraw(&mut window);
    }
    // The Inline's line, not the one in its file, and none for a Script's code.
    assert_eq!(line(&window, "line 5"), Some(Some(8)));
    assert_eq!(line(&window, "nothing_here"), Some(None));
}

#[test]
fn an_error_in_the_status_row_goes_away() {
    let mut window = open("next.x3d");
    wait(&mut window, "the world", |r| title(r) == "Next room");
    window.state().tab().engine.report().error = Some("a passing error".into());
    window.run_steps(3);
    window.get_by_label("a passing error");
    let from = Instant::now();
    while window.query_by_label("a passing error").is_some() {
        assert!(from.elapsed().as_secs() < 30);
        window.step();
        std::thread::sleep(Duration::from_millis(50));
    }
    assert!(from.elapsed().as_secs() >= 8);
}

#[test]
fn the_source_is_shown() {
    let mut window = open("next.x3d");
    wait(&mut window, "the world", |r| title(r) == "Next room");
    keys(&mut window, Modifiers::COMMAND, Key::U);
    window.get_by_label_contains("<X3D profile=\"Interchange\"");
    save_picture(&mut window, "source.png");
    let text = std::fs::read_to_string("tests/worlds/next.x3d").unwrap();
    assert_eq!(copied(&mut window), text);
    // It is the front tab's, and an empty tab has none.
    keys(&mut window, Modifiers::COMMAND, Key::T);
    window.get_by_label("There is no world here.");
    window.get_by_label("Open a world, or drop its file here.");
}

#[test]
fn a_picture_of_the_world_is_saved() {
    let folder = Folder::new("picture");
    let mut window = start(Some(world("room.x3d")), folder.store());
    wait(&mut window, "the world", |r| title(r) == "Test room");
    redraw(&mut window);
    let pictures = folder.0.join("pictures");
    for name in ["Test room.png", "Test room 2.png"] {
        window.key_press(Key::F12);
        let from = Instant::now();
        while window.query_by_label_contains(name).is_none() {
            assert!(from.elapsed() < Duration::from_secs(20), "{name}");
            std::thread::sleep(Duration::from_millis(5));
            window.step();
        }
        let image = image::open(pictures.join(name)).unwrap().into_rgb8();
        let count = |colour| image.pixels().filter(|p| p.0 == colour).count();
        // The world alone, as wide as the window.
        assert_eq!(image.width(), 800);
        assert!(image.height() < 600);
        assert!(count([255, 0, 0]) > 5000 && count([0, 255, 0]) > 5000);
        assert_eq!(image.get_pixel(0, 0).0, image.get_pixel(799, 0).0);
    }
}

#[test]
fn every_viewpoint_gets_its_picture() {
    let folder = Folder::new("tour");
    let mut window = start(Some(world("fly.x3d")), folder.store());
    wait(&mut window, "the world", |r| r.viewpoints.len() == 3);
    window.state().tab().engine.send(Command::Viewpoint(1));
    let two = |r: &Report| r.viewpoints.get(1).is_some_and(|v| v.bound);
    wait(&mut window, "the second viewpoint", two);
    press(&mut window, "Menu");
    press(&mut window, "Save a picture from each viewpoint");
    let from = Instant::now();
    while window.query_by_label_contains("Saved 3 pictures").is_none() {
        assert!(from.elapsed() < Duration::from_secs(40));
        std::thread::sleep(Duration::from_millis(5));
        window.step();
    }
    // The user is back where they were.
    wait(&mut window, "the second viewpoint again", two);
    let title = window.state().tab().title();
    let pictures = ["One", "Two", "Three"].map(|name| {
        let path = folder.0.join(format!("pictures/{title} {name}.png"));
        image::open(path).unwrap().into_rgb8()
    });
    // Each is farther away than the one before.
    let seen = pictures.map(|picture| {
        let sky = *picture.get_pixel(0, 0);
        picture.pixels().filter(|p| **p != sky).count()
    });
    assert!(
        seen[0] > seen[1] && seen[1] > seen[2] && seen[2] > 0,
        "{seen:?}"
    );
}

#[test]
fn a_paused_world_gets_its_pictures() {
    let folder = Folder::new("still-tour");
    let mut window = start(Some(world("still.x3d")), folder.store());
    wait(&mut window, "the world", |r| r.viewpoints.len() == 2);
    redraw(&mut window);
    press(&mut window, "Pause");
    press(&mut window, "Menu");
    press(&mut window, "Save a picture from each viewpoint");
    let from = Instant::now();
    while window.query_by_label_contains("Saved 2 pictures").is_none() {
        assert!(from.elapsed() < Duration::from_secs(40));
        std::thread::sleep(Duration::from_millis(5));
        window.step();
    }
    let title = window.state().tab().title();
    // The way there was animated, and the red box is to the left of the second.
    let [one, two] = ["One", "Two"].map(|name| {
        let path = folder.0.join(format!("pictures/{title} {name}.png"));
        let picture = image::open(path).unwrap().into_rgb8();
        let red = picture.enumerate_pixels().filter(|p| p.2.0 == [255, 0, 0]);
        let places: Vec<_> = red.map(|p| p.0 as f32).collect();
        places.iter().sum::<f32>() / places.len() as f32
    });
    assert!((one - 400.).abs() < 5. && two < 100., "{one} {two}");
}

// Where the focus goes with the Tab key, by name.
fn walk(window: &mut Window) -> BTreeSet<String> {
    let mut names = BTreeSet::new();
    for _ in 0..60 {
        window.key_press(Key::Tab);
        window.run_steps(2);
        let focused = window.query_all(egui_kittest::kittest::by().predicate(|n| n.is_focused()));
        for node in focused {
            let node = node.accesskit_node();
            let name = node.label().unwrap_or_default();
            assert!(!name.is_empty(), "a {:?} has no name", node.role());
            names.insert(name);
        }
    }
    names
}

#[test]
fn the_keyboard_reaches_every_control() {
    let folder = Folder::new("keys");
    let mut window = start(Some(world("room.x3d")), folder.store());
    wait(&mut window, "the world", |r| {
        title(r) == "Test room" && r.viewpoints.len() == 2
    });
    keys(&mut window, Modifiers::COMMAND, Key::D);
    keys(&mut window, Modifiers::COMMAND, Key::U);
    let names = walk(&mut window);
    for name in [
        "Test room",
        "Close Test room",
        "New tab",
        "Reload",
        "Open a file",
        "Address",
        "Remove the bookmark",
        "Menu",
        "World",
        "Viewpoint",
        "Navigation type",
        "View all",
        "Pause",
        "Sound",
        "Volume",
        "Messages",
        "Source",
        "Copy",
        "Close the panel",
    ] {
        assert!(names.contains(name), "{name} is not among {names:?}");
    }

    // Everything that can be used has a name.
    for role in [
        Role::Button,
        Role::Tab,
        Role::ComboBox,
        Role::Slider,
        Role::TextInput,
    ] {
        for node in window.query_all_by_role(role) {
            let label = node.accesskit_node().label();
            assert!(
                label.is_some_and(|l| !l.is_empty()),
                "a {role:?} has no name"
            );
        }
    }

    // An empty tab, and the menu and the dialog by keyboard alone.
    keys(&mut window, Modifiers::COMMAND, Key::T);
    let names = walk(&mut window);
    for name in ["Clear the recent worlds", "Remove Test room"] {
        assert!(names.contains(name), "{name} is not among {names:?}");
    }
    window.get_by_label("Menu").focus();
    window.step();
    keys(&mut window, Modifiers::NONE, Key::Enter);
    let names = walk(&mut window);
    assert!(names.contains("Settings…"), "{names:?}");
    save_picture(&mut window, "menu.png");
    window.get_by_label("Settings…").focus();
    window.step();
    keys(&mut window, Modifiers::NONE, Key::Enter);
    let names = walk(&mut window);
    let dialog = ["Close", "Open the last tabs at start", "Play sound"];
    assert!(dialog.iter().all(|name| names.contains(*name)), "{names:?}");
}

#[test]
fn time_is_the_time_of_day() {
    let mut window = open("clock.x3d");
    let says = |window: &Window, what: &str| {
        let messages = &window.state().tab().messages;
        messages.iter().any(|m| m.text.contains(what))
    };
    let from = Instant::now();
    while !says(&window, "year 2") {
        assert!(from.elapsed() < Duration::from_secs(20));
        redraw(&mut window);
    }
    // Some steps later, the clock whose one cycle ended in 1970 has not run.
    for _ in 0..5 {
        redraw(&mut window);
    }
    assert!(!says(&window, "ran"));
}

#[test]
fn about_names_the_build_and_the_graphics() {
    let mut window = start(None, Store::default());
    press(&mut window, "Menu");
    window.get_by_label("Help");
    press(&mut window, "About");
    save_picture(&mut window, "about.png");
    let version = about::version();
    window.get_by_label_contains(&version);
    let copied = copied(&mut window);
    let device = window.state().render.adapter.get_info().name;
    assert!(
        copied.contains(&version) && copied.contains(&device),
        "{copied}"
    );
    keys(&mut window, Modifiers::NONE, Key::Escape);
    assert!(window.query_by_label_contains(&version).is_none());
}
