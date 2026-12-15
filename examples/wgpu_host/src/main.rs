use anyhow::{Context, Result, bail, ensure};
use std::{
    env,
    fs::File,
    io::{self, BufRead, Write},
    path::Path,
};

#[allow(
    dead_code,
    non_camel_case_types,
    non_upper_case_globals,
    non_snake_case
)]
mod ffi {
    include!(concat!(env!("OUT_DIR"), "/ffi.rs"));
}
mod camera;
mod cave;
mod feed;
mod gpu;
mod images;
mod lighting;
mod material;
mod mesh;
mod render;
mod shadow;
mod splats;
mod volume;

fn render(
    g: &gpu::Gpu,
    path: &str,
    output: &str,
    w: u32,
    h: u32,
    n: u32,
    camera_file: Option<&str>,
) -> Result<()> {
    let limit = g.device.limits().max_texture_dimension_2d;
    ensure!(
        w > 0 && h > 0 && w <= limit && h <= limit && w as u64 * h as u64 <= 1 << 24,
        "invalid image dimensions"
    );
    ensure!(matches!(n, 1 | 4), "expected 1 or 4 samples");
    let mut session = feed::Session::load(Path::new(path), w, h)?;
    let host = if let Some(file) = camera_file {
        let values = std::fs::read_to_string(file)?
            .split_whitespace()
            .map(str::parse::<f32>)
            .collect::<Result<Vec<_>, _>>()?;
        ensure!(
            values.len() == 32 && values.iter().all(|x| x.is_finite()),
            "expected 32 finite camera values"
        );
        let view = glam::Mat4::from_cols_slice(&values);
        let projection = glam::Mat4::from_cols_slice(&values[16..]);
        let pose = camera::inverse(view);
        let eye = ffi::x3d_view_eye {
            position: pose.w_axis.truncate().to_array(),
            up: pose.y_axis.truncate().to_array(),
        };
        unsafe {
            feed::check(ffi::x3d_session_set_view_volumes_ex(
                session.raw,
                (projection * view).to_cols_array().as_ptr(),
                &eye,
                [w as i32, h as i32].as_ptr(),
                1,
                1,
            ))?;
        }
        Some((view, projection))
    } else {
        None
    };
    let scene = session.tick(g, 0., host.is_some())?;
    let pixels = scene.pixels(g, w, h, n, host, &mut material::Captures::new(), None)?;
    let mut file = File::create(output)?;
    write!(file, "P6\n{w} {h}\n255\n")?;
    file.write_all(&pixels)?;
    Ok(())
}
fn main() -> Result<()> {
    let mut args = env::args().skip(1);
    let path = args.next().context(
        "usage: x3d-wgpu scene.x3d -o out.ppm [-w W -H H --samples 1|4] [--camera file] or x3d-wgpu --cave scene.x3d FRAMES [--live]",
    )?;
    let g = gpu::Gpu::new()?;
    if path == "--cave" {
        let scene = args.next().context("missing scene")?;
        let frames = args.next().context("missing frame count")?.parse()?;
        let mode = match args.next().as_deref() {
            None => cave::Mode::Exact,
            Some("--live") => cave::Mode::Live,
            Some(other) => bail!("unknown option {other}"),
        };
        cave::run(&g, Path::new(&scene), frames, mode)?;
        ensure!(gpu::validation_errors() == 0, "Vulkan validation errors");
        return Ok(());
    }
    if path == "--batch" {
        // One tab-separated request per line. Reuse the device and pipelines,
        // but create an independent session and set of captures for each.
        for line in io::stdin().lock().lines() {
            let line = line?;
            let fields = line.split('\t').collect::<Vec<_>>();
            let [path, out, w, h, n] = fields.as_slice() else {
                bail!("expected scene, output, width, height and samples")
            };
            let errors = gpu::validation_errors();
            render(&g, path, out, w.parse()?, h.parse()?, n.parse()?, None)
                .with_context(|| path.to_string())?;
            ensure!(
                gpu::validation_errors() == errors,
                "{path}: Vulkan validation errors"
            );
            println!("ok");
            io::stdout().flush()?;
        }
        return Ok(());
    }
    let (mut w, mut h, mut n) = (96, 96, 1);
    let mut output = None;
    let mut camera = None;
    while let Some(key) = args.next() {
        let value = args.next().context("missing option value")?;
        match key.as_str() {
            "-w" => w = value.parse()?,
            "-H" => h = value.parse()?,
            "--samples" => n = value.parse()?,
            "--camera" => camera = Some(value),
            "-o" => output = Some(value),
            _ => bail!("unknown option {key}"),
        }
    }
    render(
        &g,
        &path,
        &output.context("missing -o")?,
        w,
        h,
        n,
        camera.as_deref(),
    )?;
    ensure!(gpu::validation_errors() == 0, "Vulkan validation errors");
    Ok(())
}
