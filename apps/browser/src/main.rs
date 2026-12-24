use anyhow::Result;
use x3d_browser::{app, location};

const USAGE: &str = "usage: x3d-browser [ADDRESS or FILE]";

fn main() -> Result<()> {
    let mut args = std::env::args().skip(1);
    let first = args.next();
    if args.next().is_some() || first.as_deref().is_some_and(|a| a.starts_with('-')) {
        println!("{USAGE}");
        return Ok(());
    }
    let address = first.map(|text| location::typed(&text)).transpose()?;
    let mut options = eframe::NativeOptions::default();
    options.viewport = options.viewport.with_inner_size([1280., 800.]);
    options.wgpu_options.wgpu_setup = app::wgpu_setup();
    let app = Box::new(
        |cc: &eframe::CreationContext<'_>| -> Result<Box<dyn eframe::App>, _> {
            Ok(Box::new(app::App::new(cc, address)?))
        },
    );
    eframe::run_native("x3d-browser", options, app).map_err(|error| anyhow::anyhow!("{error}"))
}
