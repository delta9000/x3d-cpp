//! Runs the window, again on a new device when the old one is lost.
use crate::{
    about,
    app::{self, App},
    store::{Item, Session, Store},
};
use anyhow::Result;
use eframe::{egui, egui_wgpu::WgpuError};
use std::{
    cell::RefCell,
    panic::{AssertUnwindSafe, catch_unwind, resume_unwind},
    rc::Rc,
};
use url::Url;

// The app outlives its window.
struct Window(Rc<RefCell<Option<App>>>);

impl eframe::App for Window {
    fn ui(&mut self, ui: &mut egui::Ui, frame: &mut eframe::Frame) {
        if let Some(app) = &mut *self.0.borrow_mut() {
            app.ui(ui, frame);
        }
    }
    fn on_exit(&mut self) {
        if let Some(app) = &mut *self.0.borrow_mut() {
            app.on_exit();
        }
    }
}

// On macOS the application's own icon stays.
fn icon() -> egui::IconData {
    if cfg!(target_os = "macos") {
        return egui::IconData::default();
    }
    let png = include_bytes!("../package/x3d-browser.png");
    eframe::icon_data::from_png_bytes(png).expect("the icon is a PNG file")
}

// No graphics device is the likeliest reason that a first start fails.
fn explain(error: eframe::Error) -> anyhow::Error {
    // Without any driver it is already the surface that fails.
    let device = matches!(
        &error,
        eframe::Error::Wgpu(
            WgpuError::CreateSurfaceError(_)
                | WgpuError::RequestAdapterError(_)
                | WgpuError::RequestDeviceError(_)
        )
    );
    if !device {
        return anyhow::anyhow!("{error}");
    }
    let needs = if cfg!(windows) {
        "a graphics driver for Direct3D 12"
    } else if cfg!(target_os = "macos") {
        "a graphics device for Metal"
    } else {
        "a Vulkan driver, such as the package mesa-vulkan-drivers"
    };
    let guide = about::page("how-to/use-the-desktop-browser/#when-it-does-not-start");
    anyhow::anyhow!("X3D Browser needs {needs}.\n{guide}\n\n{error}")
}

pub fn run(address: Option<Url>) -> Result<()> {
    #[cfg(target_os = "macos")]
    crate::finder::listen();
    let app = Rc::<RefCell<Option<App>>>::default();
    let mut tries = 0;
    let store = Store::user();
    loop {
        let mut options = eframe::NativeOptions::default();
        let session: Session = store.read(Item::Session).unwrap_or_default();
        options.viewport = options.viewport.with_inner_size(session.window());
        options.viewport.icon = Some(icon().into());
        options.wgpu_options.wgpu_setup = app::wgpu_setup();
        let (kept, address, store) = (app.clone(), address.clone(), store.clone());
        let window = Box::new(
            move |cc: &eframe::CreationContext<'_>| -> Result<Box<dyn eframe::App>, _> {
                let mut app = kept.borrow_mut();
                match &mut *app {
                    Some(app) => app.renew(cc)?,
                    None => *app = Some(App::with_store(cc, address, store)?),
                }
                drop(app);
                Ok(Box::new(Window(kept)))
            },
        );
        let ran = catch_unwind(AssertUnwindSafe(|| {
            eframe::run_native("x3d-browser", options, window)
        }));
        let lost = app.borrow().as_ref().is_some_and(App::lost);
        match ran {
            Ok(result) => result.map_err(explain)?,
            // egui panics when the device goes away between two of its calls.
            // The next window then ends at once, and the one after it opens.
            Err(_) if lost => {}
            Err(panic) => resume_unwind(panic),
        }
        if !lost {
            return Ok(());
        }
        tries += 1;
        anyhow::ensure!(tries < 10, "the graphics device was lost ten times");
    }
}
