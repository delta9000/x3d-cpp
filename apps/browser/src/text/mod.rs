//! Text in the fonts of the system: the library asks for a line's glyphs, and
//! the renderer draws them from one texture.
mod atlas;
mod files;
mod fonts;

pub use atlas::texture;
pub use files::WorldFonts;

use atlas::Placed;
use fonts::{Fonts, Style};
use std::{
    cell::RefCell,
    collections::HashMap,
    ffi::{CStr, c_char, c_void},
    panic::{AssertUnwindSafe, catch_unwind},
    sync::{Arc, LazyLock, Mutex, MutexGuard, PoisonError, Weak},
};
use x3d::sys::*;

/// Looks for the fonts of the system, so that the first world need not wait.
pub fn find_fonts() {
    fonts::find();
}

// The fonts of every world by their number, which the library hands back. So a
// call that comes too late finds nothing.
static WORLDS: LazyLock<Mutex<HashMap<usize, Weak<Mutex<Fonts>>>>> = LazyLock::new(Mutex::default);

fn fonts_of(user: *mut c_void) -> Option<Arc<Mutex<Fonts>>> {
    lock(&WORLDS).get(&user.addr())?.upgrade()
}

// Whatever happened to the thread that held it before.
fn lock<T>(mutex: &Mutex<T>) -> MutexGuard<'_, T> {
    mutex.lock().unwrap_or_else(PoisonError::into_inner)
}

// SAFETY: the library passes strings that last for the call.
unsafe fn text<'a>(p: *const c_char) -> &'a str {
    if p.is_null() {
        return "";
    }
    unsafe { CStr::from_ptr(p) }.to_str().unwrap_or("")
}

unsafe extern "C" fn glyph(
    user: *mut c_void,
    request: *const x3d_glyph_request,
    out: *mut x3d_glyph_metrics,
) -> x3d_glyph_status {
    // SAFETY: both live for the call.
    let (request, out) = unsafe { (&*request, &mut *out) };
    let family = unsafe { text(request.family) };
    let (face, language) = unsafe { (text(request.style), text(request.language)) };
    let style = Style::new(family, face, language, request.scope);
    let c = char::from_u32(request.codepoint).unwrap_or('\u{fffd}');
    let Some(fonts) = fonts_of(user) else {
        return X3D_GLYPH_FAILED;
    };
    // The library takes the first family that has an A. A panic must not reach it.
    let found = catch_unwind(AssertUnwindSafe(|| {
        let mut fonts = lock(&fonts);
        if fonts.has(&style) {
            return fonts.glyph(&style, c).ok_or(X3D_GLYPH_FAILED);
        }
        Err(if fonts.expects(&style) {
            X3D_GLYPH_PENDING
        } else {
            X3D_GLYPH_FAILED
        })
    }));
    let found = match found {
        Ok(Ok(found)) => found,
        Ok(Err(status)) => return status,
        Err(_) => return X3D_GLYPH_FAILED,
    };
    out.advance_em = found.advance;
    out.ascent = found.ascent;
    out.descent = found.descent;
    out.has_glyph_box = 1;
    (out.size_x, out.size_y) = (0., 0.);
    if let Some(p) = found.placed {
        out.bearing_x = p.left;
        out.size_x = p.right - p.left;
        out.size_y = p.top - p.bottom;
        out.top = p.top;
        out.has_atlas_uv = 1;
        [out.u0, out.v0, out.u1, out.v1] = p.uv;
        out.atlas = ATLAS;
    }
    X3D_GLYPH_READY
}
const ATLAS: u64 = 1;

thread_local! {
    // The library copies them when the call is over.
    static QUADS: RefCell<Vec<x3d_text_quad>> = const { RefCell::new(Vec::new()) };
}

unsafe extern "C" fn line(
    user: *mut c_void,
    request: *const x3d_text_request,
    out: *mut x3d_text_line,
) -> u8 {
    // SAFETY: as in `glyph`.
    let (request, out) = unsafe { (&*request, &mut *out) };
    let bytes =
        unsafe { x3d_wgpu::feed::slice(request, request.text.data.cast(), request.text.size) };
    let Ok(string) = std::str::from_utf8(bytes) else {
        return 0;
    };
    let style = unsafe {
        Style::new(
            text(request.family),
            text(request.style),
            text(request.language),
            request.scope,
        )
    };
    let Some(fonts) = fonts_of(user) else {
        return 0;
    };
    let shaped = catch_unwind(AssertUnwindSafe(|| {
        let mut fonts = lock(&fonts);
        if request.horizontal != 0 {
            fonts.line(&style, string, request.left_to_right != 0)
        } else {
            fonts.column(&style, string, request.top_to_bottom != 0)
        }
    }));
    let Ok(Some(shaped)) = shaped else {
        return 0;
    };
    let quad = |p: &Placed| x3d_text_quad {
        left: p.left,
        top: p.top,
        width: p.right - p.left,
        height: p.top - p.bottom,
        u0: p.uv[0],
        v0: p.uv[1],
        u1: p.uv[2],
        v1: p.uv[3],
    };
    QUADS.with_borrow_mut(|quads| {
        quads.clear();
        quads.extend(shaped.glyphs.iter().map(quad));
        out.quads = quads.as_ptr();
        out.quad_count = quads.len();
    });
    out.advance_em = shaped.advance.max(0.);
    out.ascent = shaped.ascent;
    out.descent = shaped.descent;
    out.atlas = ATLAS;
    1
}

#[cfg(test)]
mod tests;
