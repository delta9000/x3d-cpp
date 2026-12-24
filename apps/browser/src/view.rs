//! Where the user looks: turned by a gamepad, and kept when a world loads again.
use anyhow::Result;
use x3d::{NavMode, Session};

/// A rigid transform in column-major order.
type Matrix = [f32; 16];

/// The view into a world, for the same world loaded again.
pub struct View {
    viewpoint: Option<usize>,
    offset: Matrix,
    /// The user has not moved in a world without viewpoints.
    pub frame_all: bool,
    pub mode: Option<NavMode>,
}

impl View {
    pub fn of(world: &Session, frame_all: bool, mode: Option<NavMode>) -> Result<Self> {
        Ok(Self {
            viewpoint: world.viewpoints()?.iter().position(|v| v.bound),
            offset: world.view_offset()?,
            frame_all,
            mode,
        })
    }

    pub fn apply(&self, world: &mut Session) -> Result<()> {
        let viewpoints = world.viewpoints()?.len();
        world.set_navigation(self.mode)?;
        match self.viewpoint {
            // The one the user was at is gone.
            Some(index) if index >= viewpoints => return Ok(()),
            Some(index) => world.bind_viewpoint(index)?,
            None if viewpoints > 0 => return Ok(()),
            None => {}
        }
        Ok(world.set_view_offset(&self.offset)?)
    }
}

/// How close to straight up or down the view can turn.
const LIMIT: f32 = std::f32::consts::FRAC_PI_2 - 0.02;

/// Turns the view right and up by angles in radians, about the world's up.
pub fn look(world: &mut Session, [right, up]: [f32; 2]) -> Result<()> {
    if right == 0. && up == 0. {
        return Ok(());
    }
    let view = world.camera()?.view;
    let offset = turn(&world.view_offset()?, &view, right, up);
    Ok(world.set_view_offset(&offset)?)
}

fn turn(offset: &Matrix, view: &Matrix, right: f32, up: f32) -> Matrix {
    // The world's up as the camera sees it. The camera looks along -z.
    let y = [view[4], view[5], view[6]];
    let pitch = (-y[2]).clamp(-1., 1.).asin();
    let up = (pitch + up).clamp(-LIMIT, LIMIT) - pitch;
    let (sin, cos) = (-right).sin_cos();
    let yaw = |v: [f32; 3]| -> [f32; 3] {
        let dot = (0..3).map(|i| y[i] * v[i]).sum::<f32>();
        let cross = std::array::from_fn::<_, 3, _>(|i| {
            let (j, k) = ((i + 1) % 3, (i + 2) % 3);
            y[j] * v[k] - y[k] * v[j]
        });
        std::array::from_fn(|i| v[i] * cos + cross[i] * sin + y[i] * dot * (1. - cos))
    };
    let (s, c) = up.sin_cos();
    let axes = [[1., 0., 0.], [0., c, s], [0., -s, c]].map(yaw);
    let mut turned = *offset;
    for (column, axis) in axes.iter().enumerate() {
        for row in 0..3 {
            turned[column * 4 + row] = (0..3).map(|i| offset[i * 4 + row] * axis[i]).sum();
        }
    }
    turned
}

#[cfg(test)]
mod tests {
    use super::*;

    const HOME: Matrix = [
        1., 0., 0., 0., 0., 1., 0., 0., 0., 0., 1., 0., 0., 0., 0., 1.,
    ];
    // With no viewpoint the offset is the camera, and the view its inverse.
    fn view(camera: &Matrix) -> Matrix {
        let mut view = HOME;
        for i in 0..3 {
            for j in 0..3 {
                view[i * 4 + j] = camera[j * 4 + i];
            }
        }
        view
    }

    #[test]
    fn looking_turns_about_the_worlds_up() {
        let mut camera = HOME;
        for (right, up) in [(0.5, 0.), (0., 0.4), (1.2, 0.3), (0., 9.), (-0.7, -1.)] {
            camera = turn(&camera, &view(&camera), right, up);
            // The camera's right stays level and its up stays up.
            assert!(camera[1].abs() < 1e-5, "{camera:?}");
            assert!(camera[5] > 0.);
        }
        let right = turn(&HOME, &HOME, 0.5, 0.);
        // Looking along -z and turning right faces +x.
        assert!((-right[8] - 0.5f32.sin()).abs() < 1e-6, "{right:?}");
        let up = turn(&HOME, &HOME, 0., 0.5);
        assert!((-up[9] - 0.5f32.sin()).abs() < 1e-6, "{up:?}");
    }
}
