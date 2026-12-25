//! Native wgpu renderer for the x3d-cpp C ABI. The `x3d-wgpu` executable
//! renders files and CAVE frames; hosts can embed the same renderer and
//! draw into their own device and targets: a window with
//! [`world_view::WorldView`], a room with [`cave::Cache::draw_into`].
pub use x3d::sys as ffi;

pub mod camera;
pub mod cave;
mod decoding;
pub mod feed;
pub mod gpu;
pub mod images;
pub mod lighting;
pub mod material;
pub mod mesh;
mod movies;
pub mod occluders;
pub mod options;
pub mod program;
pub mod render;
pub mod shadow;
pub mod splats;
pub mod volume;
pub mod world_view;
