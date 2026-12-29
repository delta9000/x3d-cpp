use crate::sys::*;
use std::{ffi::CStr, fmt, ptr};

/// Why a call failed.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[non_exhaustive]
pub enum Status {
    Argument,
    Parse,
    Limit,
    NotFound,
    Type,
    NotWritable,
    NotReadable,
    Unsupported,
    Detached,
    Busy,
    Memory,
    Internal,
    /// An earlier call failed part way. The session can only be dropped.
    SessionFailed,
    Io,
    /// Bytes are still on their way: load again once the resolver has them.
    Pending,
    Cancelled,
    /// A status this crate does not know.
    Other(i32),
}

impl From<x3d_status> for Status {
    fn from(status: x3d_status) -> Self {
        match status {
            X3D_ERR_ARGUMENT => Self::Argument,
            X3D_ERR_PARSE => Self::Parse,
            X3D_ERR_LIMIT => Self::Limit,
            X3D_ERR_NOT_FOUND => Self::NotFound,
            X3D_ERR_TYPE => Self::Type,
            X3D_ERR_NOT_WRITABLE => Self::NotWritable,
            X3D_ERR_NOT_READABLE => Self::NotReadable,
            X3D_ERR_UNSUPPORTED => Self::Unsupported,
            X3D_ERR_DETACHED => Self::Detached,
            X3D_ERR_BUSY => Self::Busy,
            X3D_ERR_MEMORY => Self::Memory,
            X3D_ERR_INTERNAL => Self::Internal,
            X3D_ERR_SESSION_FAILED => Self::SessionFailed,
            X3D_ERR_IO => Self::Io,
            X3D_PENDING => Self::Pending,
            X3D_ERR_CANCELLED => Self::Cancelled,
            _ => Self::Other(status as i32),
        }
    }
}

/// A failed call and the library's explanation.
#[derive(Clone, Debug)]
pub struct Error {
    pub status: Status,
    pub message: String,
    /// Where the text did not parse, from 1. The message names it too.
    pub line: Option<u32>,
}

impl Error {
    pub(crate) fn new(status: Status, message: impl Into<String>) -> Self {
        Self {
            status,
            message: message.into(),
            line: None,
        }
    }
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        if self.message.is_empty() {
            write!(f, "{:?}", self.status)
        } else {
            f.write_str(&self.message)
        }
    }
}
impl std::error::Error for Error {}

pub type Result<T, E = Error> = std::result::Result<T, E>;

/// The error of a `sys` call made just before on this thread.
pub fn check(status: x3d_status) -> Result<()> {
    if status == X3D_OK {
        return Ok(());
    }
    // SAFETY: never NULL, and copied before another call can replace it.
    let message = unsafe { CStr::from_ptr(x3d_last_error()) };
    let error = Error::new(status.into(), message.to_string_lossy());
    let line = known(unsafe { x3d_last_error_line() });
    Err(Error { line, ..error })
}

/// A line of the C API, where 0 is an unknown one.
pub(crate) fn known(line: u32) -> Option<u32> {
    (line > 0).then_some(line)
}

/// The value a `sys` call writes through its result pointer.
pub fn out<T: Default>(call: impl FnOnce(*mut T) -> x3d_status) -> Result<T> {
    let mut value = T::default();
    check(call(&mut value))?;
    Ok(value)
}

/// As [`out`], for a call that takes the struct's size after the pointer.
pub fn sized<T: Default>(call: impl FnOnce(*mut T, usize) -> x3d_status) -> Result<T> {
    out(|p| call(p, size_of::<T>()))
}

/// As [`out`], for a call that gives an object to free.
pub fn ptr_out<T>(call: impl FnOnce(*mut *mut T) -> x3d_status) -> Result<*mut T> {
    let mut value = ptr::null_mut();
    check(call(&mut value))?;
    Ok(value)
}
