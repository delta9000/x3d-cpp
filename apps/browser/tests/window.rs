//! The whole browser on whatever Vulkan device there is, without a display.
use eframe::egui::{self, Pos2, Vec2};
use egui_kittest::{Harness, kittest::Queryable};
use std::{
    path::Path,
    time::{Duration, Instant},
};
use x3d::ViewpointStep;
use x3d_browser::{
    app,
    engine::{Command, Report},
    location,
};

type Window<'a> = Harness<'a, app::App>;

fn open(world: &str) -> Window<'static> {
    let url = location::file(&Path::new("tests/worlds").join(world)).unwrap();
    Harness::builder()
        .with_size([800., 600.])
        .wgpu_setup(app::wgpu_setup())
        .build_eframe(move |cc| app::App::new(cc, Some(url)).unwrap())
}

// Runs the window until the engine reports what is expected.
fn wait(window: &mut Window, what: &str, done: impl Fn(&Report) -> bool) {
    let start = Instant::now();
    while !done(&window.state().engine.report()) {
        let report = window.state().engine.report();
        let (error, late) = (report.error.clone(), start.elapsed().as_secs() > 60);
        drop(report);
        assert!(error.is_none() && !late, "waiting for {what}: {error:?}");
        window.step();
        std::thread::sleep(Duration::from_millis(5));
    }
}
// Runs until a picture asked for from now on is shown.
fn redraw(window: &mut Window) {
    let number = |r: &Report| r.picture.as_ref().map_or(0, |p| p.number);
    let next = number(&window.state().engine.report()) + 3;
    wait(window, "a picture", |r| number(r) >= next);
    window.step();
}

// How many pixels of the window have a colour, and where their middle is.
fn find(window: &mut Window, colour: [u8; 3]) -> (usize, Pos2) {
    let image = window.render().unwrap();
    if let Ok(path) = std::env::var("X3D_BROWSER_OUT") {
        image.save(path).unwrap();
    }
    let near = |p: &[u8; 4]| (0..3).all(|c| p[c].abs_diff(colour[c]) < 12);
    let (mut count, mut sum) = (0, Vec2::ZERO);
    for (x, y, pixel) in image.enumerate_pixels() {
        if near(&pixel.0) {
            count += 1;
            sum += Vec2::new(x as f32, y as f32);
        }
    }
    (count, (sum / count.max(1) as f32).to_pos2())
}

fn click(window: &mut Window, at: Pos2) {
    window.hover_at(at);
    redraw(window);
    // Pressed and released within one frame, as a tap can be.
    for pressed in [true, false] {
        window.event(egui::Event::PointerButton {
            pos: at,
            button: egui::PointerButton::Primary,
            pressed,
            modifiers: egui::Modifiers::NONE,
        });
    }
    redraw(window);
}

fn title(report: &Report) -> &str {
    report.world.as_ref().map_or("", |(_, title)| title)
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

    // A Script answers the click.
    click(&mut window, on_box);
    let painted = find(&mut window, [255, 255, 0]).0;
    assert!(painted > 5000, "{painted} {:?}", window.state().messages);
    assert_eq!(find(&mut window, [255, 0, 0]).0, 0);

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

#[test]
fn a_movie_plays_with_its_sound() {
    let mut window = open("movie.x3d");
    wait(&mut window, "the world", |r| title(r) == "Cinema");
    // Red, then blue, then from the start again.
    for colour in [[255, 0, 0], [0, 0, 255], [255, 0, 0]] {
        let start = Instant::now();
        while find(&mut window, colour).0 < 10_000 {
            assert!(start.elapsed().as_secs() < 30, "{colour:?} is not shown");
            redraw(&mut window);
        }
    }
    if std::env::var_os("X3D_BROWSER_SOUND").is_some() {
        wait(&mut window, "sound", |r| r.loudness > 0.05);
    }
    let messages = &window.state().messages;
    let told = messages.iter().filter(|m| m.contains("green.png")).count();
    assert_eq!(told, 1, "{messages:?}");
}

#[test]
fn a_bad_address_leaves_the_world_running() {
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    let field = window.get_by_role(egui::Role::TextInput);
    field.focus();
    window.step();
    window.key_press_modifiers(egui::Modifiers::COMMAND, egui::Key::A);
    window.event(egui::Event::Text("/missing.x3d".into()));
    window.step();
    window.key_press(egui::Key::Enter);
    window.step();
    window.step();
    let report = window.state().engine.report();
    assert!(
        report
            .error
            .as_ref()
            .is_some_and(|e| e.contains("no such file"))
    );
    assert_eq!(title(&report), "Test room");
}

#[test]
fn a_script_titles_the_window_and_steps_reach_the_world() {
    let mut window = open("described.x3d");
    wait(&mut window, "the description", |r| {
        title(r) == "Described 32"
    });
    let bound = |r: &Report| r.navigation.as_ref().and_then(|n| n.viewpoint);
    wait(&mut window, "a viewpoint", |r| bound(r) == Some(0));
    let engine = &window.state().engine;
    engine.send(Command::ViewpointStep(ViewpointStep::Last));
    engine.send(Command::ViewpointStep(ViewpointStep::Previous));
    engine.send(Command::Look([1., 0.]));
    wait(&mut window, "the second", |r| bound(r) == Some(1));
}
