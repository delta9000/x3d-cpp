//! Where the user looks and how they move, kept when a world loads again.
use anyhow::Result;
use glam::{DMat4, DQuat, Mat4};
use x3d::{NavMode, Session, sys::x3d_camera_data};

/// A rigid transform in column-major order.
type Matrix = [f32; 16];

/// What the user has set instead of the world.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Controls {
    pub mode: Option<NavMode>,
    pub headlight: Option<bool>,
    /// Times the world's own speed.
    pub speed: f32,
    pub collision: bool,
    /// Turn about the middle of a world that names no centre of rotation.
    pub orbit_scene: bool,
}
impl Default for Controls {
    fn default() -> Self {
        Self {
            mode: None,
            headlight: None,
            speed: 1.,
            collision: true,
            orbit_scene: true,
        }
    }
}
impl Controls {
    pub fn apply(&self, world: &mut Session) -> x3d::Result<()> {
        world.set_navigation(self.mode)?;
        world.set_speed(self.speed)?;
        world.set_collision(self.collision)?;
        world.set_orbit_scene(self.orbit_scene)
    }
}

/// How the surfaces of the world are drawn.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum Surfaces {
    #[default]
    Filled,
    Wireframe,
    Points,
}

/// What is shown of how the world is made.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Shown {
    pub surfaces: Surfaces,
    /// A box around each object.
    pub boxes: bool,
    /// A mark where each viewpoint is.
    pub viewpoints: bool,
    pub statistics: bool,
}

/// The camera as a node to paste at the top of the world's file, in XML or in
/// the ClassicVRML and VRML97 encodings.
pub fn viewpoint(camera: &x3d_camera_data, classic: bool) -> String {
    let numbers = |values: &[f64]| {
        let short = |v: &f64| {
            let v = (v * 1e5).round() / 1e5;
            // No negative zero.
            (v + 0.).to_string()
        };
        values.iter().map(short).collect::<Vec<_>>().join(" ")
    };
    let pose: DMat4 = Mat4::from_cols_array(&camera.view).as_dmat4().inverse();
    let (_, turn, place) = pose.to_scale_rotation_translation();
    // The shorter way round.
    let turn = if turn.w < 0. { -turn } else { turn };
    let (axis, angle) = DQuat::normalize(turn).to_axis_angle();
    let (node, field) = if camera.ortho != 0 {
        (
            "OrthoViewpoint",
            camera.ortho_extent.map(f64::from).to_vec(),
        )
    } else {
        ("Viewpoint", vec![camera.field_of_view.into()])
    };
    let place = numbers(&place.to_array());
    let turn = numbers(&[axis.x, axis.y, axis.z, angle]);
    let field = numbers(&field);
    if classic {
        let field = if camera.ortho != 0 {
            format!("[{field}]")
        } else {
            field
        };
        format!(
            "{node} {{ description \"New view\" position {place} orientation {turn} fieldOfView {field} }}"
        )
    } else {
        format!(
            "<{node} description='New view' position='{place}' orientation='{turn}' fieldOfView='{field}'/>"
        )
    }
}

/// The view into a world, for the same world loaded again.
pub struct View {
    viewpoint: Option<usize>,
    offset: Matrix,
    /// All of a model shows, and the user has not moved.
    pub frame_all: bool,
    pub controls: Controls,
}

impl View {
    pub fn of(world: &Session, frame_all: bool, controls: Controls) -> Result<Self> {
        Ok(Self {
            viewpoint: world.viewpoints()?.iter().position(|v| v.bound),
            offset: world.view_offset()?,
            frame_all,
            controls,
        })
    }

    pub fn apply(&self, world: &mut Session) -> Result<()> {
        let viewpoints = world.viewpoints()?.len();
        self.controls.apply(world)?;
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

#[cfg(test)]
mod tests {
    use super::*;
    use x3d::{Document, LoadOptions, NoResolver, SessionOptions};

    // What is copied shows the same view again.
    #[test]
    fn a_copied_view_comes_back() {
        let camera = |head: &str, body: &str, tail: &str| {
            let text = format!("{head}{body}{tail}");
            let document = Document::parse(text.as_bytes(), NoResolver, LoadOptions::default());
            let mut world = document.unwrap().start(SessionOptions::default()).unwrap();
            world.tick(0.).unwrap();
            world.camera().unwrap()
        };
        let xml = |body: &str| camera("<X3D version='4.1'><Scene>", body, "</Scene></X3D>");
        let classic = |body: &str| camera("#X3D V4.1 utf8\nPROFILE Full\n", body, "");
        for body in [
            "<Viewpoint/>",
            "<Viewpoint position='1.5 -2 300' orientation='1 2 3 4' fieldOfView='0.5'/>",
            "<OrthoViewpoint position='0 9 0' orientation='1 0 0 -1.5708' fieldOfView='-2 -1 2 1'/>",
        ] {
            let was = xml(body);
            for is in [
                xml(&viewpoint(&was, false)),
                classic(&viewpoint(&was, true)),
            ] {
                let same =
                    |a: &[f32], b: &[f32]| a.iter().zip(b).all(|(a, b)| (a - b).abs() < 1e-2);
                assert!(
                    same(&was.view, &is.view),
                    "{body}: {:?} {:?}",
                    was.view,
                    is.view
                );
                assert_eq!(was.ortho, is.ortho);
                assert!(same(&was.ortho_extent, &is.ortho_extent));
                assert!(same(&[was.field_of_view], &[is.field_of_view]));
            }
        }
        assert_eq!(
            viewpoint(&xml("<Viewpoint fieldOfView='0.5'/>"), false),
            "<Viewpoint description='New view' position='0 0 10' orientation='1 0 0 0' fieldOfView='0.5'/>"
        );
    }
}
