//! What a world may do only once the user agrees.
mod common;

use common::*;
use egui_kittest::kittest::Queryable;
use std::{
    collections::HashMap,
    fs,
    path::Path,
    time::{Duration, Instant},
};
use x3d_browser::{
    engine::{Answer, Command},
    location,
    store::Store,
};

const GREEN: [u8; 3] = [0, 255, 0];

const WORLD: &str = r#"<X3D version="4.0" profile="Immersive">
<head><meta name="title" content="Reader"/></head>
<Scene><Viewpoint position="0 0 4"/><Inline url='"../parts/picture.x3d"'/></Scene></X3D>"#;
const PICTURE: &str = r#"<X3D version="4.0" profile="Immersive"><Scene>
<Shape><Appearance><ImageTexture url='"images/a.png"'/></Appearance><Box/></Shape></Scene></X3D>"#;

fn green(window: &mut Window) {
    let from = Instant::now();
    while find(window, GREEN).0 < 5000 {
        assert!(from.elapsed().as_secs() < 20, "no picture");
        redraw(window);
    }
}
fn read(folder: &Path, store: Store) -> Window<'static> {
    let world = location::file(&folder.join("world/world.x3d")).unwrap();
    let mut window = start(Some(world), store);
    wait(&mut window, "the world", |r| title(r) == "Reader");
    window
}

#[test]
fn files_of_another_folder_wait_for_the_user() {
    let folder = Folder::new("permissions");
    fs::create_dir_all(folder.0.join("world")).unwrap();
    fs::create_dir_all(folder.0.join("parts/images")).unwrap();
    fs::write(folder.0.join("world/world.x3d"), WORLD).unwrap();
    fs::write(folder.0.join("parts/picture.x3d"), PICTURE).unwrap();
    fs::copy(
        "tests/worlds/green.png",
        folder.0.join("parts/images/a.png"),
    )
    .unwrap();
    let parts = dunce::canonicalize(folder.0.join("parts")).unwrap();

    let mut window = read(&folder.0, folder.store());
    asked(&mut window, "Allow");
    window.get_by_label(parts.to_str().unwrap());
    save_picture(&mut window, "files.png");
    press(&mut window, "No");
    redraw(&mut window);
    redraw(&mut window);
    assert!(window.query_by_label("Allow").is_none());
    assert_eq!(find(&mut window, GREEN).0, 0);
    let messages = &window.state().tab().messages;
    let told = messages
        .iter()
        .any(|m| m.text.contains("outside the world's folder"));
    assert!(told, "{messages:?}");

    // Once lasts as long as the world, also when its file changes.
    press(&mut window, "Reload");
    asked(&mut window, "Allow");
    press(&mut window, "Allow");
    green(&mut window);
    fs::write(
        folder.0.join("world/world.x3d"),
        WORLD.replace("Reader", "Again"),
    )
    .unwrap();
    wait(&mut window, "the changed world", |r| title(r) == "Again");
    green(&mut window);
    fs::write(folder.0.join("world/world.x3d"), WORLD).unwrap();
    wait(&mut window, "the first world", |r| title(r) == "Reader");
    press(&mut window, "Reload");
    asked(&mut window, "Always");
    press(&mut window, "Always");
    green(&mut window);
    drop(window);

    // Another run knows the answer, until it is taken back.
    let mut window = read(&folder.0, folder.store());
    green(&mut window);
    assert!(window.query_by_label("Allow").is_none());
    press(&mut window, "Menu");
    press(&mut window, "Settings…");
    save_picture(&mut window, "permissions.png");
    let remove = window.get_by_label_contains("Remove: ");
    remove.click();
    window.run_steps(3);
    assert!(window.query_by_label_contains("Remove: ").is_none());
    press(&mut window, "Close");
    press(&mut window, "Reload");
    asked(&mut window, "Allow");
}

#[test]
fn files_of_another_site_wait_for_the_user() {
    let folder = Folder::new("other-site");
    let other = serve(HashMap::from([(
        "/green.png",
        &include_bytes!("worlds/green.png")[..],
    )]));
    let world = format!(
        "<X3D version='4.1' profile='Full'><head><meta name='title' content='Two sites'/></head>
        <Scene><Viewpoint position='0 0 4'/><Shape><Appearance>
        <ImageTexture url='\"{other}green.png\"'/></Appearance><Box/></Shape></Scene></X3D>"
    );
    let site = serve(HashMap::from([("/world.x3d", world.leak().as_bytes())]));
    let start = |store| {
        let mut window = start(Some(site.join("world.x3d").unwrap()), store);
        wait(&mut window, "the world", |r| title(r) == "Two sites");
        window
    };
    let refused = |window: &Window| {
        let mut messages = window.state().tab().messages.iter();
        messages.any(|m| m.text.contains("this world may not load from 127.0.0.1:"))
    };

    let mut window = start(folder.store());
    asked(&mut window, "Allow");
    window.get_by_label(&other.as_str()["http://".len()..other.as_str().len() - 1]);
    save_picture(&mut window, "site.png");
    assert_eq!(find(&mut window, GREEN).0, 0);
    press(&mut window, "No");
    redraw(&mut window);
    redraw(&mut window);
    assert!(refused(&window) && window.query_by_label("Allow").is_none());
    press(&mut window, "Reload");
    asked(&mut window, "Always");
    press(&mut window, "Always");
    green(&mut window);
    drop(window);

    // Another run knows the answer. The settings come before it.
    let mut window = start(folder.store());
    green(&mut window);
    press(&mut window, "Menu");
    press(&mut window, "Settings…");
    save_picture(&mut window, "sites.png");
    press(&mut window, "Only from the sites below");
    press(&mut window, "Close");
    press(&mut window, "Reload");
    let from = Instant::now();
    while !refused(&window) {
        assert!(from.elapsed().as_secs() < 20, "it still loads");
        redraw(&mut window);
    }
    assert!(window.query_by_label("Allow").is_none());
    press(&mut window, "Menu");
    press(&mut window, "Settings…");
    press(&mut window, "Allow all");
    press(&mut window, "Close");
    press(&mut window, "Reload");
    green(&mut window);
}

#[test]
fn an_answer_is_only_for_the_world_that_asked() {
    let folder = Folder::new("answers");
    fs::create_dir_all(folder.0.join("world")).unwrap();
    fs::write(folder.0.join("world/world.x3d"), WORLD).unwrap();
    let mut window = read(&folder.0, Store::default());
    asked(&mut window, "Allow");
    let (number, parts) = {
        let report = window.state().tab().engine.report();
        (report.number, report.asking.clone().unwrap())
    };
    press(&mut window, "Reload");
    wait(&mut window, "the world again", |r| r.number > number);
    asked(&mut window, "Allow");
    // What the user said to the first one, on its way while the second came.
    let answer = |number| Command::Answer(number, Answer::Files(parts.clone(), true));
    window.state().tab().engine.send(answer(number));
    redraw(&mut window);
    redraw(&mut window);
    let asking = window.state().tab().engine.report().asking.clone();
    assert_eq!(asking.as_ref(), Some(&parts));
    window.state().tab().engine.send(answer(number + 1));
    wait(&mut window, "the answer", |r| r.asking.is_none());
}

#[test]
fn a_question_stays_while_the_user_reads_it() {
    const WORLD: &str = r#"<X3D version="4.1" profile="Full">
<head><meta name="title" content="Asks twice"/></head><Scene>
<TimeSensor DEF="Clock" loop="true" cycleInterval="0.1"/>
<Script DEF="Asks"><field name="again" type="SFTime" accessType="inputOnly"/><![CDATA[ecmascript:
  function initialize() { open('https://user:word@good.example/'); }
  function again() { open('https://bad.example/'); }
  function open(url) { Browser.loadURL(new MFString(url), new MFString()); }
]]></Script>
<ROUTE fromNode="Clock" fromField="cycleTime" toNode="Asks" toField="again"/></Scene></X3D>"#;
    let folder = Folder::new("questions");
    let file = folder.0.join("world.x3d");
    fs::write(&file, WORLD).unwrap();
    let mut window = start(Some(location::file(&file).unwrap()), Store::default());
    let from = Instant::now();
    while window.query_by_label("Always").is_none() {
        assert!(from.elapsed().as_secs() < 20, "nothing is asked");
        window.step();
    }
    // A click that was on its way does not count.
    assert!(!enabled(&window, "Always") && !enabled(&window, "Open in the web browser"));
    assert!(enabled(&window, "No"));
    let told = |window: &Window| {
        let mut messages = window.state().tab().messages.iter();
        messages.any(|m| m.text == "warning: not opened: https://bad.example/")
    };
    while !told(&window) {
        assert!(from.elapsed().as_secs() < 20, "it asks once");
        redraw(&mut window);
    }
    asked(&mut window, "Always");
    window.get_by_label("https://good.example/");
}

#[test]
fn an_email_is_started_only_when_the_user_agrees() {
    let mut window = open("writes.x3d");
    wait(&mut window, "the world", |r| title(r) == "Writes");
    asked(&mut window, "Open the email program");
    window.get_by_label("ann@example.com");
    press(&mut window, "No");
    redraw(&mut window);
    assert!(window.query_by_label("Open the email program").is_none());
}

#[test]
fn a_script_that_may_open_tabs_is_not_asked_about() {
    let mut window = open("asks.x3d");
    wait(&mut window, "the world", |r| title(r) == "Asks");
    asked(&mut window, "Always");
    press(&mut window, "Always");
    wait(&mut window, "the next world", |r| title(r) == "Next room");
    window.step();
    press(&mut window, "Close Next room");
    // Not at the pace of a flood.
    std::thread::sleep(Duration::from_secs(2));
    press(&mut window, "Reload");
    wait(&mut window, "the next world", |r| title(r) == "Next room");
}

#[test]
fn a_world_hears_the_user_only_when_allowed() {
    if std::env::var_os("X3D_BROWSER_SOUND").is_none() {
        return;
    }
    let mut window = open("listens.x3d");
    wait(&mut window, "the world", |r| title(r) == "Listens");
    asked(&mut window, "Allow");
    window.get_by_label("your microphone");
    assert_eq!(window.state().tab().engine.report().loudness, 0.);
    press(&mut window, "Allow");
    wait(&mut window, "the microphone", |r| r.loudness > 0.01);
    asked(&mut window, "Microphone on");
    save_picture(&mut window, "microphone.png");
    press(&mut window, "Microphone on");
    wait(&mut window, "silence", |r| r.loudness == 0.);
    redraw(&mut window);
    assert!(window.query_by_label("Microphone on").is_none());
    assert!(window.query_by_label("Allow").is_none());
}

#[test]
fn a_world_joins_an_exercise_only_when_allowed() {
    const RED: [u8; 3] = [255, 0, 0];
    let mut window = open("exercise.x3d");
    wait(&mut window, "the world", |r| title(r) == "Exercise");
    asked(&mut window, "Allow");
    window.get_by_label("127.0.0.1:47118");
    assert_eq!(find(&mut window, RED).0, 0);
    press(&mut window, "Allow");
    let from = Instant::now();
    while find(&mut window, RED).0 < 5000 {
        assert!(from.elapsed().as_secs() < 20, "nothing was heard");
        redraw(&mut window);
    }
    assert!(window.query_by_label("Allow").is_none());

    press(&mut window, "Reload");
    asked(&mut window, "No");
    press(&mut window, "No");
    for _ in 0..20 {
        redraw(&mut window);
    }
    assert_eq!(find(&mut window, RED).0, 0);
    assert!(window.query_by_label("Allow").is_none());
}
