//! What the View menu can show of how a world is made: boxes around its
//! objects, marks where its viewpoints are, and numbers.
use crate::{status, view::Shown};
use anyhow::Result;
use eframe::egui::{self, Align2, Color32, FontId, Pos2, Rect, Stroke};
use glam::{DMat4, DVec3, DVec4, Vec4Swizzles};
use std::time::{Duration, Instant};
use x3d_wgpu::{
    camera::{self, Camera},
    cave::Times,
    feed::{Content, Scene},
    world_view::WorldView,
};

/// More boxes than this hide the world.
const BOXES: usize = 2000;
const VIEWPOINTS: usize = 200;
/// The length of a viewpoint's mark, as a part of its distance, or of half the
/// picture's height without perspective.
const MARK: f64 = 0.05;
/// How often the numbers change.
const COUNTED: Duration = Duration::from_millis(500);

/// A line in the picture, from 0 to 1 across it and down.
type Line = [[f32; 2]; 2];

/// Lines over a picture, made with it so that they move together.
#[derive(Default)]
pub struct Marks {
    pub boxes: Vec<Line>,
    pub viewpoints: Vec<Mark>,
}
pub struct Mark {
    lines: Vec<Line>,
    pub name: String,
    at: [f32; 2],
}

/// One layer's way from the world to the picture.
struct Lens {
    clip: DMat4,
    // Left, top, width and height in the picture.
    area: [f64; 4],
}
impl Lens {
    fn new(camera: Camera, rect: camera::Rect, [w, h]: [u32; 2]) -> Self {
        let area = rect.flip(h);
        let [w, h] = [w, h].map(f64::from);
        Self {
            clip: camera.projection(rect).as_dmat4() * camera.view.as_dmat4(),
            area: [
                f64::from(area.x) / w,
                f64::from(area.y) / h,
                f64::from(area.w) / w,
                f64::from(area.h) / h,
            ],
        }
    }
    fn place(&self, p: DVec4) -> [f32; 2] {
        let p = p.xy() / p.w;
        let [x, y, w, h] = self.area;
        [
            (x + w * (p.x + 1.) / 2.) as f32,
            (y + h * (1. - p.y) / 2.) as f32,
        ]
    }
    /// The part of a line in front of the camera. Depth is reversed, so the
    /// near plane is where z reaches w.
    fn line(&self, a: DVec3, b: DVec3) -> Option<Line> {
        let [mut a, mut b] = [a, b].map(|p| self.clip * p.extend(1.));
        let [da, db] = [a, b].map(|p| p.w - p.z);
        if da < 0. && db < 0. {
            return None;
        }
        let near = a.lerp(b, da / (da - db));
        if da < 0. {
            a = near;
        } else if db < 0. {
            b = near;
        }
        let line = [self.place(a), self.place(b)];
        // Beside the picture.
        let outside =
            |axis: usize| line.iter().all(|p| p[axis] < 0.) || line.iter().all(|p| p[axis] > 1.);
        let drawn = line.as_flattened().iter().all(|x| x.is_finite());
        (drawn && !outside(0) && !outside(1)).then_some(line)
    }
}

impl Marks {
    pub fn of(view: &WorldView, size: [u32; 2], shown: Shown) -> Result<Option<Self>> {
        let Some(scene) = view.scene().filter(|_| shown.boxes || shown.viewpoints) else {
            return Ok(None);
        };
        let mut marks = Self::default();
        for layer in &scene.layers {
            let rect = camera::Rect::full(size[0], size[1]).region(layer.data.viewport, false);
            if !rect.valid() {
                continue;
            }
            let camera = Camera::from(layer.camera);
            let lens = Lens::new(camera, rect, size);
            if shown.boxes {
                marks.add_boxes(scene, layer.data.ordinal, &lens);
            }
            if shown.viewpoints && layer.data.active != 0 {
                marks.add_viewpoints(view, camera, &lens)?;
            }
        }
        Ok(Some(marks))
    }

    fn add_boxes(&mut self, scene: &Scene, layer: i32, lens: &Lens) {
        let items = scene.items.iter().filter(|item| {
            item.info.layer == layer && item.info.render_target == 0 && item.lo.x <= item.hi.x
        });
        for item in items {
            if self.boxes.len() >= 12 * BOXES {
                return;
            }
            let model = item.model.as_dmat4();
            let corner = |i: usize| {
                let axis = |k: usize| {
                    if i >> k & 1 == 0 {
                        item.lo[k]
                    } else {
                        item.hi[k]
                    }
                };
                model.transform_point3(DVec3::new(axis(0).into(), axis(1).into(), axis(2).into()))
            };
            let edges = (0..8).flat_map(|i| [1, 2, 4].map(|side| (i, i | side)));
            let lines = edges
                .filter(|(a, b)| a != b)
                .filter_map(|(a, b)| lens.line(corner(a), corner(b)));
            self.boxes.extend(lines);
        }
    }

    // A camera's pyramid, the same size in the picture from near and far.
    fn add_viewpoints(&mut self, view: &WorldView, camera: Camera, lens: &Lens) -> Result<()> {
        let world = view.session().world.borrow();
        let from = camera.view.as_dmat4();
        for (i, viewpoint) in world.viewpoints()?.iter().enumerate().take(VIEWPOINTS) {
            let pose = DMat4::from_cols_array(&viewpoint.pose.map(f64::from));
            let eye = pose.w_axis.truncate();
            let depth = -from.transform_point3(eye).z;
            if depth <= camera.near {
                continue;
            }
            // Without perspective w is 1, and the way up tells the scale.
            let long = if camera.ortho {
                MARK / lens.clip.row(1).truncate().length()
            } else {
                MARK * depth
            };
            let at = |x: f64, y: f64, z: f64| {
                let to = |v: DVec4| v.truncate().normalize_or_zero();
                eye + (to(pose.x_axis) * x + to(pose.y_axis) * y - to(pose.z_axis) * z) * long
            };
            let base = [
                at(-0.6, -0.45, 1.),
                at(0.6, -0.45, 1.),
                at(0.6, 0.45, 1.),
                at(-0.6, 0.45, 1.),
            ];
            // The mark on top says which way is up.
            let top = [at(-0.3, 0.55, 1.), at(0., 0.9, 1.), at(0.3, 0.55, 1.)];
            let around = (0..4).map(|k| (base[k], base[(k + 1) % 4]));
            let lines = (around.chain(base.map(|corner| (eye, corner))))
                .chain((0..3).map(|k| (top[k], top[(k + 1) % 3])))
                .filter_map(|(a, b)| lens.line(a, b))
                .collect();
            self.viewpoints.push(Mark {
                lines,
                name: status::viewpoint_name(i, viewpoint),
                at: lens.place(lens.clip * eye.extend(1.)),
            });
        }
        Ok(())
    }

    /// Draws them over the picture in `rect`.
    pub fn paint(&self, painter: &egui::Painter, rect: Rect) {
        let place = |p: [f32; 2]| rect.min + rect.size() * egui::Vec2::from(p);
        // A dark edge keeps them apart from a bright world.
        let lines = |lines: &[Line], stroke: Stroke| {
            let edge = Stroke::new(stroke.width + 1.5, Color32::from_black_alpha(110));
            for stroke in [edge, stroke] {
                for &[a, b] in lines {
                    painter.line_segment([place(a), place(b)], stroke);
                }
            }
        };
        lines(
            &self.boxes,
            Stroke::new(1., Color32::from_rgb(90, 220, 255)),
        );
        let colour = Color32::from_rgb(255, 190, 40);
        for mark in &self.viewpoints {
            lines(&mark.lines, Stroke::new(1.5, colour));
            let ends = mark.lines.as_flattened().iter().map(|end| end[1]);
            let below = ends.fold(mark.at[1], f32::max);
            let at: Pos2 = place([mark.at[0], below]) + egui::vec2(0., 3.);
            let font = FontId::proportional(12.);
            let text = painter.layout_no_wrap(mark.name.clone(), font, colour);
            let area = Align2::CENTER_TOP.anchor_size(at, text.size());
            painter.rect_filled(area.expand(2.), 2., Color32::from_black_alpha(160));
            painter.galley(area.min, text, colour);
        }
    }
}

/// How a world is drawn, over the last half second.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Statistics {
    pub frames: f64,
    /// Milliseconds a frame for the world's step, and for telling the graphics
    /// device what to draw.
    pub step: f64,
    pub drawing: f64,
    pub objects: usize,
    pub seen: usize,
    pub triangles: usize,
    pub calls: usize,
    pub lights: usize,
}

/// Times the frames for [`Statistics`].
#[derive(Default)]
pub struct Counting {
    since: Option<Instant>,
    frames: u32,
    step: Duration,
    drawing: Duration,
    last: Option<Statistics>,
}
impl Counting {
    pub fn stepped(&mut self, time: Duration) {
        self.step += time;
    }
    pub fn drawn(&mut self, time: Duration, times: &Times, view: &WorldView) -> Option<Statistics> {
        self.drawing += time;
        self.frames += 1;
        let since = *self.since.get_or_insert_with(Instant::now);
        let scene = view.scene()?;
        // The first numbers come at once, without a frame rate.
        if self.last.is_none() || since.elapsed() >= COUNTED {
            let frames = f64::from(self.frames);
            let each = |time: Duration| time.as_secs_f64() * 1000. / frames;
            let first = self.last.is_none();
            self.last = Some(Statistics {
                frames: match first {
                    true => 0.,
                    false => frames / since.elapsed().as_secs_f64(),
                },
                step: each(self.step),
                drawing: each(self.drawing),
                objects: scene.items.len(),
                seen: times.drawn,
                triangles: scene
                    .items
                    .iter()
                    .map(|item| triangles(&item.content))
                    .sum(),
                calls: times.calls,
                lights: scene.lights.list.len(),
            });
            *self = Self {
                since: Some(Instant::now()),
                last: self.last.take(),
                ..Self::default()
            };
        }
        self.last.clone()
    }
}

fn triangles(content: &Content) -> usize {
    match content {
        Content::Surface(surface) if surface.0.topology == x3d::sys::X3D_TOPOLOGY_TRIANGLES => {
            surface.0.count() as usize / 3
        }
        _ => 0,
    }
}

impl Statistics {
    /// One line for each number, with its name.
    pub fn lines(&self) -> [(&'static str, String); 7] {
        let time = |ms: f64| format!("{ms:.1} ms");
        [
            (
                "Frames a second",
                match self.frames {
                    0. => "…".into(),
                    frames => format!("{frames:.0}"),
                },
            ),
            ("World, each frame", time(self.step)),
            ("Drawing, each frame", time(self.drawing)),
            (
                "Objects in view",
                format!("{} of {}", grouped(self.seen), grouped(self.objects)),
            ),
            ("Triangles", grouped(self.triangles)),
            ("Draw calls", grouped(self.calls)),
            ("Lights", grouped(self.lights)),
        ]
    }
}

fn grouped(n: usize) -> String {
    let digits = n.to_string();
    let mut text = String::new();
    for (i, digit) in digits.chars().enumerate() {
        if i > 0 && (digits.len() - i).is_multiple_of(3) {
            text.push(',');
        }
        text.push(digit);
    }
    text
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn numbers_are_grouped() {
        assert_eq!(grouped(7), "7");
        assert_eq!(grouped(123), "123");
        assert_eq!(grouped(1234), "1,234");
        assert_eq!(grouped(1234567), "1,234,567");
    }
}
