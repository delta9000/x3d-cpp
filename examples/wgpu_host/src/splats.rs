use crate::{feed::*, ffi::*, gpu::*};
use anyhow::{Result, ensure};
use glam::{DMat3, DQuat, Mat4, Vec3};
use wgpu::{BindGroup, Buffer, BufferUsages as Usage, CommandEncoder, IndexFormat, RenderPass};

pub struct Splats {
    positions: Vec<[f32; 3]>,
    scales: Vec<[f32; 3]>,
    rotations: Vec<[f32; 4]>,
    alpha: Vec<f32>,
    sh: Vec<f32>,
    degree: i32,
    linear: u8,
}
impl Splats {
    pub fn read(s: &Session, id: u32, positions: &[[f32; 3]]) -> Result<Self> {
        unsafe {
            let h = Owned(
                out(|p| x3d_session_item_splats(s.raw, id, p))?,
                x3d_splats_free,
            );
            let d = out(|p| x3d_splats_view(h.0, p))?;
            let n = d.count;
            ensure!(
                n == positions.len() && n <= 1 << 24 && (0..=3).contains(&d.sh_degree),
                "invalid splat count or degree"
            );
            let scales = slice(&h, d.scales.cast(), n).to_vec();
            let rotations = slice(&h, d.rotations.cast(), n).to_vec();
            let alpha = slice(&h, d.opacities, n).to_vec();
            ensure!(
                scales.len() == n && rotations.len() == n && alpha.len() == n,
                "missing splat attributes"
            );
            let count = n * 3 * (d.sh_degree as usize + 1).pow(2);
            let mut sh = slice(&h, d.sh, count).to_vec();
            sh.resize(count, 0.);
            Ok(Self {
                positions: positions.to_vec(),
                scales,
                rotations,
                alpha,
                sh,
                degree: d.sh_degree,
                linear: d.linear_color,
            })
        }
    }
}
pub struct Batch {
    group: BindGroup,
    indices: Buffer,
    count: u32,
}
impl Batch {
    pub fn new(
        g: &Gpu,
        enc: &mut CommandEncoder,
        items: &[(&Item, &Splats)],
        view: Mat4,
    ) -> Result<Option<Self>> {
        let n = items.iter().map(|(_, s)| s.positions.len()).sum::<usize>();
        if n == 0 {
            return Ok(None);
        }
        let limit = g.device.limits().max_storage_buffer_binding_size as usize;
        ensure!(
            n <= limit / 32
                && items.len() <= limit / 48
                && items.iter().map(|(_, s)| s.sh.len()).sum::<usize>() <= limit / 4,
            "splat attributes exceed storage limit"
        );
        let mut centers = Vec::new();
        let mut shapes = Vec::new();
        let mut placements = Vec::new();
        let mut sh = Vec::new();
        for (j, (it, s)) in items.iter().enumerate() {
            let m = DMat3::from_mat4(it.model.as_dmat4());
            for col in 0..3 {
                placements.extend(m.col(col).normalize_or_zero().as_vec3().to_array());
                placements.push([s.degree as f32, s.linear as f32, 0.][col]);
            }
            for (i, &pos) in s.positions.iter().enumerate() {
                let a = Vec3::from(s.scales[i]);
                let pitch = a.min_element();
                let smooth = (a * a + Vec3::splat(0.2 * pitch * pitch)).map(f32::sqrt);
                let ratio = a / smooth;
                let comp = if pitch > 0. {
                    ratio.x * ratio.y * ratio.z
                } else {
                    1.
                };
                centers.push(
                    it.model
                        .transform_point3(pos.into())
                        .extend(s.alpha[i] * comp)
                        .to_array(),
                );
                let rot = DQuat::from_array(s.rotations[i].map(f64::from));
                let mr = m * DMat3::from_quat(rot) * DMat3::from_diagonal(smooth.as_dvec3());
                let c = (mr * mr.transpose()).as_mat3();
                let offset = sh.len() + i * 3 * (s.degree as usize + 1).pow(2);
                shapes.push([
                    c.x_axis.x,
                    c.x_axis.y,
                    c.x_axis.z,
                    c.y_axis.y,
                    c.y_axis.z,
                    c.z_axis.z,
                    f32::from_bits(j as _),
                    f32::from_bits(offset as _),
                ]);
            }
            sh.extend_from_slice(&s.sh);
        }
        let centers = g.storage(&centers);
        let order = sort(g, enc, &centers, n as u32, eye(view))?;
        let group = g.group(
            &g.splats,
            &[
                order.as_entire_binding(),
                centers.as_entire_binding(),
                g.storage(&shapes).as_entire_binding(),
                g.storage(&placements).as_entire_binding(),
                g.storage(&sh).as_entire_binding(),
            ],
        );
        let indices: Vec<_> = (0..SPLAT_BATCH as u16)
            .flat_map(|i| [0, 1, 2, 2, 1, 3].map(|j| 4 * i + j))
            .collect();
        Ok(Some(Self {
            group,
            indices: g.buffer(&indices, Usage::INDEX),
            count: n as u32,
        }))
    }
    pub fn draw(&self, g: &Gpu, pass: &mut RenderPass, frame: &BindGroup, samples: u32) {
        pass.set_pipeline(&g.pipeline(Kind::Splat, samples));
        pass.set_bind_group(0, frame, &[]);
        pass.set_bind_group(1, &self.group, &[]);
        pass.set_index_buffer(self.indices.slice(..), IndexFormat::Uint16);
        let batch = SPLAT_BATCH as u32;
        let n = self.count / batch;
        let tail = self.count % batch;
        if n > 0 {
            pass.draw_indexed(0..6 * batch, 0, 0..n);
        }
        if tail > 0 {
            pass.draw_indexed(0..6 * tail, 0, n..n + 1);
        }
    }
}
// Use the same affine cofactor order as the reference. Eye rounding
// determines which equal-distance splats need the tie pass.
fn eye(view: Mat4) -> [f32; 4] {
    let m = view.to_cols_array();
    let det = m[0] * (m[5] * m[10] - m[9] * m[6])
        + m[1] * (m[8] * m[6] - m[4] * m[10])
        + m[2] * (m[4] * m[9] - m[8] * m[5]);
    let mut out = [0.; 4];
    if det != 0. {
        for (i, x) in out[..3].iter_mut().enumerate() {
            let a = if i == 0 { 4 } else { 0 };
            let b = if i == 2 { 4 } else { 8 };
            let v = m[a] * m[b + 2] * m[13] - m[a] * m[b + 1] * m[14] + m[b] * m[a + 1] * m[14]
                - m[b] * m[a + 2] * m[13]
                - m[12] * m[a + 1] * m[b + 2]
                + m[12] * m[a + 2] * m[b + 1];
            *x = v * (if i == 1 { -1. } else { 1. } / det);
        }
    }
    out
}
fn sort(
    g: &Gpu,
    enc: &mut CommandEncoder,
    centers: &Buffer,
    n: u32,
    eye: [f32; 4],
) -> Result<Buffer> {
    ensure!(
        n.div_ceil(256) <= g.device.limits().max_compute_workgroups_per_dimension,
        "splat dispatch limit"
    );
    let tiles = n.div_ceil(128);
    let capacity = n.div_ceil(1024);
    let depth = 2 * n.ilog2();
    let leaves = n.min(1 + 2 * capacity * depth);
    let storage = |size: u32| {
        g.device.create_buffer(&wgpu::BufferDescriptor {
            label: None,
            size: size as _,
            usage: Usage::STORAGE,
            mapped_at_creation: false,
        })
    };
    let order = storage(n * 8);
    let tmp = storage(n * 8);
    let offsets = storage(tiles * 64);
    let scratch = storage(n * 8);
    let jobs = storage((1 + 2 * capacity + leaves) * 16);
    let dispatch = [0, 1].map(|_| {
        g.buffer(
            &vec![[0u32, 1, 1]; depth.max(1) as usize],
            Usage::INDIRECT | Usage::STORAGE,
        )
    });
    let camera = g.uniform(&eye);
    let group = |step, reverse, write: usize| {
        let params = g.buffer(&[step, tiles, capacity, depth], Usage::UNIFORM);
        let (a, b) = if reverse {
            (&tmp, &order)
        } else {
            (&order, &tmp)
        };
        g.group(
            &g.sort,
            &[
                &params,
                &camera,
                centers,
                a,
                b,
                &offsets,
                &scratch,
                &jobs,
                &dispatch[write],
            ]
            .map(Buffer::as_entire_binding),
        )
    };
    let mut pass = enc.begin_compute_pass(&Default::default());
    let run = |pass: &mut wgpu::ComputePass, entry, n| {
        pass.set_pipeline(&g.compute(entry));
        pass.dispatch_workgroups(n, 1, 1);
    };
    pass.set_bind_group(0, &group(0, false, 0), &[]);
    run(&mut pass, "keys", n.div_ceil(256));
    for i in 0..8 {
        pass.set_bind_group(0, &group(i, i % 2 != 0, 0), &[]);
        run(&mut pass, "histogram", tiles.div_ceil(64));
        run(&mut pass, "prefix", 1);
        run(&mut pass, "scatter", tiles.div_ceil(64));
    }
    if n > 16 {
        pass.set_bind_group(0, &group(0, false, 0), &[]);
        run(&mut pass, "ties", n.div_ceil(256));
        if n > 1024 {
            for i in 0..depth {
                let k = i as usize % 2;
                pass.set_bind_group(0, &group(i, false, 1 - k), &[]);
                pass.set_pipeline(&g.compute("partitionRange"));
                pass.dispatch_workgroups_indirect(&dispatch[k], 12 * i as u64);
            }
        }
        run(&mut pass, "finishTies", leaves.div_ceil(64));
    }
    Ok(order)
}
