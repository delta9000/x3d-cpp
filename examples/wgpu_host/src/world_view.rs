//! A running world in a window: every layer through its own camera.
use crate::{
    cave::{Cache, Eye, Mode, Target, Times, Visibility, replace, update},
    feed::{Headlight, Scene, Session},
    gpu::{COLOR, DEPTH, Gpu, level, texture},
    material::Captures,
};
use anyhow::{Context, Result, ensure};
use glam::Mat4;
use std::{path::Path, rc::Rc, time::Instant};
use wgpu::{PollType, SubmissionIndex, TextureView};

/// Keeps a world's meshes, images and pipelines on one device between frames.
///
/// Tick the session, then draw. The session's surface has the size of the
/// targets.
pub struct WorldView {
    session: Rc<Session>,
    scene: Option<Scene>,
    mode: Mode,
    // One target, once its size and format are known, and its depth.
    target: Vec<Target>,
    depth: Option<TextureView>,
    // Images the full renderer drew, for RenderedTexture and generated cubes.
    images: Captures,
    stale: bool,
    headlight: Headlight,
}

impl WorldView {
    pub fn new(session: Rc<Session>, mode: Mode) -> Self {
        session.own_cameras.set(true);
        Self {
            session,
            scene: None,
            mode,
            target: Vec::new(),
            depth: None,
            images: Captures::new(),
            stale: false,
            headlight: Headlight::Scene,
        }
    }

    pub fn session(&self) -> &Rc<Session> {
        &self.session
    }

    /// Draws with this headlight instead of the world's from the next draw on.
    /// A RenderedTexture keeps its own.
    pub fn set_headlight(&mut self, headlight: Headlight) {
        self.headlight = headlight;
    }
    /// Whether the last draw had a headlight in the layer the user moves in.
    pub fn headlight(&self) -> bool {
        let mut layers = self.scene.iter().flat_map(|scene| &scene.layers);
        match self.headlight {
            Headlight::Scene => layers.any(|l| l.data.active != 0 && l.data.headlight != 0),
            set => set != Headlight::Off,
        }
    }

    /// Reads every image again at the next draw. Call it when images that
    /// [`Session::awaits_images`] tells of have arrived.
    pub fn reload_images(&mut self) {
        self.stale = true;
    }

    /// Draws the last tick's world into a whole, single-sampled Rgba8Unorm or
    /// Bgra8Unorm texture.
    pub fn draw(
        &mut self,
        g: &Gpu,
        color: &TextureView,
        times: &mut Times,
    ) -> Result<SubmissionIndex> {
        let output = color.texture();
        let (size, format) = ([output.width(), output.height()], output.format());
        match &mut self.scene {
            Some(scene) if !self.stale => {
                update(g, scene, &mut self.target, &self.images, self.mode)?;
            }
            Some(scene) => {
                g.splats.borrow_mut().begin_frame();
                let full = self.session.full()?;
                replace(g, scene, &mut self.target, &self.images, &full, self.mode)?;
            }
            None => {
                g.splats.borrow_mut().begin_frame();
                let full = self.session.full()?;
                self.scene = Some(self.session.snapshot(g, &full)?);
            }
        }
        self.stale = false;
        let scene = self.scene.as_mut().context("no scene")?;
        for layer in &mut scene.layers {
            layer.lighting = self.headlight;
        }
        if (self.target.first()).is_none_or(|t| t.size != size || t.format != format) {
            self.target = vec![Target {
                size,
                format,
                eyes: 0..1,
                cache: Cache::new(g, scene, &self.images, self.mode, size, format)?,
            }];
            self.depth = None;
        }
        let depth = self.depth.get_or_insert_with(|| {
            let samples = self.mode.samples();
            level(
                &texture(&g.device, [size[0], size[1], 1], DEPTH, samples, 1),
                0,
                0,
            )
        });
        // The session's cameras draw, so the eye only carries the size.
        let eye = Eye::new(Mat4::IDENTITY, Mat4::IDENTITY, size)?;
        if self.target[0].cache.is_none() {
            return scene.draw_into(g, &eye, &mut self.images, times, color, depth);
        }
        let visibility = Visibility::query(scene, &[], &self.target)?;
        let cache = self.target[0].cache.as_mut().context("no cache")?;
        cache.draw_into(g, &*scene, 0, &eye, &visibility, times, color, depth)
    }
}

/// Draws a scene for some seconds of its own time, 60 frames to the second,
/// while the view turns from side to side, and prints how long the frames took.
/// Each frame runs from its tick until the GPU has finished drawing it.
pub fn run(g: &Gpu, path: &Path, seconds: u32, size: [u32; 2]) -> Result<()> {
    let limit = g.device.limits().max_texture_dimension_2d;
    ensure!(
        seconds > 1 && size.iter().all(|&x| (1..=limit).contains(&x)),
        "--window needs at least two seconds and a size the device can draw"
    );
    let start = Instant::now();
    let session = Session::load_with_input(path, size[0], size[1], true)?;
    let load = start.elapsed().as_secs_f64();
    let mut view = WorldView::new(session, Mode::Smooth);
    let color = texture(&g.device, [size[0], size[1], 1], COLOR, 1, 1);
    let color = level(&color, 0, 0);
    let mut frames = Vec::new();
    for f in 0..seconds.saturating_mul(60) {
        let t = f as f64 / 60.;
        let start = Instant::now();
        {
            let mut world = view.session.world.borrow_mut();
            let turn = Mat4::from_rotation_y(0.3 * t.sin() as f32);
            world.set_view_offset(&turn.to_cols_array())?;
            world.tick(t)?;
        }
        let submission_index = Some(view.draw(g, &color, &mut Times::default())?);
        g.device.poll(PollType::Wait {
            submission_index,
            timeout: None,
        })?;
        frames.push(start.elapsed().as_secs_f64() * 1e3);
    }
    let mut steady = frames.split_off(60);
    let first = frames.into_iter().fold(0., f64::max);
    steady.sort_by(f64::total_cmp);
    let at = |q: f64| steady[((steady.len() - 1) as f64 * q) as usize];
    println!(
        "{}: load {load:.2} s, frame median {:.1} ms, 99th {:.1}, longest {:.1}, longest in first second {first:.1}",
        path.file_stem().unwrap_or_default().display(),
        at(0.5),
        at(0.99),
        at(1.),
    );
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{cave::live_error, gpu::validation_errors};

    // Columns and rows from the first to the last pixel of a colour.
    fn extent(image: &[u8], width: usize, channel: usize) -> [usize; 2] {
        let lit = |p: &[u8]| (0..3).all(|c| if c == channel { p[c] > 200 } else { p[c] < 50 });
        let (mut lo, mut hi) = ([usize::MAX; 2], [0; 2]);
        for (i, _) in image.chunks_exact(3).enumerate().filter(|(_, p)| lit(p)) {
            for (k, at) in [i % width, i / width].into_iter().enumerate() {
                (lo[k], hi[k]) = (lo[k].min(at), hi[k].max(at + 1));
            }
        }
        assert!(hi[0] > 0, "colour {channel} is not drawn");
        [hi[0] - lo[0], hi[1] - lo[1]]
    }

    fn differs(what: &str, mode: Mode, actual: &[u8], expected: &[u8], width: u32) {
        if mode == Mode::Smooth {
            return between(what, actual, expected, width as usize);
        }
        let e = live_error(actual, expected, width as usize, 2);
        println!(
            "{what} {mode:?} foreground={} over={}",
            e.foreground, e.over
        );
        assert!(e.over * 1000 <= e.foreground * 2, "{what} {mode:?}");
    }
    // A pixel on an edge, and on a letter's, takes its share of the colours
    // beside it, so each channel lies between those of the pixels around it.
    fn between(what: &str, actual: &[u8], expected: &[u8], width: usize) {
        let height = expected.len() / 3 / width;
        let mut over = 0;
        for y in 0..height {
            for x in 0..width {
                over += (0..3).any(|c| {
                    let (mut lo, mut hi) = (u8::MAX, 0);
                    for ny in y.saturating_sub(1)..(y + 2).min(height) {
                        for nx in x.saturating_sub(1)..(x + 2).min(width) {
                            let e = expected[(ny * width + nx) * 3 + c];
                            (lo, hi) = (lo.min(e), hi.max(e));
                        }
                    }
                    let a = actual[(y * width + x) * 3 + c];
                    a < lo.saturating_sub(2) || a > hi.saturating_add(2)
                }) as usize;
            }
        }
        println!("{what} Smooth over={over}");
        assert!(over * 1000 <= width * height, "{what} Smooth");
    }

    // The window equals a fresh snapshot through the full renderer, after a
    // resize too, and a layer's viewport does not stretch what it shows.
    #[test]
    #[ignore = "requires Vulkan"]
    fn window_views() -> Result<()> {
        let g = Gpu::new()?;
        for name in ["window", "overlay", "backdrop", "live", "programs"] {
            let path = format!("tests/{name}.x3d");
            let open = || -> Result<_> {
                let session = Session::load(Path::new(&path), 640, 320)?;
                session.fit.set(false);
                Ok(session)
            };
            let reference = open()?;
            let mut views = Vec::new();
            for mode in [Mode::Live, Mode::Smooth] {
                views.push((mode, WorldView::new(open()?, mode)));
            }
            for (t, [w, h]) in [(0., [640, 320]), (0.1, [640, 320]), (0.4, [300, 500])] {
                let tick = |s: &Session| -> Result<()> {
                    let mut world = s.world.borrow_mut();
                    world.set_surface([w, h], 1.)?;
                    Ok(world.tick(t)?)
                };
                tick(&reference)?;
                let scene = reference.snapshot(&g, &reference.full()?)?;
                for (mode, view) in &mut views {
                    tick(view.session())?;
                    let color = texture(&g.device, [w, h, 1], COLOR, 1, 1);
                    view.draw(&g, &level(&color, 0, 0), &mut Times::default())?;
                    // The first frame only gives the next ones something to update.
                    if t == 0. {
                        continue;
                    }
                    let encoder = g.device.create_command_encoder(&Default::default());
                    let actual = Scene::readback(&g, encoder, &color)?;
                    let images = &mut Captures::new();
                    let expected = scene.pixels(&g, w, h, mode.samples(), None, images, None)?;
                    differs(&format!("{name} t={t}"), *mode, &actual, &expected, w);
                    if name == "window" && *mode == Mode::Live {
                        for channel in [0, 1] {
                            let [across, down] = extent(&actual, w as usize, channel);
                            let round = across.abs_diff(down) * 20 <= down;
                            assert!(round, "{across} x {down}");
                        }
                    }
                }
            }
        }
        assert_eq!(validation_errors(), 0);
        Ok(())
    }
}
