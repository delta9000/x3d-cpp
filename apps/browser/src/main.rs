// A window without a console beside it.
#![cfg_attr(windows, windows_subsystem = "windows")]
use anyhow::{Result, bail, ensure};
use std::{io::IsTerminal, process::ExitCode};
use x3d_browser::{about, location, shell};

const USAGE: &str = "\
usage: x3d-browser [ADDRESS or FILE]

Opens an X3D, VRML or glTF world from a file or the web. Without one the window
opens empty.

  -h, --help     Print this and exit
  -V, --version  Print the version and exit";

fn run() -> Result<()> {
    let mut args = std::env::args().skip(1);
    let first = args.next();
    match first.as_deref() {
        Some("-h" | "--help") => {
            println!("{USAGE}");
            return Ok(());
        }
        Some("-V" | "--version") => {
            println!("x3d-browser {}", about::version());
            return Ok(());
        }
        Some(option) if option.starts_with('-') => {
            bail!("there is no option {option}. Try x3d-browser --help")
        }
        _ => {}
    }
    ensure!(args.next().is_none(), "only one world opens at a time");
    let address = first.map(|text| location::typed(&text)).transpose()?;
    shell::run(address)
}

fn main() -> ExitCode {
    let Err(error) = run() else {
        return ExitCode::SUCCESS;
    };
    eprintln!("Error: {error:?}");
    // Started from a menu or an icon there is no terminal to read that in.
    if !std::io::stderr().is_terminal() {
        rfd::MessageDialog::new()
            .set_level(rfd::MessageLevel::Error)
            .set_title("X3D browser")
            .set_description(format!("{error:#}"))
            .show();
    }
    ExitCode::FAILURE
}
