//! Every key and touch gesture that moves the user in a world.
use eframe::egui::{self, Event, Key, Pos2, TouchPhase, Vec2, pos2};
use std::{
    thread,
    time::{Duration, Instant},
};
use x3d::NavMode;
use x3d_browser::{engine::Command, view::Controls};

mod common;
use common::*;

fn enter(world: &str) -> Window<'static> {
    let mut window = open(world);
    wait(&mut window, "the world", |r| r.world.is_some());
    redraw(&mut window);
    window
}
// How many red pixels there are, and their middle.
fn red(window: &mut Window) -> (f32, Pos2) {
    redraw(window);
    let image = window.render().unwrap();
    let (mut count, mut sum) = (0., Vec2::ZERO);
    for (x, y, p) in image.enumerate_pixels() {
        if p[0] > 240 && p[1] < 12 && p[2] < 12 {
            count += 1.;
            sum += Vec2::new(x as f32, y as f32);
        }
    }
    assert!(count > 0., "nothing red");
    (count, (sum / count).to_pos2())
}
// §G.2 of ISO/IEC 19775-1.
#[test]
fn keys_go_from_viewpoint_to_viewpoint() {
    let mut window = enter("fly.x3d");
    click(&mut window, pos2(20., 300.));
    for (key, expected) in [
        (Key::PageDown, 1),
        (Key::PageDown, 2),
        (Key::PageDown, 0),
        (Key::PageUp, 2),
        (Key::PageUp, 1),
        (Key::Home, 0),
        (Key::End, 2),
    ] {
        window.key_press(key);
        wait(&mut window, &format!("{key:?}"), |r| {
            r.viewpoints.get(expected).is_some_and(|v| v.bound)
        });
    }
}

// §G.3: in FLY the arrow keys go forward, back, left and right.
#[test]
fn keys_move_the_user() {
    let mut window = enter("fly.x3d");
    click(&mut window, pos2(20., 300.));
    let (size, place) = red(&mut window);
    for (keys, seen) in [
        ([Key::ArrowUp, Key::W], "larger"),
        ([Key::ArrowDown, Key::S], "smaller"),
        ([Key::ArrowLeft, Key::A], "to the right"),
        ([Key::ArrowRight, Key::D], "to the left"),
    ] {
        for key in keys {
            window.key_down(key);
            let start = Instant::now();
            loop {
                let (size_now, place_now) = red(&mut window);
                let (growth, by) = (size_now / size, place_now.x - place.x);
                let done = match seen {
                    "larger" => growth > 1.05 && by.abs() < 3.,
                    "smaller" => growth < 0.95 && by.abs() < 3.,
                    "to the right" => by > 10.,
                    _ => by < -10.,
                };
                if done {
                    break;
                }
                let late = start.elapsed().as_secs() > 10;
                assert!(!late, "{key:?}: {growth} {by}, not {seen}");
            }
            window.key_up(key);
            let size_now = red(&mut window).0;
            // Released, it stops.
            assert!((red(&mut window).0 / size_now - 1.).abs() < 0.01, "{key:?}");
            window.state().tab().engine.send(Command::ResetView);
            redraw(&mut window);
        }
    }
}

// A gamepad that falls silent does not leave the user travelling.
#[test]
fn travel_ends_by_itself() {
    let mut window = enter("fly.x3d");
    let (size, _) = red(&mut window);
    // How far one goes depends on how fast the pictures come.
    let start = Instant::now();
    while red(&mut window).0 < size * 1.05 {
        assert!(start.elapsed().as_secs() < 60);
        let travel = Command::Travel([1., 0., 0.]);
        window.state().tab().engine.send(travel);
    }
    thread::sleep(Duration::from_millis(500));
    let near = red(&mut window).0;
    thread::sleep(Duration::from_millis(300));
    let later = red(&mut window).0;
    assert!((later / near - 1.).abs() < 0.01, "{near} {later}");
}

fn eye(window: &Window) -> [f32; 3] {
    let report = window.state().tab().engine.report();
    let m = report.camera.as_ref().unwrap().view;
    // The inverse of a rigid world-to-eye matrix.
    [0, 4, 8].map(|i| -(0..3).map(|k| m[i + k] * m[12 + k]).sum::<f32>())
}
fn moved(from: [f32; 3], to: [f32; 3]) -> f32 {
    (0..3)
        .map(|i| (to[i] - from[i]).powi(2))
        .sum::<f32>()
        .sqrt()
}
// Does something, and runs the window until the eye is that far from where it was.
fn goes(window: &mut Window, what: &str, by: f32, act: impl FnOnce(&mut Window)) {
    let (from, start) = (eye(window), Instant::now());
    act(window);
    while moved(from, eye(window)) < by {
        assert!(start.elapsed().as_secs() < 10, "{what}: the eye stays");
        redraw(window);
    }
}

#[test]
fn the_user_moves_in_a_paused_world() {
    let mut window = enter("still.x3d");
    let ticks = |window: &Window| {
        let messages = &window.state().tab().messages;
        let told = messages.iter().filter(|m| m.text.contains("tick"));
        told.map(|m| m.count).sum::<usize>()
    };
    let start = Instant::now();
    while ticks(&window) == 0 {
        assert!(start.elapsed().as_secs() < 20);
        redraw(&mut window);
    }
    press(&mut window, "Pause");
    redraw(&mut window);
    let before = ticks(&window);

    let at = pos2(20., 300.);
    click(&mut window, at);
    for mode in [
        NavMode::Fly,
        NavMode::Walk,
        NavMode::Examine,
        NavMode::Explore,
    ] {
        let send = |window: &Window, command| window.state().tab().engine.send(command);
        let mode = Some(mode);
        send(
            &window,
            Command::Controls(Controls {
                mode,
                ..Default::default()
            }),
        );
        for key in [Key::ArrowUp, Key::A] {
            let what = format!("{mode:?} {key:?}");
            goes(&mut window, &what, 0.2, |w| w.key_down(key));
            window.key_up(key);
            redraw(&mut window);
        }
        // A gamepad's stick.
        goes(&mut window, &format!("{mode:?} stick"), 0.05, |w| {
            send(w, Command::Travel([-1., 0., 0.]));
        });
        // The wheel.
        thread::sleep(Duration::from_millis(300));
        redraw(&mut window);
        goes(&mut window, &format!("{mode:?} wheel"), 0.05, |w| {
            send(w, Command::Zoom(0.1));
        });
        send(&window, Command::ResetView);
        redraw(&mut window);
    }

    // To another viewpoint, on the way for a second.
    let from = eye(&window);
    goes(&mut window, "the way to a viewpoint", 1., |w| {
        w.key_press(Key::PageDown)
    });
    assert!(eye(&window)[0] > from[0]);
    thread::sleep(Duration::from_millis(1100));
    redraw(&mut window);
    let there = eye(&window);
    assert!((there[0] - 4.).abs() < 0.01, "{there:?}");

    // The world has stood still, and goes on.
    assert_eq!(ticks(&window), before);
    press(&mut window, "Resume");
    let start = Instant::now();
    while ticks(&window) == before {
        assert!(start.elapsed().as_secs() < 20);
        redraw(&mut window);
    }
}

#[test]
fn a_captured_mouse_turns_the_head_until_it_is_let_go() {
    let mut window = enter("still.x3d");
    // How far to the right the user looks.
    let ahead = |window: &Window| {
        let report = window.state().tab().engine.report();
        -report.camera.as_ref().unwrap().view[2]
    };
    let turn = |window: &mut Window| {
        let before = ahead(window);
        window.event(Event::MouseMoved(Vec2::new(40., 0.)));
        redraw(window);
        ahead(window) - before
    };
    press(&mut window, "View");
    press(&mut window, "FPS mouse look");
    assert_eq!(turn(&mut window), 0.);
    let world = pos2(20., 300.);
    click(&mut window, world);
    assert!(turn(&mut window) > 0.1);
    goes(&mut window, "W", 0.2, |w| w.key_down(Key::W));
    window.key_press(Key::Escape);
    redraw(&mut window);
    let stopped = eye(&window);
    redraw(&mut window);
    assert!(moved(stopped, eye(&window)) < 0.001);
    assert_eq!(turn(&mut window), 0.);

    // A dialog takes the mouse back too.
    press(&mut window, "View");
    press(&mut window, "FPS mouse look");
    click(&mut window, world);
    assert!(turn(&mut window) > 0.05);
    window.key_press(Key::F1);
    window.run_steps(3);
    assert_eq!(turn(&mut window), 0.);
}

// The events of egui-winit: the first finger is the pointer as well.
struct Fingers(Vec<Pos2>);
impl Fingers {
    fn touch(&self, window: &mut Window, finger: usize, phase: TouchPhase) {
        let pos = self.0[finger];
        window.event(Event::Touch {
            device_id: egui::TouchDeviceId(1),
            id: egui::TouchId(finger as u64),
            phase,
            pos,
            force: None,
        });
        if finger > 0 {
            return;
        }
        let button = |pressed| Event::PointerButton {
            pos,
            button: egui::PointerButton::Primary,
            pressed,
            modifiers: egui::Modifiers::NONE,
        };
        match phase {
            TouchPhase::Start => {
                window.event(Event::PointerMoved(pos));
                window.event(button(true));
            }
            TouchPhase::Move => window.event(Event::PointerMoved(pos)),
            _ => {
                window.event(button(false));
                window.event(Event::PointerGone);
            }
        }
    }
    fn start(window: &mut Window, at: &[Pos2]) -> Self {
        let fingers = Self(at.to_vec());
        for finger in 0..at.len() {
            fingers.touch(window, finger, TouchPhase::Start);
            redraw(window);
        }
        fingers
    }
    fn go(&mut self, window: &mut Window, to: &[Pos2]) {
        let from = self.0.clone();
        for step in 1..=5 {
            for finger in 0..to.len() {
                self.0[finger] = from[finger].lerp(to[finger], step as f32 / 5.);
                self.touch(window, finger, TouchPhase::Move);
            }
            redraw(window);
        }
    }
    fn end(self, window: &mut Window) {
        for finger in 0..self.0.len() {
            self.touch(window, finger, TouchPhase::End);
            redraw(window);
        }
    }
}

#[test]
fn fingers_drag_pan_and_pinch() {
    let mut window = enter("fly.x3d");
    let (size, place) = red(&mut window);

    // One finger turns the head, as a drag does.
    let mut finger = Fingers::start(&mut window, &[pos2(100., 300.)]);
    finger.go(&mut window, &[pos2(160., 300.)]);
    finger.end(&mut window);
    let turned = red(&mut window).1.x - place.x;
    assert!(turned.abs() > 30., "{turned}");
    window.state().tab().engine.send(Command::ResetView);
    let (_, back) = red(&mut window);
    assert!((back - place).length() < 2.);

    // Two that move together carry the world with them.
    let at = [pos2(100., 300.), pos2(200., 300.)];
    let mut fingers = Fingers::start(&mut window, &at);
    let by = Vec2::new(60., 0.);
    fingers.go(&mut window, &[at[0] + by, at[1] + by]);
    let (panned_size, panned) = red(&mut window);
    assert!(panned.x - place.x > 15., "{panned} {place}");
    assert!(
        (panned_size / size - 1.).abs() < 0.15,
        "{panned_size} {size}"
    );
    // The finger that stays does not drag.
    let held = Fingers(vec![at[0] + by]);
    fingers.touch(&mut window, 1, TouchPhase::End);
    redraw(&mut window);
    let mut held = held;
    held.go(&mut window, &[at[0]]);
    held.end(&mut window);
    let (_, still) = red(&mut window);
    assert!((still - panned).length() < 2., "{still} {panned}");
    window.state().tab().engine.send(Command::ResetView);

    // Two that part bring it nearer.
    let mut fingers = Fingers::start(&mut window, &at);
    fingers.go(&mut window, &[pos2(90., 300.), pos2(210., 300.)]);
    fingers.end(&mut window);
    let (near, _) = red(&mut window);
    assert!(near > size * 1.2, "{near} {size}");
}

#[test]
fn a_tap_clicks_and_a_pinch_does_not() {
    let mut window = enter("room.x3d");
    let (_, at) = red(&mut window);
    let fingers = Fingers::start(&mut window, &[at, at + Vec2::new(30., 0.)]);
    fingers.end(&mut window);
    redraw(&mut window);
    let painted = |window: &Window| {
        let messages = &window.state().tab().messages;
        messages
            .iter()
            .filter(|m| m.text.contains("painted"))
            .count()
    };
    assert_eq!(painted(&window), 0);
    Fingers::start(&mut window, &[at]).end(&mut window);
    let start = Instant::now();
    while painted(&window) == 0 {
        assert!(start.elapsed().as_secs() < 20);
        redraw(&mut window);
    }
}
