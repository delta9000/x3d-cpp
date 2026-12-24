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
    location,
    store::Store,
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

fn click_the_box(window: &mut Window) {
    let at = find(window, RED).1;
    window.hover_at(at);
    redraw(window);
    for pressed in [true, false] {
        window.event(egui::Event::PointerButton {
            pos: at,
            button: egui::PointerButton::Primary,
            pressed,
            modifiers: egui::Modifiers::NONE,
        });
        window.step();
    }
}

#[test]
fn a_stuck_world_can_be_left() {
    let mut window = open("stuck.x3d");
    wait(&mut window, "the world", |r| title(r) == "Stuck room");
    redraw(&mut window);
    click_the_box(&mut window);
    wait(&mut window, "silence", |r| r.unresponsive().is_some());
    window.step();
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
    window.state_mut().tab_mut().open(world("stuck.x3d"));
    wait(&mut window, "the world", |r| title(r) == "Stuck room");
    redraw(&mut window);
    click_the_box(&mut window);
    wait(&mut window, "silence", |r| r.unresponsive().is_some());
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
    window.state().tab().engine.send(Command::Zoom(0.1));
    window.state().tab().engine.send(Command::Look([0.2, 0.]));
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
    std::fs::remove_dir_all(&folder).unwrap();
    assert!(window.state().tab().engine.report().error.is_none());
    assert!(bound(1)(&window.state().tab().engine.report()));
    assert!(size > 1000 && place.x < 390., "{size} {place}");
    assert!(size.abs_diff(size_after) < size / 50, "{size} {size_after}");
    assert!((place - place_after).length() < 2., "{place} {place_after}");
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
        engine.send(Command::Draw(Surface { size, scale: 1. }));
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
    // The world goes on with nothing to draw on.
    for _ in 0..5 {
        let size = [320, 240];
        engine.send(Command::Draw(Surface { size, scale: 1. }));
        thread::sleep(Duration::from_millis(50));
    }
    assert!(first.lost.load(Ordering::Relaxed));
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
