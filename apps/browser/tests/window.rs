//! A world in the window: what is seen, heard and clicked.
mod common;

use common::*;
use eframe::egui;
use egui_kittest::kittest::{NodeT, Queryable};
use std::{
    path::Path,
    time::{Duration, Instant},
};
use x3d::ViewpointStep;
use x3d_browser::{
    engine::{Command, Report},
    location,
    store::Store,
    view::Controls,
};

fn enter(window: &mut Window, address: &str) {
    keys(window, egui::Modifiers::COMMAND, egui::Key::L);
    window.get_by_label("Address").type_text(address);
    window.run_steps(2);
    window.key_press(egui::Key::Enter);
    window.run_steps(3);
}

#[test]
fn a_world_is_seen_clicked_and_left() {
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    redraw(&mut window);
    window.get_by_label("World");

    // The background, a box and an image from a file.
    const SKY: [u8; 3] = [0, 0, 77];
    assert!(find(&mut window, SKY).0 > 100_000);
    let (red, on_box) = find(&mut window, [255, 0, 0]);
    let (green, on_link) = find(&mut window, [0, 255, 0]);
    assert!(red > 5000 && green > 5000, "red {red}, green {green}");

    // The bubble says what the pointer is on, and lets it through.
    window.hover_at(on_box);
    wait(&mut window, "the sensor", |r| r.target.sensor);
    window.run_steps(3);
    window.get_by_label("Paint the box");
    save_picture(&mut window, "bubble.png");
    window.hover_at(egui::pos2(20., 540.));
    redraw(&mut window);
    assert!(window.query_by_label("Paint the box").is_none());

    // A Script answers the click.
    click(&mut window, on_box);
    let painted = find(&mut window, [255, 255, 0]).0;
    assert!(
        painted > 5000,
        "{painted} {:?}",
        window.state().tab().messages
    );
    // Only the row below tells in red of a machine without sound.
    assert!(find(&mut window, [255, 0, 0]).0 < 1000);

    // The world's tone, where there is a device to play it on.
    if std::env::var_os("X3D_BROWSER_SOUND").is_some() {
        wait(&mut window, "sound", |r| r.loudness > 0.05);
    }

    // From the side the box and the picture line up.
    let bound = |i: usize| move |r: &Report| r.viewpoints.get(i).is_some_and(|v| v.bound);
    window.key_press(egui::Key::PageDown);
    wait(&mut window, "the second viewpoint", bound(1));
    window.key_press(egui::Key::Home);
    wait(&mut window, "the first viewpoint", bound(0));
    std::thread::sleep(Duration::from_secs(1));
    redraw(&mut window);

    // Walking moves the picture.
    window.key_down(egui::Key::ArrowUp);
    std::thread::sleep(Duration::from_millis(500));
    redraw(&mut window);
    window.key_up(egui::Key::ArrowUp);
    redraw(&mut window);
    let nearer = find(&mut window, [0, 255, 0]).0;
    assert!(nearer > green + green / 20, "{green} then {nearer}");
    window.key_press(egui::Key::Home);
    std::thread::sleep(Duration::from_secs(1));
    redraw(&mut window);

    // The link leads on, and Back returns.
    click(&mut window, on_link);
    wait(&mut window, "the next world", |r| title(r) == "Next room");
    redraw(&mut window);
    assert!(find(&mut window, [255, 0, 255]).0 > 5000);
    window.get_by_label_contains("Messages");
    window.get_by_label("Back").click();
    wait(&mut window, "the first world", |r| title(r) == "Test room");
    redraw(&mut window);
    assert!(find(&mut window, [255, 0, 0]).0 > 5000);
}

// ISO/IEC 19775-1 7.2.2: the default Viewpoint, 10 m from the origin, and the default Background.
#[test]
fn a_world_without_a_viewpoint_starts_at_the_default_one() {
    let mut window = open("bare.x3d");
    wait(&mut window, "the world", |r| title(r) == "Bare");
    redraw(&mut window);
    let field = window.get_by_label("World").rect();
    let metre = field.height() / 2. / (std::f32::consts::FRAC_PI_8.tan() * 10.);
    let (red, middle) = find(&mut window, [255, 0, 0]);
    let expected = field.center() + egui::vec2(3. * metre, 0.);
    assert!((middle - expected).length() < 2., "{middle} {expected}");
    let area = (2. * metre).powi(2);
    assert!((red as f32 - area).abs() < area * 0.05, "{red} {area}");
    let beside = image(&mut window);
    let corner = field.left_top() + egui::vec2(10., 10.);
    let black = beside.get_pixel(corner.x as u32, corner.y as u32);
    assert_eq!(black.0, [0, 0, 0, 255]);

    // A model names no viewer, so all of it shows. This one is 6 cm tall.
    let model = "../../runtime/import/tests/fixtures/draco/Avocado/glTF/Avocado.gltf";
    let mut window = start(
        Some(location::file(Path::new(model)).unwrap()),
        Store::default(),
    );
    wait(&mut window, "the model", |r| {
        (r.camera).is_some_and(|c| c.view[14].abs() < 1.)
    });
}

#[test]
fn a_movie_plays_with_its_sound() {
    let mut window = open("movie.x3d");
    wait(&mut window, "the world", |r| title(r) == "Cinema");
    // Red, then blue, then from the start again.
    for colour in [[255, 0, 0], [0, 0, 255], [255, 0, 0]] {
        let start = std::time::Instant::now();
        while find(&mut window, colour).0 < 10_000 {
            assert!(start.elapsed().as_secs() < 90, "{colour:?} is not shown");
            redraw(&mut window);
        }
    }
    if std::env::var_os("X3D_BROWSER_SOUND").is_some() {
        wait(&mut window, "sound", |r| r.loudness > 0.05);
    }
    let messages = &window.state().tab().messages;
    let told = messages
        .iter()
        .filter(|m| m.text.contains("green.png"))
        .count();
    assert_eq!(told, 1, "{messages:?}");
}

#[test]
fn a_failed_world_says_so_and_leads_back() {
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    redraw(&mut window);
    let missing = url::Url::from_file_path(std::env::temp_dir().join("missing.x3d")).unwrap();
    window.state_mut().tab_mut().open(missing);
    wait_past_errors(&mut window, "the failure", |r| r.failed.is_some());
    window.run_steps(3);
    window.get_by_label("there is no such file");
    window.get_by_label("Try again");
    window.get_by_label("Close missing.x3d");
    // Without a sound device there is a message, which is red too.
    let red = find(&mut window, [255, 0, 0]).0;
    assert!(red < 1000, "the old world is shown: {red}");
    save_picture(&mut window, "failure.png");

    press(&mut window, "Go back to Test room");
    redraw(&mut window);
    assert!(find(&mut window, [255, 0, 0]).0 > 5000);
    let tab = window.state().tab();
    assert_eq!(tab.url(), Some(&world("room.x3d")));
    assert!(tab.has_future());
}

#[test]
fn a_new_address_takes_the_place_of_the_old() {
    let mut window = open("next.x3d");
    wait(&mut window, "the world", |r| title(r) == "Next room");
    let address = |window: &Window| window.get_by_label("Address").value().unwrap();
    let old = address(&window);
    let type_ = |window: &mut Window, text: &str| {
        keys(window, egui::Modifiers::COMMAND, egui::Key::L);
        window.get_by_label("Address").type_text(text);
        window.run_steps(2);
    };
    type_(&mut window, "nowhere");
    assert_eq!(address(&window), "nowhere");
    window.key_press(egui::Key::Escape);
    window.run_steps(3);
    assert_eq!(address(&window), old);

    // The same with the pointer.
    window.get_by_label("Address").click();
    window.run_steps(3);
    let new = location::shown(&world("fly.x3d"));
    window.get_by_label("Address").type_text(&new);
    window.key_press(egui::Key::Enter);
    wait(&mut window, "the typed world", |r| title(r) == "Fly room");
}

#[test]
fn a_damaged_file_opens_at_the_line() {
    let mut window = open("damaged.x3d");
    wait_past_errors(&mut window, "the failure", |r| r.failed.is_some());
    window.run_steps(3);
    press(&mut window, "Show line 5 of the source");
    window.get_by_label("    <Shape><Box></Shape>");
    save_picture(&mut window, "damaged.png");
}

#[test]
fn controls_step_through_the_viewpoints() {
    let mut window = open("fly.x3d");
    wait(&mut window, "the world", |r| r.viewpoints.len() > 1);
    redraw(&mut window);
    let bound = |n: usize| move |r: &Report| r.viewpoints.get(n).is_some_and(|v| v.bound);
    press(&mut window, "Next viewpoint");
    wait(&mut window, "the second viewpoint", bound(1));
    press(&mut window, "Previous viewpoint");
    wait(&mut window, "the first viewpoint", bound(0));
    keys(&mut window, egui::Modifiers::NONE, egui::Key::F1);
    window.get_by_label("In the world");
    save_picture(&mut window, "keys.png");
    keys(&mut window, egui::Modifiers::NONE, egui::Key::Escape);
    assert!(window.query_by_label("In the world").is_none());
}

#[test]
fn a_bad_address_leaves_the_world_running() {
    let folder = Folder::new("bad-address");
    let mut window = start(Some(world("room.x3d")), folder.store());
    wait(&mut window, "the world", |r| title(r) == "Test room");
    redraw(&mut window);
    let old = window.get_by_label("Address").value();
    // A picture has just been saved.
    window.key_press(egui::Key::F12);
    let from = Instant::now();
    while window.query_by_label_contains("Saved ").is_none() {
        assert!(from.elapsed().as_secs() < 20);
        redraw(&mut window);
    }
    enter(&mut window, "ftp://a.b/c.x3d");
    window.get_by_label_contains("only http, https and file addresses open");
    assert!(window.query_by_label_contains("Saved ").is_none());
    save_picture(&mut window, "bad-address.png");
    assert_eq!(title(&window.state().tab().engine.report()), "Test room");
    // The field still has the keys.
    window.key_press(egui::Key::Escape);
    window.run_steps(3);
    assert_eq!(window.get_by_label("Address").value(), old);
}

#[test]
fn a_missing_file_has_a_page_of_its_own() {
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    let old = window.get_by_label("Address").value();
    enter(&mut window, "/missing.x3d");
    wait_past_errors(&mut window, "the failure", |r| r.failed.is_some());
    window.get_by_label("This world did not open");
    window.get_by_label_contains("there is no such file");
    save_picture(&mut window, "missing.png");
    press(&mut window, "Go back to Test room");
    assert_eq!(window.get_by_label("Address").value(), old);
    assert!(window.query_by_label("This world did not open").is_none());

    keys(&mut window, egui::Modifiers::COMMAND, egui::Key::T);
    enter(&mut window, "/missing.x3d");
    wait_past_errors(&mut window, "the failure", |r| r.failed.is_some());
    window.get_by_label("This world did not open");
}

#[test]
fn the_picture_of_the_world_before_fades() {
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    redraw(&mut window);
    assert!(window.query_by_label("Opening room.x3d").is_none());
    let from = Instant::now();
    while window.query_by_label("Opening room.x3d").is_none() {
        assert!(from.elapsed().as_secs() < 20);
        // As if the picture were another world's. The next one ends that.
        window.state().tab().engine.report().stale = true;
        window.step();
    }
    save_picture(&mut window, "fading.png");
    redraw(&mut window);
    assert!(window.query_by_label("Opening room.x3d").is_none());
}

#[test]
fn a_script_titles_the_window_and_steps_reach_the_world() {
    let mut window = open("described.x3d");
    wait(&mut window, "the description", |r| {
        title(r) == "Described 32"
    });
    let bound = |r: &Report| r.navigation.as_ref().and_then(|n| n.viewpoint);
    wait(&mut window, "a viewpoint", |r| bound(r) == Some(0));
    let engine = &window.state().tab().engine;
    engine.send(Command::ViewpointStep(ViewpointStep::Last));
    engine.send(Command::ViewpointStep(ViewpointStep::Previous));
    engine.send(Command::Look([1., 0.]));
    wait(&mut window, "the second", |r| bound(r) == Some(1));
}

#[test]
fn the_view_menu_shows_how_a_world_is_made() {
    const RED: [u8; 3] = [255, 0, 0];
    let mut window = open("look.x3d");
    wait(&mut window, "the world", |r| title(r) == "Dark room");
    redraw(&mut window);
    let (filled, _) = find(&mut window, RED);
    let marks = |window: &Window| {
        let report = window.state().tab().engine.report();
        report.picture.as_ref().unwrap().marks.clone()
    };
    assert!(marks(&window).is_none());

    press(&mut window, "View");
    press(&mut window, "Show");
    press(&mut window, "Wireframe");
    press(&mut window, "Bounding boxes");
    press(&mut window, "Viewpoints");
    press(&mut window, "Statistics");
    // The numbers of the second half second have a rate.
    wait(&mut window, "a frame rate", |r| {
        r.statistics.as_ref().is_some_and(|s| s.frames > 0.)
    });
    redraw(&mut window);
    window.get_by_label("Frames a second");
    let (drawn, _) = find(&mut window, RED);
    assert!(drawn > 0 && drawn < filled / 2, "{drawn} of {filled}");
    let shown = marks(&window).unwrap();
    assert_eq!(shown.boxes.len(), 24);
    // The user stands where the only viewpoint is.
    assert!(shown.viewpoints.is_empty());
    {
        let report = window.state().tab().engine.report();
        let statistics = report.statistics.as_ref().unwrap();
        assert_eq!((statistics.objects, statistics.seen), (2, 2));
        assert!(statistics.triangles > 12);
    }

    window.state().tab().engine.send(Command::Zoom(-3.));
    wait(&mut window, "the viewpoint's mark", |r| {
        let marks = r.picture.as_ref().and_then(|p| p.marks.as_ref());
        marks.is_some_and(|m| m.viewpoints.iter().any(|v| v.name == "Door"))
    });
    redraw(&mut window);
    save_picture(&mut window, "made.png");

    press(&mut window, "Surfaces");
    press(&mut window, "Points");
    // The menu lies over the ball.
    press(&mut window, "View");
    redraw(&mut window);
    save_picture(&mut window, "points.png");
    let (corners, _) = find(&mut window, RED);
    assert!(corners > 0 && corners < filled / 2, "{corners} of {filled}");
}

// Every graphics interface has its own rules for drawing points and lines. The
// marks of a world have the same size on all.
#[test]
fn points_and_lines_have_their_size() {
    let mut window = open("marks.x3d");
    wait(&mut window, "the world", |r| title(r) == "Marks");
    redraw(&mut window);
    save_picture(&mut window, "marks.png");
    let image = image(&mut window);
    let back = image.get_pixel(100, 300).0;
    // How many whole pixels of the colour there are in these rows. The edges
    // of a mark are smooth, so some are there in part.
    let ink = |rows: std::ops::Range<u32>, colour: [u8; 3]| {
        let far = |p: [u8; 4]| (0..3).map(|c| p[c].abs_diff(back[c]) as f32).sum::<f32>();
        let pixels = rows.flat_map(|y| (150..650).map(move |x| (x, y)));
        let sum: f32 = pixels.map(|(x, y)| far(image.get_pixel(x, y).0)).sum();
        sum / far([colour[0], colour[1], colour[2], 255])
    };
    for (name, rows, colour, size) in [
        ("points", 140..170, [255, 0, 0], 7.),
        ("points of 8", 200..235, [0, 255, 0], 256.),
        ("line", 265..295, [0, 0, 255], 380.),
        ("line of 6", 325..365, [255, 255, 0], 2316.),
        ("dashes", 395..420, [255, 0, 255], 254.),
        ("slope", 440..530, [0, 255, 255], 380.),
    ] {
        let drawn = ink(rows, colour);
        assert!(
            (drawn / size - 1.).abs() < 0.02,
            "{name}: {drawn} for {size}"
        );
    }
}

#[test]
fn a_script_sets_the_browser_options() {
    const RED: [u8; 3] = [255, 0, 0];
    let mut window = open("options.x3d");
    wait(&mut window, "the world", |r| title(r) == "Options");
    redraw(&mut window);
    let (filled, ball) = find(&mut window, RED);
    window.get_by_label("Navigation type");
    window.get_by_label("Next viewpoint");

    let lines =
        (window.state().render.device.features()).contains(wgpu::Features::POLYGON_MODE_LINE);
    click(&mut window, ball);
    let honoured = [
        "Antialiased Dashboard PrimitiveQuality QualityWhenMoving",
        if lines { " Shading" } else { "" },
        " TextureQuality",
    ];
    wait(&mut window, "the options", |r| {
        title(r) == honoured.concat()
    });
    redraw(&mut window);
    if lines {
        let (drawn, _) = find(&mut window, RED);
        assert!(drawn > 0 && drawn < filled / 2, "{drawn} of {filled}");
    }

    // The lists give way to the world, until the user wants them back.
    assert!(window.query_by_label("Navigation type").is_none());
    assert!(window.query_by_label("Next viewpoint").is_none());
    press(&mut window, "View");
    press(&mut window, "Navigation lists");
    wait(&mut window, "the lists", |r| r.dashboard);
    press(&mut window, "View");
    window.get_by_label("Navigation type");
    window.get_by_label("Next viewpoint");

    // Scripts read how the world is drawn now.
    window.state().tab().engine.send(Command::Dashboard(false));
    wait(&mut window, "no lists", |r| !r.dashboard);
    click(&mut window, ball);
    let shading = if lines {
        "Wireframe false"
    } else {
        "Phong false"
    };
    wait(&mut window, "the properties", |r| title(r) == shading);

    // They are a new world's no longer.
    press(&mut window, "Reload");
    wait(&mut window, "the world again", |r| {
        title(r) == "Options" && r.dashboard
    });
    redraw(&mut window);
    assert!(find(&mut window, RED).0 > filled - filled / 20);
}

#[test]
fn the_user_lights_and_crosses_a_world_their_own_way() {
    const GREEN: [u8; 3] = [0, 255, 0];
    const RED: [u8; 3] = [255, 0, 0];
    let mut window = open("look.x3d");
    wait(&mut window, "the world", |r| title(r) == "Dark room");
    redraw(&mut window);
    assert_eq!(find(&mut window, GREEN).0, 0);
    let (far, ball) = find(&mut window, RED);
    assert!(far > 0);

    press(&mut window, "View");
    press(&mut window, "Headlight");
    wait(&mut window, "the light", |r| r.headlight);
    redraw(&mut window);
    assert!(find(&mut window, GREEN).0 > 0);
    save_picture(&mut window, "view.png");
    press(&mut window, "Collision");
    wait(&mut window, "no collision", |r| !r.controls.collision);
    press(&mut window, "Back to the world's own settings");
    wait(&mut window, "the world's own light", |r| {
        !r.headlight && r.controls == Controls::default()
    });
    redraw(&mut window);
    assert_eq!(find(&mut window, GREEN).0, 0);

    // From a tilted view to the horizon, and back.
    let up = |r: &Report| r.camera.map_or(0., |c| c.view[5]);
    window.state().tab().engine.send(Command::Look([0., 1.]));
    wait(&mut window, "a tilted view", |r| up(r) < 0.99);
    window.state().tab().engine.send(Command::Look([0., 0.]));
    redraw(&mut window);
    press(&mut window, "Level the view");
    wait(&mut window, "a level view", |r| up(r) > 0.9999);
    press(&mut window, "View");
    press(&mut window, "Back to the viewpoint");
    redraw(&mut window);
    press(&mut window, "View");

    window.get_by_label("Copy as a Viewpoint").click();
    let copied = (0..3).find_map(|_| {
        window.step();
        let commands = &window.output().platform_output.commands;
        commands.iter().find_map(|command| match command {
            egui::OutputCommand::CopyText(text) => Some(text.clone()),
            _ => None,
        })
    });
    assert!(copied.unwrap().contains("position='0 0 12'"));

    // Two clicks on the ball go to it, and two beside it show both again.
    clicks(&mut window, ball, 2);
    let (near, middle) = find(&mut window, RED);
    assert!(near > far * 2, "{far} {near}");
    let field = window.get_by_label("World").rect();
    assert!((middle - field.center()).length() < 4., "{middle}");
    clicks(&mut window, field.left_top() + egui::vec2(20., 20.), 2);
    let (both, _) = find(&mut window, RED);
    assert!(both < near / 2, "{near} {both}");
}

#[test]
fn a_tileset_shows_the_detail_the_view_needs() {
    let mut window = open("tiles/tileset.json");
    let loaded = |r: &Report| title(r) == "tiles" && r.camera.is_some() && r.pending == 0;
    wait(&mut window, "the tiles", loaded);
    redraw(&mut window);
    const COARSE: [u8; 3] = [255, 0, 0];
    const FINE: [u8; 3] = [0, 255, 0];
    let (near, on_tile) = find(&mut window, FINE);
    assert!(near > 20_000, "{near}");
    // The text that counts the errors is red too.
    const TEXT: usize = 400;
    assert!(find(&mut window, COARSE).0 < TEXT);
    let messages = format!("{:?}", window.state().tab().messages);
    assert_eq!(messages.matches("gone.glb").count(), 1, "{messages}");

    // The coarse tile takes over far away.
    window.state().tab().engine.send(Command::Zoom(-1.8));
    redraw(&mut window);
    redraw(&mut window);
    let far = find(&mut window, COARSE).0;
    assert!((TEXT..near / 9).contains(&far), "{far}");
    assert_eq!(find(&mut window, FINE).0, 0);

    // The tiles are objects of the world: a double click goes to one.
    clicks(&mut window, on_tile, 2);
    std::thread::sleep(Duration::from_secs(2));
    redraw(&mut window);
    redraw(&mut window);
    let again = find(&mut window, FINE).0;
    assert!(again > 20_000, "{again}");
}

#[test]
fn the_nodes_of_a_world_are_shown_and_found() {
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    redraw(&mut window);
    keys(&mut window, egui::Modifiers::COMMAND, egui::Key::I);
    let rows = |n: usize| move |r: &Report| r.tree.as_ref().is_some_and(|t| t.rows.len() == n);
    wait(&mut window, "the root nodes", rows(7));
    redraw(&mut window);
    press(&mut window, "Open Transform");
    wait(&mut window, "the box's nodes", rows(9));
    redraw(&mut window);
    press(&mut window, "TouchSensor Touch");
    let over = |now: &'static str| {
        move |r: &Report| {
            let values = r.tree.iter().flat_map(|tree| &tree.values);
            values
                .into_iter()
                .any(|v| v.name == "isOver" && v.text == now)
        }
    };
    wait(&mut window, "its fields", over("false"));
    redraw(&mut window);
    window.get_by_label("isOver");
    let on_box = find(&mut window, [255, 0, 0]).1;
    window.hover_at(on_box);
    wait(&mut window, "a field that changes", over("true"));

    // A click finds the node and does not follow the link.
    press(&mut window, "Find");
    let on_link = find(&mut window, [0, 255, 0]).1;
    click(&mut window, on_link);
    wait(&mut window, "the picture's nodes", rows(11));
    redraw(&mut window);
    window.get_by_label("Close Anchor");
    let selected = |window: &Window| {
        let tree = window.state().tab().engine.report().tree.clone().unwrap();
        let row = tree.rows.iter().position(|r| Some(r.node) == tree.selected);
        row.map(|i| (tree.rows[i].depth, tree.rows[i].node_type.clone()))
    };
    assert_eq!(selected(&window), Some((2, "Shape".into())));
    save_picture(&mut window, "scene.png");
    std::thread::sleep(Duration::from_millis(500));
    redraw(&mut window);
    assert_eq!(title(&window.state().tab().engine.report()), "Test room");

    // Another world starts with its root nodes.
    window.state_mut().tab_mut().reload();
    wait(&mut window, "the root nodes again", rows(7));
}

#[test]
fn objects_are_hidden_and_shown() {
    const RED: [u8; 3] = [255, 0, 0];
    const GREEN: [u8; 3] = [0, 255, 0];
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    redraw(&mut window);
    keys(&mut window, egui::Modifiers::COMMAND, egui::Key::I);
    wait(&mut window, "the nodes", |r| r.tree.is_some());
    redraw(&mut window);
    press(&mut window, "Find");
    let on_box = find(&mut window, RED).1;
    click(&mut window, on_box);
    let hidden = |n: usize| move |r: &Report| r.tree.as_ref().is_some_and(|t| t.hidden.len() == n);
    wait(&mut window, "the shape", |r| {
        r.tree.as_ref().is_some_and(|t| t.selected.is_some())
    });
    let mut after = |button: &str, count| {
        redraw(&mut window);
        press(&mut window, button);
        wait(&mut window, button, hidden(count));
        redraw(&mut window);
        save_picture(&mut window, &format!("{button}.png"));
        [RED, GREEN].map(|colour| find(&mut window, colour).0 > 1000)
    };
    assert_eq!(after("Hide", 1), [false, true]);
    assert_eq!(after("Show", 0), [true, true]);
    assert_eq!(after("Show only", 1), [true, false]);
    assert_eq!(after("Show all", 0), [true, true]);
}

#[test]
fn a_field_is_changed_by_hand() {
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    redraw(&mut window);
    keys(&mut window, egui::Modifiers::COMMAND, egui::Key::I);
    wait(&mut window, "the nodes", |r| r.tree.is_some());
    redraw(&mut window);
    press(&mut window, "Find");
    let (whole, on_box) = find(&mut window, [255, 0, 0]);
    click(&mut window, on_box);
    let value = |name: &'static str, now: &'static str| {
        move |r: &Report| {
            let values = r.tree.iter().flat_map(|tree| &tree.values);
            values.into_iter().any(|v| v.name == name && v.text == now)
        }
    };
    wait(&mut window, "the shape", value("visible", "true"));
    redraw(&mut window);
    press(&mut window, "visible");
    wait(&mut window, "the change", value("visible", "false"));
    redraw(&mut window);
    assert!(find(&mut window, [255, 0, 0]).0 < 1000);

    press(&mut window, "visible");
    wait(&mut window, "the change back", value("visible", "true"));
    press(&mut window, "Transform");
    wait(&mut window, "its scale", value("scale", "1 1 1"));
    redraw(&mut window);

    let enter = |window: &mut Window, text: &str| {
        let input = window.get_by_role_and_label(egui::Role::TextInput, "scale");
        input.focus();
        window.run_steps(2);
        window.key_press_modifiers(egui::Modifiers::COMMAND, egui::Key::A);
        window.run_steps(2);
        let input = window.get_by_role_and_label(egui::Role::TextInput, "scale");
        input.type_text(text);
        window.run_steps(2);
        window.key_press(egui::Key::Enter);
        window.run_steps(2);
    };
    enter(&mut window, "0.5 0.5");
    wait(&mut window, "the reason", |r| {
        r.tree.as_ref().is_some_and(|t| t.refused.is_some())
    });
    enter(&mut window, "0.5 0.5 0.5");
    wait(&mut window, "the new scale", value("scale", "0.5 0.5 0.5"));
    redraw(&mut window);
    save_picture(&mut window, "edit.png");
    let half = find(&mut window, [255, 0, 0]).0;
    assert!(half > 1000 && half < whole / 2, "{whole} then {half}");
    let report = window.state().tab().engine.report();
    assert!(report.tree.as_ref().unwrap().refused.is_none());
}

#[test]
fn a_file_that_is_no_world_says_what_it_is() {
    let folder = Folder::new("no-world");
    std::fs::create_dir(folder.0.join("folder.x3d")).unwrap();
    std::fs::write(folder.0.join("empty.x3d"), "").unwrap();
    std::fs::write(folder.0.join("notes.txt"), "Buy milk").unwrap();
    let mut window = open("next.x3d");
    wait(&mut window, "the world", |r| title(r) == "Next room");
    keys(&mut window, egui::Modifiers::COMMAND, egui::Key::I);
    wait(&mut window, "the nodes", |r| r.tree.is_some());
    for (name, reason) in [
        ("folder.x3d", "this is a folder, not a file"),
        ("empty.x3d", "the file is empty"),
        ("notes.txt", "neither an X3D nor a VRML world"),
    ] {
        let url = location::file(&folder.0.join(name)).unwrap();
        window.state_mut().tab_mut().open(url);
        wait_past_errors(&mut window, reason, |r| r.failed.as_deref() == Some(reason));
        window.run_steps(3);
        window.get_by_label(reason);
        // The world before it still runs, but is not the one shown.
        window.get_by_label("There is no world here.");
    }
    let server = serve(Default::default());
    window
        .state_mut()
        .tab_mut()
        .open(server.join("a.x3d").unwrap());
    let reason = "the server has no such file";
    wait_past_errors(&mut window, reason, |r| r.failed.as_deref() == Some(reason));
}

#[test]
fn a_small_window_has_every_control() {
    let mut window = egui_kittest::Harness::builder()
        .with_size([400., 300.])
        .wgpu_setup(x3d_browser::app::wgpu_setup())
        .build_eframe(|cc| x3d_browser::app::App::new(cc, Some(world("room.x3d"))).unwrap());
    wait(&mut window, "the world", |r| {
        title(r) == "Test room" && r.viewpoints.len() == 2
    });
    redraw(&mut window);
    // It tells of an error on a machine without sound.
    let messages = window.get_by_label_contains("Messages").accesskit_node();
    let messages = messages.label().unwrap();
    let inside = |window: &Window, name: &str| {
        let all = egui::Rect::from_min_size(egui::Pos2::ZERO, egui::vec2(400., 300.));
        let rect = window.get_by_label(name).rect();
        assert!(all.contains_rect(rect), "{name} is at {rect}");
        rect
    };
    let names = [
        "Pause",
        "Viewpoint",
        "Next viewpoint",
        "Navigation type",
        "View",
        "View all",
        messages.as_str(),
        "Sound",
    ];
    let rects = names.map(|name| inside(&window, name));
    for (i, rect) in rects.iter().enumerate() {
        let over = rects[..i].iter().position(|other| other.intersects(*rect));
        assert_eq!(over.map(|over| names[over]), None, "under {}", names[i]);
    }
    keys(&mut window, egui::Modifiers::COMMAND, egui::Key::I);
    assert!(window.get_by_label("World").rect().height() > 40.);
    keys(&mut window, egui::Modifiers::COMMAND, egui::Key::I);

    keys(&mut window, egui::Modifiers::NONE, egui::Key::F1);
    inside(&window, "In the world");
    inside(&window, "Close");
    save_picture(&mut window, "small.png");
    keys(&mut window, egui::Modifiers::NONE, egui::Key::Escape);
    press(&mut window, "Menu");
    press(&mut window, "Settings…");
    inside(&window, "Play sound");
    inside(&window, "Close");
}

#[derive(Debug)]
struct Dropped(std::path::PathBuf);
impl egui::DroppedFile for Dropped {
    fn path(&self) -> &std::path::Path {
        &self.0
    }
    fn bytes(&self) -> Result<Vec<u8>, String> {
        std::fs::read(&self.0).map_err(|error| error.to_string())
    }
}

#[test]
fn a_file_takes_the_keys_from_the_address() {
    let mut window = open("next.x3d");
    wait(&mut window, "the world", |r| title(r) == "Next room");
    keys(&mut window, egui::Modifiers::COMMAND, egui::Key::L);
    assert!(window.get_by_label("Address").is_focused());
    let path = std::fs::canonicalize("tests/worlds/fly.x3d").unwrap();
    let file = std::sync::Arc::new(Dropped(path));
    window.input_mut().dropped_files.push(file);
    wait(&mut window, "the dropped world", |r| title(r) == "Fly room");
    assert!(!window.get_by_label("Address").is_focused());
}
