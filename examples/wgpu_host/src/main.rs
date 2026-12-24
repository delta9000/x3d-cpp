use anyhow::{Context, Result, bail, ensure};
use std::{
    env,
    fs::File,
    io::{self, BufRead, Write},
    path::Path,
};

use x3d_wgpu::{cave, feed, gpu, material, splats::Lod, world_view};

const USAGE: &str = "\
usage: x3d-wgpu scene.x3d -o out.ppm [options]
       x3d-wgpu --cave scene.x3d FRAMES [--live]
       x3d-wgpu --window scene.x3d SECONDS [-w W -H H]
       x3d-wgpu --batch
  -o FILE               output image, binary PPM (required)
  -w W, -H H            image size in pixels (default 96 x 96)
  --samples 1|4         samples per pixel (default 1)
  --camera FILE         view then reverse-Z projection, 32 column-major floats
  --splat-lod PX COUNT  merge splats narrower than PX, draw at most COUNT per layer
  --cave                time 12 CAVE views per frame and print CSV; --live draws in live mode
  --window              time a window that looks around the world (default 1920 x 1080)
  --batch               read scene, output, width, height, samples per line, tab-separated
  -h, --help            print this help";

fn render(
    g: &gpu::Gpu,
    path: &str,
    output: &str,
    w: u32,
    h: u32,
    n: u32,
    camera_file: Option<&str>,
    splat_lod: Option<Lod>,
) -> Result<()> {
    let limit = g.device.limits().max_texture_dimension_2d;
    ensure!(
        w > 0 && h > 0 && w <= limit && h <= limit && w as u64 * h as u64 <= 1 << 24,
        "invalid image dimensions"
    );
    ensure!(matches!(n, 1 | 4), "expected 1 or 4 samples");
    let session = feed::Session::load(Path::new(path), w, h)?;
    session.splat_lod.set(splat_lod);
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
        cave::set_views(&session, &[cave::Eye::new(view, projection, [w, h])?])?;
        Some((view, projection))
    } else {
        None
    };
    let scene = session.tick(g, 0., host.is_some())?;
    let pixels = scene.pixels(g, w, h, n, host, &mut material::Captures::new(), None)?;
    for problem in session.take_problems() {
        eprintln!("{path}: {problem}");
    }
    let mut file = File::create(output)?;
    write!(file, "P6\n{w} {h}\n255\n")?;
    file.write_all(&pixels)?;
    Ok(())
}
fn main() -> Result<()> {
    let mut args = env::args().skip(1);
    let Some(path) = args.next() else {
        bail!("missing scene\n{USAGE}")
    };
    if path == "-h" || path == "--help" {
        println!("{USAGE}");
        return Ok(());
    }
    if path == "--cave" {
        let scene = args.next().context("missing scene")?;
        let frames = args.next().context("missing frame count")?.parse()?;
        let mode = match args.next().as_deref() {
            None => cave::Mode::Exact,
            Some("--live") => cave::Mode::Live,
            Some(other) => bail!("unknown option {other}"),
        };
        let g = gpu::Gpu::new()?;
        cave::run(&g, Path::new(&scene), frames, mode)?;
        ensure!(gpu::validation_errors() == 0, "Vulkan validation errors");
        return Ok(());
    }
    if path == "--window" {
        let scene = args.next().context("missing scene")?;
        let seconds = args.next().context("missing seconds")?.parse()?;
        let mut size = [1920, 1080];
        while let Some(key) = args.next() {
            let value = args.next().context("missing option value")?.parse()?;
            match key.as_str() {
                "-w" => size[0] = value,
                "-H" => size[1] = value,
                _ => bail!("unknown option {key}\n{USAGE}"),
            }
        }
        let g = gpu::Gpu::new()?;
        world_view::run(&g, Path::new(&scene), seconds, size)?;
        ensure!(gpu::validation_errors() == 0, "Vulkan validation errors");
        return Ok(());
    }
    if path == "--batch" {
        let g = gpu::Gpu::new()?;
        // One tab-separated request per line. Reuse the device and pipelines,
        // but create an independent session and set of captures for each.
        for line in io::stdin().lock().lines() {
            let line = line?;
            let fields = line.split('\t').collect::<Vec<_>>();
            let [path, out, w, h, n] = fields.as_slice() else {
                bail!("expected scene, output, width, height and samples")
            };
            let errors = gpu::validation_errors();
            render(
                &g,
                path,
                out,
                w.parse()?,
                h.parse()?,
                n.parse()?,
                None,
                None,
            )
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
    let mut lod = None;
    while let Some(key) = args.next() {
        let value = args.next().context("missing option value")?;
        match key.as_str() {
            "-w" => w = value.parse()?,
            "-H" => h = value.parse()?,
            "--samples" => n = value.parse()?,
            "--camera" => camera = Some(value),
            "-o" => output = Some(value),
            "--splat-lod" => {
                let budget = args.next().context("missing splat count")?.parse()?;
                let pixels = value.parse()?;
                lod = Some(Lod { pixels, budget });
            }
            _ => bail!("unknown option {key}\n{USAGE}"),
        }
    }
    let output = output.context("missing -o")?;
    let g = gpu::Gpu::new()?;
    render(&g, &path, &output, w, h, n, camera.as_deref(), lod)?;
    ensure!(gpu::validation_errors() == 0, "Vulkan validation errors");
    Ok(())
}
