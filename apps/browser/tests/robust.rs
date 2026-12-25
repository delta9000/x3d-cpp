//! Loads that hang, worlds that hang, files that change and devices that go.
use eframe::egui::{self, Pos2, Vec2};
use egui_kittest::kittest::Queryable;
use std::{
    io::{Read, Write},
    net::TcpListener,
    sync::atomic::Ordering,
    thread,
    time::{Duration, Instant},
};
use x3d_browser::{
    engine::{Command, Engine, Report, Setup},
    inspect::Inspect,
    location,
    store::Store,
    view::Controls,
    world::Surface,
};
use x3d_wgpu::gpu::Gpu;

mod common;
use common::*;

const RED: [u8; 3] = [255, 0, 0];

// How many pixels have a colour, and where their middle is.
fn count(pixels: impl Iterator<Item = [u8; 4]>, width: usize, colour: [u8; 3]) -> (usize, Pos2) {
    let (mut count, mut sum) = (0, Vec2::ZERO);
    for (i, p) in pixels.enumerate() {
        if (0..3).all(|c| p[c].abs_diff(colour[c]) < 12) {
            count += 1;
            sum += Vec2::new((i % width) as f32, (i / width) as f32);
        }
    }
    (count, (sum / count.max(1) as f32).to_pos2())
}
#[test]
fn escape_stops_a_load() {
    let listener = TcpListener::bind("127.0.0.1:0").unwrap();
    let silent = format!("http://{}/a.x3d", listener.local_addr().unwrap());
    let silent = url::Url::parse(&silent).unwrap();
    let server = thread::spawn(move || {
        let (mut stream, _) = listener.accept().unwrap();
        let _ = stream.read(&mut [0; 4096]);
        let reply = b"HTTP/1.1 200 OK\r\nContent-Length: 4096\r\n\r\n<X3D ";
        stream.write_all(reply).unwrap();
        // Ends when the browser hangs up.
        while stream.read(&mut [0; 64]).is_ok_and(|n| n > 0) {}
    });
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    window.state_mut().tab_mut().open(silent);
    wait(&mut window, "bytes", |r| {
        r.progress() == Some((5, Some(4096)))
    });
    window.step();
    window.get_by_label_contains("1 of 4 KiB");
    window.key_press(egui::Key::Escape);
    window.step();
    window.step();
    server.join().unwrap();
    let report = window.state().tab().engine.report();
    assert!(report.loading.is_none() && report.error.is_none());
    assert_eq!(title(&report), "Test room");
    drop(report);
    let url = window.state().tab().url().cloned();
    assert_eq!(
        url,
        Some(world("room.x3d")),
        "the address is another world's"
    );
}

fn hang(window: &mut Window) {
    let time = Duration::from_secs(60);
    window.state().tab().engine.send(Command::Hang(time));
    wait(window, "silence", |r| r.unresponsive().is_some());
}

#[test]
fn a_stuck_world_can_be_left() {
    let mut window = open("fly.x3d");
    wait(&mut window, "the world", |r| title(r) == "Fly room");
    redraw(&mut window);
    hang(&mut window);
    window.run_steps(3);
    window.get_by_label_contains("No response for");
    window.get_by_label("Close the world").click();
    window.step();
    window.step();
    assert!(window.state().tab().engine.report().world.is_none());
    // Another world runs while the old one is still at it.
    let start = Instant::now();
    window.state_mut().tab_mut().open(world("room.x3d"));
    wait_past_errors(&mut window, "the next world", |r| title(r) == "Test room");
    redraw(&mut window);
    assert!(find(&mut window, RED).0 > 5000);
    assert!(start.elapsed().as_secs() < 40, "{:?}", start.elapsed());

    // Closing the window does not wait for a stuck world either.
    hang(&mut window);
    let start = Instant::now();
    drop(window);
    assert!(start.elapsed().as_secs() < 2, "{:?}", start.elapsed());
}

#[test]
fn a_changed_file_loads_again() {
    let folder = std::env::temp_dir().join(format!("x3d-browser-{}", std::process::id()));
    std::fs::create_dir_all(&folder).unwrap();
    let path = folder.join("fly.x3d");
    let text = std::fs::read_to_string("tests/worlds/fly.x3d").unwrap();
    std::fs::write(&path, &text).unwrap();
    let mut window = start(Some(location::file(&path).unwrap()), Store::default());
    wait(&mut window, "the world", |r| title(r) == "Fly room");
    redraw(&mut window);
    let bound = |i: usize| move |r: &Report| r.viewpoints.get(i).is_some_and(|v| v.bound);
    window.state().tab().engine.send(Command::Viewpoint(1));
    wait(&mut window, "the second viewpoint", bound(1));
    let controls = Controls {
        headlight: Some(true),
        speed: 3.,
        collision: false,
        ..Controls::default()
    };
    window
        .state()
        .tab()
        .engine
        .send(Command::Controls(controls));
    window.state().tab().engine.send(Command::Zoom(0.1));
    // How far a turn goes depends on how fast the pictures come.
    let start = Instant::now();
    while find(&mut window, RED).1.x > 380. {
        assert!(start.elapsed().as_secs() < 60);
        window.state().tab().engine.send(Command::Look([0.3, 0.]));
        redraw(&mut window);
    }
    window.state().tab().engine.send(Command::Look([0., 0.]));
    redraw(&mut window);
    let (size, place) = find(&mut window, RED);

    // Half a file, as an editor leaves it for a moment, is told of and no more.
    std::fs::write(&path, &text[..text.len() / 2]).unwrap();
    wait_past_errors(&mut window, "the error", |r| r.error.is_some());
    assert_eq!(title(&window.state().tab().engine.report()), "Fly room");
    std::fs::write(&path, text.replace("Fly room", "New room")).unwrap();
    wait_past_errors(&mut window, "the new world", |r| title(r) == "New room");
    redraw(&mut window);
    thread::sleep(Duration::from_millis(1500));
    redraw(&mut window);
    let (size_after, place_after) = find(&mut window, RED);
    assert!(window.state().tab().engine.report().error.is_none());
    assert!(bound(1)(&window.state().tab().engine.report()));
    assert_eq!(window.state().tab().engine.report().controls, controls);
    assert!(size > 1000 && place.x < 390., "{size} {place}");
    assert!(size.abs_diff(size_after) < size / 50, "{size} {size_after}");
    assert!((place - place_after).length() < 2., "{place} {place_after}");

    // The open nodes stay open, the selected one selected, and a program that
    // was let in may come back.
    window.state().tab().engine.send(Command::Serve(true));
    let token = |r: &Report| r.remote.as_ref().map(|remote| remote.token.clone());
    wait(&mut window, "the listener", |r| token(r).is_some());
    let let_in = token(&window.state().tab().engine.report());
    keys(&mut window, egui::Modifiers::COMMAND, egui::Key::I);
    let tree = |r: &Report| r.tree.clone();
    wait(&mut window, "the nodes", |r| tree(r).is_some());
    let first = tree(&window.state().tab().engine.report()).unwrap();
    let parent = first.rows.iter().find(|r| r.has_children).unwrap().node;
    for command in [Inspect::Open(parent, true), Inspect::Select(parent)] {
        window.state().tab().engine.send(Command::Inspect(command));
    }
    let open = first.rows.len() + 1;
    wait(&mut window, "its children", |r| {
        tree(r).is_some_and(|t| t.rows.len() >= open && t.selected == Some(parent))
    });
    std::fs::write(&path, text.replace("Fly room", "Last room")).unwrap();
    wait(&mut window, "the last world", |r| title(r) == "Last room");
    wait(&mut window, "its nodes", |r| tree(r).is_some());
    let last = tree(&window.state().tab().engine.report()).unwrap();
    let still = token(&window.state().tab().engine.report());
    std::fs::remove_dir_all(&folder).unwrap();
    assert_eq!(still, let_in);
    assert!(last.rows.len() >= open && last.selected.is_some_and(|node| node != parent));
}

fn draw(size: [u32; 2]) -> Command {
    let surface = Surface { size, scale: 1. };
    let tree = false;
    Command::Draw {
        surface,
        tree,
        shown: Default::default(),
    }
}
fn setup() -> Setup {
    let gpu = Gpu::new().unwrap();
    Setup::new(gpu.device, gpu.queue, || {})
}
// Asks for pictures until one is the device's, and counts its red.
fn picture(engine: &Engine, setup: &Setup) -> usize {
    let size = [320, 240];
    let from = engine.report().picture.as_ref().map_or(0, |p| p.number);
    let start = Instant::now();
    let picture = loop {
        engine.send(draw(size));
        thread::sleep(Duration::from_millis(20));
        let report = engine.report();
        assert!(start.elapsed().as_secs() < 60, "{:?}", report.error);
        if let Some(picture) = report.picture.clone()
            && picture.number > from + 2
            && picture.view.texture().width() == size[0]
        {
            break picture;
        }
    };
    let device = Gpu::from_device(setup.device.clone(), setup.queue.clone()).unwrap();
    let encoder = device.device.create_command_encoder(&Default::default());
    let pixels = x3d_wgpu::feed::Scene::readback(&device, encoder, picture.view.texture()).unwrap();
    let pixels = pixels.as_chunks().0.iter().map(|&[r, g, b]| [r, g, b, 255]);
    count(pixels, size[0] as usize, RED).0
}

#[test]
fn a_lost_device_is_replaced() {
    let first = setup();
    let engine = Engine::new(first.clone());
    engine.send(Command::Open(world("fly.x3d")));
    let before = picture(&engine, &first);
    assert!(before > 1000, "{before}");
    engine.send(Command::Viewpoint(1));
    let second = picture(&engine, &first);
    assert!(second < before, "{second}");

    first.device.destroy();
    // The next picture tells, and the world goes on with nothing to draw on.
    let start = Instant::now();
    while !first.lost.load(Ordering::Relaxed) {
        assert!(start.elapsed().as_secs() < 60);
        engine.send(draw([320, 240]));
        thread::sleep(Duration::from_millis(50));
    }
    let next = setup();
    engine.send(Command::Renew(next.clone()));
    let after = picture(&engine, &next);
    assert!(after.abs_diff(second) < 20, "{second} {after}");
    assert_eq!(title(&engine.report()), "Fly room");

    // A world that loses every device is closed.
    engine.send(Command::Renew(setup()));
    let start = Instant::now();
    while engine.report().world.is_some() {
        assert!(start.elapsed().as_secs() < 60);
        thread::sleep(Duration::from_millis(5));
    }
    assert!(engine.report().failed.as_ref().unwrap().contains("twice"));
}

#[test]
fn an_old_picture_is_known_as_one() {
    let engine = Engine::new(setup());
    engine.send(Command::Open(world("fly.x3d")));
    let start = Instant::now();
    let mut old = None;
    let mut seen = false;
    loop {
        let report = engine.report();
        assert!(start.elapsed().as_secs() < 60, "{:?}", report.error);
        let number = report.picture.as_ref().map(|p| p.number);
        if title(&report) == "Fly room" {
            assert!(!report.stale, "the first world has no picture before it");
            if number.is_some() && old.is_none() {
                old = number;
                drop(report);
                // Its Text needs a shader of its own, so the picture takes a while.
                engine.send(Command::Open(world("own-font.x3d")));
            }
        } else if title(&report) == "Own fonts" {
            seen |= report.stale;
            if !report.stale {
                assert!(number > old);
                break;
            }
        }
        thread::sleep(Duration::from_micros(100));
    }
    assert!(seen);
}

// Asks for a picture as often as this for two seconds. How many came, and the
// lines the world printed meanwhile.
fn watch(engine: &Engine, every: u64) -> (u64, usize) {
    let seen = |r: &Report| (r.picture.as_ref().unwrap().number, r.printed.len());
    let (pictures, lines) = seen(&engine.report());
    let start = Instant::now();
    while start.elapsed().as_secs() < 2 {
        engine.send(draw([320, 240]));
        thread::sleep(Duration::from_millis(every));
    }
    let now = seen(&engine.report());
    (now.0 - pictures, now.1 - lines)
}

#[test]
fn a_still_world_is_drawn_again_only_for_a_change() {
    let setup = setup();
    let engine = Engine::new(setup.clone());
    engine.send(Command::Open(world("look.x3d")));
    picture(&engine, &setup);
    // The headlight may still go on or off in the first pictures.
    let (pictures, _) = watch(&engine, 16);
    assert!((4..=9).contains(&pictures), "{pictures}");

    // What the user does shows at once.
    let number = |engine: &Engine| engine.report().picture.as_ref().unwrap().number;
    let mut waits = Vec::new();
    for _ in 0..10 {
        let (before, start) = (number(&engine), Instant::now());
        engine.send(Command::Viewpoint(0));
        engine.send(draw([320, 240]));
        while number(&engine) == before {
            assert!(start.elapsed().as_secs() < 60);
            thread::sleep(Duration::from_millis(1));
        }
        waits.push(start.elapsed());
    }
    waits.sort();
    assert!(waits[5].as_millis() < 150, "{waits:?}");
}

#[test]
fn a_slow_window_gets_one_tick_for_each_picture() {
    let setup = setup();
    let engine = Engine::new(setup.clone());
    engine.send(Command::Open(world("ticks.x3d")));
    picture(&engine, &setup);
    let (pictures, ticks) = watch(&engine, 100);
    assert!(pictures >= 10, "{pictures}");
    assert!(
        ticks > 0 && ticks as u64 <= pictures + 2,
        "{ticks} {pictures}"
    );

    // A world nobody looks at goes on without pictures.
    let ticks = |engine: &Engine| engine.report().printed.len();
    let before = ticks(&engine);
    thread::sleep(Duration::from_secs(2));
    assert!(ticks(&engine) > before + 10);
}
