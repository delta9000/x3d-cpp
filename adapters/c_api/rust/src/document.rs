use crate::{
    error::{Error, Result, Status, check, known, out, sized},
    resource::{self, Resolver, Shared},
    session::{Session, SessionOptions},
    sys::*,
};
use std::{
    ffi::{CStr, CString, c_char, c_void},
    ptr,
    sync::{Arc, Mutex},
    time::Duration,
};

struct CancelFlag(*mut x3d_cancel);
// SAFETY: the flag may be set, cleared and read from any thread.
unsafe impl Send for CancelFlag {}
unsafe impl Sync for CancelFlag {}
impl Drop for CancelFlag {
    fn drop(&mut self) {
        unsafe { x3d_cancel_free(self.0) }
    }
}

/// Stops a load, or a session's current tick, from any thread. Clones share
/// one flag.
#[derive(Clone)]
pub struct Cancel(Arc<CancelFlag>);

impl Cancel {
    pub fn new() -> Result<Self> {
        Ok(Self(Arc::new(CancelFlag(ptr_out(|p| unsafe {
            x3d_cancel_create(p)
        })?))))
    }
    /// Everything using this flag returns [`Status::Cancelled`] until
    /// [`Cancel::reset`].
    pub fn request(&self) {
        unsafe { x3d_cancel_request(self.0.0) }
    }
    pub fn reset(&self) {
        unsafe { x3d_cancel_reset(self.0.0) }
    }
}

pub(crate) fn ptr_out<T>(call: impl FnOnce(*mut *mut T) -> x3d_status) -> Result<*mut T> {
    let mut value = ptr::null_mut();
    check(call(&mut value))?;
    Ok(value)
}

pub(crate) fn c_string(text: &str) -> Result<CString> {
    CString::new(text).map_err(|_| Error::new(Status::Argument, "text contains a NUL"))
}

/// Takes a buffer's bytes and frees it.
pub(crate) fn take_buffer(call: impl FnOnce(*mut x3d_buffer) -> x3d_status) -> Result<Vec<u8>> {
    let mut buffer = out(call)?;
    let bytes = if buffer.data.is_null() {
        Vec::new()
    } else {
        // SAFETY: an owned buffer of `size` bytes, freed after the copy.
        unsafe { std::slice::from_raw_parts(buffer.data, buffer.size) }.to_vec()
    };
    unsafe { x3d_buffer_free(&mut buffer) };
    Ok(bytes)
}

/// SAFETY: `text` is NULL or a NUL-terminated string that is live for the call.
pub(crate) unsafe fn text(text: *const std::ffi::c_char) -> String {
    if text.is_null() {
        return String::new();
    }
    unsafe { CStr::from_ptr(text) }
        .to_string_lossy()
        .into_owned()
}

/// SAFETY: a view whose bytes are live for the call.
pub(crate) unsafe fn view_text(view: x3d_string) -> String {
    if view.data.is_null() {
        return String::new();
    }
    let bytes = unsafe { std::slice::from_raw_parts(view.data.cast::<u8>(), view.size) };
    String::from_utf8_lossy(bytes).into_owned()
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Encoding {
    /// Detects the encoding. Only for reading.
    #[default]
    Auto,
    Xml,
    ClassicVrml,
    Json,
    /// Only for [`Document::write_with`].
    Vrml97,
}
impl Encoding {
    pub(crate) fn raw(self) -> x3d_encoding {
        match self {
            Self::Auto => X3D_ENCODING_AUTO,
            Self::Xml => X3D_ENCODING_XML,
            Self::ClassicVrml => X3D_ENCODING_CLASSIC,
            Self::Json => X3D_ENCODING_JSON,
            Self::Vrml97 => X3D_ENCODING_VRML97,
        }
    }
}

/// How to read a document. Limits left at 0 keep the library's defaults.
#[derive(Default)]
pub struct LoadOptions {
    pub encoding: Encoding,
    /// The directory or url that relative urls start from.
    pub base: String,
    pub cancel: Option<Cancel>,
    pub timeout: Option<Duration>,
    pub max_input_bytes: u64,
    pub max_nodes: u64,
    /// Accept EXTERNPROTOs whose bytes are pending: their instances appear once
    /// the running session gets them. Without it such a load is
    /// [`Status::Pending`].
    pub defer_extern_protos: bool,
    /// Load the SDK's extension nodes. Needs `sys::X3D_FEATURE_EXTENSIONS`.
    pub extensions: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Severity {
    Warning,
    Error,
}
/// A problem in a document.
#[derive(Clone, Debug)]
pub struct Diagnostic {
    pub severity: Severity,
    /// One of `sys::X3D_DIAGNOSTIC_CATEGORY_*`.
    pub category: u32,
    pub message: String,
    /// Its line in the document's own file, from 1. The message names it too.
    pub line: Option<u32>,
}

pub(crate) fn diagnostics(list: *mut x3d_diagnostics) -> Result<Vec<Diagnostic>> {
    struct List(*mut x3d_diagnostics);
    impl Drop for List {
        fn drop(&mut self) {
            unsafe { x3d_diagnostics_free(self.0) }
        }
    }
    if list.is_null() {
        return Ok(Vec::new());
    }
    let list = List(list);
    let count = out(|p| unsafe { x3d_diagnostics_count(list.0, p) })?;
    (0..count)
        .map(|i| {
            let d = sized::<x3d_diagnostic>(|p, n| unsafe { x3d_diagnostics_at(list.0, i, p, n) })?;
            Ok(Diagnostic {
                severity: if d.severity == X3D_DIAGNOSTIC_SEVERITY_ERROR {
                    Severity::Error
                } else {
                    Severity::Warning
                },
                category: d.category,
                message: unsafe { text(d.message) },
                line: known(d.line),
            })
        })
        .collect()
}

/// A parsed world. [`Document::start`] runs it.
pub struct Document {
    pub(crate) raw: *mut x3d_doc,
    pub(crate) resolver: Shared,
    pub(crate) cancel: Option<Cancel>,
}
// SAFETY: a document may move to another thread, and so may its resolver. It is
// not Sync: the library does not guard documents against concurrent calls.
unsafe impl Send for Document {}
impl Drop for Document {
    fn drop(&mut self) {
        unsafe { x3d_doc_free(self.raw) }
    }
}

impl Document {
    /// Reads X3D in XML, ClassicVRML or JSON, or VRML97, gzip included. The
    /// Inline and EXTERNPROTO documents it names come from `resolver`, now and
    /// while a session runs it.
    pub fn parse(
        bytes: &[u8],
        resolver: impl Resolver + 'static,
        options: LoadOptions,
    ) -> Result<Self> {
        Self::check_abi()?;
        let resolver: Shared = Arc::new(Mutex::new(Box::new(resolver)));
        let base = c_string(&options.base)?;
        let load = x3d_load_options {
            struct_size: size_of::<x3d_load_options>() as _,
            encoding: options.encoding.raw(),
            base_dir: base.as_ptr(),
            resource_handler: Some(resource::resolve),
            resource_user: resource::user(&resolver),
            cancel: options.cancel.as_ref().map_or(ptr::null(), |c| c.0.0),
            timeout_seconds: options.timeout.map_or(0., |t| t.as_secs_f64().max(1e-9)),
            max_input_bytes: options.max_input_bytes,
            max_nodes: options.max_nodes,
            defer_extern_protos: options.defer_extern_protos.into(),
            extensions: options.extensions.into(),
            ..Default::default()
        };
        // SAFETY: the strings outlive the call, and the document keeps the
        // resolver and the cancel flag.
        let raw =
            ptr_out(|p| unsafe { x3d_doc_load_memory(bytes.as_ptr(), bytes.len(), &load, p) })?;
        Ok(Self {
            raw,
            resolver,
            cancel: options.cancel,
        })
    }

    /// Reads glTF (.gltf or .glb) as a world, with what the import could not map.
    pub fn import_gltf(
        bytes: &[u8],
        name: &str,
        base: &str,
        resolver: impl Resolver + 'static,
    ) -> Result<(Self, Vec<Diagnostic>)> {
        Self::check_abi()?;
        let resolver: Shared = Arc::new(Mutex::new(Box::new(resolver)));
        let (name, base) = (c_string(name)?, c_string(base)?);
        let mut warnings = ptr::null_mut();
        let raw = ptr_out(|p| unsafe {
            x3d_doc_import_gltf(
                bytes.as_ptr(),
                bytes.len(),
                name.as_ptr(),
                base.as_ptr(),
                Some(resource::resolve),
                resource::user(&resolver),
                ptr::null(),
                p,
                &mut warnings,
            )
        })?;
        let doc = Self {
            raw,
            resolver,
            cancel: None,
        };
        Ok((doc, diagnostics(warnings)?))
    }

    /// Reads a Gaussian splat capture (.spz or .ply) as a world.
    pub fn import_splats(bytes: &[u8], name: &str) -> Result<(Self, Vec<Diagnostic>)> {
        Self::check_abi()?;
        let name = c_string(name)?;
        let mut warnings = ptr::null_mut();
        let raw = ptr_out(|p| unsafe {
            x3d_doc_import_splats(bytes.as_ptr(), bytes.len(), name.as_ptr(), p, &mut warnings)
        })?;
        let doc = Self {
            raw,
            resolver: Arc::new(Mutex::new(Box::new(resource::NoResolver))),
            cancel: None,
        };
        Ok((doc, diagnostics(warnings)?))
    }

    fn check_abi() -> Result<()> {
        let (major, minor) = unsafe { (x3d_abi_version(), x3d_abi_minor()) };
        if major == X3D_C_API_VERSION && minor >= X3D_C_API_MINOR {
            return Ok(());
        }
        Err(Error::new(
            Status::Unsupported,
            format!(
                "the x3d_c library has ABI {major}.{minor}; \
                 this program needs {X3D_C_API_VERSION}.{X3D_C_API_MINOR}"
            ),
        ))
    }

    /// Lets `cancel` stop the session made from this document, as
    /// [`LoadOptions::cancel`] does. Imports and `Browser.replaceWorld` make
    /// documents without one.
    pub fn with_cancel(mut self, cancel: Cancel) -> Self {
        self.cancel = Some(cancel);
        self
    }

    /// Every problem in this document, without loading what it refers to.
    pub fn validate(&self) -> Result<Vec<Diagnostic>> {
        diagnostics(ptr_out(|p| unsafe { x3d_doc_validate(self.raw, p) })?)
    }

    /// The head's `<meta>` names and contents, in document order.
    pub fn meta(&self) -> Result<Vec<(String, String)>> {
        let count = out(|p| unsafe { x3d_doc_meta_count(self.raw, p) })?;
        (0..count)
            .map(|i| {
                let m =
                    sized::<x3d_meta_data>(|p, n| unsafe { x3d_doc_meta_at(self.raw, i, p, n) })?;
                Ok(unsafe { (view_text(m.name), view_text(m.content)) })
            })
            .collect()
    }

    /// The document as text. [`Encoding::Auto`] is an error.
    pub fn write(&self, encoding: Encoding) -> Result<Vec<u8>> {
        take_buffer(|p| unsafe { x3d_doc_write(self.raw, encoding.raw(), p) })
    }

    /// The document with other urls. `map` gets every entry of every url list as
    /// the document has it, and `None` keeps the entry. A panic in `map` ends
    /// the process. Comes with what [`Encoding::Vrml97`] has no place for.
    pub fn write_with<F: FnMut(&str) -> Option<String>>(
        &self,
        encoding: Encoding,
        map: F,
    ) -> Result<(Vec<u8>, Vec<Diagnostic>)> {
        let mut mapping = (map, CString::default());
        let options = x3d_write_options {
            struct_size: size_of::<x3d_write_options>() as u32,
            encoding: encoding.raw(),
            url_handler: Some(map_url::<F>),
            url_user: ptr::from_mut(&mut mapping).cast(),
            ..Default::default()
        };
        let mut omitted = ptr::null_mut();
        let bytes =
            take_buffer(|p| unsafe { x3d_doc_write_with(self.raw, &options, p, &mut omitted) })?;
        Ok((bytes, diagnostics(omitted)?))
    }

    /// Every url list the document loads something from now or later, and not
    /// the ones an Anchor opens. The first entry that loads is the one used.
    pub fn resource_urls(&self) -> Result<Vec<Vec<String>>> {
        let mut lists: Vec<Vec<String>> = Vec::new();
        let user = ptr::from_mut(&mut lists).cast();
        check(unsafe { x3d_doc_resource_urls(self.raw, Some(add_urls), user) })?;
        Ok(lists)
    }

    /// Runs the world.
    pub fn start(self, options: SessionOptions) -> Result<Session> {
        // SAFETY: nothing is changed.
        unsafe { self.start_with(options, |_| {}) }
    }

    /// As [`Document::start`], after `adjust` has changed the C options.
    ///
    /// # Safety
    /// Every pointer and callback `adjust` sets follows the C ABI's rules and
    /// stays valid until the session is dropped. The resource handler and the
    /// cancel flag belong to the session: leave them. An Anchor or browser
    /// handler set here takes over from [`Session::take_events`].
    pub unsafe fn start_with(
        self,
        options: SessionOptions,
        adjust: impl FnOnce(&mut x3d_session_options),
    ) -> Result<Session> {
        Session::create(self, options, adjust)
    }

    pub fn as_ptr(&self) -> *const x3d_doc {
        self.raw
    }
    pub(crate) fn cancel_ptr(&self) -> *const x3d_cancel {
        self.cancel.as_ref().map_or(ptr::null(), |c| c.0.0)
    }
}

unsafe extern "C" fn add_urls(user: *mut c_void, urls: *const x3d_string, count: usize) {
    // SAFETY: `user` is the list in resource_urls, and `urls` has `count` entries.
    unsafe {
        let urls = std::slice::from_raw_parts(urls, count);
        let urls = urls.iter().map(|url| view_text(*url)).collect();
        (*user.cast::<Vec<Vec<String>>>()).push(urls);
    }
}

// The answer stays in the tuple until the next call.
unsafe extern "C" fn map_url<F: FnMut(&str) -> Option<String>>(
    user: *mut c_void,
    url: *const c_char,
) -> *const c_char {
    // SAFETY: `write_with` passes this tuple and is waiting for the call.
    let (map, answer) = unsafe { &mut *user.cast::<(F, CString)>() };
    let url = unsafe { CStr::from_ptr(url) }.to_str().ok();
    match url.and_then(map).and_then(|url| CString::new(url).ok()) {
        Some(url) => {
            *answer = url;
            answer.as_ptr()
        }
        None => ptr::null(),
    }
}
