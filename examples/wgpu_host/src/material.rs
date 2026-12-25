use crate::{feed::*, ffi::*, gpu::*, images::*, mesh::Mesh, program::Author};
use anyhow::Result;
use std::{collections::HashMap, sync::Arc};
use wgpu::{BindGroup, BindingResource, Texture};
include!(concat!(env!("OUT_DIR"), "/modes.rs"));
pub type Captures = HashMap<u64, Texture>;
/// Targets whose image the runtime asked for and nobody has drawn yet.
pub type Requests = std::collections::HashSet<u64>;
#[derive(Default)]
pub struct Material {
    pub front: x3d_material_data,
    pub back: Option<x3d_material_data>,
    pub alpha: bool,
    pub(crate) classic: bool,
    /// An author's shader program, drawn in place of the material.
    pub(crate) program: Option<Box<Author>>,
    slots: [Option<Slot>; SLOTS],
    stages: u32,
}
struct Slot {
    texture: Option<Arc<Shared>>,
    target: u64,
    mip: bool,
    cube: bool,
    words: [f32; TEX_BYTES / 4],
}
fn mode(s: &str) -> u32 {
    if s.trim() == "SELECTARG1" {
        2
    } else {
        MODES.iter().position(|&v| v == s.trim()).unwrap_or(0) as u32
    }
}
pub fn wrap(t: &x3d_texture_data) -> [u32; 3] {
    std::array::from_fn(|i| match t.boundary_mode[i] {
        0 => {
            if [t.repeat_s, t.repeat_t, t.repeat_r][i] != 0 {
                1
            } else {
                3
            }
        }
        n => n,
    })
}
// Both magnification and minification reduce to at(0, 0, uv, false).
fn classic_texture(t: &x3d_texture_data, combine: [u32; 4]) -> bool {
    matches!(t.source, X3D_TEXTURE_SOURCE_URL | X3D_TEXTURE_SOURCE_PIXELS)
        && t.target == 0
        && t.texcoord_set == 0
        && t.has_tex_coord_gen == 0
        && t.anisotropic_degree <= 1.
        && matches!(t.mag_filter, X3D_MAG_DEFAULT | X3D_MAG_AVG_PIXEL)
        && matches!(t.min_filter, X3D_MIN_DEFAULT | X3D_MIN_AVG_PIXEL)
        && combine == [0; 4]
}

impl Material {
    /// Of a line that no light or fog reaches.
    pub(crate) fn white() -> Self {
        Self {
            front: x3d_material_data {
                model: X3D_MATERIAL_UNLIT,
                emissive: [1.; 3],
                filled: 1,
                ..Default::default()
            },
            classic: true,
            ..Default::default()
        }
    }
    /// While an image decodes, `previous` lends the one it takes the place of.
    pub fn read(
        g: &Gpu,
        s: &Session,
        id: u32,
        mesh: &Mesh,
        particles: bool,
        previous: Option<&Self>,
    ) -> Result<Self> {
        unsafe {
            let handle = Owned(
                out(|p| x3d_session_item_material(s.raw, id, p))?,
                x3d_material_free,
            );
            let m = handle.0;
            let front = sized(|p, n| x3d_material_view(m, p, n))?;
            let back = if (particles || (!mesh.solid && mesh.topology == X3D_TOPOLOGY_TRIANGLES))
                && front.has_back_material != 0
                && front.back_material_constraint_met != 0
            {
                let b = out(|p| x3d_material_back(m, p))?;
                Some(sized(|p, n| x3d_material_view(b, p, n))?)
            } else {
                None
            };
            let unlit =
                front.model == X3D_MATERIAL_UNLIT || (front.point_sprite != 0 && !mesh.normals);
            let physical = front.model == X3D_MATERIAL_PHYSICAL && !unlit;
            let mut mat = Self {
                front,
                back,
                slots: Default::default(),
                stages: 0,
                alpha: false,
                program: Author::read(g, s, id, &front)?.map(Box::new),
                classic: matches!(front.model, X3D_MATERIAL_PHONG | X3D_MATERIAL_UNLIT),
            };
            let limit = g.device.limits().max_texture_dimension_2d;
            for i in 0..front.texture_count {
                let mut t = sized(|p, n| x3d_material_texture_at(m, i, p, n))?;
                s.textures.get().filter(&mut t);
                let base = matches!(
                    t.slot,
                    X3D_TEXTURE_SLOT_DIFFUSE | X3D_TEXTURE_SLOT_BASE_COLOR
                ) || (unlit && t.slot == X3D_TEXTURE_SLOT_EMISSIVE);
                let k = if base {
                    if mat.stages >= 4 {
                        continue;
                    }
                    mat.stages += 1;
                    mat.stages as usize - 1
                } else {
                    match t.slot {
                        X3D_TEXTURE_SLOT_NORMAL => 4,
                        X3D_TEXTURE_SLOT_EMISSIVE => 5,
                        X3D_TEXTURE_SLOT_METALLIC_ROUGHNESS if physical => 6,
                        X3D_TEXTURE_SLOT_SPECULAR if !physical => 6,
                        X3D_TEXTURE_SLOT_OCCLUSION => 7,
                        X3D_TEXTURE_SLOT_AMBIENT => 8,
                        X3D_TEXTURE_SLOT_SHININESS => 9,
                        _ => continue,
                    }
                };
                if mat.slots[k].is_some() {
                    continue;
                }
                let cube = matches!(
                    t.source,
                    X3D_TEXTURE_SOURCE_CUBE | X3D_TEXTURE_SOURCE_GENERATED_CUBE
                );
                let volume = t.source == X3D_TEXTURE_SOURCE_3D;
                let mip = t.generate_mipmaps != 0
                    && matches!(t.min_filter, 3 | 4 | 6 | 7)
                    && !volume
                    && !cube;
                let mut slot = Slot {
                    target: t.target,
                    texture: None,
                    mip,
                    cube,
                    words: [0.; TEX_BYTES / 4],
                };
                let f = &mut slot.words;
                let [u, v, w] = wrap(&t);
                uint(f, 4, &[u, v, t.mag_filter, t.min_filter]);
                put(f, 8, &t.border_color);
                let modes = string(t.multi_mode);
                let (mr, ma) = modes.split_once(',').unwrap_or((&modes, &modes));
                let src = match string(t.multi_source).as_str() {
                    "DIFFUSE" => 1,
                    "SPECULAR" => 2,
                    "FACTOR" => 3,
                    _ => 0,
                };
                let fun = match string(t.multi_function).as_str() {
                    "COMPLEMENT" => 1,
                    "ALPHAREPLICATE" => 2,
                    _ => 0,
                };
                let generator = if t.has_tex_coord_gen != 0 {
                    t.tex_coord_gen_mode.max(1)
                } else {
                    0
                };
                let combine = [mode(mr), mode(ma), src, fun];
                uint(
                    f,
                    12,
                    &[
                        t.texcoord_set,
                        0,
                        combine[0],
                        combine[1],
                        src,
                        fun,
                        generator,
                        if cube {
                            1
                        } else if volume {
                            2
                        } else {
                            0
                        },
                    ],
                );
                f[13] = t.anisotropic_degree.max(1.);
                put(f, 20, &t.multi_color);
                f[23] = t.multi_alpha;
                let params = slice(
                    &handle,
                    t.tex_coord_gen_parameter,
                    t.tex_coord_gen_parameter_count,
                );
                let count = match generator {
                    8 | 9 => {
                        f[24..27].fill(1.);
                        6
                    }
                    10 | 11 => {
                        f[24] = 1.;
                        4
                    }
                    _ => 0,
                };
                put(f, 24, &params[..params.len().min(count)]);
                for r in 0..3 {
                    let row = [0, 3, 6].map(|c| t.generated_transform[c + r]);
                    put(f, 32 + r * 4, &row);
                }
                put(f, 44, &t.texture3d_matrix);
                uint(f, 84, &[(physical && (k < 4 || k == 5)) as u32]);
                let stage = |j| {
                    sized(|p, n| x3d_material_texture_stage_at(m, i, j, p, n))
                        .ok()
                        .and_then(|x| image(s, &x, limit))
                };
                let composed_cube = cube && t.stage_count > 0 && t.rgba.is_null();
                let composed_volume = volume && t.rgba.is_null() && t.stage_count > 0;
                // The session scopes URLs to its content root.
                let mut key = (s.raw as usize).to_le_bytes().to_vec();
                key.extend([mip, volume, cube].map(u8::from));
                identify(s, &mut key, &t);
                if composed_cube || composed_volume {
                    for j in 0..t.stage_count {
                        if let Ok(x) = sized(|p, n| x3d_material_texture_stage_at(m, i, j, p, n)) {
                            identify(s, &mut key, &x);
                        } else {
                            key.push(0);
                        }
                    }
                }
                let waits = s.decoder.waits();
                slot.texture = g.images.get(s, key, || {
                    if composed_cube {
                        let faces = FACES.map(stage);
                        if faces.iter().all(Option::is_none) {
                            return Ok(None);
                        }
                        let (texture, rects) = atlas(g, &faces)?;
                        return Ok(Some(Shared {
                            texture,
                            alpha: false,
                            channel: false,
                            size: [0; 3],
                            rects,
                        }));
                    }
                    let im = if composed_volume {
                        stacked(&(0..t.stage_count).map(stage).collect::<Vec<_>>(), limit)
                    } else {
                        image_or_wait(s, &t, limit)
                    };
                    let Some(im) = im.filter(|im| !cube || im.d == 6) else {
                        return Ok(None);
                    };
                    let size = [im.w, im.h, im.d];
                    let texture = if volume {
                        let Some(slices) = slices_per_layer(size, &g.device.limits()) else {
                            return Ok(None);
                        };
                        upload_volume(g, &im, slices)
                    } else {
                        upload(g, &im, mip)?
                    };
                    Ok(Some(Shared {
                        texture,
                        alpha: im.alpha,
                        channel: im.channel,
                        size,
                        rects: Vec::new(),
                    }))
                })?;
                if slot.texture.is_none()
                    && s.decoder.waits() > waits
                    && let Some(old) = previous.and_then(|m| m.slots[k].as_ref())
                    && old.words[19].to_bits() == f[19].to_bits()
                    && old.target == 0
                {
                    slot.texture = old.texture.clone();
                }
                if let Some(im) = &slot.texture {
                    put(f, 60, im.rects.as_flattened());
                    if base && !cube && !volume {
                        // The alpha channel is enough for a MultiTexture stage,
                        // whose mode can lower it, and for a translucent border.
                        let channel = im.channel
                            && (!modes.is_empty()
                                || (t.border_color[3] < 1.
                                    && [u, v].contains(&X3D_BOUNDARY_CLAMP_TO_BOUNDARY)));
                        mat.alpha |= im.alpha || channel;
                    }
                    if volume {
                        let [width, height, depth] = im.size;
                        put(
                            f,
                            60,
                            &[
                                width as _,
                                height as _,
                                depth as _,
                                (im.texture.height() / height) as _,
                                u as _,
                                v as _,
                                w as _,
                                matches!(t.mag_filter, 3 | 4) as u8 as f32,
                            ],
                        );
                    }
                }
                mat.classic &= k == 0 && slot.texture.is_some() && classic_texture(&t, combine);
                mat.slots[k] = Some(slot);
            }
            Ok(mat)
        }
    }
    // Live drawing interpolates in hardware. Image cube directions and
    // back or hatched faces keep the exact capture reconstruction.
    pub fn live(&self) -> bool {
        self.back.is_none()
            && self.front.hatched == 0
            && !self.slots.iter().flatten().any(|s| {
                let layered = |t: &Arc<Shared>| t.texture.depth_or_array_layers() == 6;
                s.cube && s.texture.as_ref().is_some_and(layered)
            })
    }
    /// Samples a RenderedTexture or generated cube map.
    pub fn captured(&self) -> bool {
        self.slots.iter().flatten().any(|s| s.target != 0)
    }
    /// The shared images, held while a material is replaced.
    pub(crate) fn images(&self) -> impl Iterator<Item = Arc<Shared>> + '_ {
        self.slots
            .iter()
            .flatten()
            .filter_map(|s| s.texture.clone())
            .chain(self.program.iter().flat_map(|p| p.images()))
    }
    pub fn textured(&self) -> bool {
        self.slots.iter().any(Option::is_some)
    }
    pub fn uses_mips(&self, target: u64) -> bool {
        self.slots
            .iter()
            .flatten()
            .any(|s| s.target == target && s.mip)
            || self.program.as_ref().is_some_and(|p| p.uses_mips(target))
    }
    pub fn blended(&self, mesh: &Mesh) -> bool {
        self.front.alpha_mode == X3D_ALPHA_BLEND
            || (self.front.alpha_mode == X3D_ALPHA_AUTO
                && (self.front.transparency > 0. || mesh.colors == 2 || self.alpha))
    }
    pub fn group(&self, g: &Gpu, images: &Captures) -> BindGroup {
        let mut data = [0.; TEXS_BYTES / 4];
        let mut views = Vec::new();
        for (k, slot) in self.slots.iter().enumerate() {
            let mut texture = &g.white;
            if let Some(s) = slot {
                let o = k * TEX_BYTES / 4;
                put(&mut data, o, &s.words);
                let target = images.get(&s.target);
                let bound = target.or(s.texture.as_ref().map(|t| &*t.texture));
                texture = bound.unwrap_or(&g.white);
                put(&mut data, o, &[texture.width() as _, texture.height() as _]);
                uint(
                    &mut data,
                    o + 2,
                    &[
                        if s.mip { texture.mip_level_count() } else { 1 },
                        bound.is_some() as u32,
                    ],
                );
                if s.cube && texture.depth_or_array_layers() == 6 {
                    for j in 0..6 {
                        put(
                            &mut data,
                            o + 60 + j * 4,
                            &[
                                0.,
                                texture.width() as _,
                                texture.height() as _,
                                (j + 1) as _,
                            ],
                        );
                    }
                }
            }
            views.push(array_view(texture));
        }
        uint(&mut data, SLOTS * TEX_BYTES / 4, &[self.stages]);
        let buffer = g.uniform(&data);
        let mut entries = vec![buffer.as_entire_binding()];
        entries.extend(views.iter().map(BindingResource::TextureView));
        g.group(&g.material, &entries)
    }
}

#[test]
fn classic_texture_requires_default_sampling() {
    let t = x3d_texture_data {
        source: X3D_TEXTURE_SOURCE_URL,
        mag_filter: X3D_MAG_DEFAULT,
        min_filter: X3D_MIN_DEFAULT,
        ..Default::default()
    };
    assert!(classic_texture(&t, [0; 4]));
    for i in 0..4 {
        let mut combine = [0; 4];
        combine[i] = 1;
        assert!(!classic_texture(&t, combine));
    }
    for other in [
        x3d_texture_data {
            source: X3D_TEXTURE_SOURCE_CUBE,
            ..t
        },
        x3d_texture_data { target: 1, ..t },
        x3d_texture_data {
            texcoord_set: 1,
            ..t
        },
        x3d_texture_data {
            has_tex_coord_gen: 1,
            ..t
        },
        x3d_texture_data {
            anisotropic_degree: 2.,
            ..t
        },
        x3d_texture_data {
            mag_filter: X3D_MAG_NEAREST_PIXEL,
            ..t
        },
        x3d_texture_data {
            min_filter: X3D_MIN_AVG_PIXEL_AVG_MIPMAP,
            ..t
        },
    ] {
        assert!(!classic_texture(&other, [0; 4]));
    }
}
