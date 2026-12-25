//! A running world in a window: every layer through its own camera.
use crate::{
    cave::{Cache, Eye, Mode, Target, Times, Visibility, replace, update},
    feed::{Document, Headlight, LoadOptions, Scene, Session},
    gpu::{COLOR, DEPTH, Gpu, Polygons, level, texture},
    material::Captures,
    options::{Drawing, offered},
};
use anyhow::{Context, Result, ensure};
use glam::Mat4;
use std::{
    path::Path,
    rc::Rc,
    time::{Duration, Instant},
};
use wgpu::{
    Features, FilterMode, PollType, SubmissionIndex, TextureFormat, TextureView,
    util::{TextureBlitter, TextureBlitterBuilder},
};
use x3d::Shading;

/// How long after the camera's last movement it still counts as moving, so that
/// a slow hand does not switch the quality to and fro.
const REST: Duration = Duration::from_millis(200);

/// Keeps a world's meshes, images and pipelines on one device between frames.
///
/// Tick the session, then draw. The session's surface has the size of the
/// targets. The drawing follows the [`options`](crate::options) of the session.
pub struct WorldView {
    session: Rc<Session>,
    scene: Option<Scene>,
    mode: Mode,
    // The options at the last draw.
    drawing: Drawing,
    // The target, once its size and format are known, and then a smaller one for
    // while the camera moves, where the world asks for that.
    target: Vec<Target>,
    depth: Vec<TextureView>,
    smaller: Option<Smaller>,
    // The cameras of the last draw, and when they last moved.
    cameras: Vec<[f32; 16]>,
    moved: Option<Instant>,
    // Images the full renderer drew, for RenderedTexture and generated cubes.
    images: Captures,
    stale: bool,
    // Nothing has changed since the last picture.
    still: bool,
    headlight: Headlight,
    polygons: Polygons,
    drawn_polygons: Polygons,
}

/// A picture of the size of the second target, and what draws it into the first.
struct Smaller {
    color: TextureView,
    blitter: TextureBlitter,
}

impl WorldView {
    pub fn new(session: Rc<Session>, mode: Mode) -> Self {
        session.own_cameras.set(true);
        Self {
            session,
            scene: None,
            mode,
            drawing: Drawing::default(),
            target: Vec::new(),
            depth: Vec::new(),
            smaller: None,
            cameras: Vec::new(),
            moved: None,
            images: Captures::new(),
            stale: false,
            still: false,
            headlight: Headlight::Scene,
            polygons: Polygons::Filled,
            drawn_polygons: Polygons::Filled,
        }
    }

    pub fn session(&self) -> &Rc<Session> {
        &self.session
    }

    /// Draws with this headlight instead of the world's from the next draw on.
    /// A RenderedTexture keeps its own.
    pub fn set_headlight(&mut self, headlight: Headlight) {
        self.still &= headlight == self.headlight;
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

    /// Draws surfaces filled, as lines or as points from the next draw on. Filled
    /// ones are lines while the world's option `Shading` is `Wireframe`.
    pub fn set_polygons(&mut self, polygons: Polygons) {
        self.polygons = polygons;
    }

    /// The options that the last draw followed.
    pub fn drawing(&self) -> Drawing {
        self.drawing
    }
    /// Whether the last draw was of less than the whole size.
    pub fn moving(&self) -> bool {
        self.moved.is_some() && self.drawing.moving < 1.
    }

    fn drawn_mode(&self) -> Mode {
        match self.mode {
            Mode::Smooth if !self.drawing.antialiased => Mode::Live,
            mode => mode,
        }
    }

    // Takes up the options. What was made for the old ones goes.
    fn follow_options(&mut self, g: &Gpu) {
        let new = Drawing::of(&self.session.world.borrow());
        let old = std::mem::replace(&mut self.drawing, new);
        let lines = new.shading == Shading::Wireframe
            && self.polygons == Polygons::Filled
            && g.device.features().contains(Features::POLYGON_MODE_LINE);
        let polygons = if lines {
            Polygons::Lines
        } else {
            self.polygons
        };
        g.polygons.set(polygons);
        // A cache holds pipelines and the items' uniforms.
        if self.drawn_polygons != polygons
            || old.antialiased != new.antialiased
            || old.shading != new.shading
            || old.moving != new.moving
        {
            self.drop_targets();
            self.still = false;
        }
        self.drawn_polygons = polygons;
        self.session.flat.set(new.shading == Shading::Flat);
        // A material holds its filters.
        self.stale |= self.session.textures.replace(new.textures) != new.textures;
    }
    // A RenderedTexture that is drawn once is not drawn again for the next target.
    fn drop_targets(&mut self) {
        for cache in self.target.drain(..).filter_map(|t| t.cache) {
            self.images.extend(cache.captures().clone());
        }
        self.depth.clear();
        self.smaller = None;
    }
    fn add_target(
        &mut self,
        g: &Gpu,
        size: [u32; 2],
        format: TextureFormat,
        mode: Mode,
    ) -> Result<()> {
        let scene = self.scene.as_ref().context("no scene")?;
        let mut images = self.images.clone();
        for cache in self.target.iter().filter_map(|t| t.cache.as_ref()) {
            images.extend(cache.captures().clone());
        }
        self.target.push(Target {
            size,
            format,
            eyes: 0..1,
            cache: Cache::new(g, scene, &images, mode, size, format)?,
        });
        let depth = texture(&g.device, [size[0], size[1], 1], DEPTH, mode.samples(), 1);
        self.depth.push(level(&depth, 0, 0));
        Ok(())
    }
    // Whether a camera has moved between two draws a moment ago.
    fn follow_cameras(&mut self) {
        let layers = self.scene.iter().flat_map(|scene| &scene.layers);
        let cameras: Vec<_> = layers.map(|layer| layer.camera.view).collect();
        if !self.cameras.is_empty() && cameras != self.cameras {
            self.moved = Some(Instant::now());
        }
        self.cameras = cameras;
        self.moved = self.moved.filter(|at| at.elapsed() < REST);
    }

    /// The world as it was drawn last.
    pub fn scene(&self) -> Option<&Scene> {
        self.scene.as_ref()
    }

    /// Reads every image again at the next draw. Call it when images that
    /// [`Session::awaits_images`] tells of have arrived.
    pub fn reload_images(&mut self) {
        self.stale |= !self.session.recheck_images();
    }

    /// Whether a new picture of the same size would be the one drawn last, as of
    /// the last [`WorldView::update`]. False if in doubt.
    pub fn still(&self) -> bool {
        self.still && !self.stale && !self.moving()
    }

    /// Takes in the last tick without drawing it.
    pub fn update(&mut self, g: &Gpu) -> Result<()> {
        self.follow_options(g);
        let mode = self.drawn_mode();
        match &mut self.scene {
            Some(scene) if !self.stale => {
                update(g, scene, &mut self.target, &self.images, mode)?;
                self.still &= scene.still;
            }
            Some(scene) => {
                g.splats.borrow_mut().begin_frame();
                let full = self.session.full()?;
                replace(g, scene, &mut self.target, &self.images, &full, mode)?;
                self.still = false;
            }
            None => {
                g.splats.borrow_mut().begin_frame();
                let full = self.session.full()?;
                self.scene = Some(self.session.snapshot(g, &full)?);
                self.still = false;
            }
        }
        self.stale = false;
        Ok(())
    }

    /// Draws the last tick's world into a whole, single-sampled Rgba8Unorm or
    /// Bgra8Unorm texture.
    pub fn draw(
        &mut self,
        g: &Gpu,
        color: &TextureView,
        times: &mut Times,
    ) -> Result<SubmissionIndex> {
        self.update(g)?;
        self.draw_updated(g, color, times)
    }

    /// As [`WorldView::draw`], for a world that [`WorldView::update`] has just
    /// taken in.
    pub fn draw_updated(
        &mut self,
        g: &Gpu,
        color: &TextureView,
        times: &mut Times,
    ) -> Result<SubmissionIndex> {
        self.still = true;
        g.polygons.set(self.drawn_polygons);
        let mode = self.drawn_mode();
        let output = color.texture();
        let (size, format) = ([output.width(), output.height()], output.format());
        let scene = self.scene.as_mut().context("no scene")?;
        for layer in &mut scene.layers {
            layer.lighting = self.headlight;
        }
        if (self.target.first()).is_none_or(|t| t.size != size || t.format != format) {
            self.drop_targets();
            self.add_target(g, size, format, mode)?;
        }
        self.follow_cameras();
        if !self.moving() {
            return self.draw_target(g, 0, color, times);
        }
        if self.target.len() == 1 {
            let part = |n: u32| ((n as f32 * self.drawing.moving) as u32).max(1);
            let size = size.map(part);
            self.add_target(g, size, format, mode)?;
            let color = texture(&g.device, [size[0], size[1], 1], format, 1, 1);
            self.smaller = Some(Smaller {
                color: level(&color, 0, 0),
                blitter: TextureBlitterBuilder::new(&g.device, format)
                    .sample_type(FilterMode::Linear)
                    .build(),
            });
        }
        let smaller = self.smaller.take().context("no smaller picture")?;
        self.draw_target(g, 1, &smaller.color, times)?;
        let mut encoder = g.device.create_command_encoder(&Default::default());
        (smaller.blitter).copy(&g.device, &mut encoder, &smaller.color, color);
        self.smaller = Some(smaller);
        g.queue
            .submit([encoder.finish()])
            .context("nothing was drawn")
    }

    fn draw_target(
        &mut self,
        g: &Gpu,
        index: usize,
        color: &TextureView,
        times: &mut Times,
    ) -> Result<SubmissionIndex> {
        let scene = self.scene.as_mut().context("no scene")?;
        let depth = &self.depth[index];
        // The session's cameras draw, so the eye only carries the size.
        let eye = Eye::new(Mat4::IDENTITY, Mat4::IDENTITY, self.target[index].size)?;
        if self.target[index].cache.is_none() {
            return scene.draw_into(g, &eye, &mut self.images, times, color, depth);
        }
        let visibility = Visibility::query(scene, &[], &self.target)?;
        let cache = self.target[index].cache.as_mut().context("no cache")?;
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
    let options = x3d::SessionOptions {
        size,
        pixels_per_point: 1.,
        browser_options: offered(&g.device),
        ..Default::default()
    };
    let scene = LoadOptions {
        allow_script_resources: true,
        ..Default::default()
    };
    let session = Document::parse(path, scene)?.start(options)?;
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
    use crate::{
        cave::{cache::set, live_error},
        feed::{Asset, Assets, Content},
        ffi::*,
        gpu::validation_errors,
    };
    use std::sync::{
        Arc,
        atomic::{AtomicBool, Ordering},
    };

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
        views(
            &["window", "overlay", "backdrop", "live", "programs"],
            Polygons::Filled,
        )
    }
    // Thin, wide, patterned, coloured and see-through lines.
    #[test]
    #[ignore = "requires Vulkan"]
    fn line_views() -> Result<()> {
        views(&["lines", "turning-line"], Polygons::Filled)
    }
    #[test]
    #[ignore = "requires Vulkan"]
    fn corner_views() -> Result<()> {
        views(&["overlay", "live", "programs"], Polygons::Points(3))
    }
    fn views(names: &[&str], polygons: Polygons) -> Result<()> {
        let g = Gpu::new()?;
        for &name in names {
            let path = format!("tests/{name}.x3d");
            let open = || -> Result<_> {
                let session = Session::load(Path::new(&path), 640, 320)?;
                session.fit.set(false);
                Ok(session)
            };
            let reference = open()?;
            let mut views = Vec::new();
            for mode in [Mode::Live, Mode::Smooth] {
                let mut view = WorldView::new(open()?, mode);
                view.set_polygons(polygons);
                views.push((mode, view));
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
                    if name == "window" && *mode == Mode::Live && polygons == Polygons::Filled {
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

    // A world is still when the next picture would be the last one again.
    #[test]
    #[ignore = "requires Vulkan"]
    fn still_views() -> Result<()> {
        let g = Gpu::new()?;
        let color = texture(&g.device, [320, 160, 1], COLOR, 1, 1);
        let color = level(&color, 0, 0);
        for (name, moves) in [("lines", false), ("window", true)] {
            let path = format!("tests/{name}.x3d");
            let session = Session::load_with_input(Path::new(&path), 320, 160, true)?;
            let mut view = WorldView::new(session, Mode::Smooth);
            let still = |view: &mut WorldView, t| -> Result<bool> {
                view.session().world.borrow_mut().tick(t)?;
                view.update(&g)?;
                Ok(view.still())
            };
            let draw = |view: &mut WorldView| view.draw(&g, &color, &mut Times::default());
            assert!(!still(&mut view, 0.1)?, "{name} was never drawn");
            draw(&mut view)?;
            assert!(still(&mut view, 0.1)?, "{name}");
            assert_eq!(still(&mut view, 0.3)?, !moves, "{name}");
            // A change stays one until it is drawn.
            assert_eq!(still(&mut view, 0.3)?, !moves, "{name}");
            draw(&mut view)?;
            assert!(still(&mut view, 0.3)?, "{name}");
            view.set_headlight(Headlight::Off);
            assert!(!still(&mut view, 0.3)?, "{name}");
            draw(&mut view)?;
            assert!(still(&mut view, 0.3)?, "{name}");
            let turn = Mat4::from_rotation_y(0.1).to_cols_array();
            view.session().world.borrow_mut().set_view_offset(&turn)?;
            assert!(!still(&mut view, 0.3)?, "{name}");
        }
        // No delta tells of a bounding box that appears, moves or goes.
        let path = std::env::temp_dir().join(format!("x3d-box-{}.x3d", std::process::id()));
        std::fs::write(
            &path,
            "<X3D profile='Full' version='4.0'><Scene><Transform DEF='Unseen'>
            <Shape DEF='Hidden' visible='false' bboxDisplay='true'><Box/></Shape>
            </Transform></Scene></X3D>",
        )?;
        let session = Session::load_with_input(&path, 320, 160, true);
        std::fs::remove_file(&path)?;
        let mut view = WorldView::new(session?, Mode::Smooth);
        let mut t = 0.;
        let mut next = |view: &mut WorldView| -> Result<bool> {
            t += 0.1;
            view.session().world.borrow_mut().tick(t)?;
            view.update(&g)?;
            let still = view.still();
            view.draw(&g, &color, &mut Times::default())?;
            Ok(still)
        };
        for (def, field, type_, value) in [
            (c"Hidden", c"bboxDisplay", X3D_SFBOOL, &[0.][..]),
            (c"Hidden", c"bboxDisplay", X3D_SFBOOL, &[f32::from_bits(1)]),
            (c"Unseen", c"translation", X3D_SFVEC3F, &[1.5, 1.5, 0.]),
        ] {
            next(&mut view)?;
            assert!(next(&mut view)?);
            set(view.session(), def, field, type_, value)?;
            assert!(!next(&mut view)?, "{def:?} {field:?} {value:?}");
        }
        assert_eq!(validation_errors(), 0);
        Ok(())
    }

    // A window that decodes in the background gets to the picture of one that
    // does not, whatever each shape waits for.
    #[test]
    #[ignore = "requires Vulkan"]
    fn background_images() -> Result<()> {
        let folder = std::env::temp_dir().join(format!("x3d-decoding-{}", std::process::id()));
        std::fs::create_dir_all(&folder)?;
        for i in 0..6u32 {
            let noise = |x: u32, y: u32| (x * 7919 + y * 104729 + i * 31).wrapping_mul(2654435761);
            let image = image::RgbaImage::from_fn(160, 160, |x, y| {
                let n = noise(x / 8, y / 8).to_le_bytes();
                let fine = noise(x, y) as u8 % 32;
                image::Rgba([
                    n[1] | fine,
                    n[2] | fine,
                    n[3],
                    if i == 5 { 128 } else { 255 },
                ])
            });
            image.save(folder.join(format!("{i}.png")))?;
        }
        std::fs::write(folder.join("broken.png"), [7; 40000])?;
        let shape = |x: f32, y: f32, textures: &str| {
            format!(
                "<Transform translation='{x} {y} 0'><Shape><Appearance DEF='A{}'>
                <Material/>{textures}</Appearance><Box/></Shape></Transform>",
                (x + 3. + 10. * (y + 2.)) as i32
            )
        };
        let one = |i: &str| format!("<ImageTexture url='{i}'/>");
        let scene = [
            shape(-3., 1.2, &one("0.png")),
            shape(0., 1.2, &one("0.png")),
            shape(3., 1.2, &one("\"broken.png\" \"1.png\"")),
            shape(
                -3.,
                -1.2,
                &format!(
                    "<MultiTexture>{}{}</MultiTexture>",
                    one("2.png"),
                    one("3.png")
                ),
            ),
            shape(0., -1.2, &one("broken.png")),
            shape(3., -1.2, &one("5.png")),
            // Gets its image one update after the first shape that has it.
            shape(0., 3.3, &one("5.png")),
        ];
        let path = folder.join("scene.x3d");
        let head = "<X3D profile='Full' version='4.0'><Scene><Viewpoint position='0 0 9'/>";
        std::fs::write(&path, format!("{head}{}</Scene></X3D>", scene.concat()))?;
        let g = Gpu::new()?;
        let color = texture(&g.device, [320, 200, 1], COLOR, 1, 1);
        let mut views = Vec::new();
        // The last one gets its files late, as from the web.
        struct Late(std::path::PathBuf, AtomicBool);
        impl Assets for Late {
            fn read(&self, _: &str, url: &str, _: u64) -> Asset {
                match std::fs::read(self.0.join(url)) {
                    _ if !self.1.load(Ordering::Relaxed) => Asset::Pending,
                    Ok(bytes) => Asset::Ready(bytes),
                    Err(_) => Asset::Failed,
                }
            }
        }
        let late = Arc::new(Late(folder.clone(), AtomicBool::new(false)));
        for (background, late) in [(false, None), (true, None), (true, Some(late.clone()))] {
            let mut session = Session::load(&path, 320, 200)?;
            if let Some(assets) = late {
                let own = Rc::into_inner(session).context("shared")?;
                session = Session::attach(own.world.into_inner(), assets);
            }
            session.fit.set(false);
            if background {
                session.decode_in_background();
            }
            views.push(WorldView::new(session, Mode::Smooth));
        }
        let picture = |view: &mut WorldView, time: f64| -> Result<Vec<u8>> {
            view.session().world.borrow_mut().tick(time)?;
            view.draw(&g, &level(&color, 0, 0), &mut Times::default())?;
            Scene::readback(
                &g,
                g.device.create_command_encoder(&Default::default()),
                &color,
            )
        };
        let expected = picture(&mut views[0], 0.)?;
        let first = picture(&mut views[1], 0.)?;
        assert!(views[1].session().decoding() > 0 && first != expected);
        let settle = |view: &mut WorldView| -> Result<Vec<u8>> {
            for frame in 1..1000 {
                let picture = picture(view, frame as f64 / 100.)?;
                if view.session().decoding() == 0 {
                    return Ok(picture);
                }
                std::thread::sleep(std::time::Duration::from_millis(5));
            }
            anyhow::bail!("still decoding")
        };
        assert!(settle(&mut views[1])? == expected);
        assert!(!views[1].session().awaits_images());
        assert!(picture(&mut views[2], 0.)? != expected && views[2].session().awaits_images());
        late.1.store(true, Ordering::Relaxed);
        views[2].reload_images();
        assert!(!views[2].stale);
        assert!(settle(&mut views[2])? == expected);
        assert!(!views[2].session().awaits_images());
        std::fs::remove_dir_all(&folder)?;
        assert_eq!(validation_errors(), 0);
        Ok(())
    }

    // What each browser option does to the picture, set and taken back in a
    // running world.
    #[test]
    #[ignore = "requires Vulkan"]
    fn browser_options() -> Result<()> {
        const SIZE: [u32; 2] = [240, 240];
        let g = Gpu::new()?;
        let color = texture(&g.device, [SIZE[0], SIZE[1], 1], COLOR, 1, 1);
        let folder = std::env::temp_dir().join(format!("x3d-options-{}", std::process::id()));
        std::fs::create_dir_all(&folder)?;
        let open = |body: &str| -> Result<WorldView> {
            let path = folder.join("scene.x3d");
            let head = "<X3D profile='Full' version='4.1'><Scene><NavigationInfo headlight='false' transitionType='TELEPORT'/>
                <DirectionalLight direction='-0.3 -0.5 -1'/>
                <DirectionalLight direction='0.4 0.2 1' color='0 1 0'/>";
            std::fs::write(&path, format!("{head}{body}</Scene></X3D>"))?;
            let options = x3d::SessionOptions {
                size: SIZE,
                browser_options: offered(&g.device),
                ..Default::default()
            };
            let session = Document::parse(&path, LoadOptions::default())?.start(options)?;
            session.fit.set(false);
            Ok(WorldView::new(session, Mode::Smooth))
        };
        let mut time = 0.;
        let mut picture = |view: &mut WorldView| -> Result<Vec<u8>> {
            time += 0.01;
            view.session().world.borrow_mut().tick(time)?;
            view.draw(&g, &level(&color, 0, 0), &mut Times::default())?;
            let encoder = g.device.create_command_encoder(&Default::default());
            Scene::readback(&g, encoder, &color)
        };
        let set = |view: &WorldView, name: &str, value: &str| -> Result<()> {
            Ok((view.session().world.borrow_mut()).set_browser_option(name, value)?)
        };
        let colours = |image: &[u8]| {
            let all: std::collections::BTreeSet<_> = image.as_chunks::<3>().0.iter().collect();
            all.len()
        };
        let drawn = |image: &[u8]| {
            image
                .as_chunks::<3>()
                .0
                .iter()
                .filter(|p| **p != [0; 3])
                .count()
        };
        let covered = |image: &[u8]| image.iter().step_by(3).filter(|r| **r > 127).count();
        let red = "<Appearance><UnlitMaterial emissiveColor='1 0 0'/></Appearance>";
        let white = "<Appearance><Material/></Appearance>";

        // A box and both sides of a face already have the normals of their triangles.
        let faces = |shape: &str| {
            format!(
                "<Transform rotation='1 2 0 0.8'><Shape>{white}{shape}</Shape></Transform>
                <Viewpoint position='0 0 6'/><Viewpoint position='0 0 -6' orientation='0 1 0 3.14159'/>"
            )
        };
        let face = "<IndexedFaceSet solid='false' coordIndex='0 1 2 3'>
            <Coordinate point='-1 -1 0 1 -1 0 1 1 0 -1 1 0'/></IndexedFaceSet>";
        for shape in ["<Box/>", face] {
            let mut view = open(&faces(shape))?;
            for viewpoint in 0..2 {
                (view.session().world.borrow_mut()).bind_viewpoint(viewpoint)?;
                set(&view, "Shading", "Phong")?;
                picture(&mut view)?;
                let smooth = picture(&mut view)?;
                set(&view, "Shading", "Flat")?;
                let flat = picture(&mut view)?;
                assert!(drawn(&smooth) > 3000, "{shape} {viewpoint}");
                let most = smooth.iter().zip(&flat).map(|(a, b)| a.abs_diff(*b)).max();
                assert!(most <= Some(1), "{shape} {viewpoint}: {most:?}");
            }
        }

        // A sphere's do not. At Low quality it has 8 bands of 8 faces.
        let mut view = open(&format!(
            "<Shape>{white}<Sphere radius='2'/></Shape><Viewpoint position='0 0 6'/>"
        ))?;
        let smooth = picture(&mut view)?;
        set(&view, "Antialiased", "FALSE")?;
        set(&view, "PrimitiveQuality", "Low")?;
        let sharp = picture(&mut view)?;
        set(&view, "Shading", "Flat")?;
        let flat = picture(&mut view)?;
        assert!(colours(&sharp) > 150, "{}", colours(&sharp));
        assert!((10..=65).contains(&colours(&flat)), "{}", colours(&flat));
        if g.device.features().contains(Features::POLYGON_MODE_LINE) {
            set(&view, "Shading", "Wireframe")?;
            let lines = drawn(&picture(&mut view)?);
            assert!(lines > 200 && lines < drawn(&flat) / 3, "{lines}");
        }
        for (name, value) in [("Shading", "Gouraud"), ("Antialiased", "TRUE")] {
            set(&view, name, value)?;
        }
        let low = drawn(&picture(&mut view)?);
        set(&view, "PrimitiveQuality", "High")?;
        let high = drawn(&picture(&mut view)?);
        set(&view, "PrimitiveQuality", "Medium")?;
        assert!(picture(&mut view)? == smooth);
        let medium = drawn(&smooth);
        assert!(low < medium && medium < high, "{low} {medium} {high}");

        // Only edges have other colours than the shape's own.
        let mut view = open(&format!(
            "<Transform rotation='0 0 1 0.3'><Shape>{red}<Box/></Shape></Transform><Viewpoint position='0 0 6'/>"
        ))?;
        let still = picture(&mut view)?;
        assert!(colours(&still) > 2);
        set(&view, "Antialiased", "FALSE")?;
        assert_eq!(colours(&picture(&mut view)?), 2);
        set(&view, "Antialiased", "TRUE")?;
        assert!(picture(&mut view)? == still);

        // Half the size shows in the picture of a moving camera, until it rests.
        set(&view, "QualityWhenMoving", "Low")?;
        assert!(picture(&mut view)? == still && !view.moving());
        let turn = |view: &WorldView, angle: f32| -> Result<()> {
            let turn = Mat4::from_rotation_y(angle).to_cols_array();
            Ok((view.session().world.borrow_mut()).set_view_offset(&turn)?)
        };
        for angle in [0.1, 0.] {
            turn(&view, angle)?;
            let coarse = picture(&mut view)?;
            assert!(view.moving() && !view.still() && coarse != still);
            // Its edges are wider, but half red at the same places.
            let off = covered(&coarse).abs_diff(covered(&still));
            assert!(angle != 0. || off < covered(&still) / 100, "{off}");
        }
        std::thread::sleep(REST);
        assert!(picture(&mut view)? == still && !view.moving() && view.still());
        set(&view, "QualityWhenMoving", "High")?;
        view.update(&g)?;
        assert!(!view.still());
        turn(&view, 0.1)?;
        picture(&mut view)?;
        assert!(!view.moving());

        // A chessboard of 128 by 128 texels, from near and far.
        let texels: String = (0..128 * 128)
            .map(|i| {
                if (i / 128 + i % 128) % 2 == 0 {
                    "0 "
                } else {
                    "255 "
                }
            })
            .collect();
        let board = |filters: &str| {
            format!(
                "<Shape><Appearance><PixelTexture image='128 128 1 {texels}'>{filters}</PixelTexture></Appearance>
                <Box size='4 4 0.01'/></Shape>
                <Viewpoint position='0 0 0.2'/><Viewpoint position='0 0 20'/>"
            )
        };
        // The middle of the picture, all of it on the board.
        let middle = |image: Vec<u8>| -> Vec<u8> {
            let rows = image.chunks_exact(SIZE[0] as usize * 3).skip(105).take(30);
            rows.flat_map(|row| row[105 * 3..135 * 3].to_vec())
                .collect()
        };
        let mut view = open(&board(""))?;
        let mut looks = |view: &mut WorldView, quality: &str| -> Result<[Vec<u8>; 2]> {
            set(view, "TextureQuality", quality)?;
            let mut look = |viewpoint| -> Result<_> {
                (view.session().world.borrow_mut()).bind_viewpoint(viewpoint)?;
                picture(view)?;
                Ok(middle(picture(view)?))
            };
            Ok([look(0)?, look(1)?])
        };
        let medium = looks(&mut view, "Medium")?;
        let low = looks(&mut view, "Low")?;
        let high = looks(&mut view, "High")?;
        let spread = |image: &[u8]| image.iter().max().unwrap() - image.iter().min().unwrap();
        assert!(colours(&low[0]) == 2 && colours(&medium[0]) > 20);
        assert!(high[0] == medium[0]);
        let far = [&low, &medium, &high].map(|look| spread(&look[1]));
        assert!(far[0] > 200 && far[1] > 60 && far[2] < 40, "{far:?}");
        assert!(looks(&mut view, "Medium")? == medium);
        // The filters the world names stay.
        let named =
            "<TextureProperties magnificationFilter='AVG_PIXEL' minificationFilter='AVG_PIXEL'/>";
        let mut view = open(&board(named))?;
        for quality in ["Low", "High", "Medium"] {
            assert!(looks(&mut view, quality)? == medium, "{quality}");
        }
        std::fs::remove_dir_all(&folder)?;
        assert_eq!(validation_errors(), 0);
        Ok(())
    }

    // A shape the device cannot draw leaves the others alone.
    #[test]
    #[ignore = "requires Vulkan"]
    fn undrawable_shapes() -> Result<()> {
        let path = std::env::temp_dir().join(format!("x3d-undrawable-{}.x3d", std::process::id()));
        let values: String = (0..20000)
            .map(|i| format!("{} ", i as f32 / 20000.))
            .collect();
        std::fs::write(
            &path,
            format!(
                "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape>
                <IsoSurfaceVolumeData dimensions='1 1 1' surfaceValues='{values}'>
                  <PixelTexture3D containerField='voxels' image='1 2 2 2 0 255 0 255 0 255 0 255'/>
                </IsoSurfaceVolumeData></Scene></X3D>"
            ),
        )?;
        let g = Gpu::request(wgpu::Features::empty(), |limits| {
            limits.max_storage_buffer_binding_size = 128 << 10;
        })?;
        let session = Session::load(&path, 64, 64)?;
        let scene = session.snapshot(&g, &session.full()?)?;
        std::fs::remove_file(&path)?;
        assert_eq!(scene.items.len(), 1);
        let problems = session.take_problems();
        assert!(
            matches!(&problems[..], [p] if p.contains("volume tables")),
            "{problems:?}"
        );
        assert!(session.take_problems().is_empty());
        Ok(())
    }

    // A device that binds 256 KB at a time draws meshes of over a megabyte as one
    // that can bind them whole does.
    #[test]
    #[ignore = "requires Vulkan"]
    fn oversized_meshes() -> Result<()> {
        let wave = |i: usize| (i as f32 * 0.07).sin();
        let list =
            |n: usize, each: &dyn Fn(usize) -> String| -> String { (0..n).map(each).collect() };
        let heights = list(120 * 120, &|i| format!("{} ", wave(i) * 0.05));
        let points = list(12000, &|i| {
            let x = (i % 400) as f32 / 100. - 2.;
            format!("{x} {} 0 ", 1. + (i / 400) as f32 / 40.)
        });
        let line = list(12000, &|i| {
            format!("{} {} 0 ", i as f32 / 3000. - 2., wave(i) * 0.3 - 1.2)
        });
        let scene = format!(
            "<X3D profile='Full' version='4.0'><Scene><Viewpoint position='0 0 5'/>
            <DirectionalLight direction='0.3 0 -1'/>
            <Transform translation='-2 0.6 0' rotation='1 0 0 1'><Shape>
              <Appearance><Material/></Appearance>
              <ElevationGrid xDimension='120' zDimension='120' xSpacing='0.034' zSpacing='0.01'
                solid='false' creaseAngle='3' height='{heights}'/>
            </Shape></Transform>
            <Shape><PointSet><Coordinate point='{points}'/></PointSet></Shape>
            <Shape><Appearance><Material emissiveColor='1 1 1'/><LineProperties linetype='4'/></Appearance>
              <LineSet vertexCount='12000'><Coordinate point='{line}'/></LineSet></Shape>
            </Scene></X3D>"
        );
        let folder = std::env::temp_dir().join(format!("x3d-oversized-{}", std::process::id()));
        std::fs::create_dir_all(&folder)?;
        let path = folder.join("scene.x3d");
        std::fs::write(&path, scene)?;
        let mut images = Vec::new();
        for most in [u64::MAX, 256 << 10] {
            let g = Gpu::request(wgpu::Features::empty(), |limits| {
                let bound = &mut limits.max_storage_buffer_binding_size;
                *bound = (*bound).min(most);
            })?;
            let session = Session::load(&path, 320, 320)?;
            session.fit.set(false);
            let scene = session.snapshot(&g, &session.full()?)?;
            let parts = scene.items.iter().filter_map(|it| match &it.content {
                Content::Surface(surface) => Some(surface.0.parts.len()),
                _ => None,
            });
            let parts: Vec<_> = parts.collect();
            assert_eq!(parts.len(), 3);
            assert!(
                parts.iter().all(|&n| (n > 1) == (most != u64::MAX)),
                "{parts:?}"
            );
            let full = scene.pixels(&g, 320, 320, 1, None, &mut Default::default(), None)?;
            let session = Session::load(&path, 320, 320)?;
            session.fit.set(false);
            let mut view = WorldView::new(session, Mode::Smooth);
            let color = texture(&g.device, [320, 320, 1], COLOR, 1, 1);
            view.draw(&g, &level(&color, 0, 0), &mut Times::default())?;
            let encoder = g.device.create_command_encoder(&Default::default());
            images.push((full, Scene::readback(&g, encoder, &color)?));
        }
        std::fs::remove_dir_all(&folder)?;
        assert!(images[0] == images[1]);
        assert_eq!(validation_errors(), 0);
        Ok(())
    }
}
