//! Load, run and edit X3D worlds from Rust.
//!
//! A [`Document`] is a parsed world and a [`Session`] runs it. Both can move
//! between threads and are used by one at a time. The bytes a world asks for
//! come from the [`Resolver`] it was loaded with.
//!
//! A program that moves things each frame finds a node once with
//! [`Session::find_def`] and then writes with [`Session::set_field`] and reads with
//! [`Session::field`] and [`Session::body_state`].
//!
//! A renderer starts with [`Session::snapshot`], calls [`Session::delta`] after
//! each tick and reads each item that these name: [`Session::item_mesh`]
//! or [`Session::item_deformed_mesh`], [`Session::item_material`] and
//! [`Session::item_transform`].
//!
//! Calls without a method here are in [`sys`]: pass [`Session::as_ptr`] and
//! [`Node::as_ptr`], and turn the status into a [`Result`] with [`check`],
//! [`out`], [`sized`] or [`ptr_out`].

/// The C ABI as bindgen reads it. `x3d_c.h` documents every call.
#[allow(
    dead_code,
    missing_docs,
    non_camel_case_types,
    non_upper_case_globals,
    non_snake_case,
    unsafe_op_in_unsafe_fn,
    clippy::all
)]
pub mod sys {
    include!(concat!(env!("OUT_DIR"), "/sys.rs"));
}

mod audio;
mod document;
mod edits;
mod error;
mod feed;
mod fields;
mod input;
mod movie;
mod nodes;
mod physics;
mod resource;
mod session;
mod tiles;

pub use audio::{AudioFeed, AudioPump, audio_queue};
pub use document::{Cancel, Diagnostic, Document, Encoding, LoadOptions, Severity};
pub use edits::{Edit, Listener, Place};
pub use error::{Error, Result, Status, check, out, ptr_out, sized};
pub use feed::{
    BackMaterial, Changes, Environment, Layer, Material, Mesh, Step, Texture, projection,
};
pub use fields::{BodyState, Element, FieldInput, FieldOutput, Image, Item};
pub use input::{Key, Modifiers, NavKey, Pointer, StringKey, Target};
pub use movie::{Movie, MovieFrame, MovieInfo, MovieSource, MovieTexture};
pub use nodes::{Access, Field, Node, Outline, OutlineRow};
pub use physics::{Contact, ContactPhase, Touch};
pub use resource::{Answer, NoResolver, Resolver, ResourceKind, ResourceRequest};
pub use session::{
    AudioInput, AudioRequest, DisEndpoint, DisHandler, Event, FontLibrary, LoadProblem, NavMode,
    Navigation, RenderingProperties, Request, Session, SessionOptions, Shading, Viewpoint,
    ViewpointStep,
};
pub use tiles::{TileSelection, Tileset, TilesetOptions, tileset_frame};

/// Whether the linked library has a part, one of `sys::X3D_FEATURE_*`.
pub fn has_feature(feature: u32) -> bool {
    sized(|p, n| unsafe { sys::x3d_get_build_info(p, n) })
        .is_ok_and(|info| info.features & sys::x3d_feature::from(feature) != 0)
}
