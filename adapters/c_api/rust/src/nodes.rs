//! Looking into a running world: its nodes and their fields.
use crate::{
    document::{Diagnostic, Document, Encoding, c_string, diagnostics, take_buffer, view_text},
    error::{Error, Result, Status, check, out, ptr_out, sized},
    session::Session,
    sys::*,
};
use std::{ffi::CStr, ptr, str::FromStr};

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
impl Node {
    /// The handle for a `sys` call on the node's own session.
    pub fn as_ptr(self) -> *const x3d_node {
        self.raw
    }
}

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
pub(crate) struct Value(pub(crate) *mut x3d_field_value);
impl Drop for Value {
    fn drop(&mut self) {
        unsafe { x3d_field_value_free(self.0) }
    }
}

/// What the elements of a type are made of, and of how many.
enum Parts {
    Bool,
    Int,
    Float(usize),
    Double(usize),
    Text,
    Image,
}
/// The type of a field with one element of this type. The SF and the MF tag
/// follow each other.
pub(crate) fn single(field_type: x3d_field_type) -> x3d_field_type {
    field_type.saturating_sub((field_type + 1) % 2)
}
/// Such as `SFVec3f`, or empty for a type the library cannot pass on.
pub(crate) fn type_name(field_type: x3d_field_type) -> &'static str {
    let known = (field_type as usize).checked_sub(1);
    known.and_then(|i| TYPES.get(i)).unwrap_or(&"")
}
fn parts(field_type: x3d_field_type) -> Option<Parts> {
    Some(match single(field_type) as _ {
        X3D_SFBOOL => Parts::Bool,
        X3D_SFINT32 => Parts::Int,
        X3D_SFFLOAT => Parts::Float(1),
        X3D_SFDOUBLE | X3D_SFTIME => Parts::Double(1),
        X3D_SFVEC2F => Parts::Float(2),
        X3D_SFVEC3F | X3D_SFCOLOR => Parts::Float(3),
        X3D_SFVEC4F | X3D_SFCOLORRGBA | X3D_SFROTATION => Parts::Float(4),
        X3D_SFVEC2D => Parts::Double(2),
        X3D_SFVEC3D => Parts::Double(3),
        X3D_SFVEC4D | X3D_SFQUATERNION => Parts::Double(4),
        X3D_SFMATRIX3F => Parts::Float(9),
        X3D_SFMATRIX4F => Parts::Float(16),
        X3D_SFMATRIX3D => Parts::Double(9),
        X3D_SFMATRIX4D => Parts::Double(16),
        X3D_SFSTRING | X3D_SFENUM => Parts::Text,
        X3D_SFIMAGE => Parts::Image,
        _ => return None,
    })
}

// The first `most` elements of a value, as text.
unsafe fn elements(value: &x3d_value, most: usize) -> Vec<String> {
    unsafe fn all<T>(value: &x3d_value, count: usize) -> &[T] {
        if value.data.is_null() {
            return &[];
        }
        unsafe { std::slice::from_raw_parts(value.data.cast(), count) }
    }
    fn join<T: ToString>(numbers: &[T], width: usize) -> Vec<String> {
        let text = |element: &[T]| {
            let parts: Vec<_> = element.iter().map(T::to_string).collect();
            parts.join(" ")
        };
        numbers.chunks(width).map(text).collect()
    }
    let shown = value.count.min(most);
    unsafe {
        match parts(value.type_) {
            Some(Parts::Bool) => {
                let word = |bit: &u8| (*bit != 0).to_string();
                all(value, shown).iter().map(word).collect()
            }
            Some(Parts::Int) => join::<i32>(all(value, shown), 1),
            Some(Parts::Float(width)) => join::<f32>(all(value, shown * width), width),
            Some(Parts::Double(width)) => join::<f64>(all(value, shown * width), width),
            Some(Parts::Text) => {
                let text = |s: &x3d_string| quoted(&view_text(*s));
                all(value, shown).iter().map(text).collect()
            }
            Some(Parts::Image) => {
                let size =
                    |i: &x3d_image| format!("{} x {} x {} bytes", i.width, i.height, i.components);
                all(value, shown).iter().map(size).collect()
            }
            None => Vec::new(),
        }
    }
}

fn quoted(text: &str) -> String {
    let text = text.replace('\\', r"\\").replace('"', "\\\"");
    format!("\"{}\"", text.replace('\n', r"\n"))
}

fn malformed(text: &str) -> Error {
    Error::new(Status::Argument, text)
}

fn numbers<T: FromStr>(text: &str, width: usize) -> Result<Vec<T>> {
    let words = text.split(|c: char| c.is_whitespace() || c == ',');
    let words = words.filter(|word| !word.is_empty());
    let numbers = words
        .map(|word| {
            let number = word.parse().ok();
            // Rust also reads "inf" and "nan".
            let number = number.filter(|_| !word.contains(['n', 'N']));
            number.ok_or_else(|| malformed(&format!("\"{word}\" is not a number of this type")))
        })
        .collect::<Result<Vec<T>>>()?;
    if numbers.len() % width != 0 {
        return Err(malformed(&format!("a value here has {width} numbers")));
    }
    Ok(numbers)
}

// Strings in quotes, or all of the text as one.
fn strings(text: &str) -> Result<Vec<String>> {
    if !text.trim_start().starts_with('"') {
        let some = !text.trim().is_empty();
        return Ok(some.then(|| text.to_owned()).into_iter().collect());
    }
    let mut strings = Vec::new();
    let mut open: Option<String> = None;
    let mut letters = text.chars();
    while let Some(c) = letters.next() {
        match (&mut open, c) {
            (Some(_), '"') => strings.extend(open.take()),
            (Some(string), '\\') => match letters.next() {
                Some('n') => string.push('\n'),
                next => string.extend(next),
            },
            (Some(string), c) => string.push(c),
            (None, '"') => open = Some(String::new()),
            (None, c) if c.is_whitespace() || c == ',' => {}
            (None, _) => return Err(malformed("text between the strings")),
        }
    }
    match open {
        Some(_) => Err(malformed("a string has no end")),
        None => Ok(strings),
    }
}

impl Session {
    pub(crate) fn node(&self, raw: *const x3d_node) -> Node {
        let session = self.number;
        Node { raw, session }
    }
    pub(crate) fn raw(&self, node: Node) -> Result<*const x3d_node> {
        if node.session != self.number {
            let text = "the node belongs to another session";
            return Err(Error::new(Status::Argument, text));
        }
        Ok(node.raw)
    }
    pub(crate) fn raw_or_null(&self, node: Option<Node>) -> Result<*const x3d_node> {
        node.map_or(Ok(ptr::null()), |node| self.raw(node))
    }
    /// The node of a handle that a `sys` call gave.
    ///
    /// # Safety
    /// The handle is not NULL and comes from a call on this session.
    pub unsafe fn node_from_ptr(&self, raw: *const x3d_node) -> Node {
        self.node(raw)
    }

    /// The type of a node, such as `Transform`.
    pub fn node_type(&self, node: Node) -> Result<String> {
        let node = self.raw(node)?;
        let name = out(|p| unsafe { x3d_session_node_type(self.as_ptr(), node, p) })?;
        // SAFETY: the name lives as long as the session.
        Ok(unsafe { view_text(name) })
    }
    // Also by the ROUTE name of an output. `None` for an unknown field.
    pub(crate) fn field_type(&self, node: Node, field: &str) -> Result<Option<x3d_field_type>> {
        let (node, field) = (self.raw(node)?, c_string(field)?);
        let found = |name: &CStr| {
            sized::<x3d_field_desc>(|p, n| unsafe {
                x3d_session_find_field(self.as_ptr(), node, name.as_ptr(), p, n)
            })
        };
        match found(&field) {
            Ok(known) => Ok(Some(known.type_)),
            Err(e) if e.status == Status::NotFound => {
                let bytes = field.to_bytes().strip_suffix(b"_changed");
                let name = bytes.and_then(|b| std::ffi::CString::new(b).ok());
                Ok(name.and_then(|name| found(&name).ok()).map(|f| f.type_))
            }
            Err(e) => Err(e),
        }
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
        // SAFETY: the steps last until the next call that picks or changes the world.
        let steps = unsafe { self.steps(hit.path, hit.path_count) };
        // The inside of a StaticGroup has no nodes.
        Ok(steps.into_iter().map_while(|step| step.node).collect())
    }

    /// The fields a node has, with those a Script declares.
    pub fn fields(&self, node: Node) -> Result<Vec<Field>> {
        let node = self.raw(node)?;
        let count = out(|p| unsafe { x3d_session_field_count(self.as_ptr(), node, p) })?;
        let field = |i| unsafe {
            let field =
                sized::<x3d_field_desc>(|p, n| x3d_session_field_at(self.as_ptr(), node, i, p, n))?;
            let name = CStr::from_ptr(field.name);
            Ok(Field {
                name: name.to_string_lossy().into_owned(),
                field_type: type_name(field.type_),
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

    /// A field's value now as text, with at most `most` elements, and how many
    /// elements it has. An error for an `inputOnly` field and for one of nodes.
    pub fn field_text(&self, node: Node, field: &str, most: usize) -> Result<(String, usize)> {
        let (node, name) = (self.raw(node)?, c_string(field)?);
        let value = Value(ptr_out(|p| unsafe {
            x3d_session_get_field(self.as_ptr(), node, name.as_ptr(), p)
        })?);
        let view = out(|p| unsafe { x3d_field_value_view(value.0, p) })?;
        // SAFETY: the view is laid out as its type says and lives in `value`.
        Ok((unsafe { elements(&view, most) }.join(", "), view.count))
    }

    /// Sets an `inputOutput` field at the next tick from text as
    /// [`Session::field_text`] writes it. A single string needs no quotes.
    /// Images and nodes cannot be set.
    pub fn set_field_text(&mut self, node: Node, field: &str, text: &str) -> Result<()> {
        let (node, name) = (self.raw(node)?, c_string(field)?);
        let known = sized::<x3d_field_desc>(|p, n| unsafe {
            x3d_session_find_field(self.as_ptr(), node, name.as_ptr(), p, n)
        })?;
        let set = |count, data| {
            let type_ = known.type_;
            let value = x3d_value { type_, count, data };
            // SAFETY: the data is laid out as its type says, and copied.
            check(unsafe { x3d_session_set_field(self.as_ptr(), node, name.as_ptr(), &value) })
        };
        match parts(known.type_) {
            Some(Parts::Bool) => {
                let words = text.split_whitespace().map(|word| match word {
                    "true" | "TRUE" => Ok(1),
                    "false" | "FALSE" => Ok(0),
                    _ => Err(malformed("a value here is true or false")),
                });
                let bits: Vec<u8> = words.collect::<Result<_>>()?;
                set(bits.len(), bits.as_ptr().cast())
            }
            Some(Parts::Int) => {
                let all = numbers::<i32>(text, 1)?;
                set(all.len(), all.as_ptr().cast())
            }
            Some(Parts::Float(width)) => {
                let all = numbers::<f32>(text, width)?;
                if !all.iter().all(|n| n.is_finite()) {
                    return Err(malformed("a number is too large"));
                }
                set(all.len() / width, all.as_ptr().cast())
            }
            Some(Parts::Double(width)) => {
                let all = numbers::<f64>(text, width)?;
                if !all.iter().all(|n| n.is_finite()) {
                    return Err(malformed("a number is too large"));
                }
                set(all.len() / width, all.as_ptr().cast())
            }
            Some(Parts::Text) => {
                let all = strings(text)?;
                let view = |s: &String| x3d_string {
                    data: s.as_ptr().cast(),
                    size: s.len(),
                };
                let views: Vec<_> = all.iter().map(view).collect();
                set(views.len(), views.as_ptr().cast())
            }
            Some(Parts::Image) | None => {
                let text = "a field of this type cannot be set from text";
                Err(Error::new(Status::Unsupported, text))
            }
        }
    }

    /// Where a node is, as text that finds it again in this world or in a new
    /// session of the same file.
    pub fn node_path(&self, node: Node) -> Result<String> {
        let node = self.raw(node)?;
        let path = take_buffer(|p| unsafe { x3d_session_node_path(self.as_ptr(), node, p) })?;
        Ok(String::from_utf8_lossy(&path).into_owned())
    }
    /// How many nodes there are in each list on the way to a node, from a path
    /// that [`Self::node_path`] gave. A path by DEF name has no lists.
    pub fn child_counts(&self, path: &str) -> Vec<usize> {
        let count = |(parent, field): (Option<&str>, &str)| {
            let parent = parent.map(|path| self.raw(self.find_path(path)?));
            let parent = parent.transpose()?.unwrap_or(ptr::null());
            let field = c_string(&unescaped(field).unwrap_or_default())?;
            out(|p| unsafe { x3d_session_child_count(self.as_ptr(), parent, field.as_ptr(), p) })
        };
        lists(path).map(|list| count(list).unwrap_or(0)).collect()
    }
    /// The world as it is now, or one node of it with what is below it, as
    /// text that loads as the same world. XML, ClassicVRML or JSON. What changed
    /// inside an Inline or a PROTO instance is not in it. Comes with what the
    /// text cannot say.
    pub fn write(
        &mut self,
        node: Option<Node>,
        encoding: Encoding,
    ) -> Result<(Vec<u8>, Vec<Diagnostic>)> {
        let node = self.raw_or_null(node)?;
        let (session, mut omitted) = (self.as_ptr(), ptr::null_mut());
        let bytes = take_buffer(|p| unsafe {
            x3d_session_write(session, node, encoding.raw(), 0, p, &mut omitted)
        })?;
        Ok((bytes, diagnostics(omitted)?))
    }

    /// Valid content that has no effect, such as an empty first view or an
    /// animation nothing starts. Call after the first tick. Walks the whole scene.
    pub fn hints(&self) -> Result<Vec<Diagnostic>> {
        diagnostics(ptr_out(|p| unsafe { x3d_session_hints(self.as_ptr(), p) })?)
    }

    pub fn find_path(&self, path: &str) -> Result<Node> {
        let path = c_string(path)?;
        let mut node = ptr::null();
        check(unsafe { x3d_session_find_path(self.as_ptr(), path.as_ptr(), &mut node) })?;
        Ok(self.node(node))
    }
}

// The lists on the way of a path: each node that has one, and the field.
fn lists(path: &str) -> impl Iterator<Item = (Option<&str>, &str)> {
    let places = path
        .strip_prefix("/roots/")
        .map(|_| path.match_indices('/'));
    let mut slashes = places.into_iter().flatten().map(|(at, _)| at);
    std::iter::from_fn(move || {
        let (start, end) = (slashes.next()?, slashes.next()?);
        Some(match start {
            0 => (None, ""),
            _ => (Some(&path[..start]), &path[start + 1..end]),
        })
    })
}

// A name in a path, without its %XX.
fn unescaped(name: &str) -> Option<String> {
    let mut parts = name.split('%');
    let mut bytes = parts.next()?.as_bytes().to_vec();
    for part in parts {
        bytes.push(u8::from_str_radix(part.get(..2)?, 16).ok()?);
        bytes.extend(&part.as_bytes()[2..]);
    }
    String::from_utf8(bytes).ok()
}

fn nowhere() -> Error {
    Error::new(Status::NotFound, "no such node in the document")
}

impl Document {
    // The node at a path. `count` gets the length of each list on the way.
    fn at_path(&mut self, path: &str, mut count: impl FnMut(usize)) -> Result<*mut x3d_doc_node> {
        let Some(path) = path.strip_prefix("/roots/") else {
            // Of a name in an Inline there is no such DEF.
            let name = c_string(&unescaped(path).ok_or_else(nowhere)?)?;
            return ptr_out(|p| unsafe { x3d_doc_find_def(self.raw, name.as_ptr(), p) });
        };
        let mut steps = path.split('/');
        let mut node = ptr::null_mut();
        let mut slot = Some("");
        while let Some(name) = slot {
            let name = c_string(&unescaped(name).ok_or_else(nowhere)?)?;
            let index = steps.next().and_then(|index| index.parse().ok());
            let index = index.ok_or_else(nowhere)?;
            count(out(|p| unsafe {
                x3d_doc_child_count(self.raw, node, name.as_ptr(), p)
            })?);
            node =
                ptr_out(|p| unsafe { x3d_doc_child_at(self.raw, node, name.as_ptr(), index, p) })?;
            slot = steps.next();
        }
        Ok(node)
    }
    /// What [`Session::child_counts`] is for the document. Where the two differ,
    /// the running scene has other nodes, and the path may lead to another one.
    pub fn child_counts(&mut self, path: &str) -> Vec<usize> {
        let mut counts = Vec::new();
        // A path that ends early has fewer of them.
        let _ = self.at_path(path, |count| counts.push(count));
        counts
    }

    /// Sets a field of the node at `path`, as [`Session::node_path`] gives it
    /// for a session of this document, from text as
    /// [`Session::set_field_text`] takes it. An error where the document itself
    /// has no such node, or another type of node is
    /// there. The type of a PROTO instance is the PROTO's name.
    pub fn set_field_text(
        &mut self,
        path: &str,
        node_type: &str,
        field: &str,
        text: &str,
    ) -> Result<()> {
        let node = self.at_path(path, |_| ())?;
        let there = sized::<x3d_doc_node_info>(|p, n| unsafe {
            x3d_doc_node_describe(self.raw, node, p, n)
        })?;
        if unsafe { view_text(there.type_) } != node_type {
            return Err(nowhere());
        }
        let mut count = 0;
        check(unsafe { x3d_doc_field_count(self.raw, node, &mut count) })?;
        let mut known = None;
        for index in 0..count {
            let one = sized::<x3d_field_desc>(|p, n| unsafe {
                x3d_doc_field_at(self.raw, node, index, p, n)
            })?;
            // SAFETY: the document keeps the name.
            if unsafe { CStr::from_ptr(one.name) }.to_bytes() == field.as_bytes() {
                known = Some(one.type_);
            }
        }
        // The library reads text as an XML attribute has it.
        let text = match known.unwrap_or_default() as _ {
            X3D_SFSTRING | X3D_SFENUM => strings(text)?.concat(),
            X3D_MFSTRING | X3D_MFENUM => {
                let quote = |s: &String| {
                    let text = s.replace('\\', r"\\").replace('"', "\\\"");
                    format!("\"{text}\"")
                };
                let all: Vec<_> = strings(text)?.iter().map(quote).collect();
                all.join(" ")
            }
            X3D_SFBOOL | X3D_MFBOOL => text.to_lowercase(),
            _ => text.to_owned(),
        };
        let (field, text) = (c_string(field)?, c_string(&text)?);
        check(unsafe { x3d_doc_set_field_text(self.raw, node, field.as_ptr(), text.as_ptr()) })
    }
}
