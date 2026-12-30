//! Reading and writing fields as Rust values, for programs that do so every frame.
use crate::{
    document::{c_string, view_text},
    error::{Error, Result, Status, check, out, ptr_out, sized},
    nodes::{Node, Value, single},
    session::Session,
    sys::*,
};
use std::{
    borrow::Cow,
    ffi::{c_char, c_void},
    ptr, slice,
};

/// The value of an `SFImage`.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Image<'a> {
    pub width: u32,
    pub height: u32,
    /// Bytes in a pixel: 1 grey, 2 grey and alpha, 3 RGB, 4 RGBA.
    pub components: u32,
    /// Rows from the bottom up.
    pub pixels: Cow<'a, [u8]>,
}

/// Where a RigidBody is in the simulation, in world coordinates.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct BodyState {
    pub position: [f32; 3],
    /// An axis and an angle in radians, as an `SFRotation` has them.
    pub orientation: [f32; 4],
    pub linear_velocity: [f32; 3],
    pub angular_velocity: [f32; 3],
    /// False while the engine has put the body to sleep.
    pub awake: bool,
}

/// Hands the library elements of a type it knows.
pub type Give<'a> = &'a mut dyn FnMut(x3d_field_type, *const c_void) -> Result<()>;

mod sealed {
    pub trait Sealed {}
}
use sealed::Sealed;

/// One element of a field to write.
pub trait Item: Sealed + Sized {
    /// Passes the elements on, for a field with elements of the type `wanted`.
    #[doc(hidden)]
    fn give(items: &[Self], wanted: x3d_field_type, to: Give) -> Result<()>;
}

/// One element of a field as it is read.
pub trait Element: Sealed + Sized {
    #[doc(hidden)]
    const TYPES: &'static [x3d_field_type];
    #[doc(hidden)]
    type Raw;
    /// SAFETY: `raw` and what it points to are live.
    #[doc(hidden)]
    unsafe fn read(raw: &Self::Raw) -> Self;
}

/// What [`Session::set_field`] takes: one [`Item`] for an SF field, a slice, an
/// array or a `Vec` of them by reference for an MF field.
///
/// | Rust | X3D |
/// |---|---|
/// | `bool`, `i32` | `SFBool`, `SFInt32` |
/// | `f32` | `SFFloat` |
/// | `[f32; 3]` | `SFVec3f`, `SFColor` |
/// | `[f32; 4]` | `SFVec4f`, `SFColorRGBA`, `SFRotation` (axis, then the angle in radians) |
/// | `f64` | `SFDouble`, `SFTime` |
/// | `[f64; 4]` | `SFVec4d`, `SFQuaternion` |
/// | `[f32; N]`, `[f64; N]` | `SFVec2f`, `SFVec2d`, `SFVec3d` and, with 9 or 16 numbers, the matrices |
/// | `&str`, `String` | `SFString`, and the enumerations |
/// | [`Image`] | `SFImage` |
///
/// An `f64` also sets a field of 32-bit numbers, rounded, so that `0.5` and
/// `[0., 1., 0.]` need no type.
pub trait FieldInput: Sealed {
    #[doc(hidden)]
    const MANY: bool;
    #[doc(hidden)]
    fn count(&self) -> usize;
    #[doc(hidden)]
    fn give(&self, wanted: x3d_field_type, to: Give) -> Result<()>;
}

/// What [`Session::field`] gives: one [`Element`] of an SF field, or a `Vec` of
/// those of an MF field. The types are those of [`FieldInput`], with `String`
/// for text.
pub trait FieldOutput: Sealed + Sized {
    /// SAFETY: the value is live and laid out as its type says.
    #[doc(hidden)]
    unsafe fn read(value: &x3d_value) -> Option<Self>;
    /// Whether a field of this type has such values.
    #[doc(hidden)]
    fn fits(field_type: x3d_field_type) -> bool;
}

impl<T: Sealed> Sealed for Vec<T> {}
impl<T: Sealed> Sealed for &[T] {}
impl<T: Sealed> Sealed for &Vec<T> {}
impl<T: Sealed, const N: usize> Sealed for &[T; N] {}

impl<T: Item> FieldInput for T {
    const MANY: bool = false;
    fn count(&self) -> usize {
        1
    }
    fn give(&self, wanted: x3d_field_type, to: Give) -> Result<()> {
        T::give(slice::from_ref(self), wanted, to)
    }
}
macro_rules! lists {
    ($([$($n:tt)*] $list:ty),*) => {$(
        impl<T: Item, $($n)*> FieldInput for $list {
            const MANY: bool = true;
            fn count(&self) -> usize {
                self.len()
            }
            fn give(&self, wanted: x3d_field_type, to: Give) -> Result<()> {
                T::give(&self[..], wanted, to)
            }
        }
    )*};
}
lists!([] &[T], [] &Vec<T>, [const N: usize] &[T; N]);

unsafe fn elements<T: Element>(value: &x3d_value) -> Option<&[T::Raw]> {
    if !T::TYPES.contains(&single(value.type_)) {
        return None;
    }
    if value.data.is_null() {
        return Some(&[]);
    }
    Some(unsafe { slice::from_raw_parts(value.data.cast(), value.count) })
}
impl<T: Element> FieldOutput for T {
    unsafe fn read(value: &x3d_value) -> Option<Self> {
        if value.type_ != single(value.type_) {
            return None;
        }
        unsafe { Some(T::read(elements::<T>(value)?.first()?)) }
    }
    fn fits(field_type: x3d_field_type) -> bool {
        T::TYPES.contains(&field_type)
    }
}
impl<T: Element> FieldOutput for Vec<T> {
    unsafe fn read(value: &x3d_value) -> Option<Self> {
        if value.type_ == single(value.type_) {
            return None;
        }
        let all = unsafe { elements::<T>(value)? };
        Some(all.iter().map(|raw| unsafe { T::read(raw) }).collect())
    }
    fn fits(field_type: x3d_field_type) -> bool {
        field_type != single(field_type) && T::TYPES.contains(&single(field_type))
    }
}

// The type to name to the library. For a field of another type its error says
// what does not fit.
fn fitting(types: &[x3d_field_type], wanted: x3d_field_type) -> x3d_field_type {
    if types.contains(&wanted) {
        wanted
    } else {
        types[0]
    }
}

macro_rules! numbers {
    ($($number:ty: $($types:ident)*),* $(,)?) => {$(
        impl Sealed for $number {}
        impl Element for $number {
            const TYPES: &'static [x3d_field_type] = &[$($types as _),*];
            type Raw = Self;
            unsafe fn read(raw: &Self) -> Self {
                *raw
            }
        }
    )*};
}
numbers! {
    i32: X3D_SFINT32,
    f32: X3D_SFFLOAT,
    [f32; 2]: X3D_SFVEC2F,
    [f32; 3]: X3D_SFVEC3F X3D_SFCOLOR,
    [f32; 4]: X3D_SFVEC4F X3D_SFCOLORRGBA X3D_SFROTATION,
    [f32; 9]: X3D_SFMATRIX3F,
    [f32; 16]: X3D_SFMATRIX4F,
    f64: X3D_SFDOUBLE X3D_SFTIME,
    [f64; 2]: X3D_SFVEC2D,
    [f64; 3]: X3D_SFVEC3D,
    [f64; 4]: X3D_SFVEC4D X3D_SFQUATERNION,
    [f64; 9]: X3D_SFMATRIX3D,
    [f64; 16]: X3D_SFMATRIX4D,
}
macro_rules! as_they_are {
    ($($number:ty),*) => {$(
        impl Item for $number {
            fn give(items: &[Self], wanted: x3d_field_type, to: Give) -> Result<()> {
                to(fitting(Self::TYPES, wanted), items.as_ptr().cast())
            }
        }
    )*};
}
as_they_are!(
    bool, i32, f32, [f32; 2], [f32; 3], [f32; 4], [f32; 9], [f32; 16]
);

fn round(number: &f64) -> Result<f32> {
    let rounded = *number as f32;
    if number.is_finite() && !rounded.is_finite() {
        return Err(Error::new(Status::Argument, "a number is too large"));
    }
    Ok(rounded)
}
fn round_all<const N: usize>(numbers: &[f64; N]) -> Result<[f32; N]> {
    let mut rounded = [0.; N];
    for (to, from) in rounded.iter_mut().zip(numbers) {
        *to = round(from)?;
    }
    Ok(rounded)
}
macro_rules! or_rounded {
    ($($number:ty: $small:ty, $round:ident;)*) => {$(
        impl Item for $number {
            fn give(items: &[Self], wanted: x3d_field_type, to: Give) -> Result<()> {
                if !<$small>::TYPES.contains(&wanted) {
                    return to(fitting(Self::TYPES, wanted), items.as_ptr().cast());
                }
                if let [one] = items {
                    return to(wanted, ptr::from_ref(&$round(one)?).cast());
                }
                let all: Vec<$small> = items.iter().map($round).collect::<Result<_>>()?;
                to(wanted, all.as_ptr().cast())
            }
        }
    )*};
}
or_rounded! {
    f64: f32, round;
    [f64; 2]: [f32; 2], round_all;
    [f64; 3]: [f32; 3], round_all;
    [f64; 4]: [f32; 4], round_all;
    [f64; 9]: [f32; 9], round_all;
    [f64; 16]: [f32; 16], round_all;
}

impl Sealed for bool {}
impl Element for bool {
    const TYPES: &'static [x3d_field_type] = &[X3D_SFBOOL as _];
    type Raw = u8;
    unsafe fn read(raw: &u8) -> Self {
        *raw != 0
    }
}

const TEXT: &[x3d_field_type] = &[X3D_SFSTRING as _, X3D_SFENUM as _];
impl Sealed for String {}
impl Element for String {
    const TYPES: &'static [x3d_field_type] = TEXT;
    type Raw = x3d_string;
    unsafe fn read(raw: &x3d_string) -> Self {
        unsafe { view_text(*raw) }
    }
}
fn give_text<T: AsRef<str>>(items: &[T], wanted: x3d_field_type, to: Give) -> Result<()> {
    let view = |s: &T| x3d_string {
        data: s.as_ref().as_ptr().cast(),
        size: s.as_ref().len(),
    };
    let wanted = fitting(TEXT, wanted);
    if let [one] = items {
        return to(wanted, ptr::from_ref(&view(one)).cast());
    }
    let views: Vec<_> = items.iter().map(view).collect();
    to(wanted, views.as_ptr().cast())
}
impl Item for String {
    fn give(items: &[Self], wanted: x3d_field_type, to: Give) -> Result<()> {
        give_text(items, wanted, to)
    }
}
impl Sealed for &str {}
impl Item for &str {
    fn give(items: &[Self], wanted: x3d_field_type, to: Give) -> Result<()> {
        give_text(items, wanted, to)
    }
}

const IMAGE: &[x3d_field_type] = &[X3D_SFIMAGE as _];
impl Sealed for Image<'_> {}
impl Element for Image<'static> {
    const TYPES: &'static [x3d_field_type] = IMAGE;
    type Raw = x3d_image;
    unsafe fn read(raw: &x3d_image) -> Self {
        let [width, height, components] =
            [raw.width, raw.height, raw.components].map(|n| u32::try_from(n).unwrap_or(0));
        let size = width as usize * height as usize * components as usize;
        let pixels = if size == 0 {
            Vec::new()
        } else {
            unsafe { slice::from_raw_parts(raw.pixels, size) }.to_vec()
        };
        Self {
            width,
            height,
            components,
            pixels: pixels.into(),
        }
    }
}
impl Item for Image<'_> {
    fn give(items: &[Self], wanted: x3d_field_type, to: Give) -> Result<()> {
        let view = |image: &Self| {
            let sizes = [image.width, image.height, image.components];
            let bytes = (sizes.iter()).try_fold(1usize, |all, n| all.checked_mul(*n as usize));
            let [Ok(width), Ok(height), Ok(components)] = sizes.map(i32::try_from) else {
                return Err(Error::new(Status::Argument, "an image is too large"));
            };
            // The library reads this many.
            if bytes != Some(image.pixels.len()) {
                let text = "an image has other than width x height x components bytes";
                return Err(Error::new(Status::Argument, text));
            }
            Ok(x3d_image {
                width,
                height,
                components,
                pixels: image.pixels.as_ptr(),
            })
        };
        let views: Vec<_> = items.iter().map(view).collect::<Result<_>>()?;
        to(fitting(IMAGE, wanted), views.as_ptr().cast())
    }
}

// Calls with a name as C has it, which needs no allocation for a short one.
fn named<T>(name: &str, call: impl FnOnce(*const c_char) -> Result<T>) -> Result<T> {
    let mut short = [0u8; 64];
    if name.len() < short.len() && !name.as_bytes().contains(&0) {
        short[..name.len()].copy_from_slice(name.as_bytes());
        return call(short.as_ptr().cast());
    }
    call(c_string(name)?.as_ptr())
}

type Write = unsafe extern "C" fn(
    *mut x3d_session,
    *const x3d_node,
    *const c_char,
    *const x3d_value,
) -> x3d_status;

impl Session {
    /// The node with this DEF name in the world's own file.
    /// [`Session::find_path`] also reaches into Inlines. Keep the node: it needs
    /// no other lookup.
    pub fn find_def(&self, name: &str) -> Result<Node> {
        let mut node = ptr::null();
        named(name, |name| {
            check(unsafe { x3d_session_find_def(self.as_ptr(), name, &mut node) })
        })?;
        Ok(self.node(node))
    }

    /// A field's value now: `let at: [f32; 3] = session.field(node, "translation")?`.
    /// [`Status::Type`] when the field has another type. An error for an
    /// `inputOnly` field and for one of nodes.
    pub fn field<T: FieldOutput>(&self, node: Node, field: &str) -> Result<T> {
        let node = self.raw(node)?;
        let value = named(field, |name| {
            ptr_out(|p| unsafe { x3d_session_get_field(self.as_ptr(), node, name, p) })
        })?;
        let value = Value(value);
        let view = out(|p| unsafe { x3d_field_value_view(value.0, p) })?;
        // SAFETY: the view is laid out as its type says and lives in `value`.
        unsafe { T::read(&view) }.ok_or_else(|| {
            let known = crate::nodes::type_name(view.type_);
            let text = format!("{field} is an {known}, not {}", std::any::type_name::<T>());
            Error::new(Status::Type, text)
        })
    }

    /// Sets an `inputOutput` field at the next tick. [`FieldInput`] lists the
    /// types. Only a list of texts, of images or of rounded numbers allocates here.
    ///
    /// ```no_run
    /// # fn frame(session: &mut x3d::Session, forces: Vec<[f32; 3]>) -> x3d::Result<()> {
    /// let drone = session.find_def("DroneBody")?;
    /// session.set_field(drone, "forces", &forces)?;
    /// session.set_field(drone, "torques", &[[0., 0.1, 0.]])?;
    /// session.set_field(drone, "linearVelocity", [0., 1., 0.])?;
    /// # Ok(())
    /// # }
    /// ```
    pub fn set_field(&mut self, node: Node, field: &str, value: impl FieldInput) -> Result<()> {
        self.write_field(node, field, value, x3d_session_set_field)
    }
    /// Sends an event to an `inputOnly` or `inputOutput` field, such as one of a
    /// Script, at the next tick.
    pub fn post_event(&mut self, node: Node, field: &str, value: impl FieldInput) -> Result<()> {
        self.write_field(node, field, value, x3d_session_post_event)
    }
    fn write_field<V: FieldInput>(
        &mut self,
        node: Node,
        field: &str,
        value: V,
        write: Write,
    ) -> Result<()> {
        let (node, session) = (self.raw(node)?, self.as_ptr());
        named(field, |name| {
            let known = sized::<x3d_field_desc>(|p, n| unsafe {
                x3d_session_find_field(session, node, name, p, n)
            })?;
            value.give(single(known.type_), &mut |type_, data| {
                // The MF tag of a type follows its SF tag.
                let type_ = type_ + x3d_field_type::from(V::MANY);
                let count = value.count();
                let value = x3d_value { type_, count, data };
                // SAFETY: the data is laid out as its type says, and copied.
                check(unsafe { write(session, node, name, &value) })
            })
        })
    }

    /// Where the physics engine has a RigidBody. [`Status::NotFound`] for one that it
    /// does not simulate.
    pub fn body_state(&self, body: Node) -> Result<BodyState> {
        let body = self.raw(body)?;
        let state = sized::<x3d_body_state>(|p, n| unsafe {
            x3d_session_body_state(self.as_ptr(), body, p, n)
        })?;
        Ok(BodyState {
            position: state.position,
            orientation: state.orientation,
            linear_velocity: state.linear_velocity,
            angular_velocity: state.angular_velocity,
            awake: state.awake != 0,
        })
    }
}
