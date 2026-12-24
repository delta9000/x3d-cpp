//! A gamepad: sticks move and look, buttons go from viewpoint to viewpoint.
use crate::{
    engine::{Command, Engine},
    input::{Step, step_to},
};
use eframe::egui::Ui;
use gilrs::{Axis, Button, GamepadId, Gilrs};
use x3d::{NavMode, Viewpoint};

/// Radians a second with the stick at its end.
const TURN: f32 = 2.;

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
        let (focused, seconds) = ui.input(|i| (i.focused, i.stable_dt.min(0.1)));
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
            commands(&was, &now, mode, seconds, &report.viewpoints)
        };
        for command in commands {
            engine.send(command);
        }
    }
}

fn commands(
    was: &State,
    now: &State,
    mode: NavMode,
    seconds: f32,
    viewpoints: &[Viewpoint],
) -> Vec<Command> {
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
    // Travel is repeated while it lasts, and ended once.
    let still = [0.; 3];
    if travel(now) != still || travel(was) != still {
        commands.push(Command::Travel(travel(now)));
    }
    if head && now.right != [0.; 2] {
        commands.push(Command::Look(now.right.map(|by| by * TURN * seconds)));
    }
    for (now, was, step) in [
        (now.next, was.next, Step::Next),
        (now.previous, was.previous, Step::Previous),
    ] {
        if now && !was {
            commands.extend(step_to(step, viewpoints).map(Command::Viewpoint));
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
        let walk = commands(&REST, &sticks, NavMode::Walk, 0.1, &[]);
        assert!(
            matches!(walk[..], [Command::Travel([1., 0.5, 0.1]), Command::Look([x, y])]
            if (x + 0.05).abs() < 1e-6 && (y - 0.1).abs() < 1e-6)
        );
        let examine = commands(&REST, &sticks, NavMode::Examine, 0.1, &[]);
        assert!(matches!(examine[..], [Command::Travel([1., 0.25, 0.6])]));
        // Letting go ends the travel, once.
        let end = commands(&sticks, &REST, NavMode::Walk, 0.1, &[]);
        assert!(matches!(end[..], [Command::Travel([0., 0., 0.])]));
        assert!(commands(&REST, &REST, NavMode::Walk, 0.1, &[]).is_empty());
    }

    #[test]
    fn buttons_act_once() {
        let viewpoints = [false, true, false].map(|bound| Viewpoint {
            description: String::new(),
            bound,
            groups: Vec::new(),
            listed: true,
        });
        let press = |now: &State| commands(&REST, now, NavMode::Walk, 0.1, &viewpoints);
        let next = State { next: true, ..REST };
        assert!(matches!(press(&next)[..], [Command::Viewpoint(2)]));
        assert!(commands(&next, &next, NavMode::Walk, 0.1, &viewpoints).is_empty());
        let previous = State {
            previous: true,
            ..REST
        };
        assert!(matches!(press(&previous)[..], [Command::Viewpoint(0)]));
        assert!(commands(&REST, &next, NavMode::Walk, 0.1, &[]).is_empty());
        let all = State { all: true, ..REST };
        assert!(matches!(press(&all)[..], [Command::ViewAll]));
    }
}
