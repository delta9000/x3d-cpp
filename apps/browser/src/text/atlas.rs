//! One texture with the signed distance to every glyph's outline: ink is where
//! it is at least a half, and the edge stays sharp when the text is enlarged.
use wgpu::{Extent3d, Queue, Texture};

/// Texels along a side. The glyphs' places in it never change.
pub const SIDE: usize = 4096;
/// Texels of an em.
pub const EM: f32 = 64.;
/// How far from the outline the distance is told, in texels.
const SPREAD: f32 = 4.;
const PAD: usize = SPREAD as usize;
/// Samples of a texel along a side, for the inside of the outline.
const FINE: usize = 4;
/// The largest glyph, in ems.
const LARGEST: f32 = 8.;

/// A glyph's box in ems from its origin, y up, and where its ink is.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Placed {
    pub left: f32,
    pub bottom: f32,
    pub right: f32,
    pub top: f32,
    pub uv: [f32; 4],
}

/// The outline as closed lines, in ems.
#[derive(Default)]
pub struct Outline {
    pub contours: Vec<Vec<[f32; 2]>>,
}
impl Outline {
    fn bounds(&self) -> Option<[f32; 4]> {
        let points = || self.contours.iter().flatten();
        points().next()?;
        let mut b = [f32::MAX, f32::MAX, f32::MIN, f32::MIN];
        for p in points() {
            b = [
                b[0].min(p[0]),
                b[1].min(p[1]),
                b[2].max(p[0]),
                b[3].max(p[1]),
            ];
        }
        (b[2] > b[0] && b[3] > b[1] && b.iter().all(|v| v.abs() <= LARGEST)).then_some(b)
    }
}

pub struct Atlas {
    // Rows run upwards.
    texels: Vec<u8>,
    // Where the renderer reads them.
    copy: Option<(Queue, Texture)>,
    // The row being filled: where the next glyph goes, and its height.
    x: usize,
    y: usize,
    height: usize,
}

impl Default for Atlas {
    fn default() -> Self {
        Self {
            texels: vec![0; SIDE * SIDE],
            copy: None,
            x: 0,
            y: 0,
            height: 0,
        }
    }
}

impl Atlas {
    /// Keeps the glyphs in this texture, made by [`texture`].
    pub fn draw_on(&mut self, queue: &Queue, texture: &Texture) {
        let used = self.y + self.height;
        write(queue, texture, [0, 0], [SIDE, used], &self.texels);
        self.copy = Some((queue.clone(), texture.clone()));
    }
    /// Forgets every glyph.
    pub fn clear(&mut self) {
        (self.x, self.y, self.height) = (0, 0, 0);
    }

    /// Draws a glyph, `bolder` ems wider on every side. None when it has no
    /// ink, is too large, or the atlas is full.
    pub fn add(&mut self, outline: &Outline, bolder: f32) -> Option<Placed> {
        let ink = outline.bounds()?;
        let low = [ink[0] - bolder, ink[1] - bolder];
        let high = [ink[2] + bolder, ink[3] + bolder];
        let size = [0, 1].map(|i| ((high[i] - low[i]) * EM).ceil() as usize + 2 * PAD);
        let [x, y] = self.room(size)?;
        let pad = PAD as f32 / EM;
        let origin = low.map(|v| v - pad);
        let texels = distances(outline, origin, size, bolder * EM);
        for (row, line) in texels.chunks_exact(size[0]).enumerate() {
            let at = (y + row) * SIDE + x;
            self.texels[at..at + size[0]].copy_from_slice(line);
        }
        if let Some((queue, texture)) = &self.copy {
            write(queue, texture, [x, y], size, &texels);
        }
        let at = |v: f32, i: usize| {
            let corner = [x, y][i] as f32;
            (corner + (v - origin[i]) * EM) / SIDE as f32
        };
        Some(Placed {
            left: low[0],
            bottom: low[1],
            right: high[0],
            top: high[1],
            uv: [at(low[0], 0), at(low[1], 1), at(high[0], 0), at(high[1], 1)],
        })
    }

    // Rows of glyphs, from the bottom up.
    fn room(&mut self, size: [usize; 2]) -> Option<[usize; 2]> {
        if self.x + size[0] > SIDE {
            self.y += self.height;
            (self.x, self.height) = (0, 0);
        }
        if size[0] > SIDE || self.y + size[1] > SIDE {
            return None;
        }
        let at = [self.x, self.y];
        self.x += size[0];
        self.height = self.height.max(size[1]);
        Some(at)
    }
}

/// A texture for the glyphs of one world at a time.
pub fn texture(device: &wgpu::Device) -> Texture {
    device.create_texture(&wgpu::TextureDescriptor {
        label: Some("glyphs"),
        size: Extent3d {
            width: SIDE as u32,
            height: SIDE as u32,
            depth_or_array_layers: 1,
        },
        mip_level_count: 1,
        sample_count: 1,
        dimension: wgpu::TextureDimension::D2,
        format: wgpu::TextureFormat::R8Unorm,
        usage: wgpu::TextureUsages::TEXTURE_BINDING | wgpu::TextureUsages::COPY_DST,
        view_formats: &[],
        texture_binding_view_dimension: None,
    })
}

fn write(queue: &Queue, texture: &Texture, at: [usize; 2], size: [usize; 2], texels: &[u8]) {
    if size[1] == 0 {
        return;
    }
    let target = wgpu::TexelCopyTextureInfo {
        origin: wgpu::Origin3d {
            x: at[0] as u32,
            y: at[1] as u32,
            z: 0,
        },
        ..texture.as_image_copy()
    };
    let layout = wgpu::TexelCopyBufferLayout {
        offset: 0,
        bytes_per_row: Some(size[0] as u32),
        rows_per_image: None,
    };
    let extent = Extent3d {
        width: size[0] as u32,
        height: size[1] as u32,
        depth_or_array_layers: 1,
    };
    queue.write_texture(target, &texels[..size[0] * size[1]], layout, extent);
}

// The distance at the middle of each texel of a box that starts at `origin`.
fn distances(outline: &Outline, origin: [f32; 2], size: [usize; 2], bolder: f32) -> Vec<u8> {
    let (w, h) = (size[0] * FINE, size[1] * FINE);
    let inside = fill(outline, origin, w, h);
    let out = squared_distances(&inside, w, h, true);
    let within = squared_distances(&inside, w, h, false);
    // From the middle of a sample to the outline, which passes between two.
    let signed = |i: usize| {
        if inside[i] {
            within[i].sqrt() - 0.5
        } else {
            0.5 - out[i].sqrt()
        }
    };
    let mut texels = Vec::with_capacity(size[0] * size[1]);
    for y in 0..size[1] {
        for x in 0..size[0] {
            let i = (y * FINE + FINE / 2) * w + x * FINE + FINE / 2;
            let sum = signed(i) + signed(i - 1) + signed(i - w) + signed(i - w - 1);
            let texels_in = sum / (4 * FINE) as f32 + bolder;
            let value = 0.5 + texels_in / (2. * SPREAD);
            texels.push((value.clamp(0., 1.) * 255.).round() as u8);
        }
    }
    texels
}

// Which samples the outline winds around. Its contours may overlap.
fn fill(outline: &Outline, origin: [f32; 2], w: usize, h: usize) -> Vec<bool> {
    let scale = EM * FINE as f32;
    let mut crossings: Vec<Vec<(f32, i32)>> = vec![Vec::new(); h];
    for contour in &outline.contours {
        let next = contour.iter().cycle().skip(1);
        for (a, b) in contour.iter().zip(next) {
            let [a, b] = [a, b].map(|p| [0, 1].map(|i| (p[i] - origin[i]) * scale - 0.5));
            let (low, high, turn) = if a[1] < b[1] { (a, b, 1) } else { (b, a, -1) };
            let rows = low[1].ceil().max(0.) as usize..(high[1].ceil().max(0.) as usize).min(h);
            for y in rows {
                let t = (y as f32 - low[1]) / (high[1] - low[1]);
                crossings[y].push((low[0] + t * (high[0] - low[0]), turn));
            }
        }
    }
    let mut inside = vec![false; w * h];
    for (row, line) in crossings.iter_mut().zip(inside.chunks_exact_mut(w)) {
        row.sort_by(|a, b| a.0.total_cmp(&b.0));
        let mut winding = 0;
        for pair in row.windows(2) {
            winding += pair[0].1;
            if winding != 0 {
                let [from, to] = [pair[0].0, pair[1].0].map(|x| (x.ceil().max(0.) as usize).min(w));
                line[from..to].fill(true);
            }
        }
    }
    inside
}

// The squared distance of every sample to the nearest one that is `wanted`
// (Felzenszwalb and Huttenlocher, Distance Transforms of Sampled Functions).
fn squared_distances(inside: &[bool], w: usize, h: usize, wanted: bool) -> Vec<f32> {
    let far = ((w + h) * (w + h)) as f32;
    let at = |&v: &bool| if v == wanted { 0. } else { far };
    let mut field: Vec<f32> = inside.iter().map(at).collect();
    let mut line = Vec::new();
    for x in 0..w {
        line.clear();
        line.extend((0..h).map(|y| field[y * w + x]));
        for (y, v) in lowest(&line).into_iter().enumerate() {
            field[y * w + x] = v;
        }
    }
    for row in field.chunks_exact_mut(w) {
        let new = lowest(row);
        row.copy_from_slice(&new);
    }
    field
}
// At each place the lowest of the parabolas that stand on the line's values.
fn lowest(line: &[f32]) -> Vec<f32> {
    let mut hull: Vec<(usize, f32)> = Vec::with_capacity(line.len());
    for (q, &v) in line.iter().enumerate() {
        let mut from = f32::NEG_INFINITY;
        while let Some(&(p, start)) = hull.last() {
            let square = |n: usize| (n * n) as f32;
            from = ((v + square(q)) - (line[p] + square(p))) / (2 * (q - p)) as f32;
            if from > start {
                break;
            }
            hull.pop();
            from = f32::NEG_INFINITY;
        }
        hull.push((q, from));
    }
    let mut k = 0;
    (0..line.len())
        .map(|x| {
            while hull.get(k + 1).is_some_and(|next| next.1 < x as f32) {
                k += 1;
            }
            let p = hull[k].0;
            let d = x.abs_diff(p) as f32;
            d * d + line[p]
        })
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn square(low: f32, high: f32) -> Vec<[f32; 2]> {
        vec![[low, low], [high, low], [high, high], [low, high]]
    }
    fn value(atlas: &Atlas, u: f32, v: f32) -> f32 {
        let at = |f: f32| (f * SIDE as f32) as usize;
        atlas.texels[at(v) * SIDE + at(u)] as f32 / 255.
    }

    #[test]
    fn ink_ends_at_the_outline() {
        let mut atlas = Atlas::default();
        // Two squares that overlap, and the first glyph is not in the corner.
        atlas
            .add(
                &Outline {
                    contours: vec![square(0., 0.3)],
                },
                0.,
            )
            .unwrap();
        let outline = Outline {
            contours: vec![square(0., 0.5), square(0.25, 1.)],
        };
        let placed = atlas.add(&outline, 0.).unwrap();
        assert_eq!(
            [placed.left, placed.bottom, placed.right, placed.top],
            [0., 0., 1., 1.]
        );
        let [u0, v0, u1, v1] = placed.uv;
        assert!((u1 - u0 - EM / SIDE as f32).abs() < 1e-6);
        let sample = |x: f32, y: f32| value(&atlas, u0 + x * (u1 - u0), v0 + y * (v1 - v0));
        for (x, y, ink) in [
            (0.1, 0.1, true),
            (0.9, 0.9, true),
            // Where one square's edge lies in the other.
            (0.375, 0.375, true),
            (0.49, 0.4, true),
            (0.9, 0.1, false),
            (0.1, 0.9, false),
        ] {
            assert_eq!(sample(x, y) >= 0.5, ink, "{x} {y} {}", sample(x, y));
        }
        // A texel and a half inside the left edge, then as far outside.
        assert!((sample(1.5 / EM, 0.1) - (0.5 + 1.5 / 8.)).abs() < 0.03);
        assert!((sample(-1.5 / EM, 0.1) - (0.5 - 1.5 / 8.)).abs() < 0.03);
    }

    #[test]
    fn a_full_atlas_and_odd_outlines_place_nothing() {
        let mut atlas = Atlas::default();
        let outline = |contours| Outline { contours };
        assert!(atlas.add(&outline(vec![]), 0.).is_none());
        assert!(atlas.add(&outline(vec![square(0., 9.)]), 0.).is_none());
        let bad = vec![[0., 0.], [f32::NAN, 1.], [f32::INFINITY, 0.]];
        assert!(atlas.add(&outline(vec![bad]), 0.).is_none());
        atlas.y = SIDE - 20;
        assert!(atlas.add(&outline(vec![square(0., 1.)]), 0.).is_none());
        assert!(atlas.add(&outline(vec![square(0., 0.1)]), 0.).is_some());
    }
}
