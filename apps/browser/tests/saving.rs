//! A copy of a world, with the files it uses.
mod common;

use common::*;
use eframe::egui::{Key, Modifiers};
use egui_kittest::kittest::Queryable;
use std::{
    collections::HashMap,
    fs,
    path::{Path, PathBuf},
    time::{Duration, Instant},
};
use x3d_browser::{engine::Command, inspect::Inspect, location, store::Store};

const GREEN: [u8; 3] = [0, 255, 0];
const PNG: &[u8] = include_bytes!("worlds/green.png");

const WORLD: &str = r##"<X3D version="4.0" profile="Immersive">
<head><meta name="title" content="Gallery"/></head>
<Scene><!-- the author's words -->
<Viewpoint position="0 0 4"/>
<Anchor url='"next.x3d"'><Inline url='"parts/picture.x3d"'/></Anchor>
<Transform translation="0 9 0"><Shape><Appearance><ImageTexture url='"/shared/a.png?v=2"'/></Appearance>
<Box/></Shape></Transform>
</Scene></X3D>"##;
const PICTURE: &str = "#X3D V4.0 utf8\nPROFILE Immersive\n\
    Shape { appearance Appearance { texture ImageTexture { url \"../../shared/b.png\" } } geometry Box {} }\n";

// What the window says once the copy is written, or could not be.
fn save(window: &mut Window, path: &Path) -> String {
    window.state_mut().copy_to(path.to_owned());
    let start = Instant::now();
    let saved = format!("Saved {}", path.display());
    loop {
        window.step();
        let error = window.state().tab().engine.report().error.take();
        if let Some(error) = error {
            return error;
        }
        if window.query_by_label_contains(&saved).is_some() {
            return "saved".into();
        }
        assert!(start.elapsed().as_secs() < 30, "nothing was saved");
        std::thread::sleep(Duration::from_millis(5));
    }
}

// Until the dialog has the files. It stays where it is then.
fn searched(window: &mut Window) {
    let start = Instant::now();
    let mut at = None;
    while {
        window.step();
        window
            .query_by_label_contains("Looking for the files")
            .is_some()
    } {
        at = Some(window.get_by_label("Cancel").rect());
        assert!(start.elapsed().as_secs() < 30, "the search goes on");
        std::thread::sleep(Duration::from_millis(5));
    }
    window.run_steps(2);
    if let Some(at) = at {
        assert_eq!(window.get_by_label("Cancel").rect(), at);
    }
}

fn below(folder: &Path) -> Vec<PathBuf> {
    let mut found = Vec::new();
    for entry in fs::read_dir(folder).unwrap() {
        let path = entry.unwrap().path();
        if path.is_dir() {
            found.extend(below(&path));
        } else {
            found.push(path);
        }
    }
    found.sort();
    found
}

#[test]
fn a_world_from_the_web_is_kept_with_its_files() {
    let server = serve(HashMap::from([
        ("/w/world.x3d", WORLD.as_bytes()),
        ("/w/parts/picture.x3d", PICTURE.as_bytes()),
        ("/shared/a.png", PNG),
        ("/shared/b.png", PNG),
    ]));
    let folder = Folder::new("saving");
    let mut window = start(Some(server.join("w/world.x3d").unwrap()), Store::default());
    wait(&mut window, "the world", |r| title(r) == "Gallery");
    let from = Instant::now();
    while find(&mut window, GREEN).0 < 5000 {
        assert!(from.elapsed().as_secs() < 30, "no picture");
        redraw(&mut window);
    }
    wait(&mut window, "its files", |r| r.pending == 0);

    keys(&mut window, Modifiers::COMMAND, Key::S);
    window.get_by_label("Save a copy");
    searched(&mut window);
    window.get_by_label_contains("With the 3 files it uses");
    save_picture(&mut window, "copy.png");
    let copy = folder.0.join("mine.x3d");
    assert_eq!(save(&mut window, &copy), "saved");

    let host = format!("127.0.0.1_{}", server.port().unwrap());
    let shared = folder.0.join(host).join("shared");
    let picture = folder.0.join("parts/picture.x3d");
    let mut expected = vec![shared.join("a.png"), shared.join("b.png"), copy.clone()];
    expected.push(picture.clone());
    expected.sort();
    assert_eq!(below(&folder.0), expected);
    let text = fs::read_to_string(&copy).unwrap();
    assert!(
        text.contains(server.join("w/next.x3d").unwrap().as_str()),
        "{text}"
    );
    let text = fs::read_to_string(&picture).unwrap();
    assert!(
        text.starts_with("#X3D") && text.contains("\"../127"),
        "{text}"
    );

    // The copy needs no server.
    window
        .state_mut()
        .tab_mut()
        .open(location::file(&copy).unwrap());
    wait(&mut window, "the copy", |r| {
        title(r) == "Gallery"
            && r.world
                .as_ref()
                .is_some_and(|(url, _)| url.scheme() == "file")
    });
    redraw(&mut window);
    let problems = &window.state().tab().messages;
    assert!(problems.is_empty(), "{problems:?}");
    assert!(find(&mut window, GREEN).0 > 5000);

    // Again is no trouble, but another file is not written over.
    let again = |window: &mut Window, name| {
        keys(window, Modifiers::COMMAND, Key::S);
        save(window, &folder.0.join("again").join(name))
    };
    fs::create_dir(folder.0.join("again")).unwrap();
    assert_eq!(again(&mut window, "mine.x3d"), "saved");
    assert_eq!(again(&mut window, "same.x3d"), "saved");
    fs::write(folder.0.join("again/parts/picture.x3d"), "mine").unwrap();
    let refused = again(&mut window, "other.x3d");
    assert!(
        refused.contains("in the way") && refused.contains("picture.x3d"),
        "{refused}"
    );
    assert!(!folder.0.join("again/other.x3d").exists());
}

#[test]
fn a_copy_takes_another_format_and_leaves_files_behind() {
    let folder = Folder::new("formats");
    let mut window = open("next.x3d");
    wait(&mut window, "the world", |r| title(r) == "Next room");
    redraw(&mut window);
    let menu = |window: &mut Window| {
        press(window, "Menu");
        press(window, "Save a copy…");
    };
    menu(&mut window);
    assert_eq!(save(&mut window, &folder.0.join("a.x3d")), "saved");
    let own = fs::read("tests/worlds/next.x3d").unwrap();
    assert_eq!(fs::read(folder.0.join("a.x3d")).unwrap(), own);

    for (name, start) in [
        ("b.x3dv", &b"#X3D V"[..]),
        ("c.x3dj", b"{"),
        ("d.wrl", b"#VRML V2.0 utf8"),
        ("e.x3dz", &[0x1f, 0x8b]),
    ] {
        menu(&mut window);
        assert_eq!(save(&mut window, &folder.0.join(name)), "saved");
        assert!(
            fs::read(folder.0.join(name)).unwrap().starts_with(start),
            "{name}"
        );
        if name == "d.wrl" {
            // VRML97 has no place for the title.
            let messages = &window.state().tab().messages;
            let told = messages.iter().any(|m| m.text.contains("d.wrl: omitted"));
            assert!(told, "{messages:?}");
        }
        window
            .state_mut()
            .tab_mut()
            .open(location::file(&folder.0.join(name)).unwrap());
        wait(&mut window, name, |r| {
            r.world
                .as_ref()
                .is_some_and(|(url, _)| url.path().ends_with(name))
        });
        redraw(&mut window);
        assert!(find(&mut window, [255, 0, 255]).0 > 5000, "{name}");
    }

    // Without an extension the copy keeps the format.
    menu(&mut window);
    assert_eq!(save(&mut window, &folder.0.join("f")), "saved");
    assert!(folder.0.join("f.x3dz").exists());

    menu(&mut window);
    press(&mut window, "Cancel");
    assert!(window.query_by_label("Save a copy").is_none());
}

#[test]
fn a_model_from_the_web_is_kept_with_its_buffer() {
    let text = fs::read_to_string("tests/worlds/tiles/coarse.gltf").unwrap();
    let start_of = text.find("data:application").unwrap();
    let end = start_of + text[start_of..].find('"').unwrap();
    let model = format!("{}m.bin{}", &text[..start_of], &text[end..]);
    let corners: [f32; 12] = [-1., -1., 0., 1., -1., 0., 1., 1., 0., -1., 1., 0.];
    let mut buffer: Vec<u8> = corners.iter().flat_map(|n| n.to_le_bytes()).collect();
    buffer.extend([0u16, 1, 2, 0, 2, 3].iter().flat_map(|n| n.to_le_bytes()));
    let server = serve(HashMap::from([
        ("/m.gltf", model.leak().as_bytes()),
        ("/m.bin", &*buffer.leak()),
    ]));
    let folder = Folder::new("model");
    let mut window = start(Some(server.join("m.gltf").unwrap()), Store::default());
    wait(&mut window, "the model", |r| r.world.is_some());
    redraw(&mut window);
    assert!(find(&mut window, [255, 0, 0]).0 > 5000);
    keys(&mut window, Modifiers::COMMAND, Key::S);
    searched(&mut window);
    window.get_by_label_contains("With the file it uses");
    let refused = save(&mut window, &folder.0.join("m.x3d"));
    assert!(refused.contains("only be saved as .gltf"), "{refused}");
    keys(&mut window, Modifiers::COMMAND, Key::S);
    assert_eq!(save(&mut window, &folder.0.join("n.gltf")), "saved");
    assert_eq!(
        below(&folder.0),
        [folder.0.join("m.bin"), folder.0.join("n.gltf")]
    );
}

#[test]
fn a_copy_has_the_changes_of_the_scene_panel() {
    const RED: [u8; 3] = [255, 0, 0];
    let folder = Folder::new("changes");
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    redraw(&mut window);
    keys(&mut window, Modifiers::COMMAND, Key::I);
    wait(&mut window, "the nodes", |r| r.tree.is_some());
    redraw(&mut window);
    press(&mut window, "Find");
    let (_, on_box) = find(&mut window, RED);
    click(&mut window, on_box);
    let visible = |now: &'static str| {
        move |r: &x3d_browser::engine::Report| {
            let values = r.tree.iter().flat_map(|tree| &tree.values);
            values
                .into_iter()
                .any(|v| v.name == "visible" && v.text == now)
        }
    };
    wait(&mut window, "the shape", visible("true"));
    redraw(&mut window);
    press(&mut window, "visible");
    wait(&mut window, "the change", visible("false"));

    keys(&mut window, Modifiers::COMMAND, Key::S);
    window.get_by_label_contains("with your changes in the scene panel");
    let copy = folder.0.join("changed.x3d");
    assert_eq!(save(&mut window, &copy), "saved");
    let tab = window.state_mut().tab_mut();
    tab.open(location::file(&copy).unwrap());
    wait(&mut window, "the copy", |r| {
        let world = r.world.as_ref();
        world.is_some_and(|(url, _)| url.path().ends_with("changed.x3d"))
    });
    redraw(&mut window);
    assert_eq!(find(&mut window, RED).0, 0);

    // The file loads again without the changes, and so does its copy.
    keys(&mut window, Modifiers::COMMAND, Key::S);
    window.get_by_label_contains("as its author wrote it, without");
}

// Opens a scene from a file, with its nodes in the panel.
fn inspected(folder: &Folder, scene: &str) -> Window<'static> {
    let text = format!(
        "<X3D version='4.1' profile='Full'><head><meta name='title' content='Edited'/></head>\
        <Scene>{scene}</Scene></X3D>"
    );
    let file = folder.0.join("world.x3d");
    fs::write(&file, text).unwrap();
    let mut window = start(Some(location::file(&file).unwrap()), Store::default());
    wait(&mut window, "the world", |r| title(r) == "Edited");
    redraw(&mut window);
    keys(&mut window, Modifiers::COMMAND, Key::I);
    wait(&mut window, "the nodes", |r| r.tree.is_some());
    window
}
fn row(window: &Window, at: usize) -> x3d::Node {
    let report = window.state().tab().engine.report();
    report.tree.as_ref().unwrap().rows[at].node
}
fn inspect(window: &mut Window, commands: impl IntoIterator<Item = Inspect>) {
    for command in commands {
        let engine = &window.state().tab().engine;
        engine.send(Command::Inspect(command));
    }
    redraw(window);
}
fn hidden(node: x3d::Node) -> Inspect {
    let (field, text) = ("visible".into(), "false".into());
    Inspect::Set { node, field, text }
}

#[test]
fn a_copy_asks_no_other_site() {
    let folder = Folder::new("sites");
    let other = serve(HashMap::from([(
        "/green.png",
        &include_bytes!("worlds/green.png")[..],
    )]));
    let world = format!(
        "<X3D version='4.1' profile='Full'><head><meta name='title' content='Two sites'/></head>
        <Scene><Shape><Appearance><ImageTexture url='\"{other}green.png\"'/></Appearance><Box/></Shape>
        </Scene></X3D>"
    );
    let site = serve(HashMap::from([("/world.x3d", world.leak().as_bytes())]));
    let mut window = start(Some(site.join("world.x3d").unwrap()), Store::default());
    asked(&mut window, "Allow");
    keys(&mut window, Modifiers::COMMAND, Key::S);
    assert_eq!(save(&mut window, &folder.0.join("copy.x3d")), "saved");
    let messages = &window.state().tab().messages;
    let mut texts = messages.iter().map(|m| &m.text);
    let told = texts.any(|text| text.contains("has not been allowed to load from"));
    assert!(told, "{messages:?}");
}

#[test]
fn a_change_goes_to_its_own_node_or_nowhere() {
    let folder = Folder::new("places");
    let scene = "<Group><Shape><Box/></Shape></Group>\
        <Shape class='first'/><Shape class='second'/><Shape DEF='Named'/>";
    let copy = folder.0.join("copy.x3d");
    let saved = |window: &mut Window| {
        keys(window, Modifiers::COMMAND, Key::S);
        assert_eq!(save(window, &copy), "saved");
        fs::read_to_string(&copy).unwrap()
    };
    let count = |text: &str| text.matches("visible=").count();

    // Of a node whose row is closed again.
    let mut window = inspected(&folder, scene);
    let group = row(&window, 0);
    inspect(&mut window, [Inspect::Open(group, true)]);
    wait(&mut window, "the open group", |r| {
        r.tree.as_ref().is_some_and(|tree| tree.rows.len() == 5)
    });
    let shape = row(&window, 1);
    let close = Inspect::Open(group, false);
    inspect(&mut window, [Inspect::Select(shape), close, hidden(shape)]);
    let text = saved(&mut window);
    let (start, end) = (text.find("<Group").unwrap(), text.find("</Group").unwrap());
    assert!(count(&text) == 1 && count(&text[start..end]) == 1, "{text}");
    drop(window);

    // The world has taken out the first node, so the second is where it was.
    let script = "<Script directOutput='true'><![CDATA[ecmascript: function initialize() {
        var scene = Browser.currentScene; scene.removeRootNode(scene.rootNodes[1]); }]]></Script>";
    let mut window = inspected(&folder, &format!("{scene}{script}"));
    let (second, named) = (row(&window, 1), row(&window, 2));
    let select = [Inspect::Select(second), hidden(second)];
    inspect(&mut window, select);
    inspect(&mut window, [Inspect::Select(named), hidden(named)]);
    let text = saved(&mut window);
    let at = text.find("visible=").unwrap();
    assert!(
        count(&text) == 1 && text[..at].ends_with("DEF=\"Named\" "),
        "{text}"
    );
    let messages = &window.state().tab().messages;
    let told = messages
        .iter()
        .filter(|m| m.text.contains("the new visible of a Shape"));
    assert_eq!(told.count(), 1, "{messages:?}");
}

#[test]
fn a_world_in_the_place_of_the_files_is_saved_as_it_is() {
    let folder = Folder::new("replaced");
    let script = "<Script directOutput='true'><![CDATA[ecmascript: function initialize() {
        Browser.replaceWorld(Browser.createX3DFromString(
          '<X3D version=\"4.1\" profile=\"Full\"><Scene><Shape DEF=\"New\"/></Scene></X3D>')); }]]></Script>";
    let mut window = inspected(&folder, &format!("<Shape DEF='Old'/>{script}"));
    let has = |def: &'static str| {
        move |r: &x3d_browser::engine::Report| {
            let rows = r.tree.iter().flat_map(|tree| &tree.rows);
            rows.into_iter().any(|row| row.def == def)
        }
    };
    wait(&mut window, "the other world", has("New"));
    keys(&mut window, Modifiers::COMMAND, Key::S);
    assert!(window.query_by_label("The world's file").is_none());
    let copy = folder.0.join("copy.x3d");
    assert_eq!(save(&mut window, &copy), "saved");
    let text = fs::read_to_string(&copy).unwrap();
    assert!(text.contains("New") && !text.contains("Old"), "{text}");
    // The file is still the one the user works on.
    let text = fs::read_to_string(folder.0.join("world.x3d")).unwrap();
    let text = text
        .replace("Old", "Newer")
        .replace("replaceWorld", "print");
    fs::write(folder.0.join("world.x3d"), text).unwrap();
    wait(&mut window, "the changed file", has("Newer"));
    keys(&mut window, Modifiers::COMMAND, Key::S);
    window.get_by_label("The world's file");
}

#[test]
fn a_copy_has_the_files_that_the_world_has_not_loaded() {
    // The mill has a picture of its own, a model and a way back. The Anchor's
    // world is not part of this one.
    const VILLAGE: &str = r##"<X3D version="4.0" profile="Immersive">
<head><meta name="title" content="Village"/></head>
<Scene><Anchor url='"away.x3d"'><Shape><Box/></Shape></Anchor>
<Inline load="false" url='"gone.x3d" "late/mill.x3d"'/>
<Inline load="false" url='"lost.x3d" "lost-too.x3d"'/></Scene></X3D>"##;
    const MILL: &str = r##"<X3D version="4.0" profile="Immersive"><Scene>
<Shape><Appearance><ImageTexture url='"sail.png"'/></Appearance><Box/></Shape>
<Inline load="false" url='"m.gltf"'/><Inline load="false" url='"../village.x3d"'/></Scene></X3D>"##;
    const MODEL: &str = r#"{"asset":{"version":"2.0"},"buffers":[{"uri":"m.bin","byteLength":4}]}"#;
    let server = serve(HashMap::from([
        ("/w/village.x3d", VILLAGE.as_bytes()),
        ("/w/away.x3d", MILL.as_bytes()),
        ("/w/late/mill.x3d", MILL.as_bytes()),
        ("/w/late/sail.png", PNG),
        ("/w/late/m.gltf", MODEL.as_bytes()),
        ("/w/late/m.bin", b"1234"),
    ]));
    let folder = Folder::new("late");
    let village = server.join("w/village.x3d").unwrap();
    let mut window = start(Some(village.clone()), Store::default());
    wait(&mut window, "the world", |r| title(r) == "Village");
    keys(&mut window, Modifiers::COMMAND, Key::S);
    searched(&mut window);
    window.get_by_label_contains("With the 4 files it uses");
    window.get_by_label_contains("One file is not in the copy");
    save_picture(&mut window, "copy-late.png");
    let copy = folder.0.join("mine.x3d");
    assert_eq!(save(&mut window, &copy), "saved");
    let messages = &window.state().tab().messages;
    let told = |name: &str| messages.iter().any(|m| m.text.contains(name));
    assert!(told("w/lost.x3d: "), "{messages:?}");
    assert!(!told("gone.x3d") && !told("away.x3d"), "{messages:?}");
    let late = folder.0.join("late");
    let mut expected = ["m.bin", "m.gltf", "mill.x3d", "sail.png"]
        .map(|n| late.join(n))
        .to_vec();
    expected.push(copy.clone());
    assert_eq!(below(&folder.0), expected);
    // The way back leads to the copy.
    let mill = fs::read_to_string(late.join("mill.x3d")).unwrap();
    assert!(
        mill.contains("../mine.x3d") && !mill.contains("http"),
        "{mill}"
    );

    // Without the files there is nothing to wait for.
    keys(&mut window, Modifiers::COMMAND, Key::S);
    searched(&mut window);
    window.get_by_label_contains("With the 4 files").click();
    window.run_ok();
    assert!(window.query_by_label_contains("not in the copy:").is_none());
    let alone = folder.0.join("alone");
    fs::create_dir(&alone).unwrap();
    assert_eq!(save(&mut window, &alone.join("a.x3d")), "saved");
    assert_eq!(below(&alone), [alone.join("a.x3d")]);
}

#[test]
fn the_village_is_saved_with_its_windmill() {
    let folder = Folder::new("village");
    let worlds = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../examples/web/web/worlds");
    let village = location::file(&worlds.join("village.x3d")).unwrap();
    let mut window = start(Some(village), Store::default());
    wait(&mut window, "the village", |r| r.world.is_some());
    keys(&mut window, Modifiers::COMMAND, Key::S);
    let copy = folder.0.join("village.x3d");
    assert_eq!(save(&mut window, &copy), "saved");
    assert!(folder.0.join("village/windmill.x3d").exists());

    let tab = window.state_mut().tab_mut();
    tab.open(location::file(&copy).unwrap());
    wait(&mut window, "the copy", |r| {
        let world = r.world.as_ref();
        world.is_some_and(|(url, _)| *url == location::file(&copy).unwrap())
    });
    keys(&mut window, Modifiers::COMMAND, Key::S);
    searched(&mut window);
    assert!(window.query_by_label_contains("not in the copy").is_none());
}

const LIVE: &str = "The world as it is now";

fn open_copy(window: &mut Window, copy: &Path) {
    let url = location::file(copy).unwrap();
    window.state_mut().tab_mut().open(url.clone());
    wait(window, "the copy", |r| {
        r.world.as_ref().is_some_and(|(open, _)| *open == url)
    });
    redraw(window);
}

#[test]
fn a_copy_of_the_world_as_it_is_has_what_happened_in_it() {
    const RED: [u8; 3] = [255, 0, 0];
    const CYAN: [u8; 3] = [0, 255, 255];
    let folder = Folder::new("live");
    let world = folder.0.join("world.x3d");
    // A click turns the box green and adds one of another colour beside it.
    let text = r##"<X3D version="4.0" profile="Full"><Scene>
<NavigationInfo type='"NONE"' headlight="false"/><Viewpoint position="0 0 8"/>
<Group DEF="All"><TouchSensor DEF="Touch"/><Shape><Appearance><Material DEF="Paint" emissiveColor="1 0 0" diffuseColor="0 0 0"/></Appearance>
<Box size="4 4 1"/></Shape></Group>
<Script DEF="Builder" directOutput="true"><field name="hit" type="SFTime" accessType="inputOnly"/>
<field name="paint" type="SFNode" accessType="initializeOnly"><Material USE="Paint"/></field>
<field name="all" type="SFNode" accessType="initializeOnly"><Group USE="All"/></field><![CDATA[ecmascript:
function hit() {
  paint.emissiveColor = new SFColor(0, 1, 0);
  all.addChildren = Browser.createVrmlFromString('Transform { translation 0 2.5 0 children Shape { ' +
    'appearance Appearance { material Material { emissiveColor 0 1 1 diffuseColor 0 0 0 } } geometry Box { size 4 1 1 } } }');
}]]></Script>
<ROUTE fromNode="Touch" fromField="touchTime" toNode="Builder" toField="hit"/></Scene></X3D>"##;
    fs::write(&world, text).unwrap();
    let mut window = start(Some(location::file(&world).unwrap()), Store::default());
    wait(&mut window, "the world", |r| r.world.is_some());
    redraw(&mut window);
    let (_, on_box) = find(&mut window, RED);
    click(&mut window, on_box);
    let from = Instant::now();
    while find(&mut window, CYAN).0 < 1000 {
        assert!(from.elapsed().as_secs() < 30, "the click did nothing");
        redraw(&mut window);
    }

    // The file's copy has none of it, and the world's all.
    keys(&mut window, Modifiers::COMMAND, Key::S);
    let of_file = folder.0.join("file.x3d");
    assert_eq!(save(&mut window, &of_file), "saved");
    assert_eq!(fs::read_to_string(&of_file).unwrap(), text);
    for name in ["live.x3d", "live.x3dv", "live.x3dz"] {
        let copy = folder.0.join(name);
        keys(&mut window, Modifiers::COMMAND, Key::S);
        press(&mut window, LIVE);
        if name == "live.x3d" {
            save_picture(&mut window, "live-copy.png");
        }
        assert_eq!(save(&mut window, &copy), "saved");
        open_copy(&mut window, &copy);
        assert_eq!(find(&mut window, RED).0, 0, "{name}");
        assert!(find(&mut window, GREEN).0 > 1000, "{name}");
        assert!(find(&mut window, CYAN).0 > 1000, "{name}");
        let problems = &window.state().tab().messages;
        assert!(problems.is_empty(), "{problems:?}");
    }
}

#[test]
fn a_model_is_saved_as_the_world_made_of_it() {
    let folder = Folder::new("live-model");
    let mut window = open("tiles/coarse.gltf");
    wait(&mut window, "the model", |r| r.world.is_some());
    redraw(&mut window);
    let red = find(&mut window, [255, 0, 0]).0;
    assert!(red > 5000);
    keys(&mut window, Modifiers::COMMAND, Key::S);
    press(&mut window, LIVE);
    window.get_by_label("Format");
    let copy = folder.0.join("m.x3d");
    assert_eq!(save(&mut window, &copy), "saved");
    assert_eq!(below(&folder.0), std::slice::from_ref(&copy));
    open_copy(&mut window, &copy);
    // The copy is a world without a Viewpoint, so it starts at the default one.
    window.state().tab().engine.send(Command::ViewAll);
    redraw(&mut window);
    let again = find(&mut window, [255, 0, 0]).0;
    assert!(again.abs_diff(red) < red / 100, "{red} {again}");
}
