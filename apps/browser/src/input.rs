//! Pointer and keys from the window to the world.
use crate::{
    engine::{Command, Engine},
    inspect::Inspect,
};
use eframe::egui::{
    Context, CursorGrab, Event, EventFilter, Key, Modifiers as EguiModifiers, PointerButton, Pos2,
    Response, Ui, Vec2, ViewportCommand,
};
use std::collections::HashMap;
use x3d::{Key as WorldKey, Modifiers, NavKey, NavMode, Pointer, StringKey, ViewpointStep};

/// Radians for each step of a captured mouse.
const LOOK: f32 = 0.003;

/// X11 has no lock for the mouse, so there it is kept in the window and brought
/// back to the middle. winit tells X11 from Wayland by the same variables.
fn locks() -> bool {
    let set = |name| std::env::var_os(name).is_some_and(|v| !v.is_empty());
    !cfg!(target_os = "linux") || set("WAYLAND_DISPLAY") || set("WAYLAND_SOCKET")
}
/// Hides the mouse and keeps it where it is, or gives it back.
pub fn capture(ctx: &Context, on: bool) {
    let grab = match on {
        true if locks() => CursorGrab::Locked,
        true => CursorGrab::Confined,
        false => CursorGrab::None,
    };
    ctx.send_viewport_cmd(ViewportCommand::CursorGrab(grab));
    ctx.send_viewport_cmd(ViewportCommand::CursorVisible(!on));
}

#[derive(Default)]
pub struct Input {
    /// Mouse look is on: the next click on the world captures the mouse.
    pub(crate) mouse_look: bool,
    captured: bool,
    // The world was shown since the window last asked.
    shown: bool,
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
        self.shown = true;
        self.look(ui, area, engine, *finding);
        // Without mouse look, or to find a node.
        if (!self.mouse_look || *finding) && !self.touch(ui, area, pixels, engine) {
            self.point(ui, area, pixels, engine, finding);
        }
        // The world has the keyboard unless the Tab key or a text field took it. A
        // click on a button gives it back.
        let ctx = ui.ctx();
        let elsewhere = ctx.text_edit_focused()
            || ctx.any_popup_open()
            || ctx.memory(|m| m.top_modal_layer().is_some());
        let idle = ctx.memory(|m| m.focused().is_none());
        if area.is_pointer_button_down_on()
            || area.clicked()
            || !elsewhere && (idle || ui.input(|i| i.pointer.any_released()))
        {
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

    // In WALK and FLY a captured mouse turns the head without a button.
    fn look(&mut self, ui: &Ui, area: &Response, engine: &Engine, finding: bool) {
        if !self.mouse_look {
            return self.let_go(engine);
        }
        let mode = engine.report().navigation.as_ref().map(|n| n.mode);
        let head = matches!(mode, Some(NavMode::Walk | NavMode::Fly));
        let focused = ui.input(|i| i.focused);
        let dialog = ui.memory(|m| m.top_modal_layer().is_some());
        let left = self.captured && (!focused || !area.has_focus() || finding || dialog);
        if !head || left || ui.input_mut(|i| i.consume_key(EguiModifiers::NONE, Key::Escape)) {
            return self.let_go(engine);
        }
        if !self.captured {
            if area.clicked() && !finding {
                self.captured = true;
                self.pointer = Pointer::default();
                engine.send(Command::Pointer(self.pointer));
            }
            return;
        }
        let moved = |event: &Event| match event {
            Event::MouseMoved(by) => Some(*by),
            _ => None,
        };
        let by: Vec2 =
            ui.input(|i| (i.events.iter().filter_map(moved)).fold(Vec2::ZERO, |sum, by| sum + by));
        if by != Vec2::ZERO {
            engine.send(Command::LookDelta([by.x * LOOK, -by.y * LOOK]));
        }
        if by != Vec2::ZERO && !locks() {
            let middle = ViewportCommand::CursorPosition(area.rect.center());
            ui.ctx().send_viewport_cmd(middle);
        }
    }
    /// Ends mouse look.
    fn let_go(&mut self, engine: &Engine) {
        self.mouse_look = false;
        if std::mem::take(&mut self.captured) {
            self.release_all(engine);
        }
    }
    /// Whether the mouse belongs to the world. It is let go of where the world
    /// has not been shown since the last call.
    pub fn captures(&mut self, engine: &Engine) -> bool {
        if !std::mem::take(&mut self.shown) {
            self.let_go(engine);
        }
        self.captured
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
