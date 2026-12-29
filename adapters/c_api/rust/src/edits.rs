//! Changing a running world: new nodes, other places for them, ROUTEs, and
//! closures that hear a field.
use crate::{
    document::{Diagnostic, c_string, diagnostics},
    error::{Error, Result, Status, check, out, ptr_out},
    fields::FieldOutput,
    nodes::Node,
    session::Session,
    sys::*,
};
use std::{
    ffi::{CString, c_char, c_void},
    ptr,
};

/// A place that holds a node.
#[derive(Clone, Copy, Debug)]
pub struct Place<'a> {
    /// `None` for the root nodes.
    pub parent: Option<Node>,
    /// Empty for any field of the parent.
    pub field: &'a str,
    /// `None` for any index.
    pub index: Option<usize>,
}

/// One change of [`Session::edit`].
#[derive(Clone, Copy, Debug)]
pub enum Edit<'a> {
    /// Puts a node of [`Session::create_nodes`] into the world, or one that is
    /// there already into another place too.
    Insert {
        node: Node,
        /// `None` for the parent of `before`, else the root nodes.
        into: Option<Node>,
        /// Empty for the node's `containerField`.
        field: &'a str,
        /// The node to stand in front of. `None` for the end.
        before: Option<Node>,
    },
    /// Takes a node to another place. Its values, ROUTEs and clocks stay.
    Move {
        node: Node,
        into: Option<Node>,
        field: &'a str,
        before: Option<Node>,
        /// The place to leave, for a node in several.
        from: Option<Place<'a>>,
    },
    /// Takes a node out of its place, or out of `from` when it has several.
    Remove { node: Node, from: Option<Place<'a>> },
    /// Takes a node out of every place.
    RemoveAll { node: Node },
    AddRoute {
        from: Node,
        output: &'a str,
        to: Node,
        input: &'a str,
    },
    RemoveRoute {
        from: Node,
        output: &'a str,
        to: Node,
        input: &'a str,
    },
}

/// Names a closure of [`Session::listen`].
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub struct Listener {
    id: x3d_listener_id,
    session: u64,
}

type Hear = Box<dyn FnMut(&x3d_value) + Send>;
/// The closures of a session, which the library has pointers to.
#[derive(Default)]
pub(crate) struct Listeners(Vec<(x3d_listener_id, *mut Hear)>);
impl Drop for Listeners {
    fn drop(&mut self) {
        for (_, hear) in self.0.drain(..) {
            // SAFETY: from Box::into_raw, and the session is gone.
            drop(unsafe { Box::from_raw(hear) });
        }
    }
}

unsafe extern "C" fn on_field(
    user: *mut c_void,
    _: *const x3d_node,
    _: *const c_char,
    value: *const x3d_value,
) {
    // SAFETY: the closure lives until its listener is gone, and only the thread
    // that uses the session is here.
    unsafe { (*user.cast::<Hear>())(&*value) }
}

impl Session {
    /// The nodes in a node field, or the root nodes for `None`.
    pub fn children(&self, parent: Option<Node>, field: &str) -> Result<Vec<Node>> {
        let (parent, field) = (self.raw_or_null(parent)?, c_string(field)?);
        let (s, field) = (self.as_ptr(), field.as_ptr());
        let count = out(|p| unsafe { x3d_session_child_count(s, parent, field, p) })?;
        let mut nodes = vec![ptr::null(); count];
        out(|n| unsafe { x3d_session_children(s, parent, field, nodes.as_mut_ptr(), count, n) })?;
        let nodes = nodes.into_iter().filter(|node| !node.is_null());
        Ok(nodes.map(|node| self.node(node)).collect())
    }

    /// Makes nodes from X3D text, such as `<Shape><Box/></Shape>`. They join the
    /// world with [`Session::insert`] or [`Session::edit`]. Comes with what the
    /// text has that could not be made.
    pub fn create_nodes(&mut self, text: &str) -> Result<(Vec<Node>, Vec<Diagnostic>)> {
        let text = c_string(text)?;
        // No node takes fewer than two bytes.
        let mut nodes = vec![ptr::null(); text.as_bytes().len() / 2 + 1];
        let count = out(|count| unsafe {
            let capacity = nodes.len();
            x3d_session_create_nodes(
                self.as_ptr(),
                text.as_ptr(),
                nodes.as_mut_ptr(),
                capacity,
                count,
            )
        })?;
        nodes.truncate(count);
        let left_out = ptr_out(|p| unsafe { x3d_session_create_diagnostics(self.as_ptr(), p) })?;
        let nodes = nodes.into_iter().map(|node| self.node(node)).collect();
        Ok((nodes, diagnostics(left_out)?))
    }

    /// Puts a node into a field of `parent`, or among the root nodes for `None`.
    /// An empty `field` is the node's `containerField`, and an index past the end
    /// is the end. The edits of one tick are seen after it.
    pub fn insert(
        &mut self,
        parent: Option<Node>,
        field: &str,
        index: usize,
        node: Node,
    ) -> Result<()> {
        let (parent, field) = (self.raw_or_null(parent)?, c_string(field)?);
        let node = self.raw(node)?;
        check(unsafe { x3d_session_insert(self.as_ptr(), parent, field.as_ptr(), index, node) })
    }
    /// Takes out the node at `index` of a field of `parent`, or of the root
    /// nodes. A node without another place is gone for good.
    pub fn remove(&mut self, parent: Option<Node>, field: &str, index: usize) -> Result<()> {
        let (parent, field) = (self.raw_or_null(parent)?, c_string(field)?);
        check(unsafe { x3d_session_remove(self.as_ptr(), parent, field.as_ptr(), index) })
    }

    /// Makes several changes as one, or none of them. The message of an edit
    /// that the scene refuses starts with its number, from 1.
    ///
    /// ```no_run
    /// # use x3d::{Edit, Session};
    /// # fn hang(session: &mut Session) -> x3d::Result<()> {
    /// let (nodes, _) = session.create_nodes("<Transform><PointLight/></Transform>")?;
    /// let (lamp, room) = (nodes[0], session.find_def("Room")?);
    /// let clock = session.find_def("Clock")?;
    /// session.edit(&[
    ///     Edit::Insert { node: lamp, into: Some(room), field: "", before: None },
    ///     Edit::AddRoute { from: clock, output: "value_changed", to: lamp, input: "translation" },
    /// ])?;
    /// # Ok(())
    /// # }
    /// ```
    pub fn edit(&mut self, edits: &[Edit]) -> Result<()> {
        // The strings stay where they are when the list grows.
        let mut names: Vec<CString> = Vec::new();
        let mut name = |text: &str| {
            names.push(c_string(text)?);
            Ok(names[names.len() - 1].as_ptr())
        };
        let mut raw = Vec::with_capacity(edits.len());
        for edit in edits {
            let mut e = x3d_scene_edit {
                struct_size: size_of::<x3d_scene_edit>() as _,
                ..Default::default()
            };
            let mut leave = |e: &mut x3d_scene_edit, from: Option<Place>| -> Result<()> {
                if let Some(from) = from {
                    e.has_from = 1;
                    e.from_parent = self.raw_or_null(from.parent)?;
                    e.from_field = name(from.field)?;
                    e.from_index = from.index.unwrap_or(usize::MAX);
                }
                Ok(())
            };
            match *edit {
                Edit::Insert {
                    node,
                    into,
                    field,
                    before,
                } => {
                    e.kind = X3D_SCENE_EDIT_INSERT;
                    e.node = self.raw(node)?;
                    e.into = self.raw_or_null(into)?;
                    e.field = name(field)?;
                    e.before = self.raw_or_null(before)?;
                }
                Edit::Move {
                    node,
                    into,
                    field,
                    before,
                    from,
                } => {
                    leave(&mut e, from)?;
                    e.kind = X3D_SCENE_EDIT_MOVE;
                    e.node = self.raw(node)?;
                    e.into = self.raw_or_null(into)?;
                    e.field = name(field)?;
                    e.before = self.raw_or_null(before)?;
                }
                Edit::Remove { node, from } => {
                    leave(&mut e, from)?;
                    e.kind = X3D_SCENE_EDIT_REMOVE;
                    e.node = self.raw(node)?;
                }
                Edit::RemoveAll { node } => {
                    e.kind = X3D_SCENE_EDIT_REMOVE_ALL;
                    e.node = self.raw(node)?;
                }
                Edit::AddRoute {
                    from,
                    output,
                    to,
                    input,
                }
                | Edit::RemoveRoute {
                    from,
                    output,
                    to,
                    input,
                } => {
                    e.kind = match edit {
                        Edit::AddRoute { .. } => X3D_SCENE_EDIT_ADD_ROUTE,
                        _ => X3D_SCENE_EDIT_REMOVE_ROUTE,
                    };
                    e.node = self.raw(from)?;
                    e.field = name(output)?;
                    e.to = self.raw(to)?;
                    e.to_field = name(input)?;
                }
            }
            raw.push(e);
        }
        let mut failed = raw.len();
        // SAFETY: the names and the list outlive the call.
        check(unsafe { x3d_session_edit(self.as_ptr(), raw.as_ptr(), raw.len(), &mut failed) })
            .map_err(|mut error| {
                if failed < raw.len() {
                    error.message = format!("edit {}: {}", failed + 1, error.message);
                }
                error
            })
    }

    /// Sends what a field writes to another node's field, as a ROUTE does.
    pub fn add_route(&mut self, from: Node, output: &str, to: Node, input: &str) -> Result<()> {
        self.route(x3d_session_add_route, from, output, to, input)
    }
    pub fn remove_route(&mut self, from: Node, output: &str, to: Node, input: &str) -> Result<()> {
        self.route(x3d_session_remove_route, from, output, to, input)
    }
    fn route(
        &mut self,
        call: unsafe extern "C" fn(
            *mut x3d_session,
            *const x3d_node,
            *const c_char,
            *const x3d_node,
            *const c_char,
        ) -> x3d_status,
        from: Node,
        output: &str,
        to: Node,
        input: &str,
    ) -> Result<()> {
        let (from, to) = (self.raw(from)?, self.raw(to)?);
        let (output, input) = (c_string(output)?, c_string(input)?);
        check(unsafe { call(self.as_ptr(), from, output.as_ptr(), to, input.as_ptr()) })
    }

    /// Calls `hear` inside a tick with every value that an `inputOutput` or
    /// `outputOnly` field gets, such as `touchTime` of a TouchSensor. The types
    /// are those of [`Session::field`]. The closure cannot use the session: let it
    /// send to a channel, and act on that after the tick. A panic in it ends the
    /// process.
    ///
    /// ```no_run
    /// # fn hear(session: &mut x3d::Session) -> x3d::Result<()> {
    /// let button = session.find_def("Button")?;
    /// let (send, clicks) = std::sync::mpsc::channel();
    /// session.listen(button, "touchTime", move |time: f64| _ = send.send(time))?;
    /// session.tick(1.0)?;
    /// for time in clicks.try_iter() {
    ///     println!("clicked at {time}");
    /// }
    /// # Ok(())
    /// # }
    /// ```
    pub fn listen<T: FieldOutput>(
        &mut self,
        node: Node,
        field: &str,
        mut hear: impl FnMut(T) + Send + 'static,
    ) -> Result<Listener> {
        let known = self.field_type(node, field)?;
        if known.is_some_and(|known| !T::fits(known)) {
            let known = crate::nodes::type_name(known.unwrap_or_default());
            let text = format!("{field} is an {known}, not {}", std::any::type_name::<T>());
            return Err(Error::new(Status::Type, text));
        }
        let (raw, name) = (self.raw(node)?, c_string(field)?);
        let hear: Hear = Box::new(move |value| {
            // SAFETY: the library lays the value out as its type says.
            if let Some(value) = unsafe { T::read(value) } {
                hear(value);
            }
        });
        let user = Box::into_raw(Box::new(hear));
        let id = out(|p| unsafe {
            x3d_session_add_field_listener(
                self.as_ptr(),
                raw,
                name.as_ptr(),
                Some(on_field),
                user.cast(),
                p,
            )
        });
        match id {
            Ok(id) => {
                self.listeners.0.push((id, user));
                let session = self.number;
                Ok(Listener { id, session })
            }
            Err(error) => {
                // SAFETY: the library did not keep it.
                drop(unsafe { Box::from_raw(user) });
                Err(error)
            }
        }
    }
    /// Drops a closure of [`Session::listen`]. The session does so for the rest.
    pub fn stop_listening(&mut self, listener: Listener) -> Result<()> {
        let mut all = self.listeners.0.iter();
        let at = all.position(|(id, _)| *id == listener.id && self.number == listener.session);
        let at = at.ok_or_else(|| Error::new(Status::NotFound, "no such listener"))?;
        check(unsafe { x3d_session_remove_field_listener(self.as_ptr(), listener.id) })?;
        let (_, hear) = self.listeners.0.swap_remove(at);
        // SAFETY: the library let go of it.
        drop(unsafe { Box::from_raw(hear) });
        Ok(())
    }
}
