//! Pointer and keys from the window to the world.
use crate::{
    engine::{Command, Engine},
    inspect::Inspect,
};
use eframe::egui::{Event, EventFilter, Key, PointerButton, Pos2, Response, Ui, Vec2};
use std::collections::HashMap;
use x3d::{Key as WorldKey, Modifiers, NavKey, Pointer, StringKey, ViewpointStep};

#[derive(Default)]
pub struct Input {
    pub(crate) fps: bool,
    captured: bool,
    pointer: Pointer,
    // Two fingers are or were down, so no finger points until all are up.
    fingers: bool,
    // What releases each held key: a character's release can come after Shift's.
    held: HashMap<Key, (Option<WorldKey>, Option<NavKey>)>,
    modifiers: Modifiers,
}

fn nav_key(key: Key) -> Option<NavKey> {
    Some(match key {
        Key::ArrowUp | Key::W => NavKey::Forward,
        Key::ArrowDown | Key::S => NavKey::Back,
        Key::ArrowLeft | Key::A => NavKey::Left,
        Key::ArrowRight | Key::D => NavKey::Right,
        _ => return None,
    })
}

fn action_key(key: Key) -> Option<WorldKey> {
    Some(match key {
        Key::Home => WorldKey::Home,
        Key::End => WorldKey::End,
        Key::PageUp => WorldKey::PageUp,
        Key::PageDown => WorldKey::PageDown,
        Key::ArrowUp => WorldKey::Up,
        Key::ArrowDown => WorldKey::Down,
        Key::ArrowLeft => WorldKey::Left,
        Key::ArrowRight => WorldKey::Right,
        Key::F1 => WorldKey::Function(1),
        Key::F2 => WorldKey::Function(2),
        Key::F3 => WorldKey::Function(3),
        Key::F4 => WorldKey::Function(4),
        Key::F5 => WorldKey::Function(5),
        Key::F6 => WorldKey::Function(6),
        Key::F7 => WorldKey::Function(7),
        Key::F8 => WorldKey::Function(8),
        Key::F9 => WorldKey::Function(9),
        Key::F10 => WorldKey::Function(10),
        Key::F11 => WorldKey::Function(11),
        Key::F12 => WorldKey::Function(12),
        _ => return None,
    })
}

impl Input {
    /// `pixels` is how many pixels of the world one unit of the window has.
    /// While `finding`, a click is not for the world: it finds a node.
    pub fn update(
        &mut self,
        ui: &Ui,
        area: &Response,
        pixels: Vec2,
        engine: &Engine,
        finding: &mut bool,
    ) {
        let walk = engine
            .report()
            .navigation
            .as_ref()
            .is_some_and(|n| matches!(n.mode, x3d::NavMode::Walk | x3d::NavMode::Fly));
        let focused = ui.input(|i| i.focused);
        let escape =
            self.fps && ui.input_mut(|i| i.consume_key(eframe::egui::Modifiers::NONE, Key::Escape));
        if escape || !walk {
            self.fps = false;
        }
        let was_captured = self.captured;
        if self.captured && (!self.fps || !focused || !area.has_focus() || *finding) {
            self.captured = false;
            self.fps = false;
            self.release_all(engine);
        }
        if self.fps && walk && !self.captured && !*finding && focused && area.clicked() {
            area.request_focus();
            self.captured = true;
            self.pointer = Pointer::default();
            engine.send(Command::Pointer(self.pointer));
        }
        use eframe::egui::{CursorGrab, ViewportCommand};
        ui.ctx()
            .send_viewport_cmd(ViewportCommand::CursorGrab(if self.captured {
                CursorGrab::Locked
            } else {
                CursorGrab::None
            }));
        ui.ctx()
            .send_viewport_cmd(ViewportCommand::CursorVisible(!self.captured));
        if self.captured && was_captured {
            let delta = ui.input(|i| {
                i.events
                    .iter()
                    .filter_map(|e| match e {
                        Event::MouseMoved(d) => Some(*d),
                        _ => None,
                    })
                    .fold(Vec2::ZERO, |sum, d| sum + d)
            });
            if delta != Vec2::ZERO {
                engine.send(Command::LookDelta([delta.x * 0.003, -delta.y * 0.003]));
            }
        }
        if !self.fps && !self.touch(ui, area, pixels, engine) {
            self.point(ui, area, pixels, engine, finding);
        }
        if area.clicked() || area.drag_started() || area.is_pointer_button_down_on() {
            area.request_focus();
        }
        if area.has_focus() {
            // Arrow keys move the viewer, not the focus.
            let keep = EventFilter {
                horizontal_arrows: true,
                vertical_arrows: true,
                ..Default::default()
            };
            ui.memory_mut(|m| m.set_focus_lock_filter(area.id, keep));
            self.keys(ui, engine);
        } else {
            self.release_all(engine);
        }
    }

    // Two fingers pan and pinch. The window turns the first finger into a
    // pointer, which `point` handles.
    fn touch(&mut self, ui: &Ui, area: &Response, pixels: Vec2, engine: &Engine) -> bool {
        let (multi, touched) = ui.input(|i| (i.multi_touch(), i.any_touches()));
        if !touched {
            self.fingers = false;
        }
        let Some(multi) = multi.filter(|m| self.fingers || area.rect.contains(m.center_pos)) else {
            return self.fingers;
        };
        self.fingers = true;
        if self.pointer.present {
            // Let go beside the world, so this is no click.
            self.pointer.present = false;
            self.pointer.button = false;
            engine.send(Command::Pointer(self.pointer));
        }
        let by = multi.translation_delta * pixels;
        if by != Vec2::ZERO {
            engine.send(Command::Pan([by.x, by.y]));
        }
        if multi.zoom_delta != 1. {
            // Things grow as the fingers part.
            engine.send(Command::Zoom(multi.zoom_delta.ln()));
        }
        true
    }

    fn point(
        &mut self,
        ui: &Ui,
        area: &Response,
        pixels: Vec2,
        engine: &Engine,
        finding: &mut bool,
    ) {
        let place = |at: Pos2| {
            let at = (at - area.rect.min) * pixels;
            [at.x, at.y]
        };
        let (events, at, held) = ui.input(|i| {
            let held = i.modifiers;
            let held = Modifiers {
                shift: held.shift,
                ctrl: held.command,
                alt: held.alt,
            };
            (i.events.clone(), i.pointer.latest_pos(), held)
        });
        let send = |pointer: &mut Pointer, next: Pointer| {
            if *pointer != next {
                *pointer = next;
                engine.send(Command::Pointer(next));
            }
        };
        // A press and its release can come in one frame. The world takes both.
        for event in &events {
            if let Event::PointerButton {
                pos,
                button: PointerButton::Primary,
                pressed,
                ..
            } = *event
                && (self.pointer.button || (pressed && area.contains_pointer()))
            {
                let next = Pointer {
                    position: place(pos),
                    present: true,
                    button: pressed,
                    modifiers: held,
                };
                if pressed && !self.pointer.present {
                    // A finger comes from nowhere. The world wants to see a
                    // pointer over a sensor before it is pressed.
                    let button = false;
                    send(&mut self.pointer, Pointer { button, ..next });
                }
                if pressed && std::mem::take(finding) {
                    let button = false;
                    send(&mut self.pointer, Pointer { button, ..next });
                    engine.send(Command::Inspect(Inspect::Find));
                    continue;
                }
                send(&mut self.pointer, next);
            }
        }
        let next = Pointer {
            position: at.map_or(self.pointer.position, place),
            present: at.is_some() && (area.contains_pointer() || self.pointer.button),
            button: self.pointer.button,
            modifiers: held,
        };
        send(&mut self.pointer, next);

        if area.dragged_by(PointerButton::Secondary) || area.dragged_by(PointerButton::Middle) {
            let by = area.drag_delta() * pixels;
            if by != Vec2::ZERO {
                engine.send(Command::Pan([by.x, by.y]));
            }
        }
        if area.contains_pointer() {
            let (scroll, pinch) = ui.input(|i| (i.smooth_scroll_delta().y, i.zoom_delta()));
            let amount = scroll * 0.003 + pinch.ln() * 2.;
            if amount != 0. {
                engine.send(Command::Zoom(amount));
            }
        }
        if area.double_clicked() {
            // Two clicks on a sensor are for the world.
            let target = engine.report().target.clone();
            if !(target.sensor || target.anchor) {
                engine.send(Command::ViewObject);
            }
        }
    }

    fn keys(&mut self, ui: &Ui, engine: &Engine) {
        let (events, modifiers) = ui.input(|i| (i.events.clone(), i.modifiers));
        let now = Modifiers {
            shift: modifiers.shift,
            ctrl: modifiers.ctrl,
            alt: modifiers.alt,
        };
        self.modify(now, engine);
        // Combinations belong to the window.
        let plain = !(modifiers.command || modifiers.alt);
        let mut last = None;
        for event in events {
            match event {
                Event::Key {
                    key,
                    pressed: true,
                    repeat,
                    ..
                } => {
                    last = Some(key);
                    match key {
                        Key::Enter => engine.send(Command::StringKey(StringKey::Terminate)),
                        Key::Backspace => engine.send(Command::StringKey(StringKey::Delete)),
                        _ => {}
                    }
                    if repeat {
                        continue;
                    }
                    let nav = nav_key(key).filter(|_| plain);
                    if let Some(nav) = nav {
                        engine.send(Command::NavKey(nav, true));
                    }
                    let action = action_key(key);
                    if let Some(action) = action {
                        engine.send(Command::Key(action, true));
                    }
                    self.held.insert(key, (action, nav));
                    if plain {
                        self.viewpoint(key, engine);
                    }
                }
                Event::Key {
                    key,
                    pressed: false,
                    ..
                } => self.release(key, engine),
                Event::Text(text) => {
                    for c in text.chars() {
                        engine.send(Command::Key(WorldKey::Char(c), true));
                        // The key that typed it releases it.
                        if let Some((held, _)) = last.and_then(|key| self.held.get_mut(&key)) {
                            *held = Some(WorldKey::Char(c));
                        } else {
                            engine.send(Command::Key(WorldKey::Char(c), false));
                        }
                    }
                }
                _ => {}
            }
        }
    }

    // As in §G.2 of ISO/IEC 19775-1.
    fn viewpoint(&self, key: Key, engine: &Engine) {
        let none = engine.report().viewpoints.is_empty();
        engine.send(match key {
            Key::Home if none => Command::ResetView,
            Key::End if none => Command::ViewAll,
            Key::Home => Command::ViewpointStep(ViewpointStep::First),
            Key::End => Command::ViewpointStep(ViewpointStep::Last),
            Key::PageUp => Command::ViewpointStep(ViewpointStep::Previous),
            Key::PageDown => Command::ViewpointStep(ViewpointStep::Next),
            _ => return,
        });
    }

    fn modify(&mut self, now: Modifiers, engine: &Engine) {
        let was = std::mem::replace(&mut self.modifiers, now);
        for (was, now, key) in [
            (was.shift, now.shift, WorldKey::Shift),
            (was.ctrl, now.ctrl, WorldKey::Control),
            (was.alt, now.alt, WorldKey::Alt),
        ] {
            if was != now {
                engine.send(Command::Key(key, now));
            }
        }
    }
    fn release(&mut self, key: Key, engine: &Engine) {
        if let Some((world, nav)) = self.held.remove(&key) {
            if let Some(key) = world {
                engine.send(Command::Key(key, false));
            }
            if let Some(key) = nav {
                engine.send(Command::NavKey(key, false));
            }
        }
    }
    /// Lets go of every key, for when the world loses the keyboard.
    pub fn release_all(&mut self, engine: &Engine) {
        self.modify(Modifiers::default(), engine);
        for key in self.held.keys().copied().collect::<Vec<_>>() {
            self.release(key, engine);
        }
    }
}
