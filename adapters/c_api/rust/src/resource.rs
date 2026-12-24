use crate::sys::*;
use std::{
    ffi::{CStr, CString, c_char, c_void},
    sync::{Arc, Mutex, PoisonError},
};

/// What a world wants a url for.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
pub enum ResourceKind {
    Inline,
    ExternProto,
    Texture,
    Movie,
    Audio,
    Shader,
    Font,
    ExternalGeometry,
    Script,
    Metadata,
    /// A kind this crate does not know.
    Other(u32),
}

impl From<x3d_resource_kind> for ResourceKind {
    fn from(kind: x3d_resource_kind) -> Self {
        match kind {
            X3D_RESOURCE_INLINE => Self::Inline,
            X3D_RESOURCE_EXTERNPROTO => Self::ExternProto,
            X3D_RESOURCE_TEXTURE => Self::Texture,
            X3D_RESOURCE_MOVIE => Self::Movie,
            X3D_RESOURCE_AUDIO => Self::Audio,
            X3D_RESOURCE_SHADER => Self::Shader,
            X3D_RESOURCE_FONT => Self::Font,
            X3D_RESOURCE_EXTERNAL_GEOMETRY => Self::ExternalGeometry,
            X3D_RESOURCE_SCRIPT => Self::Script,
            X3D_RESOURCE_METADATA => Self::Metadata,
            _ => Self::Other(kind),
        }
    }
}

/// A [`Resolver`]'s answer for one url.
#[derive(Clone, Debug)]
pub enum Answer {
    Ready {
        bytes: Arc<[u8]>,
        /// Where the bytes came from, if a redirect changed it. Relative urls
        /// inside a fetched document start there.
        final_url: Option<String>,
    },
    /// Still fetching: the world asks again on a later tick.
    Pending,
    /// Not available: the world tries its next url.
    Failed,
}

impl Answer {
    pub fn ready(bytes: impl Into<Arc<[u8]>>) -> Self {
        Self::Ready {
            bytes: bytes.into(),
            final_url: None,
        }
    }
}

/// Supplies the bytes a world asks for while it loads or ticks.
///
/// `url` is absolute, or relative to nothing, once the library has resolved it
/// against the base of the document that names it. Decide here what a world may
/// read. A panic ends the process, because it cannot pass through the library.
pub trait Resolver: Send {
    fn resolve(&mut self, url: &str, kind: ResourceKind) -> Answer;
}

impl<F: FnMut(&str, ResourceKind) -> Answer + Send> Resolver for F {
    fn resolve(&mut self, url: &str, kind: ResourceKind) -> Answer {
        self(url, kind)
    }
}

/// Refuses every url.
pub struct NoResolver;
impl Resolver for NoResolver {
    fn resolve(&mut self, _: &str, _: ResourceKind) -> Answer {
        Answer::Failed
    }
}

// A document, its session and the worlds its Scripts make share one resolver,
// maybe from different threads. The library gets a pointer to the Mutex, which
// every one of those owners keeps alive.
pub(crate) type Shared = Arc<Mutex<Box<dyn Resolver>>>;

pub(crate) fn user(shared: &Shared) -> *mut c_void {
    Arc::as_ptr(shared).cast_mut().cast()
}

pub(crate) unsafe extern "C" fn resolve(
    user: *mut c_void,
    url: *const c_char,
    kind: x3d_resource_kind,
    reply: *mut x3d_resource_reply,
) -> x3d_resource_status {
    // SAFETY: `user` made this pointer, and the caller owns a clone of the Arc.
    let resolver = unsafe { &*user.cast::<Mutex<Box<dyn Resolver>>>() };
    let Ok(url) = unsafe { CStr::from_ptr(url) }.to_str() else {
        return X3D_RESOURCE_FAILED;
    };
    let answer = resolver
        .lock()
        .unwrap_or_else(PoisonError::into_inner)
        .resolve(url, kind.into());
    match answer {
        Answer::Ready { bytes, final_url } => unsafe {
            if x3d_resource_reply_data(reply, bytes.as_ptr(), bytes.len()) != 0 {
                return X3D_RESOURCE_FAILED;
            }
            if let Some(url) = final_url {
                let Ok(url) = CString::new(url) else {
                    return X3D_RESOURCE_FAILED;
                };
                if x3d_resource_reply_url(reply, url.as_ptr()) != 0 {
                    return X3D_RESOURCE_FAILED;
                }
            }
            X3D_RESOURCE_READY
        },
        Answer::Pending => X3D_RESOURCE_PENDING,
        Answer::Failed => X3D_RESOURCE_FAILED,
    }
}
