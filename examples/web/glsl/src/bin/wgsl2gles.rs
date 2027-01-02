//! wgsl2gles vertex|fragment ENTRY < module.wgsl: the entry point in GLSL ES 3.00, on stdout.
use std::io::Read;

fn run() -> Result<String, String> {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let [stage, entry] = &args[..] else { return Err("usage: wgsl2gles vertex|fragment ENTRY < module.wgsl".into()) };
    let stage = match stage.as_str() { "vertex" => naga::ShaderStage::Vertex, "fragment" => naga::ShaderStage::Fragment, s => return Err(format!("stage {s}")) };
    let mut text = String::new();
    std::io::stdin().read_to_string(&mut text).map_err(|e| e.to_string())?;
    let module = naga::front::wgsl::parse_str(&text).map_err(|e| e.emit_to_string(&text))?;
    x3d_web_glsl::gles::write(&module, stage, entry)
}

fn main() {
    match run() {
        Ok(text) => print!("{text}"),
        Err(e) => { eprintln!("wgsl2gles: {e}"); std::process::exit(1) }
    }
}
