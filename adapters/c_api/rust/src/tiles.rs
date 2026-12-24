use crate::{
    document::{ptr_out, view_text},
    error::{Error, Result, Status, check, out, sized},
    resource::{self, Resolver, Shared},
    sys::*,
};
use std::{
    ffi::CString,
    ptr,
    sync::{Arc, Mutex},
};

/// Where to put a tileset that is shown by itself, from its JSON: the origin
/// and axes for [`TilesetOptions`], and where its content then is in the world.
pub fn tileset_frame(json: &[u8]) -> Result<x3d_tileset_frame> {
    sized(|p, n| unsafe { x3d_tileset_frame_of(json.as_ptr(), json.len(), p, n) })
}

/// Limits left at 0 keep the library's defaults.
#[derive(Clone, Copy, Debug, Default)]
pub struct TilesetOptions {
    /// The point of the tileset that becomes the world's origin.
    pub origin: [f64; 3],
    /// Its directions that become +X, +Y and +Z, one after the other.
    pub basis: Option<[f64; 9]>,
    /// Files asked for or decoded in one [`Tileset::tick`].
    pub requests_per_tick: usize,
    /// Bytes of tiles kept.
    pub resident_bytes: usize,
}

/// An OGC 3D Tiles tileset, which loads the detail a camera needs.
pub struct Tileset {
    raw: *mut x3d_tileset,
    _resolver: Shared,
}
// SAFETY: the library allows any thread, one at a time, and the resolver is Send.
unsafe impl Send for Tileset {}
impl Drop for Tileset {
    fn drop(&mut self) {
        unsafe { x3d_tileset_destroy(self.raw) };
    }
}

impl Tileset {
    /// `url` is where the JSON came from. The resolver gets the tiles too.
    pub fn new(
        json: &[u8],
        url: &str,
        resolver: impl Resolver + 'static,
        options: &TilesetOptions,
    ) -> Result<Self> {
        let url = CString::new(url).map_err(|_| Error::new(Status::Argument, "NUL in the url"))?;
        let resolver: Shared = Arc::new(Mutex::new(Box::new(resolver)));
        let raw = x3d_tileset_options {
            struct_size: size_of::<x3d_tileset_options>() as u32,
            asset_handler: Some(resource::resolve),
            asset_user: resource::user(&resolver),
            origin: options.origin,
            basis: options.basis.as_ref().map_or(ptr::null(), |b| b.as_ptr()),
            requests_per_tick: options.requests_per_tick,
            resident_bytes: options.resident_bytes,
            ..Default::default()
        };
        let raw = ptr_out(|p| unsafe {
            x3d_tileset_create(json.as_ptr(), json.len(), url.as_ptr(), &raw, p)
        })?;
        Ok(Self {
            raw,
            _resolver: resolver,
        })
    }

    /// Chooses the tiles for a camera whose picture is `size` pixels, so that
    /// what is missing from the full detail is at most `error` pixels large,
    /// and goes on loading them.
    pub fn tick(
        &mut self,
        camera: &x3d_camera_data,
        size: [u32; 2],
        error: f64,
    ) -> Result<TileSelection> {
        let [width, height] = size.map(|n| n.max(1) as f32);
        let m = &camera.view;
        let eye = [0, 4, 8].map(|c| {
            let along = |r: usize| f64::from(m[c + r]) * f64::from(m[12 + r]);
            -(along(0) + along(1) + along(2))
        });
        let mut clip = [0f32; 16];
        if camera.ortho == 0 {
            let mut projection = [0f32; 16];
            check(unsafe {
                x3d_reverse_projection(
                    camera,
                    size_of_val(camera),
                    width / height,
                    projection.as_mut_ptr(),
                )
            })?;
            clip = std::array::from_fn(|i| {
                (0..4)
                    .map(|k| projection[4 * k + i % 4] * m[i - i % 4 + k])
                    .sum()
            });
        }
        let view = x3d_tile_view {
            struct_size: size_of::<x3d_tile_view>() as u32,
            eye,
            vertical_fov: camera.field_of_view.into(),
            height_pixels: height.into(),
            world_to_clip: if camera.ortho == 0 {
                clip.as_ptr()
            } else {
                ptr::null()
            },
            clip_depth: X3D_CLIP_ZERO_TO_ONE,
        };
        ptr_out(|p| unsafe { x3d_tileset_tick(self.raw, &view, 1, error, p) }).map(TileSelection)
    }
}

/// The tiles for one view, for [`Session::show_tiles`](crate::Session::show_tiles).
pub struct TileSelection(pub(crate) *mut x3d_tile_selection);
impl Drop for TileSelection {
    fn drop(&mut self) {
        unsafe { x3d_tile_selection_free(self.0) }
    }
}
impl TileSelection {
    /// Whether more is on its way.
    pub fn pending(&self) -> Result<bool> {
        Ok(out(|p| unsafe { x3d_tile_selection_pending(self.0, p) })? != 0)
    }
    /// How many contents it shows.
    pub fn count(&self) -> Result<usize> {
        out(|p| unsafe { x3d_tile_selection_count(self.0, p) })
    }
    /// Why tiles of this view are missing. They stay listed while it needs them.
    pub fn errors(&self) -> Result<Vec<String>> {
        let count = out(|p| unsafe { x3d_tile_selection_error_count(self.0, p) })?;
        (0..count)
            .map(|i| unsafe {
                out(|p| x3d_tile_selection_error_at(self.0, i, p)).map(|text| view_text(text))
            })
            .collect()
    }
}
