//! Looking into a running world: its nodes and their fields.
use crate::{
    document::{c_string, ptr_out, take_buffer, view_text},
    error::{Error, Result, Status, check, out, sized},
    session::Session,
    sys::*,
};
use std::ptr;

/// A node of one session. It can be kept and compared: when the node has left
/// the scene or the session is another one, a call with it is an error.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub struct Node {
    raw: *const x3d_node,
    session: u64,
}
// SAFETY: only a call on its session, which may be made on any thread, reads
// what the pointer names.
unsafe impl Send for Node {}
unsafe impl Sync for Node {}

/// One line of [`Session::outline`].
#[derive(Clone, Debug)]
pub struct OutlineRow {
    pub node: Node,
    /// Such as `Transform`.
    pub node_type: String,
    /// Its DEF name, or empty.
    pub def: String,
    /// The parent's field it is in, empty for a root node.
    pub field: String,
    /// Its place in that field or among the root nodes.
    pub index: usize,
    pub depth: usize,
    /// The PROTO it is an instance of, or empty.
    pub proto_name: String,
    pub has_children: bool,
    /// An Inline that has loaded: its scene's root nodes are below it.
    pub enters_inline: bool,
}

/// The open part of a scene, in the order of its file.
#[derive(Clone, Debug, Default)]
pub struct Outline {
    pub rows: Vec<OutlineRow>,
    /// There were more rows than asked for.
    pub truncated: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Access {
    InitializeOnly,
    InputOnly,
    OutputOnly,
    InputOutput,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Field {
    pub name: String,
    /// Such as `SFVec3f`, or empty for a type the library cannot pass on.
    pub field_type: &'static str,
    pub access: Access,
}

const TYPES: [&str; 46] = [
    "SFBool",
    "MFBool",
    "SFInt32",
    "MFInt32",
    "SFFloat",
    "MFFloat",
    "SFDouble",
    "MFDouble",
    "SFTime",
    "MFTime",
    "SFString",
    "MFString",
    "SFVec2f",
    "MFVec2f",
    "SFVec3f",
    "MFVec3f",
    "SFVec4f",
    "MFVec4f",
    "SFVec2d",
    "MFVec2d",
    "SFVec3d",
    "MFVec3d",
    "SFVec4d",
    "MFVec4d",
    "SFColor",
    "MFColor",
    "SFColorRGBA",
    "MFColorRGBA",
    "SFRotation",
    "MFRotation",
    "SFQuaternion",
    "MFQuaternion",
    "SFMatrix3f",
    "MFMatrix3f",
    "SFMatrix4f",
    "MFMatrix4f",
    "SFMatrix3d",
    "MFMatrix3d",
    "SFMatrix4d",
    "MFMatrix4d",
    "SFEnum",
    "MFEnum",
    "SFNode",
    "MFNode",
    "SFImage",
    "MFImage",
];

struct List(*mut x3d_outline);
impl Drop for List {
    fn drop(&mut self) {
        unsafe { x3d_outline_free(self.0) }
    }
}
struct Value(*mut x3d_field_value);
impl Drop for Value {
    fn drop(&mut self) {
        unsafe { x3d_field_value_free(self.0) }
    }
}

// The first `most` elements of a value, of `width` numbers each.
unsafe fn numbers<T: Copy + ToString>(value: &x3d_value, width: usize, most: usize) -> Vec<String> {
    if value.data.is_null() {
        return Vec::new();
    }
    let shown = value.count.min(most) * width;
    let all = unsafe { std::slice::from_raw_parts(value.data.cast::<T>(), shown) };
    let text = |element: &[T]| {
        let parts: Vec<_> = element.iter().map(T::to_string).collect();
        parts.join(" ")
    };
    all.chunks(width).map(text).collect()
}

unsafe fn elements(value: &x3d_value, most: usize) -> Vec<String> {
    // The SF and the MF tag of a type follow each other.
    let single = value.type_.saturating_sub((value.type_ + 1) % 2);
    unsafe {
        match single as _ {
            X3D_SFBOOL => {
                let bits = numbers::<u8>(value, 1, most);
                let word = |bit: String| if bit == "0" { "false" } else { "true" };
                bits.into_iter().map(|bit| word(bit).to_owned()).collect()
            }
            X3D_SFINT32 => numbers::<i32>(value, 1, most),
            X3D_SFFLOAT => numbers::<f32>(value, 1, most),
            X3D_SFDOUBLE | X3D_SFTIME => numbers::<f64>(value, 1, most),
            X3D_SFVEC2F => numbers::<f32>(value, 2, most),
            X3D_SFVEC3F | X3D_SFCOLOR => numbers::<f32>(value, 3, most),
            X3D_SFVEC4F | X3D_SFCOLORRGBA | X3D_SFROTATION => numbers::<f32>(value, 4, most),
            X3D_SFVEC2D => numbers::<f64>(value, 2, most),
            X3D_SFVEC3D => numbers::<f64>(value, 3, most),
            X3D_SFVEC4D | X3D_SFQUATERNION => numbers::<f64>(value, 4, most),
            X3D_SFMATRIX3F => numbers::<f32>(value, 9, most),
            X3D_SFMATRIX4F => numbers::<f32>(value, 16, most),
            X3D_SFMATRIX3D => numbers::<f64>(value, 9, most),
            X3D_SFMATRIX4D => numbers::<f64>(value, 16, most),
            _ if value.data.is_null() => Vec::new(),
            X3D_SFSTRING | X3D_SFENUM => {
                let shown = value.count.min(most);
                let all = std::slice::from_raw_parts(value.data.cast::<x3d_string>(), shown);
                all.iter().map(|s| format!("{:?}", view_text(*s))).collect()
            }
            X3D_SFIMAGE => {
                let shown = value.count.min(most);
                let all = std::slice::from_raw_parts(value.data.cast::<x3d_image>(), shown);
                let size =
                    |i: &x3d_image| format!("{} x {} x {} bytes", i.width, i.height, i.components);
                all.iter().map(size).collect()
            }
            _ => Vec::new(),
        }
    }
}

impl Session {
    fn node(&self, raw: *const x3d_node) -> Node {
        let session = self.number;
        Node { raw, session }
    }
    fn raw(&self, node: Node) -> Result<*const x3d_node> {
        if node.session != self.number {
            let text = "the node belongs to another session";
            return Err(Error::new(Status::Argument, text));
        }
        Ok(node.raw)
    }

    /// The root nodes, and below each node of `open` its children, up to
    /// `most` rows. Nodes that have left the scene are ignored.
    pub fn outline(&self, open: &[Node], most: usize) -> Result<Outline> {
        let open: Vec<_> = (open.iter().map(|n| self.raw(*n))).collect::<Result<_>>()?;
        let mut truncated = 0;
        let list = List(ptr_out(|p| unsafe {
            x3d_session_outline(
                self.as_ptr(),
                open.as_ptr(),
                open.len(),
                most,
                p,
                &mut truncated,
            )
        })?);
        let count = out(|p| unsafe { x3d_outline_count(list.0, p) })?;
        let row = |i| unsafe {
            let row = sized::<x3d_outline_row>(|p, n| x3d_outline_at(list.0, i, p, n))?;
            Ok(OutlineRow {
                node: self.node(row.node),
                node_type: view_text(row.type_),
                def: view_text(row.def),
                field: view_text(row.field),
                index: row.index,
                depth: row.depth,
                proto_name: view_text(row.proto_name),
                has_children: row.has_children != 0,
                enters_inline: row.enters_inline != 0,
            })
        };
        Ok(Outline {
            rows: (0..count).map(row).collect::<Result<_>>()?,
            truncated: truncated != 0,
        })
    }

    /// The nodes from a root node to the Shape, or other drawn node, under the
    /// pointer. Empty beside the world's objects.
    pub fn nodes_at_pointer(&self) -> Result<Vec<Node>> {
        let mut hit = x3d_pick_hit::default();
        out(|count| unsafe {
            let size = size_of::<x3d_pick_hit>();
            x3d_session_pick(
                self.as_ptr(),
                X3D_VIEW_NONE,
                ptr::null(),
                &mut hit,
                size,
                1,
                count,
            )
        })?;
        if hit.path.is_null() {
            return Ok(Vec::new());
        }
        // SAFETY: the steps last until the next call that picks or changes the world.
        let steps = unsafe { std::slice::from_raw_parts(hit.path, hit.path_count) };
        // The inside of a StaticGroup has no nodes.
        let known = steps.iter().take_while(|step| !step.node.is_null());
        Ok(known.map(|step| self.node(step.node)).collect())
    }

    /// The fields a node has, with those a Script declares.
    pub fn fields(&self, node: Node) -> Result<Vec<Field>> {
        let node = self.raw(node)?;
        let count = out(|p| unsafe { x3d_session_field_count(self.as_ptr(), node, p) })?;
        let field = |i| unsafe {
            let field =
                sized::<x3d_field_desc>(|p, n| x3d_session_field_at(self.as_ptr(), node, i, p, n))?;
            let name = std::ffi::CStr::from_ptr(field.name);
            let known = (field.type_ as usize).checked_sub(1);
            Ok(Field {
                name: name.to_string_lossy().into_owned(),
                field_type: known.and_then(|i| TYPES.get(i)).unwrap_or(&""),
                access: match field.access as _ {
                    X3D_ACCESS_INITIALIZE_ONLY => Access::InitializeOnly,
                    X3D_ACCESS_INPUT_ONLY => Access::InputOnly,
                    X3D_ACCESS_OUTPUT_ONLY => Access::OutputOnly,
                    _ => Access::InputOutput,
                },
            })
        };
        (0..count).map(field).collect()
    }

    /// A field's value now, as text to show: at most `most` elements and how
    /// many there are. An error for an `inputOnly` field and for one of nodes.
    pub fn field_text(&self, node: Node, field: &str, most: usize) -> Result<String> {
        let (node, name) = (self.raw(node)?, c_string(field)?);
        let value = Value(ptr_out(|p| unsafe {
            x3d_session_get_field(self.as_ptr(), node, name.as_ptr(), p)
        })?);
        let view = out(|p| unsafe { x3d_field_value_view(value.0, p) })?;
        // SAFETY: the view is laid out as its type says and lives in `value`.
        let mut text = unsafe { elements(&view, most) }.join(", ");
        if view.count > most {
            text += &format!(", … ({} in all)", view.count);
        }
        Ok(text)
    }

    /// Where a node is, as text that finds it again in this world or in a new
    /// session of the same file.
    pub fn node_path(&self, node: Node) -> Result<String> {
        let node = self.raw(node)?;
        let path = take_buffer(|p| unsafe { x3d_session_node_path(self.as_ptr(), node, p) })?;
        Ok(String::from_utf8_lossy(&path).into_owned())
    }
    pub fn find_path(&self, path: &str) -> Result<Node> {
        let path = c_string(path)?;
        let mut node = ptr::null();
        check(unsafe { x3d_session_find_path(self.as_ptr(), path.as_ptr(), &mut node) })?;
        Ok(self.node(node))
    }
}
