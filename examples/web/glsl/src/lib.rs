//! GLSL 4.50 in the Vulkan form (x3d_shader_translate's output) to WGSL.
//!
//! The page writes a stage's text at `input(length)`, calls `translate`, and reads
//! `output_length()` bytes at `output()`: the WGSL, or the error when `translate`
//! returns 0. web/webgpu/glsl.js is the caller. A panic or an exhausted stack traps,
//! and the page then starts a new instance.

use naga::{back::wgsl, front::glsl, valid, ShaderStage};
use std::sync::Mutex;

static INPUT: Mutex<Vec<u8>> = Mutex::new(Vec::new());
static OUTPUT: Mutex<String> = Mutex::new(String::new());

#[no_mangle]
pub extern "C" fn input(length: usize) -> *mut u8 {
    let mut input = INPUT.lock().unwrap();
    input.clear();
    input.resize(length, 0);
    input.as_mut_ptr()
}

#[no_mangle]
pub extern "C" fn output() -> *const u8 {
    OUTPUT.lock().unwrap().as_ptr()
}

#[no_mangle]
pub extern "C" fn output_length() -> usize {
    OUTPUT.lock().unwrap().len()
}

fn to_wgsl(source: &[u8], stage: ShaderStage) -> Result<String, String> {
    let source = std::str::from_utf8(source).map_err(|e| e.to_string())?;
    let module = glsl::Frontend::default()
        .parse(&glsl::Options::from(stage), source)
        .map_err(|e| e.to_string())?;
    // The browser validates the WGSL again.
    let info = valid::Validator::new(valid::ValidationFlags::all(), valid::Capabilities::empty())
        .validate(&module)
        .map_err(|e| e.to_string())?;
    wgsl::write_string(&module, &info, wgsl::WriterFlags::empty()).map_err(|e| e.to_string())
}

/// Returns 1 with WGSL in the output, 0 with an error message.
#[no_mangle]
pub extern "C" fn translate(fragment: u32) -> u32 {
    let stage = if fragment != 0 { ShaderStage::Fragment } else { ShaderStage::Vertex };
    let result = to_wgsl(&INPUT.lock().unwrap(), stage);
    let ok = result.is_ok();
    *OUTPUT.lock().unwrap() = result.unwrap_or_else(|e| e);
    ok.into()
}
