//! Native wgpu renderer for the x3d-cpp C ABI. The `x3d-wgpu` executable
//! renders files and CAVE frames; hosts can embed the same renderer and
//! draw into their own device and targets (see `cave::Cache::draw_into`).
#[allow(
    dead_code,
    non_camel_case_types,
    non_upper_case_globals,
    non_snake_case
)]
pub mod ffi {
    include!(concat!(env!("OUT_DIR"), "/ffi.rs"));
}
pub mod camera;
pub mod cave;
pub mod feed;
pub mod gpu;
pub mod images;
pub mod lighting;
pub mod material;
pub mod mesh;
pub mod occluders;
pub mod program;
pub mod render;
pub mod shadow;
pub mod splats;
pub mod volume;
