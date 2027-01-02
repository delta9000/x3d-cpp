// Volume styles are stored in feed order. A composed program expands to a
// flat sequence of operations with matching enter/leave pairs for blends.
use crate::{camera::*, feed::*, ffi::*, gpu::*, images::*};
use anyhow::{Result, ensure};
use glam::Vec3;
use std::collections::HashMap;
use wgpu::{BindingResource, Buffer, RenderPass, TextureView};

pub struct Volume {
    pub dims: [f32; 3],
    frame: [f32; 80],
    atlas: Option<TextureView>,
    tables: Vec<Buffer>,
}
fn surfaces(values: &[f32], contour: f32, styles: usize) -> Vec<[f32; 2]> {
    let mut ids = HashMap::new();
    let mut sorted = Vec::new();
    if values.len() == 1 && contour != 0. {
        let base = values[0] as f64;
        let step = (contour as f64).abs();
        let low = (-base / step).ceil();
        let high = ((1. - base) / step).floor();
        if base.is_finite() && step.is_finite() && high >= low && high - low < 256. {
            for i in 0..=(high - low) as usize {
                let v = (base + (low + i as f64) * step) as f32;
                if (0.0..=1.0).contains(&v) {
                    sorted.push(v);
                }
            }
        } else if (0.0..=1.0).contains(&base) {
            sorted.push(base as f32);
        }
        if base > 1. {
            sorted.push(base as f32);
        }
        ids.insert(values[0].to_bits(), 0);
        for &v in &sorted {
            let next = ids.len();
            ids.entry(v.to_bits()).or_insert(next);
        }
    } else {
        for (i, &v) in values.iter().enumerate() {
            ids.entry(v.to_bits()).or_insert(i);
        }
        sorted.extend(values);
        sorted.sort_by(f32::total_cmp);
    }
    sorted
        .into_iter()
        .map(|v| [v, (ids[&v.to_bits()] as i64).min(styles as i64 - 1) as f32])
        .collect()
}
fn emit(
    i: usize,
    styles: &[x3d_volume_style_data],
    images: &[Option<Image>],
    ops: &mut Vec<[i32; 4]>,
    own: &mut bool,
    depth: usize,
) -> Result<i32> {
    ensure!(
        depth <= 128 && ops.len() <= styles.len() * 3,
        "invalid volume style tree"
    );
    let Some(s) = styles.get(i).filter(|s| s.enabled != 0) else {
        return Ok(-1);
    };
    let mut density = -1;
    match s.kind {
        X3D_VOLUME_STYLE_COMPOSED => {
            for j in s.first_child..s.first_child + s.child_count {
                let child = emit(j, styles, images, ops, own, depth + 1)?;
                if density < 0 {
                    density = child;
                }
            }
        }
        X3D_VOLUME_STYLE_BLENDED => {
            if images.get(s.voxels as usize).is_none_or(Option::is_none) {
                return Ok(-1);
            }
            // The second volume's style: none, on or disabled.
            let style = match styles.get(s.first_child).filter(|_| s.child_count > 0) {
                None => 0,
                Some(child) if child.enabled != 0 => 1,
                Some(_) => 2,
            };
            if *own {
                ops.push([0, styles.len() as _, 0, 0]);
            }
            ops.push([1, i as _, s.voxels, style]);
            if style == 1 {
                emit(s.first_child, styles, images, ops, &mut true, depth + 1)?;
            }
            *own = false;
            ops.push([2, i as _, 0, 0]);
        }
        X3D_VOLUME_STYLE_PROJECTION => {}
        _ => {
            ops.push([0, i as _, 0, 0]);
            *own = false;
            if s.kind == X3D_VOLUME_STYLE_OPACITY_MAP {
                density = i as i32;
            }
        }
    }
    Ok(density)
}
/// The record after the last style: the default OpacityMapVolumeStyle, with
/// neither normals nor a transfer function.
fn default_map() -> [f32; 60] {
    let mut f = [0.; 60];
    put(
        &mut f,
        0,
        &[X3D_VOLUME_STYLE_OPACITY_MAP as _, 1., -1., -1.],
    );
    f
}
fn record(s: &x3d_volume_style_data) -> [f32; 60] {
    let mut f = [0.; 60];
    put(
        &mut f,
        0,
        &[
            s.kind as _,
            s.enabled as _,
            s.surface_normals as _,
            s.transfer_function as _,
            s.retained_opacity,
            s.boundary_opacity,
            s.opacity_factor,
            s.color_steps as _,
        ],
    );
    put(&mut f, 8, &s.orthogonal_color);
    put(&mut f, 12, &s.parallel_color);
    put(&mut f, 16, &s.edge_color);
    put(
        &mut f,
        20,
        &[
            s.gradient_threshold,
            s.projection_type as _,
            s.intensity_threshold,
            s.silhouette_boundary_opacity,
            s.silhouette_retained_opacity,
            s.silhouette_sharpness,
            s.lighting as _,
            s.shadows as _,
            s.has_material as _,
            s.ambient_intensity,
            s.shininess,
            s.transparency,
        ],
    );
    put(&mut f, 32, &s.diffuse);
    f[35] = s.voxels as _;
    put(&mut f, 36, &s.specular);
    f[39] = s.weight_constant1;
    put(&mut f, 40, &s.emissive);
    f[43] = s.weight_constant2;
    put(&mut f, 44, &s.cool_color);
    put(&mut f, 48, &s.warm_color);
    put(
        &mut f,
        52,
        &[
            s.weight_function1 as _,
            s.weight_function2 as _,
            s.weight_transfer_function1 as _,
            s.weight_transfer_function2 as _,
        ],
    );
    f
}
impl Volume {
    pub fn read(g: &Gpu, s: &Session, id: u32) -> Result<Self> {
        unsafe {
            let h = Owned(
                out(|p| x3d_session_item_volume(s.raw, id, p))?,
                x3d_volume_free,
            );
            let d = sized(|p, n| x3d_volume_view(h.0, p, n))?;
            let max = g.device.limits().max_storage_buffer_binding_size as usize;
            ensure!(
                d.texture_count <= max / 32
                    && d.total_style_count < max / 240
                    && d.surface_value_count <= max / 8,
                "volume tables exceed storage binding limit"
            );
            let mut styles = Vec::new();
            for i in 0..d.total_style_count {
                styles.push(sized(|p, n| x3d_volume_style_at(h.0, i, p, n))?);
            }
            let mut v = Self {
                dims: d.dimensions,
                atlas: None,
                tables: vec![],
                frame: [0.; 80],
            };
            if d.kind == X3D_VOLUME_KIND_DATA && styles.first().is_some_and(|s| s.enabled == 0) {
                return Ok(v);
            }
            let mut images = Vec::new();
            let mut tex = Vec::new();
            let mut count = 0usize;
            let mut layers = 0;
            for i in 0..d.texture_count {
                let t = sized(|p, n| x3d_volume_texture_at(h.0, i, p, n))?;
                let im = image(s, &t, g.device.limits().max_texture_dimension_2d);
                if let Some(im) = &im {
                    tex.push([im.w, im.h, im.d, count as _, im.components, 0, 0, 0]);
                    count += im.data.len() / 4;
                    layers += im.d;
                    ensure!(count <= 1 << 28, "volume atlas exceeds 1 GiB");
                } else {
                    tex.push([0; 8]);
                }
                images.push(im);
            }
            if images.get(d.voxels as usize).is_none_or(Option::is_none) {
                return Ok(v);
            }
            let limit = g.device.limits().max_texture_dimension_2d;
            let layers = layers
                .max((count as u32).div_ceil(limit * limit))
                .min(g.device.limits().max_texture_array_layers);
            let w = (count as f64 / layers as f64).sqrt().ceil() as u32;
            let height = (count as u32).div_ceil(w * layers);
            ensure!(
                w <= limit && height <= limit,
                "volume atlas exceeds device limits"
            );
            let atlas = texture(&g.device, [w, height, layers], COLOR, 1, 1);
            let mut page = vec![0u8; (w * height * 4) as usize];
            let (mut used, mut layer) = (0, 0);
            for im in images.iter().flatten() {
                let mut rest = &im.data[..];
                while !rest.is_empty() {
                    let n = rest.len().min(page.len() - used);
                    page[used..used + n].copy_from_slice(&rest[..n]);
                    used += n;
                    rest = &rest[n..];
                    if used == page.len() {
                        write(&g.queue, &atlas, [0, 0, layer], [w, height, 1], &page);
                        layer += 1;
                        used = 0;
                    }
                }
            }
            if used > 0 {
                write(&g.queue, &atlas, [0, 0, layer], [w, height, 1], &page);
            }
            v.atlas = Some(array_view(&atlas));
            let mut ops = Vec::new();
            let mut packed = Vec::new();
            for (i, st) in styles.iter().enumerate() {
                let mut words = record(st);
                if i < d.style_count {
                    let first = ops.len();
                    // 41.4.6 gives an iso-surface its opacity.
                    let mut own = d.kind != X3D_VOLUME_KIND_ISO_SURFACE;
                    let density = emit(i, &styles, &images, &mut ops, &mut own, 0)?;
                    uint(
                        &mut words,
                        56,
                        &[density as _, first as _, (ops.len() - first) as _],
                    );
                }
                packed.extend(words);
            }
            packed.extend(default_map());
            let values = surfaces(
                slice(&h, d.surface_values, d.surface_value_count),
                d.contour_step_size,
                d.style_count,
            );
            v.tables = vec![
                g.storage(&tex),
                g.storage(&packed),
                g.storage(&ops),
                g.storage(&values),
            ];
            put(&mut v.frame, 52, &v.dims);
            v.frame[55] = d.kind as _;
            put(
                &mut v.frame,
                56,
                &[d.voxels as _, d.gradients as _, d.segment_identifiers as _],
            );
            put(
                &mut v.frame,
                60,
                &[d.surface_tolerance, values.len() as _, d.style_count as _],
            );
            let mut disabled = [0; 8];
            for (i, &enabled) in slice(&h, d.segment_enabled, d.segment_enabled_count.min(256))
                .iter()
                .enumerate()
            {
                if enabled == 0 {
                    disabled[i / 32] |= 1 << (i % 32);
                }
            }
            uint(&mut v.frame, 64, &disabled);
            Ok(v)
        }
    }
    pub fn draw(
        &self,
        g: &Gpu,
        pass: &mut RenderPass,
        view: &crate::render::View,
        fog: [f32; 5],
        it: &Item,
        headlight: Option<x3d_light_data>,
        depth: &TextureView,
        previous: &TextureView,
    ) -> bool {
        let Some(atlas) = &self.atlas else {
            return false;
        };
        let r = view.region.flip(view.height);
        let camera = view.camera;
        let inv = inverse(it.model);
        let mut lights: Vec<_> = it
            .lights
            .iter()
            .map(|&i| view.scene.lights.list[i as usize])
            .collect();
        if let Some(mut head) = headlight {
            // Volume lights are packed in world space.
            head.direction = dir(inverse(camera.view), head.direction.into()).to_array();
            head.radius = 100.;
            head.beam_width = std::f32::consts::FRAC_PI_2;
            head.cut_off_angle = std::f32::consts::FRAC_PI_4;
            lights.push(head);
        }
        let mut f = self.frame.to_vec();
        put(
            &mut f,
            0,
            &inverse(mul(camera.projection(r), camera.view)).to_cols_array(),
        );
        put(&mut f, 16, &inv.to_cols_array());
        put(&mut f, 32, &it.model.to_cols_array());
        put(&mut f, 48, &[r.x as _, r.y as _, r.w as _, r.h as _]);
        f[59] = lights.len() as _;
        put(&mut f, 72, &fog[..4]);
        put(
            &mut f,
            76,
            &point(inverse(camera.view), Vec3::ZERO).to_array(),
        );
        f[79] = fog[4];
        let mut records = vec![0.; 40 * lights.len().max(1)];
        for (f, l) in records.chunks_exact_mut(40).zip(&lights) {
            put(
                f,
                0,
                &[
                    (l.type_ - 1) as _,
                    l.intensity,
                    l.ambient_intensity,
                    l.radius,
                ],
            );
            put(f, 4, &l.color);
            f[7] = l.beam_width;
            put(
                f,
                8,
                &dir(inv, -Vec3::from(l.direction))
                    .normalize_or_zero()
                    .to_array(),
            );
            f[11] = l.cut_off_angle;
            put(f, 12, &point(inv, l.location.into()).to_array());
            put(f, 16, &l.location);
            put(f, 20, &l.direction);
            put(f, 24, &l.attenuation);
            if l.type_ != X3D_LIGHT_DIRECTIONAL {
                put(f, 28, &l.world_to_falloff[..12]);
            }
        }
        let pipe = g.pipeline(Kind::Volume, view.samples);
        let frame = g.uniform(&f);
        let records = g.storage(&records);
        let mut entries = vec![
            frame.as_entire_binding(),
            BindingResource::TextureView(atlas),
            BindingResource::TextureView(depth),
        ];
        entries.extend(self.tables.iter().map(Buffer::as_entire_binding));
        entries.push(records.as_entire_binding());
        entries.push(BindingResource::TextureView(previous));
        let group = g.group(&pipe.get_bind_group_layout(0), &entries);
        pass.set_pipeline(&pipe);
        pass.set_bind_group(0, &group, &[]);
        pass.draw(0..3, 0..1);
        true
    }
}
