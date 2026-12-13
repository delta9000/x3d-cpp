use crate::{feed::Item, ffi::x3d_camera_data};
use glam::{DMat4, DVec3, Mat4, Vec3};
use wgpu::RenderPass;

#[derive(Clone, Copy, PartialEq, Eq, Hash)]
pub struct Rect {
    pub x: u32,
    pub y: u32,
    pub w: u32,
    pub h: u32,
}
impl Rect {
    pub fn full(w: u32, h: u32) -> Self {
        Self { x: 0, y: 0, w, h }
    }
    pub fn region(self, f: [f32; 4], round: bool) -> Self {
        let edge = |a: f32, n: u32| {
            ((a.clamp(0., 1.) as f64 * n as f64) + if round { 0.5 } else { 0. }) as u32
        };
        let (x, y) = (edge(f[0], self.w), edge(f[2], self.h));
        Self {
            x,
            y,
            w: edge(f[1], self.w).saturating_sub(x),
            h: edge(f[3], self.h).saturating_sub(y),
        }
    }
    pub fn intersect(self, b: Self) -> Self {
        let x = self.x.max(b.x);
        let y = self.y.max(b.y);
        Self {
            x,
            y,
            w: (self.x + self.w).min(b.x + b.w).saturating_sub(x),
            h: (self.y + self.h).min(b.y + b.h).saturating_sub(y),
        }
    }
    pub fn flip(self, height: u32) -> Self {
        Self {
            y: height - self.h - self.y,
            ..self
        }
    }
    pub fn valid(self) -> bool {
        self.w > 0 && self.h > 0
    }
    pub fn set(self, scissor: Self, pass: &mut RenderPass, height: u32) {
        let r = self.flip(height);
        let c = scissor.flip(height);
        pass.set_viewport(r.x as _, r.y as _, r.w as _, r.h as _, 0., 1.);
        pass.set_scissor_rect(c.x, c.y, c.w, c.h);
    }
}
pub fn cube_views(eye: Vec3) -> [Mat4; 6] {
    use glam::Vec3 as V;
    [
        (V::NEG_Z, V::Y),
        (V::Z, V::Y),
        (V::X, V::Y),
        (V::NEG_X, V::Y),
        (V::Y, V::Z),
        (V::NEG_Y, V::NEG_Z),
    ]
    .map(|(axis, up)| glam::camera::rh::view::look_to_mat4(eye, axis, up))
}
pub fn inverse(m: Mat4) -> Mat4 {
    m.as_dmat4().inverse().as_mat4()
}
pub fn mul(a: Mat4, b: Mat4) -> Mat4 {
    (a.as_dmat4() * b.as_dmat4()).as_mat4()
}
pub fn point(m: Mat4, p: Vec3) -> Vec3 {
    m.as_dmat4().transform_point3(p.as_dvec3()).as_vec3()
}
pub fn dir(m: Mat4, p: Vec3) -> Vec3 {
    m.as_dmat4().transform_vector3(p.as_dvec3()).as_vec3()
}

#[derive(Clone, Copy)]
pub struct Camera {
    pub view: Mat4,
    pub near: f64,
    pub far: f64,
    fov: f64,
    pub ortho: bool,
    extent: [f64; 4],
}
impl From<x3d_camera_data> for Camera {
    fn from(c: x3d_camera_data) -> Self {
        Self {
            view: Mat4::from_cols_array(&c.view),
            near: c.near_plane as _,
            far: c.far_plane as _,
            fov: c.field_of_view as _,
            ortho: c.ortho != 0,
            extent: c.ortho_extent.map(f64::from),
        }
    }
}
impl Camera {
    pub fn cube(self, view: Mat4) -> Self {
        Self {
            view,
            ortho: false,
            fov: std::f64::consts::FRAC_PI_2,
            ..self
        }
    }
    pub fn fit(&mut self, items: &[&Item], move_eye: bool) {
        let (mut lo, mut hi) = (DVec3::INFINITY, DVec3::NEG_INFINITY);
        for it in items {
            if it.lo.x > it.hi.x {
                continue;
            }
            for i in 0..8 {
                let p = DVec3::from_array(std::array::from_fn(|j| {
                    if i & (1 << j) == 0 {
                        it.lo[j] as _
                    } else {
                        it.hi[j] as _
                    }
                }));
                let p = it.model.as_dmat4().transform_point3(p);
                lo = lo.min(p);
                hi = hi.max(p);
            }
        }
        if lo.x > hi.x {
            return;
        }
        let center = (lo + hi) * 0.5;
        let diag = (hi - lo).length();
        if move_eye {
            if !(0.0 < self.fov && self.fov < std::f64::consts::PI) {
                self.fov = std::f64::consts::FRAC_PI_4;
            }
            let radius = if diag > 0. { diag * 0.5 } else { 1. };
            let mut eye = center
                + DVec3::new(0.45, 0.35, 1.).normalize()
                    * (radius / (self.fov.max(0.1) * 0.5).sin() * 1.25);
            for k in 0..3 {
                if eye[k] as f32 == center[k] as f32 {
                    eye[k] = center[k];
                }
            }
            if eye != center {
                self.view = glam::dcamera::rh::view::look_at_mat4(eye, center, DVec3::Y).as_mat4();
            }
        }
        if diag > 0. {
            self.near = (diag * 0.001).max(f32::MIN_POSITIVE as f64);
            self.far =
                (diag * 100.).max(self.view.as_dmat4().transform_point3(center).length() + diag);
        }
    }
    pub fn projection(self, r: Rect, splat_depth: bool) -> Mat4 {
        let aspect = r.w as f64 / r.h as f64;
        let n = if self.near > 0. { self.near } else { 0.1 };
        let f = if self.far > n { self.far } else { 1000. };
        let mut p = [0f64; 16];
        if self.ortho {
            let [l, b, right, t] = self.extent;
            let (mut hw, mut hh) = ((right - l) * 0.5, (t - b) * 0.5);
            if aspect > hw / hh {
                hw = hh * aspect;
            } else {
                hh = hw / aspect;
            }
            p[0] = 1. / hw;
            p[5] = 1. / hh;
            p[12] = -(l + right) * 0.5 / hw;
            p[13] = -(b + t) * 0.5 / hh;
            p[10] = 1. / (n - f);
            p[14] = n / (n - f);
            p[15] = 1.;
        } else {
            let fov = if self.fov > 0. {
                self.fov
            } else {
                std::f64::consts::FRAC_PI_4
            };
            let scale = 1. / (fov * 0.5).tan();
            p[0] = scale / aspect.max(1.);
            p[5] = scale * aspect.min(1.);
            p[10] = f / (n - f);
            p[11] = -1.;
            p[14] = n * f / (n - f);
        }
        if splat_depth {
            p[10] = if self.ortho { 2. } else { f + n } / (n - f);
            p[14] = if self.ortho { f + n } else { 2. * n * f } / (n - f);
        }
        DMat4::from_cols_array(&p).as_mat4()
    }
}
