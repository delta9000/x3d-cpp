//! A gamepad: sticks move and look, buttons go from viewpoint to viewpoint.
use crate::engine::{Command, Engine};
use eframe::egui::Ui;
use gilrs::{Axis, Button, GamepadId, Gilrs};
use x3d::{NavMode, ViewpointStep};

pub struct Pad {
    // None where there is no way to ask for gamepads.
    pads: Option<Gilrs>,
    // The one used last.
    active: Option<GamepadId>,
    state: State,
}
impl Default for Pad {
    fn default() -> Self {
        Self {
            pads: Gilrs::new().ok(),
            active: None,
            state: State::default(),
        }
    }
}

/// The controls in use. Sticks go from -1 to 1, right and up.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
struct State {
    left: [f32; 2],
    right: [f32; 2],
    /// The right trigger less the left one.
    rise: f32,
    next: bool,
    previous: bool,
    all: bool,
}

impl Pad {
    pub fn update(&mut self, ui: &Ui, engine: &Engine) {
        let Some(pads) = &mut self.pads else {
            return;
        };
        while let Some(event) = pads.next_event() {
            self.active = Some(event.id);
        }
        let focused = ui.input(|i| i.focused);
        let pad = self.active.and_then(|id| pads.connected_gamepad(id));
        let now = pad.filter(|_| focused).map(|pad| {
            let trigger = |button| pad.button_data(button).map_or(0., |b| b.value());
            State {
                left: [Axis::LeftStickX, Axis::LeftStickY].map(|axis| pad.value(axis)),
                right: [Axis::RightStickX, Axis::RightStickY].map(|axis| pad.value(axis)),
                rise: trigger(Button::RightTrigger2) - trigger(Button::LeftTrigger2),
                next: pad.is_pressed(Button::RightTrigger),
                previous: pad.is_pressed(Button::LeftTrigger),
                all: pad.is_pressed(Button::North),
            }
        });
        let now = now.unwrap_or_default();
        let was = std::mem::replace(&mut self.state, now);
        if now == State::default() && was == now {
            return;
        }
        let commands = {
            let report = engine.report();
            let mode = report.navigation.as_ref().map(|n| n.mode);
            let mode = mode.unwrap_or(NavMode::None);
            commands(&was, &now, mode)
        };
        for command in commands {
            engine.send(command);
        }
    }
}

fn commands(was: &State, now: &State, mode: NavMode) -> Vec<Command> {
    // Only a walker or flier has a head to turn. The others go round the world.
    let head = matches!(mode, NavMode::Walk | NavMode::Fly);
    let travel = |s: &State| {
        let ([x, y], [turn, tilt]) = (s.left, s.right);
        if head {
            [y, x, s.rise]
        } else {
            [y, x + turn, s.rise + tilt]
        }
    };
    let mut commands = Vec::new();
    // Both are repeated while they last, and ended once.
    let still = [0.; 3];
    if travel(now) != still || travel(was) != still {
        commands.push(Command::Travel(travel(now)));
    }
    if head && (now.right != [0.; 2] || was.right != now.right) {
        commands.push(Command::Look(now.right));
    }
    for (now, was, step) in [
        (now.next, was.next, ViewpointStep::Next),
        (now.previous, was.previous, ViewpointStep::Previous),
    ] {
        if now && !was {
            commands.push(Command::ViewpointStep(step));
        }
    }
    if now.all && !was.all {
        commands.push(Command::ViewAll);
    }
    commands
}

#[cfg(test)]
mod tests {
    use super::*;

    const REST: State = State {
        left: [0.; 2],
        right: [0.; 2],
        rise: 0.,
        next: false,
        previous: false,
        all: false,
    };

    #[test]
    fn sticks_move_and_look() {
        let sticks = State {
            left: [0.5, 1.],
            right: [-0.25, 0.5],
            rise: 0.1,
            ..REST
        };
        let walk = commands(&REST, &sticks, NavMode::Walk);
        assert!(matches!(
            walk[..],
            [Command::Travel([1., 0.5, 0.1]), Command::Look([-0.25, 0.5])]
        ));
        let examine = commands(&REST, &sticks, NavMode::Examine);
        assert!(matches!(examine[..], [Command::Travel([1., 0.25, 0.6])]));
        // Letting go ends both, once.
        let end = commands(&sticks, &REST, NavMode::Walk);
        assert!(matches!(
            end[..],
            [Command::Travel([0., 0., 0.]), Command::Look([0., 0.])]
        ));
        assert!(commands(&REST, &REST, NavMode::Walk).is_empty());
    }

    #[test]
    fn buttons_act_once() {
        let press = |now: &State| commands(&REST, now, NavMode::Walk);
        let next = State { next: true, ..REST };
        assert!(matches!(
            press(&next)[..],
            [Command::ViewpointStep(ViewpointStep::Next)]
        ));
        assert!(commands(&next, &next, NavMode::Walk).is_empty());
        let previous = State {
            previous: true,
            ..REST
        };
        assert!(matches!(
            press(&previous)[..],
            [Command::ViewpointStep(ViewpointStep::Previous)]
        ));
        let all = State { all: true, ..REST };
        assert!(matches!(press(&all)[..], [Command::ViewAll]));
    }
}
