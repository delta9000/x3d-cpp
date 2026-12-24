use crate::{
    error::{Error, Result, Status, check, out, sized},
    session::{Session, strings},
    sys::*,
};
use std::{ptr::NonNull, sync::Arc};

/// An open MPEG-1 movie. It belongs to no session, so another thread can open
/// it and decode. Needs `sys::X3D_FEATURE_MOVIES`.
pub struct Movie {
    raw: Arc<Raw>,
    info: MovieInfo,
}
struct Raw(NonNull<x3d_movie>);
// SAFETY: any thread may use a movie. Only `Movie::frame`, which takes &mut,
// changes one, and the other calls may run meanwhile.
unsafe impl Send for Raw {}
unsafe impl Sync for Raw {}
impl Drop for Raw {
    fn drop(&mut self) {
        // SAFETY: the last owner frees it.
        unsafe { x3d_movie_free(self.0.as_ptr()) }
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct MovieInfo {
    /// In pixels.
    pub size: [u32; 2],
    /// Pictures a second.
    pub frame_rate: f64,
    /// In seconds.
    pub duration: f64,
    /// 0 without a sound track.
    pub sound_channels: u32,
}

/// A picture of a [`Movie`].
#[derive(Clone, Copy, Debug)]
pub struct MovieFrame<'a> {
    /// Four bytes a pixel, rows from the bottom.
    pub rgba: &'a [u8],
    /// When it starts, in seconds. Equal for an unchanged picture.
    pub time: f64,
}

/// What a world plays in a MovieTexture: a share of a [`Movie`] that is kept
/// while the movie itself decodes on another thread.
#[derive(Clone)]
pub struct MovieSource(Arc<Raw>);

/// A MovieTexture of a running world.
#[derive(Clone, Debug, PartialEq)]
pub struct MovieTexture {
    // The handle's address, only ever compared.
    node: usize,
    /// `sys::x3d_texture_data::movie` of the textures that show it.
    pub key: u64,
    /// In order of preference, relative to `base`. Empty while its `load` is
    /// FALSE.
    pub urls: Vec<String>,
    pub base: String,
    /// Changes when the world wants the urls loaded again.
    pub refresh_generation: u64,
    /// As [`ResourceRequest::refresh`](crate::ResourceRequest::refresh).
    pub refresh: u64,
    /// Seconds into the movie to show. Infinity asks for its last picture.
    pub time: f64,
}
impl MovieTexture {
    /// The same MovieTexture, whatever it shows.
    pub fn same_node(&self, other: &Self) -> bool {
        self.node == other.node
    }
    /// The same movie of the same MovieTexture, whatever its time.
    pub fn same_source(&self, other: &Self) -> bool {
        self.same_node(other)
            && self.refresh_generation == other.refresh_generation
            && self.urls == other.urls
            && self.base == other.base
    }
}

impl Movie {
    /// Reads a program stream (.mpg) or a video stream (.m1v).
    pub fn open(bytes: &[u8]) -> Result<Self> {
        let mut raw = std::ptr::null_mut();
        check(unsafe { x3d_movie_open(bytes.as_ptr(), bytes.len(), &mut raw) })?;
        let raw = Arc::new(Raw(NonNull::new(raw).expect("a movie after success")));
        let data = sized::<x3d_movie_data>(|p, n| unsafe { x3d_movie_view(raw.0.as_ptr(), p, n) })?;
        let info = MovieInfo {
            size: [data.width, data.height],
            frame_rate: data.frame_rate,
            duration: data.duration,
            sound_channels: data.sound_channels,
        };
        Ok(Self { raw, info })
    }
    pub fn info(&self) -> MovieInfo {
        self.info
    }
    /// For [`Session::set_movie`].
    pub fn source(&self) -> MovieSource {
        MovieSource(self.raw.clone())
    }
    /// The picture at `seconds`, or the first or last one for a time outside
    /// the movie. The next one is quick to reach; any other takes the decoding
    /// of the pictures between.
    pub fn frame(&mut self, seconds: f64) -> Result<MovieFrame<'_>> {
        let raw = self.raw.0.as_ptr();
        let f = sized::<x3d_movie_frame>(|p, n| unsafe { x3d_movie_frame_at(raw, seconds, p, n) })?;
        let len = f.width as usize * f.height as usize * 4;
        // SAFETY: valid until the next call, which needs &mut self.
        let rgba = unsafe { std::slice::from_raw_parts(f.rgba, len) };
        Ok(MovieFrame { rgba, time: f.time })
    }
}

impl Session {
    /// The world's MovieTextures and the time each shows since the last tick.
    pub fn movies(&self) -> Result<Vec<MovieTexture>> {
        let count = out(|p| unsafe { x3d_session_movie_count(self.as_ptr(), p) })?;
        (0..count)
            .map(|i| unsafe {
                let m = sized::<x3d_session_movie_data>(|p, n| {
                    x3d_session_movie_at(self.as_ptr(), i, p, n)
                })?;
                Ok(MovieTexture {
                    node: m.node as usize,
                    key: m.key,
                    urls: strings(m.urls, m.url_count),
                    base: crate::document::text(m.base_url),
                    refresh_generation: m.refresh_generation,
                    refresh: m.refresh,
                    time: m.time,
                })
            })
            .collect()
    }
    /// Gives a MovieTexture of this session the movie it shows from now on:
    /// its size, duration and sound. `None` is no movie, and silence.
    /// [`Status::NotFound`] once the MovieTexture has left the world.
    pub fn set_movie(&mut self, texture: &MovieTexture, movie: Option<&MovieSource>) -> Result<()> {
        let count = out(|p| unsafe { x3d_session_movie_count(self.as_ptr(), p) })?;
        for i in 0..count {
            let m = sized::<x3d_session_movie_data>(|p, n| unsafe {
                x3d_session_movie_at(self.as_ptr(), i, p, n)
            })?;
            if m.node as usize == texture.node {
                let movie = movie.map_or(std::ptr::null(), |m| m.0.0.as_ptr().cast_const());
                return check(unsafe { x3d_session_set_movie(self.as_ptr(), m.node, movie) });
            }
        }
        Err(Error::new(Status::NotFound, "the movie has left the world"))
    }
}
