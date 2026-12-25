use crate::{
    error::{Result, check, out, sized},
    nodes::Node,
    session::Session,
    sys::*,
};
use std::ffi::CStr;

/// Whether two collidables met in the last tick.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ContactPhase {
    /// They touched for the first time, or again after parting.
    Began,
    /// They touched in an earlier tick and have not parted.
    Touching,
    /// They parted. The impulse and the approach speed are 0; the rest is that
    /// of their last contact.
    Ended,
}

/// One side of a [`Contact`].
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Touch {
    /// The RigidBody, or `None` for a shape that no body holds.
    pub body: Option<Node>,
    /// The CollidableShape that touched.
    pub shape: Node,
}

/// Two CollidableShapes that touched or parted in the last tick, in world
/// coordinates.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Contact {
    pub phase: ContactPhase,
    pub sides: [Touch; 2],
    /// Where they touched; of several places, the strongest contact.
    pub point: [f32; 3],
    /// Unit vector from the first side to the second.
    pub normal: [f32; 3],
    /// Penetration along the normal, in metres.
    pub depth: f32,
    /// The impulse along the normal that kept them apart, in newton seconds,
    /// summed over the tick's physics steps and without friction.
    pub impulse: f32,
    /// The highest speed at which they closed along the normal before a step
    /// stopped them, in metres per second.
    pub approach_speed: f32,
}
impl Contact {
    /// The side of `body` and then the other one, if `body` is part of it.
    pub fn of(&self, body: Node) -> Option<(Touch, Touch)> {
        let [a, b] = self.sides;
        if a.body == Some(body) {
            Some((a, b))
        } else if b.body == Some(body) {
            Some((b, a))
        } else {
            None
        }
    }
}

impl Session {
    /// The rigid-body contacts of the last tick: the pairs that touch, then
    /// those that parted. Needs [`SessionOptions::contacts`] and a library with
    /// `sys::X3D_FEATURE_PHYSICS`.
    ///
    /// [`SessionOptions::contacts`]: crate::SessionOptions::contacts
    pub fn contacts(&self) -> Result<Vec<Contact>> {
        let count = out(|p| unsafe { x3d_session_contact_count(self.as_ptr(), p) })?;
        (0..count)
            .map(|i| {
                let c = sized::<x3d_contact_data>(|p, n| unsafe {
                    x3d_session_contact_at(self.as_ptr(), i, p, n)
                })?;
                let side = |i: usize| Touch {
                    body: (!c.bodies[i].is_null()).then(|| self.node(c.bodies[i])),
                    shape: self.node(c.shapes[i]),
                };
                Ok(Contact {
                    phase: match c.phase {
                        X3D_CONTACT_PHASE_BEGAN => ContactPhase::Began,
                        X3D_CONTACT_PHASE_ENDED => ContactPhase::Ended,
                        _ => ContactPhase::Touching,
                    },
                    sides: [side(0), side(1)],
                    point: c.point,
                    normal: c.normal,
                    depth: c.depth,
                    impulse: c.impulse,
                    approach_speed: c.approach_speed,
                })
            })
            .collect()
    }

    /// Keep a Transform on a RigidBody from the next tick on, by adding ROUTEs
    /// from the body's `position` and `orientation` to the Transform's
    /// `translation` and `rotation`. They are values in the Transform's parent's
    /// coordinates, so the Transform belongs where those are the world's. The
    /// ROUTEs go with either node.
    pub fn follow_body(&mut self, transform: Node, body: Node) -> Result<()> {
        let (body, transform) = (self.raw(body)?, self.raw(transform)?);
        let route = |from: &CStr, to: &CStr| {
            check(unsafe {
                x3d_session_add_route(self.as_ptr(), body, from.as_ptr(), transform, to.as_ptr())
            })
        };
        route(c"position", c"translation")?;
        route(c"orientation", c"rotation")
    }
}
