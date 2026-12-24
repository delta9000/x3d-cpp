//! Files and addresses that Finder opens with the program. macOS sends them as
//! events, before or after the window is there, and not as arguments.
use crate::location;
use block2::RcBlock;
use eframe::egui;
use objc2::{
    MainThreadMarker, ffi,
    runtime::{AnyObject, Imp, Sel},
    sel,
};
use objc2_app_kit::{NSApplication, NSApplicationWillFinishLaunchingNotification};
use objc2_foundation::{
    NSArray, NSDictionary, NSNotificationCenter, NSString, NSURL, NSUserDefaults, ns_string,
};
use std::sync::{Mutex, Once, PoisonError};
use url::Url;

struct Opened {
    urls: Vec<Url>,
    window: Option<egui::Context>,
}
static OPENED: Mutex<Opened> = Mutex::new(Opened {
    urls: Vec::new(),
    window: None,
});

extern "C-unwind" fn open(_: &AnyObject, _: Sel, _: &NSApplication, urls: &NSArray<NSURL>) {
    let mut opened = OPENED.lock().unwrap_or_else(PoisonError::into_inner);
    let texts = urls.iter().filter_map(|url| url.absoluteString());
    let urls = texts.filter_map(|text| location::typed(&text.to_string()).ok());
    opened.urls.extend(urls);
    if let Some(window) = &opened.window {
        window.request_repaint();
    }
}

// winit wants its own delegate and gives it no method for files. This adds one.
fn teach(app: &NSApplication) {
    let Some(delegate) = app.delegate() else {
        return;
    };
    let object: &AnyObject = (*delegate).as_ref();
    let class = std::ptr::from_ref(object.class()).cast_mut();
    // SAFETY: the types are those of application:openURLs:, and the class has
    // no such method. The delegate is set again for AppKit to look anew.
    unsafe {
        let open: extern "C-unwind" fn(&AnyObject, Sel, &NSApplication, &NSArray<NSURL>) = open;
        let open: Imp = std::mem::transmute(open);
        ffi::class_addMethod(class, sel!(application:openURLs:), open, c"v@:@@".as_ptr());
    }
    app.setDelegate(Some(&delegate));
}

/// Has the events sent here. winit makes the application, so this waits until
/// that begins to launch.
pub fn listen() {
    static ONCE: Once = Once::new();
    ONCE.call_once(|| {
        // Else AppKit opens the program's argument a second time.
        let no = NSString::from_str("NO");
        let defaults = NSDictionary::from_slices(
            &[ns_string!("NSTreatUnknownArgumentsAsOpen")],
            &[&*no as &AnyObject],
        );
        let launching = RcBlock::new(|_| {
            let main = MainThreadMarker::new().expect("launched off the main thread");
            teach(&NSApplication::sharedApplication(main));
        });
        unsafe {
            NSUserDefaults::standardUserDefaults().registerDefaults(&defaults);
            // The observer stays as long as the program.
            NSNotificationCenter::defaultCenter().addObserverForName_object_queue_usingBlock(
                Some(NSApplicationWillFinishLaunchingNotification),
                None,
                None,
                &launching,
            );
        }
    });
}

/// What was opened since the last call. The next one repaints the window.
pub fn opened(window: &egui::Context) -> Vec<Url> {
    let mut opened = OPENED.lock().unwrap_or_else(PoisonError::into_inner);
    opened.window = Some(window.clone());
    std::mem::take(&mut opened.urls)
}
