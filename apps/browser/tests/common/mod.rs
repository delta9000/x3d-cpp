//! Drives the whole browser on whatever Vulkan device there is, without a display.
#![allow(dead_code)] // Each test file uses its part.
use eframe::egui::{self, Pos2, Vec2};
use egui_kittest::{
    Harness,
    kittest::{NodeT, Queryable},
};
use std::{
    collections::HashMap,
    io::{Read, Write},
    net::TcpListener,
    path::{Path, PathBuf},
    time::{Duration, Instant},
};
use url::Url;
use x3d_browser::{app, engine::Report, location, store::Store};

pub type Window<'a> = Harness<'a, app::App>;

pub fn world(name: &str) -> Url {
    location::file(&Path::new("tests/worlds").join(name)).unwrap()
}
pub fn open(name: &str) -> Window<'static> {
    start(Some(world(name)), Store::default())
}
pub fn start(address: Option<Url>, store: Store) -> Window<'static> {
    Harness::builder()
        .with_size([800., 600.])
        .wgpu_setup(app::wgpu_setup())
        .build_eframe(move |cc| app::App::with_store(cc, address, store).unwrap())
}

/// Serves files by their paths until the test ends.
pub fn serve(files: HashMap<&'static str, &'static [u8]>) -> Url {
    let listener = TcpListener::bind("127.0.0.1:0").unwrap();
    let url = format!("http://{}/", listener.local_addr().unwrap());
    std::thread::spawn(move || {
        for stream in listener.incoming() {
            let mut stream = stream.unwrap();
            let mut request = [0; 4096];
            let read = stream.read(&mut request).unwrap_or(0);
            let request = String::from_utf8_lossy(&request[..read]).into_owned();
            let path = request.split(' ').nth(1).unwrap_or("");
            let path = path.split('?').next().unwrap();
            let (status, body) = match files.get(path) {
                Some(body) => ("200 OK", *body),
                None => ("404 Not Found", &b""[..]),
            };
            let length = body.len();
            let head = format!(
                "HTTP/1.1 {status}\r\nContent-Length: {length}\r\nConnection: close\r\n\r\n"
            );
            let _ = stream.write_all(&[head.as_bytes(), body].concat());
        }
    });
    Url::parse(&url).unwrap()
}

/// A folder that goes away with the test.
pub struct Folder(pub PathBuf);
impl Folder {
    pub fn new(name: &str) -> Self {
        let name = format!("x3d-browser-{name}-{}", std::process::id());
        let folder = std::env::temp_dir().join(name);
        std::fs::create_dir_all(&folder).unwrap();
        Self(folder)
    }
    pub fn store(&self) -> Store {
        Store::within(&self.0)
    }
}
impl Drop for Folder {
    fn drop(&mut self) {
        let _ = std::fs::remove_dir_all(&self.0);
    }
}

// Runs the window until the engine reports what is expected.
pub fn wait(window: &mut Window, what: &str, done: impl Fn(&Report) -> bool) {
    run(window, what, false, done);
}
/// Waits through errors, or for one.
pub fn wait_past_errors(window: &mut Window, what: &str, done: impl Fn(&Report) -> bool) {
    run(window, what, true, done);
}
fn run(window: &mut Window, what: &str, errors: bool, done: impl Fn(&Report) -> bool) {
    let start = Instant::now();
    while !done(&window.state().tab().engine.report()) {
        let report = window.state().tab().engine.report();
        let error = report.failed.clone().or_else(|| report.error.clone());
        let late = start.elapsed().as_secs() > 60;
        drop(report);
        assert!(
            (errors || error.is_none()) && !late,
            "waiting for {what}: {error:?}"
        );
        window.step();
        std::thread::sleep(Duration::from_millis(5));
    }
    // The window shows what was waited for.
    window.step();
}
// Runs until a picture asked for from now on is shown.
pub fn redraw(window: &mut Window) {
    let number = |r: &Report| r.picture.as_ref().map_or(0, |p| p.number);
    let next = number(&window.state().tab().engine.report()) + 3;
    wait(window, "a picture", |r| number(r) >= next);
    window.step();
}

/// What the window shows. The harness gives up on a device that takes 10 seconds,
/// and Windows takes longer to compile a world's shaders for the processor.
pub fn image(window: &mut Window) -> image::RgbaImage {
    let device = &window.state().render.device;
    device.poll(wgpu::PollType::wait_indefinitely()).unwrap();
    window.render().unwrap()
}

// How many pixels of the window have a colour, and where their middle is.
pub fn find(window: &mut Window, colour: [u8; 3]) -> (usize, Pos2) {
    let image = image(window);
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

pub fn click(window: &mut Window, at: Pos2) {
    clicks(window, at, 1);
}
pub fn clicks(window: &mut Window, at: Pos2, times: usize) {
    window.hover_at(at);
    redraw(window);
    // Pressed and released within one frame, as a tap can be.
    for pressed in [true, false].repeat(times) {
        window.input_mut().events.push(egui::Event::PointerButton {
            pos: at,
            button: egui::PointerButton::Primary,
            pressed,
            modifiers: egui::Modifiers::NONE,
        });
    }
    redraw(window);
}

pub fn title(report: &Report) -> &str {
    report.world.as_ref().map_or("", |(_, title)| title)
}

/// Clicks the control with this name, and lets the window answer.
pub fn press(window: &mut Window, name: &str) {
    window.get_by_label(name).click();
    window.run_steps(3);
}
/// Whether a click on the control with this name does something.
pub fn enabled(window: &Window, name: &str) -> bool {
    let control = window.query_by_label(name);
    control.is_some_and(|control| !control.accesskit_node().is_disabled())
}
/// Waits until the world asks for something that this button allows.
pub fn asked(window: &mut Window, name: &str) {
    let from = Instant::now();
    while !enabled(window, name) {
        assert!(from.elapsed().as_secs() < 20, "{name} is not asked");
        redraw(window);
    }
}
pub fn keys(window: &mut Window, modifiers: egui::Modifiers, key: egui::Key) {
    window.key_press_modifiers(modifiers, key);
    window.run_steps(3);
}
pub fn save_picture(window: &mut Window, name: &str) {
    if let Ok(path) = std::env::var("X3D_BROWSER_OUT") {
        let path = Path::new(&path).with_file_name(name);
        image(window).save(path).unwrap();
    }
}
