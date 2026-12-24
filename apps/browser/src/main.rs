use anyhow::Result;
use x3d_browser::{location, shell};

const USAGE: &str = "usage: x3d-browser [ADDRESS or FILE]";

fn main() -> Result<()> {
    let mut args = std::env::args().skip(1);
    let first = args.next();
    if args.next().is_some() || first.as_deref().is_some_and(|a| a.starts_with('-')) {
        println!("{USAGE}");
        return Ok(());
    }
    let address = first.map(|text| location::typed(&text)).transpose()?;
    shell::run(address)
}
