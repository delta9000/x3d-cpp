// A window without a console beside it.
#![cfg_attr(windows, windows_subsystem = "windows")]
use anyhow::Result;
use std::process::ExitCode;
use x3d_browser::{location, shell};

const USAGE: &str = "usage: x3d-browser [ADDRESS or FILE]";

fn run() -> Result<()> {
    let mut args = std::env::args().skip(1);
    let first = args.next();
    if args.next().is_some() || first.as_deref().is_some_and(|a| a.starts_with('-')) {
        println!("{USAGE}");
        return Ok(());
    }
    let address = first.map(|text| location::typed(&text)).transpose()?;
    shell::run(address)
}

fn main() -> ExitCode {
    let Err(error) = run() else {
        return ExitCode::SUCCESS;
    };
    eprintln!("Error: {error:?}");
    // There is no terminal to read that in.
    if cfg!(any(windows, target_os = "macos")) {
        rfd::MessageDialog::new()
            .set_level(rfd::MessageLevel::Error)
            .set_title("X3D browser")
            .set_description(format!("{error:#}"))
            .show();
    }
    ExitCode::FAILURE
}
