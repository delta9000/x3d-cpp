//! Where the user looks, kept when a world loads again.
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
