//! The casters of shadowed projectors as a tree the fragment shader walks
//! (`ProjectorNode` in `shaders/surface/uniforms.wgsl`). The browser renderer
//! builds the same tree in `web/webgpu/occluders.js`.
use glam::{Mat4, Vec3};

const LEAF: usize = 4;
const WORDS: usize = 3;

// Interleave ten bits per axis of a position within the box lo..hi.
fn morton(p: Vec3, lo: Vec3, hi: Vec3) -> u32 {
    let cell = ((p - lo) / (hi - lo).max(Vec3::splat(f32::MIN_POSITIVE)) * 1023.).to_array();
    (0..3).fold(0, |code, axis| {
        // The cast saturates and sends NaN to zero.
        let mut v = (cell[axis] as u32).min(1023);
        v = (v | v << 16) & 0x030000ff;
        v = (v | v << 8) & 0x0300f00f;
        v = (v | v << 4) & 0x030c30c3;
        v = (v | v << 2) & 0x09249249;
        code | v << axis
    })
}
fn bounds(points: impl Iterator<Item = Vec3>) -> (Vec3, Vec3) {
    // A NaN operand on the left is dropped.
    points.fold((Vec3::INFINITY, Vec3::NEG_INFINITY), |(lo, hi), p| {
        (p.min(lo), p.max(hi))
    })
}
fn order(centers: &[Vec3]) -> Vec<u32> {
    let (lo, hi) = bounds(centers.iter().copied());
    let mut keys: Vec<_> = (0u32..)
        .zip(centers)
        .map(|(i, &p)| (morton(p, lo, hi), i))
        .collect();
    keys.sort_unstable();
    keys.into_iter().map(|(_, i)| i).collect()
}

pub type Triangle = [Vec3; 3];

/// Neighbouring triangles close together. Any order draws the same shadow, so
/// a pose keeps the order of the mesh it moves.
pub fn triangle_order(triangles: impl Iterator<Item = Triangle>) -> Vec<u32> {
    let centers: Vec<_> = triangles.map(|t| t.iter().map(|&p| p / 3.).sum()).collect();
    order(&centers)
}

pub struct Caster<'a> {
    /// In `triangle_order`.
    pub triangles: &'a [Triangle],
    /// Places casters of one scene next to their neighbours.
    pub center: Vec3,
    /// To the eye, whose units the shader takes times `scale`.
    pub transform: Mat4,
    pub scale: f32,
}

/// Elements of the tree over casters of these triangle counts.
pub fn count(triangles: impl Iterator<Item = usize>) -> usize {
    let nodes = triangles
        .filter(|&n| n > 0)
        .map(|n| n + 2 * n.div_ceil(LEAF));
    nodes.sum::<usize>().saturating_sub(1)
}

/// Write the tree over `nodes`, whose storage a host keeps between eyes.
pub fn build(mut casters: Vec<Caster>, mut nodes: Vec<[f32; 4]>) -> Vec<[f32; 4]> {
    casters.retain(|c| !c.triangles.is_empty());
    let centers: Vec<_> = casters.iter().map(|c| c.center).collect();
    let order = order(&centers);
    nodes.clear();
    nodes.reserve_exact(WORDS * count(casters.iter().map(|c| c.triangles.len())));
    let mut tree = Tree { nodes, casters };
    if !order.is_empty() {
        tree.casters(&order);
    }
    tree.nodes
}
struct Tree<'a> {
    nodes: Vec<[f32; 4]>,
    casters: Vec<Caster<'a>>,
}
type Bounds = (Vec3, Vec3);
fn union(a: Bounds, b: Bounds) -> Bounds {
    (a.0.min(b.0), a.1.max(b.1))
}
impl Tree<'_> {
    fn node(&mut self, content: impl FnOnce(&mut Self) -> Bounds) -> Bounds {
        let at = self.nodes.len();
        self.nodes.extend([[0.; 4]; WORDS]);
        let (lo, hi) = content(self);
        // Rays within the rounding of a face still enter.
        // A box without points stays inside out.
        let far = lo.abs().max(hi.abs()).max_element();
        let pad = (1. + far).min(1e30) * 2f32.powi(-18);
        let skip = (self.nodes.len() / WORDS) as u32;
        self.nodes[at] = (lo - pad).extend(f32::from_bits(skip)).to_array();
        self.nodes[at + 1] = (hi + pad).extend(0.).to_array();
        (lo, hi)
    }
    fn casters(&mut self, order: &[u32]) -> Bounds {
        if let &[i] = order {
            return self.triangles(i as usize, 0, self.casters[i as usize].triangles.len());
        }
        let (a, b) = order.split_at(order.len() / 2);
        self.node(|t| union(t.casters(a), t.casters(b)))
    }
    fn triangles(&mut self, caster: usize, from: usize, to: usize) -> Bounds {
        self.node(|t| {
            if to - from > LEAF {
                let half = from + (to - from).div_ceil(LEAF).div_ceil(2) * LEAF;
                return union(
                    t.triangles(caster, from, half),
                    t.triangles(caster, half, to),
                );
            }
            let c = &t.casters[caster];
            let start = t.nodes.len();
            let corners = c.triangles[from..to].as_flattened().iter();
            t.nodes.extend(corners.map(|&p| {
                let p = c.transform.transform_point3(p) * c.scale;
                p.extend(0.).to_array()
            }));
            bounds(t.nodes[start..].iter().map(|p| Vec3::from_slice(p)))
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // The shader's triangle test, over the whole list or through the boxes.
    fn occluded(
        nodes: &[[f32; 4]],
        origin: Vec3,
        dir: Vec3,
        limit: f32,
        boxes: bool,
    ) -> (bool, u32) {
        let inverse = Vec3::from_array(
            dir.to_array()
                .map(|d| if d.abs() < 1e-20 { 1e20 } else { 1. / d }),
        );
        let (mut i, mut tests) = (0, 0);
        while i < nodes.len() / WORDS {
            let [a, b, c] = std::array::from_fn(|k| Vec3::from_slice(&nodes[i * WORDS + k]));
            let skip = nodes[i * WORDS][3].to_bits() as usize;
            i += 1;
            if skip != 0 {
                assert!(skip > i);
                let (t0, t1) = ((a - origin) * inverse, (b - origin) * inverse);
                let near = t0.min(t1).max_element();
                let far = t0.max(t1).min_element();
                if boxes && !(near <= far && far >= 0. && near <= limit) {
                    i = skip;
                }
                continue;
            }
            tests += 1;
            let (e1, e2) = (b - a, c - a);
            let p = dir.cross(e2);
            let det = e1.dot(p);
            if det.abs() <= 2f32.powi(-50) * e1.abs().dot(p.abs()) {
                continue;
            }
            let tv = origin - a;
            let q = tv.cross(e1);
            let (u, v, t) = (tv.dot(p) / det, dir.dot(q) / det, e2.dot(q) / det);
            if u >= 0. && v >= 0. && u + v <= 1. && t > 1e-5 && t < limit {
                return (true, tests);
            }
        }
        (false, tests)
    }

    #[test]
    fn tree_keeps_every_hit() {
        let mut state = 1u32;
        let mut random = move || {
            state = state.wrapping_mul(1664525).wrapping_add(1013904223);
            (state >> 8) as f32 / (1 << 24) as f32
        };
        let mut point =
            move |size: f32| Vec3::from_array(std::array::from_fn(|_| (random() - 0.5) * size));
        // Meshes of 0 to 40 triangles, one flat, and two with corners that are not numbers.
        let meshes: Vec<Vec<[Vec3; 3]>> = (0..41)
            .map(|n| {
                let at = point(1.);
                let corner = |p: Vec3| if n == 7 { Vec3::new(p.x, 0.25, p.z) } else { p };
                let mut mesh: Vec<_> = (0..n)
                    .map(|_| std::array::from_fn(|_| corner(at + point(0.3))))
                    .collect();
                match n {
                    2 => mesh = vec![[Vec3::NAN; 3]; 2],
                    9 => mesh[4][1].y = f32::NAN,
                    _ => {}
                }
                mesh
            })
            .collect();
        let ordered: Vec<_> = meshes
            .iter()
            .map(|m| {
                let order = triangle_order(m.iter().copied());
                let mut sorted = order.clone();
                sorted.sort_unstable();
                assert!(sorted.into_iter().eq(0..m.len() as u32));
                order.iter().map(|&i| m[i as usize]).collect::<Vec<_>>()
            })
            .collect();
        let casters = ordered.iter().map(|triangles| Caster {
            center: triangles.first().map_or(Vec3::ZERO, |t| t[0]),
            triangles,
            transform: Mat4::IDENTITY,
            scale: 1.,
        });
        let nodes = build(casters.collect(), Vec::new());
        assert_eq!(nodes.len(), WORDS * count(meshes.iter().map(Vec::len)));
        assert_eq!(nodes[0][3].to_bits() as usize * WORDS, nodes.len());
        let (mut hits, mut walked, mut listed) = (0, 0, 0);
        for k in 0..20_000 {
            let origin = point(1.5);
            let dir = match k % 4 {
                0 => Vec3::AXES[k / 4 % 3], // zero components
                _ => point(1.).normalize(),
            };
            let limit = if k % 2 == 0 { f32::INFINITY } else { 0.5 };
            let (hit, tests) = occluded(&nodes, origin, dir, limit, true);
            let (expected, all) = occluded(&nodes, origin, dir, limit, false);
            assert_eq!(hit, expected, "{origin} {dir}");
            hits += hit as u32;
            (walked, listed) = (walked + tests, listed + all);
        }
        assert!((2_000..18_000).contains(&hits), "{hits}");
        assert!(walked * 10 < listed, "{walked} of {listed}");
        assert!(build(Vec::new(), Vec::new()).is_empty() && count([0, 0].into_iter()) == 0);
    }
}
