use crate::{
    document::{c_string, text},
    error::{Result, check, sized},
    session::Session,
    sys::*,
};

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Modifiers {
    pub shift: bool,
    pub ctrl: bool,
    pub alt: bool,
}

/// The pointer in the window.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Pointer {
    /// From the surface's top left corner, in the pixels of
    /// [`Session::set_surface`].
    pub position: [f32; 2],
    /// Over the surface, or dragging from it.
    pub present: bool,
    /// The primary button is held.
    pub button: bool,
    pub modifiers: Modifiers,
}

/// What a press at the pointer would do.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Target {
    /// The world point under the pointer.
    pub point: Option<[f32; 3]>,
    pub sensor: bool,
    pub anchor: bool,
    /// The sensor's, or the Anchor's.
    pub description: String,
}

/// A direction key for navigation.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum NavKey {
    Forward,
    Back,
    Left,
    Right,
}

/// A key for the world's KeySensor and StringSensor nodes.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Key {
    Char(char),
    /// F1 to F12.
    Function(u8),
    Home,
    End,
    PageUp,
    PageDown,
    Up,
    Down,
    Left,
    Right,
    Shift,
    Control,
    Alt,
}

/// A key that edits a StringSensor's text.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum StringKey {
    /// Ends the text, as Enter does.
    Terminate,
    /// Deletes the character before, as Backspace does.
    Delete,
}

impl Session {
    /// Moves the pointer for the next tick. Call it for every press and release
    /// as they happen: ticks take them one at a time, so none is lost, and a
    /// click takes two ticks.
    pub fn set_pointer(&mut self, pointer: Pointer) -> Result<()> {
        let bit = |held, bit| if held { bit } else { 0 };
        let raw = x3d_window_pointer {
            struct_size: size_of::<x3d_window_pointer>() as _,
            x: pointer.position[0],
            y: pointer.position[1],
            present: pointer.present.into(),
            button: pointer.button.into(),
            modifiers: bit(pointer.modifiers.shift, X3D_MODIFIER_SHIFT)
                | bit(pointer.modifiers.ctrl, X3D_MODIFIER_CTRL)
                | bit(pointer.modifiers.alt, X3D_MODIFIER_ALT),
        };
        check(unsafe { x3d_session_set_window_pointer(self.as_ptr(), &raw) })
    }
    /// What is under the pointer as of the last tick.
    pub fn target(&self) -> Result<Target> {
        let t = sized::<x3d_pointer_target>(|p, n| unsafe {
            x3d_session_pointer_target(self.as_ptr(), p, n)
        })?;
        Ok(Target {
            point: (t.hit != 0).then_some(t.point),
            sensor: t.sensor != 0,
            anchor: t.anchor != 0,
            description: unsafe { text(t.description) },
        })
    }

    /// Moves toward (positive) or away from the point of rotation.
    pub fn zoom(&mut self, amount: f32) -> Result<()> {
        check(unsafe { x3d_session_nav_zoom(self.as_ptr(), amount) })
    }
    /// Drags the world by a distance in pixels, right and down.
    pub fn pan(&mut self, [x, y]: [f32; 2]) -> Result<()> {
        let [w, h] = self.size.map(|n| n as f32);
        check(unsafe { x3d_session_nav_pan(self.as_ptr(), x / w, -y / h) })
    }
    /// Analog travel in [-1, 1] on each axis, held until the next call.
    pub fn travel(&mut self, forward: f32, right: f32, up: f32) -> Result<()> {
        check(unsafe { x3d_session_nav_move(self.as_ptr(), forward, right, up) })
    }
    /// Analog turning in [-1, 1] right and up, held until the next call. FLY and
    /// WALK turn the view, EXAMINE and EXPLORE orbit: 2 radians per second at 1.
    pub fn look(&mut self, right: f32, up: f32) -> Result<()> {
        check(unsafe { x3d_session_nav_look(self.as_ptr(), right, up) })
    }
    /// One-shot view turn in radians, right and up (WALK/FLY).
    pub fn look_delta(&mut self, right: f32, up: f32) -> Result<()> {
        check(unsafe { x3d_session_nav_look_delta(self.as_ptr(), right, up) })
    }

    /// Presses or releases a direction key.
    pub fn nav_key(&mut self, key: NavKey, down: bool) -> Result<()> {
        let key = match key {
            NavKey::Forward => X3D_NAV_KEY_FORWARD,
            NavKey::Back => X3D_NAV_KEY_BACK,
            NavKey::Left => X3D_NAV_KEY_LEFT,
            NavKey::Right => X3D_NAV_KEY_RIGHT,
        };
        check(unsafe { x3d_session_set_nav_key(self.as_ptr(), key as _, down.into()) })
    }
    /// Presses or releases a key for the world's key sensors.
    pub fn key(&mut self, key: Key, down: bool) -> Result<()> {
        let s = self.as_ptr();
        // The action codes of ISO/IEC 19775-1 Table 21.2.
        let action = match key {
            Key::Char(c) => {
                let c = c_string(c.encode_utf8(&mut [0; 4]))?;
                return check(unsafe { x3d_session_key_character(s, c.as_ptr(), down.into()) });
            }
            Key::Shift | Key::Control | Key::Alt => {
                let which = match key {
                    Key::Shift => 1,
                    Key::Control => 2,
                    _ => 3,
                };
                return check(unsafe { x3d_session_modifier_key(s, which, down.into()) });
            }
            // 0 is no action key, which the library reports.
            Key::Function(n) => {
                if n <= 12 {
                    n.into()
                } else {
                    0
                }
            }
            Key::Home => 13,
            Key::End => 14,
            Key::PageUp => 15,
            Key::PageDown => 16,
            Key::Up => 17,
            Key::Down => 18,
            Key::Left => 19,
            Key::Right => 20,
        };
        check(unsafe { x3d_session_action_key(s, action, down.into()) })
    }
    pub fn string_key(&mut self, key: StringKey) -> Result<()> {
        let key = match key {
            StringKey::Terminate => X3D_STRING_KEY_TERMINATE,
            StringKey::Delete => X3D_STRING_KEY_DELETE,
        };
        check(unsafe { x3d_session_string_key(self.as_ptr(), key) })
    }
}
