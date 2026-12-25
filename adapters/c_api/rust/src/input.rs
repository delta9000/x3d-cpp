use crate::{
    document::{c_string, text},
    error::{Result, check, out, sized},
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

type Vec3 = [f32; 3];
struct Ray {
    origin: Vec3,
    direction: Vec3,
    /// Distance to the far plane.
    far: f32,
}

// The ray through (x, y) in [0, 1] from the lower left of a viewport.
fn ray(c: &x3d_camera_data, x: f32, y: f32, aspect: f32) -> Ray {
    let v = &c.view;
    // The view is rigid, so its rotation's transpose turns eye to world.
    let world = |d: Vec3| -> Vec3 {
        std::array::from_fn(|i| v[i * 4] * d[0] + v[i * 4 + 1] * d[1] + v[i * 4 + 2] * d[2])
    };
    let eye = world([-v[12], -v[13], -v[14]]);
    let far = if c.far_limited != 0 {
        c.far_plane
    } else {
        f32::INFINITY
    };
    let (nx, ny) = (x * 2. - 1., y * 2. - 1.);
    if c.ortho != 0 {
        let [left, bottom, right, top] = c.ortho_extent;
        let (mut w, mut h) = ((right - left) / 2., (top - bottom) / 2.);
        if aspect > w / h {
            w = h * aspect;
        } else {
            h = w / aspect;
        }
        let o = world([
            (left + right) / 2. + nx * w,
            (bottom + top) / 2. + ny * h,
            0.,
        ]);
        return Ray {
            origin: std::array::from_fn(|i| eye[i] + o[i]),
            direction: world([0., 0., -1.]),
            far,
        };
    }
    let fov = if c.field_of_view > 0. {
        c.field_of_view
    } else {
        std::f32::consts::FRAC_PI_4
    };
    // fieldOfView spans the smaller side.
    let tan = (fov / 2.).tan();
    let (tx, ty) = (tan * aspect.max(1.), tan * (1. / aspect).max(1.));
    let d = world([nx * tx, ny * ty, -1.]);
    let length = d.iter().map(|x| x * x).sum::<f32>().sqrt();
    Ray {
        origin: eye,
        direction: d.map(|x| x / length),
        far: far * length,
    }
}

impl Session {
    /// Moves the pointer for the next tick. Call it for every press and release
    /// as they happen: ticks take them one at a time, so none is lost.
    pub fn set_pointer(&mut self, pointer: Pointer) -> Result<()> {
        let [w, h] = self.size.map(|n| n as f32);
        let aspect = w / h;
        let (x, y) = (pointer.position[0] / w, 1. - pointer.position[1] / h);
        // Each layer has its own camera and viewport, so one position is a
        // different ray in each. Navigation uses the active layer's.
        let mut own = None;
        let mut rays = Vec::new();
        for i in 0..out(|p| unsafe { x3d_session_layer_count(self.as_ptr(), p) })? {
            let layer = sized::<x3d_layer_data>(|p, n| unsafe {
                x3d_session_layer_at(self.as_ptr(), i, p, n)
            })?;
            let [left, right, bottom, top] = layer.viewport;
            let (lw, lh) = (right - left, top - bottom);
            if !(lw > 0. && lh > 0.) {
                continue;
            }
            let camera = sized::<x3d_camera_data>(|p, n| unsafe {
                x3d_session_layer_camera(self.as_ptr(), i, p, n)
            })?;
            let (u, v) = ((x - left) / lw, (y - bottom) / lh);
            let r = ray(&camera, u, v, aspect * lw / lh);
            let inside = (0. ..1.).contains(&u) && (0. ..1.).contains(&v);
            rays.push(x3d_layer_ray {
                struct_size: size_of::<x3d_layer_ray>() as _,
                layer: layer.ordinal,
                ray_origin: r.origin,
                ray_direction: r.direction,
                pick_distance: if inside && layer.pickable != 0 {
                    r.far
                } else {
                    0.
                },
            });
            if layer.active != 0 {
                own = Some((u, v, r));
            }
        }
        check(unsafe { x3d_session_set_layer_rays(self.as_ptr(), rays.as_ptr(), rays.len()) })?;
        let (u, v, r) = match own {
            Some(own) => own,
            None => (x, y, ray(&self.camera()?, x, y, aspect)),
        };
        let bit = |held, bit| if held { bit } else { 0 };
        let raw = x3d_pointer {
            struct_size: size_of::<x3d_pointer>() as _,
            screen_x: u,
            screen_y: v,
            ray_origin: r.origin,
            ray_direction: r.direction,
            present: pointer.present.into(),
            button: pointer.button.into(),
            modifiers: bit(pointer.modifiers.shift, X3D_MODIFIER_SHIFT)
                | bit(pointer.modifiers.ctrl, X3D_MODIFIER_CTRL)
                | bit(pointer.modifiers.alt, X3D_MODIFIER_ALT),
        };
        check(unsafe { x3d_session_set_pointer(self.as_ptr(), &raw) })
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
