use crate::cave::{Eye, Times, cpu};
use crate::{
    camera::*,
    feed::*,
    ffi::*,
    gpu::*,
    images::mipmaps,
    lighting::Illumination,
    material::*,
    mesh::{Mesh, Screen},
    program,
    splats::LodView,
};
use anyhow::{Context, Result, ensure};
use glam::{Mat4, Vec3};
use wgpu::{
    BindGroup, BindingResource::TextureView as Tex, BufferUsages, Color, CommandEncoder,
    RenderPassDescriptor, TextureView,
};

pub struct View<'a> {
    pub scene: &'a Scene,
    pub layer: &'a Layer,
    pub region: Rect,
    pub height: u32,
    pub camera: Camera,
    pub samples: u32,
    items: Vec<&'a Item>,
    bounds_items: Option<&'a [&'a Item]>,
    capture: bool,
    width: u32,
    // Draw over what is there: no depth clear and no background.
    overlay: bool,
}
pub struct Draw<'a> {
    pub it: &'a Item,
    pub mesh: &'a Mesh,
    pub mat: &'a Material,
    pub blend: bool,
    pub item: BindGroup,
    pub textures: BindGroup,
    pub(crate) slot: Option<u32>,
    pub(crate) viewport: Option<(Rect, Rect)>,
    pub(crate) author: Option<program::Prepared>,
}
fn pack_surface(f: &mut [f32], m: &x3d_material_data, physical: bool) {
    put(f, 0, if physical { &m.base_color } else { &m.diffuse });
    f[3] = 1. - m.transparency;
    put(f, 4, &m.emissive);
    if !physical {
        f[7] = m.ambient_intensity;
        put(f, 8, &m.specular);
    }
    put(
        f,
        11,
        &[
            m.shininess,
            m.metallic,
            m.roughness,
            m.normal_scale,
            m.occlusion_strength,
        ],
    );
}
/// First item word of the fog colour, mode and range.
pub(crate) const FOG_WORD: usize = 68;
/// The item words that hold the fog of the layer or of a LocalFog.
pub(crate) fn fog_words(scene: &Scene, layer: &Layer, it: &Item) -> [f32; 5] {
    let fog = scene
        .fogs
        .get(it.info.local_fog as usize)
        .unwrap_or(&layer.env.fog);
    let mut f = [0.; 5];
    if fog.visibility_range > 0. {
        f[..3].copy_from_slice(&fog.color);
        f[3] = if fog.fog_type == X3D_FOG_EXPONENTIAL {
            2.
        } else {
            1.
        };
        f[4] = fog.visibility_range;
    }
    f
}
pub fn item_data(
    scene: &Scene,
    layer: &Layer,
    height: u32,
    it: &Item,
    mesh: &Mesh,
    mat: &Material,
    blend: bool,
) -> [f32; ITEM_BYTES / 4] {
    let mut f = [0.; ITEM_BYTES / 4];
    let m = &mat.front;
    let unlit = m.model == X3D_MATERIAL_UNLIT;
    let phys = m.model == X3D_MATERIAL_PHYSICAL;
    let tris = mesh.topology == X3D_TOPOLOGY_TRIANGLES;
    put(&mut f, 0, &it.model.to_cols_array());
    put(&mut f, 16, &inverse(it.model).transpose().to_cols_array());
    pack_surface(&mut f[32..], m, phys);
    if let Some(back) = &mat.back {
        pack_surface(&mut f[48..], back, phys);
    }
    // Without normals the shader takes the triangle's own.
    let normals = mesh.normals && !(tris && scene.session.flat.get());
    let model = if unlit || (!tris && !mesh.normals) {
        1
    } else if phys {
        2
    } else {
        0
    };
    uint(
        &mut f,
        64,
        &[model, mesh.colors, it.light_start, normals as _],
    );
    put(&mut f, FOG_WORD, &fog_words(scene, layer, it));
    uint(
        &mut f,
        73,
        &[
            if tris {
                it.info.clip_plane_count.min(6)
            } else {
                0
            },
            if m.alpha_mode == X3D_ALPHA_MASK { 2 } else { 0 },
        ],
    );
    f[75] = m.alpha_cutoff;
    uint(
        &mut f,
        76,
        &[
            match mesh.coords3 {
                0 if mat.front.volume_box_default != 0 => BOX_COORDS as u32,
                sets => sets,
            },
            it.projectors,
            mesh.glyph as _,
            mesh.indexed() as u32 | ((mesh.mapped() as u32) << 1),
        ],
    );
    put(&mut f, 80, &it.info.clip_planes);
    put(&mut f, 104, &m.hatch_color);
    uint(
        &mut f,
        107,
        &[
            m.hatch_style as _,
            (!tris || m.filled != 0) as _,
            (tris && m.hatched != 0) as _,
            (mat.back.is_some() && !mesh.solid) as _,
            height,
        ],
    );
    put(&mut f, 112, &m.point_attenuation);
    put(
        &mut f,
        115,
        &[
            if m.line_applied != 0 {
                m.linewidth_scale
            } else {
                1.
            },
            m.point_size_scale,
            m.point_size_min,
            m.point_size_max,
        ],
    );
    uint(
        &mut f,
        119,
        &[
            m.point_sprite as _,
            blend as _,
            it.env_range[0],
            it.env_range[1],
        ],
    );
    f
}

impl View<'_> {
    fn draw(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        images: &Captures,
        illum: &Illumination,
        (color_view, depth_view): (&TextureView, &TextureView),
        clear: Option<Color>,
        mut times: Option<&mut Times>,
    ) -> Result<()> {
        let start = times.as_ref().map(|t| (cpu(), t.visible));
        let mut visibility = std::collections::HashMap::new();
        let (mut draws, mut volumes, mut splats) = (Vec::new(), Vec::new(), Vec::new());
        let lights = &self.scene.lights;
        let view = self.camera.view;
        let inv = inverse(view);
        let headlight = self.layer.headlight(self.camera, lights.head, self.capture);
        // Shadow fitting and casting can depend on offscreen surfaces.
        let shadows_enabled = lights.casts_shadows();
        let full = Rect::full(self.width, self.height);
        let mut visible = |r: Rect, id: u32| -> Result<bool> {
            let masks = match visibility.entry((r.w, r.h)) {
                std::collections::hash_map::Entry::Occupied(entry) => entry.into_mut(),
                std::collections::hash_map::Entry::Vacant(entry) => {
                    let start = times.as_ref().map(|_| cpu());
                    let masks = entry.insert(self.scene.session.visibility(
                        &[self.camera.projection(r) * view],
                        r.w,
                        r.h,
                    )?);
                    if let Some(stats) = times.as_deref_mut() {
                        stats.visible += cpu() - start.unwrap();
                    }
                    masks
                }
            };
            Ok(seen(masks, id) != 0)
        };
        let mut particles = std::collections::HashMap::new();
        for &it in &self.items {
            if it.info.kind == X3D_ITEM_KIND_PARTICLES {
                particles.insert(it.id, Mesh::read(g, &self.scene.session, it.id, Some(inv))?);
            }
        }
        for &it in &self.items {
            match &it.content {
                Content::Splats(s) => splats.push((it, s)),
                Content::Volume(v) => volumes.push((it, v)),
                Content::Surface(surface) => {
                    let (base, mat) = surface.as_ref();
                    let mesh = particles.get(&it.id).unwrap_or(base);
                    if mesh.count() == 0
                        || ((it.info.kind == X3D_ITEM_KIND_PARTICLES
                            || mesh.topology != X3D_TOPOLOGY_TRIANGLES)
                            && !mesh.indexed())
                    {
                        continue;
                    }
                    let (r, clip) = if self.capture {
                        (self.region, self.region)
                    } else {
                        let r = full.region(it.info.viewport, false);
                        (r, r.intersect(full.region(it.info.clip, true)))
                    };
                    let viewport = (clip.valid() && visible(r, it.id)?).then_some((r, clip));
                    if viewport.is_none() && !shadows_enabled {
                        continue;
                    }
                    let blend = mat.blended(base);
                    let f = item_data(self.scene, self.layer, self.height, it, mesh, mat, blend);
                    let item = g.group(&g.item, &[g.uniform(&f).as_entire_binding()]);
                    let textures = mat.group(g, images);
                    let author = match (&mat.program, viewport) {
                        (Some(author), Some((rect, _))) => author.prepare(
                            g,
                            enc,
                            &self.scene.session,
                            it,
                            mesh,
                            images,
                            program::Pass {
                                layer: self.layer,
                                camera: self.camera,
                                rect,
                                height: self.height,
                                headlight: headlight.is_some(),
                                format: TARGET,
                                samples: self.samples,
                                blend,
                            },
                        )?,
                        _ => None,
                    };
                    draws.push(Draw {
                        it,
                        mesh,
                        mat,
                        blend,
                        item,
                        textures,
                        slot: None,
                        viewport,
                        author,
                    });
                }
            }
        }
        // One composite draw. Its tie order depends on the full input.
        let mut any_visible = false;
        for (it, _) in &splats {
            if visible(self.region, it.id)? {
                any_visible = true;
                break;
            }
        }
        if !any_visible {
            splats.clear();
        }
        if let Some(stats) = times.as_deref_mut() {
            let (begin, previous) = start.unwrap();
            stats.groups += cpu() - begin - (stats.visible - previous);
            stats.prepared += draws.len();
        }
        let z = |it: &Item, p| eye_depth(view, it.model, p);
        let sort_key = |d: &Draw| {
            if d.blend {
                z(
                    d.it,
                    if d.it.info.kind == X3D_ITEM_KIND_PARTICLES {
                        Vec3::ZERO
                    } else {
                        d.it.center
                    },
                )
            } else {
                f32::NEG_INFINITY
            }
        };
        draws.sort_by(|a, b| sort_key(a).total_cmp(&sort_key(b)));
        volumes.sort_by(|a, b| z(a.0, Vec3::ZERO).total_cmp(&z(b.0, Vec3::ZERO)));

        let splat_items = splats.len();
        let splats: Vec<_> = splats.iter().map(|(it, s)| (it.model, *s)).collect();
        let lod = self.scene.session.splat_lod.get().map(|lod| LodView {
            lod,
            view,
            projection: self.camera.projection(self.region),
            size: [self.region.w, self.region.h],
        });
        let splats = (g.splats.borrow_mut()).prepare(g, enc, &splats, view, lod)?;
        let mut casters = Vec::new();
        let scale = lights.projector_casters(
            g,
            Some(&self.scene.session),
            &self.items,
            self.bounds_items.unwrap_or(&self.items),
            view,
            &mut casters,
        )?;
        let casters = match scale {
            Some(_) => g.storage(&casters),
            None => g.empty.clone(),
        };
        let shadows = lights.shadows(
            g,
            enc,
            illum,
            view,
            headlight,
            &draws,
            self.camera.host_projection.map(|p| p * view),
            &self.scene.session,
        )?;
        let n = self.samples;
        let mut pass = enc.begin_render_pass(&RenderPassDescriptor {
            color_attachments: &[Some(color(color_view, clear))],
            depth_stencil_attachment: Some(depth(depth_view, clear.map(|_| 0.), false)),
            ..Default::default()
        });
        self.region.set(self.region, &mut pass, self.height);
        if !self.overlay {
            pass.set_pipeline(&g.pipeline(Kind::Clear, n));
            pass.draw(0..3, 0..1);
            let pipe = g.pipeline(Kind::Background, n);
            if let Some(data) =
                self.layer
                    .env
                    .background_data(self.camera, self.region, self.capture)
                && let Some(bg) = self.layer.env.background_group(
                    g,
                    &pipe.get_bind_group_layout(0),
                    &g.uniform(&data),
                )
            {
                pass.set_pipeline(&pipe);
                pass.set_bind_group(0, &bg, &[]);
                pass.draw(0..3, 0..1);
            }
        }
        let mut frames = std::collections::HashMap::new();
        let mut blended = false;
        let mut intermediate = None;
        let make_intermediate = || {
            level(
                &texture(&g.device, [self.width, self.height, 1], TARGET, n, 1),
                0,
                0,
            )
        };
        for d in draws {
            let it = d.it;
            let mesh = d.mesh;
            let m = d.mat.front;
            let Some((r, clip)) = d.viewport else {
                continue;
            };
            if let Some(stats) = times.as_deref_mut() {
                stats.drawn += 1;
                stats.calls += 1;
            }
            if d.blend && blended {
                // Each source-over operation reads the previous byte result.
                // Preserve each MSAA sample, including partially covered edges.
                drop(pass);
                let temp = intermediate.get_or_insert_with(make_intermediate);
                g.fullscreen(enc, Kind::Quantize, temp, &[Tex(color_view)]);
                g.fullscreen(enc, Kind::Quantize, color_view, &[Tex(temp)]);
                pass = enc.begin_render_pass(&RenderPassDescriptor {
                    color_attachments: &[Some(color(color_view, None))],
                    depth_stencil_attachment: Some(depth(depth_view, None, false)),
                    ..Default::default()
                });
            }
            // An author's colours are not rounded to bytes in the shader.
            blended |= d.blend || d.author.is_some();
            r.set(clip, &mut pass, self.height);
            if let Some(author) = &d.author {
                author.draw(g, &mut pass, mesh);
                continue;
            }
            let per_sample = mesh.topology == X3D_TOPOLOGY_TRIANGLES;
            let frame = frames.entry((r, per_sample)).or_insert_with(|| {
                let mut f = lights.camera(self.camera, r, headlight.is_some(), per_sample, scale);
                put(&mut f, SHADOW_OFF / 4, shadows.matrices.as_flattened());
                lights.frame(
                    g,
                    illum,
                    &g.uniform(&f),
                    &shadows.lights,
                    &shadows.depth,
                    &casters,
                )
            });
            let env = it.env_range[1] > 0;
            let shape = mesh.shape(g, &m);
            pass.set_pipeline(&g.pipeline(
                Kind::Surface {
                    retained: false,
                    shape,
                    polygons: mesh.polygons(g),
                    solid: per_sample && mesh.solid,
                    ccw: !per_sample || (mesh.ccw != (it.model.determinant() < 0.)),
                    blend: d.blend,
                    env,
                    wide: mesh.wide(),
                },
                n,
            ));
            pass.set_bind_group(0, &*frame, &[]);
            pass.set_bind_group(1, &d.item, &[]);
            pass.set_bind_group(2, &d.textures, &[]);
            let screen = Screen {
                clip: self.camera.projection(r) * self.camera.view * it.model,
                size: [r.w, r.h],
            };
            for (part, group) in mesh.parts.iter().zip(&mesh.primitives(g, &m, Some(screen))) {
                pass.set_bind_group(3, group, &[]);
                shape.draw(&mut pass, part, r, n);
            }
        }
        for (it, vol) in volumes {
            drop(pass);
            let temp = intermediate.get_or_insert_with(make_intermediate);
            g.fullscreen(enc, Kind::Quantize, temp, &[Tex(color_view)]);
            pass = enc.begin_render_pass(&RenderPassDescriptor {
                color_attachments: &[Some(color(color_view, None))],
                depth_stencil_attachment: Some(depth(depth_view, None, true)),
                ..Default::default()
            });
            self.region.set(self.region, &mut pass, self.height);
            let fog = fog_words(self.scene, self.layer, it);
            if vol.draw(g, &mut pass, self, fog, it, headlight, depth_view, temp)
                && let Some(stats) = times.as_deref_mut()
            {
                stats.drawn += 1;
                stats.calls += 1;
            }
        }
        drop(pass);
        if let Some(prepared) = splats {
            let frame = lights.camera(
                self.camera,
                self.region.flip(self.height),
                headlight.is_some(),
                false,
                None,
            );
            let mut splats = g.splats.borrow_mut();
            splats.composite(g, enc, prepared, frame, color_view, depth_view);
            if let Some(stats) = times {
                stats.drawn += splat_items;
                stats.calls += 1;
            }
        }
        Ok(())
    }
}
impl Scene {
    fn fit_depth(
        &self,
        g: &Gpu,
        camera: &mut Camera,
        items: &[&Item],
        depth_map: bool,
    ) -> Result<()> {
        if camera.host_projection.is_some() || camera.far_limited || !(camera.ortho || depth_map) {
            return Ok(());
        }
        let mut bounds = Vec::new();
        for it in items {
            bounds.push((it.model, it.lo, it.hi));
            if let Content::Surface(surface) = &it.content {
                let (lo, hi) = if it.info.kind == X3D_ITEM_KIND_PARTICLES {
                    Mesh::read(g, &self.session, it.id, Some(inverse(camera.view)))?.bounds
                } else {
                    surface.0.bounds
                };
                bounds.push((it.model, lo, hi));
            }
        }
        camera.fit_far(bounds);
        Ok(())
    }

    // The items to draw, in scene order. It decides coplanar surfaces and
    // blended surfaces at one distance.
    fn drawn(&self, keep: impl Fn(&Item) -> bool) -> Vec<&Item> {
        let mut items: Vec<_> = self.items.iter().filter(|it| keep(it)).collect();
        items.sort_by_key(|it| it.rank);
        items
    }

    // One layer as the surface shows it. The host camera replaces the
    // viewpoint of the active layer. None for an empty viewport.
    fn layer_view<'a>(
        &'a self,
        g: &Gpu,
        layer: &'a Layer,
        [w, h]: [u32; 2],
        samples: u32,
        host: Option<(Mat4, Mat4)>,
    ) -> Result<Option<View<'a>>> {
        let region = Rect::full(w, h).region(layer.data.viewport, false);
        if !region.valid() {
            return Ok(None);
        }
        let mut camera = Camera::from(layer.camera);
        let items =
            self.drawn(|it| it.info.render_target == 0 && it.info.layer == layer.data.ordinal);
        if let Some((view, projection)) = host.filter(|_| layer.data.active != 0) {
            camera.view = view;
            camera.host_projection = Some(projection);
            camera.ortho = projection.w_axis.w != 0.;
        } else if self.fit && self.layers.len() == 1 && layer.data.ordinal == 0 {
            let own: Vec<_> = items.iter().copied().filter(|it| it.id < BOXES).collect();
            camera.fit(&own);
        }
        self.fit_depth(g, &mut camera, &items, false)?;
        Ok(Some(View {
            scene: self,
            layer,
            region,
            width: w,
            height: h,
            camera,
            samples,
            items,
            bounds_items: None,
            capture: false,
            overlay: false,
        }))
    }

    /// The camera of a layer that is not active, which no host eye replaces.
    pub(crate) fn own_camera(&self, g: &Gpu, layer: &Layer, size: [u32; 2]) -> Result<Camera> {
        // Only a camera fitted to the items has to look at them.
        let camera = Camera::from(layer.camera);
        let fitted = self.fit && self.layers.len() == 1 && layer.data.ordinal == 0;
        let region = Rect::full(size[0], size[1]).region(layer.data.viewport, false);
        if !fitted && (camera.far_limited || !camera.ortho) && region.valid() {
            return Ok(camera);
        }
        let view = self.layer_view(g, layer, size, 1, None)?;
        Ok(view.context("the layer has an empty viewport")?.camera)
    }

    // Draw the RenderedTexture and generated cube targets into `images`, or
    // only those in `wanted`.
    // True when cube maps were drawn, which EnvironmentLights may sample.
    fn captures_into(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        images: &mut Captures,
        illum: &Illumination,
        layers: &[View],
        wanted: Option<&Requests>,
    ) -> Result<bool> {
        let wants = |target| wanted.is_none_or(|w| w.contains(&target));
        // RenderedTexture descriptors already arrive in dependency order.
        for t in self.rendered.iter().filter(|t| wants(t.target)) {
            let [width, height] = t.size;
            let mut camera = Camera::from(t.layer.camera);
            let items = self.drawn(|it| it.info.render_target == t.target);
            self.fit_depth(g, &mut camera, &items, t.channels == 0)?;
            let view = View {
                scene: self,
                layer: &t.layer,
                region: Rect::full(width, height),
                width,
                height,
                camera,
                samples: 1,
                items,
                bounds_items: None,
                capture: true,
                overlay: false,
            };
            let mip = self
                .items
                .iter()
                .any(|it| matches!(&it.content, Content::Surface(s) if s.1.uses_mips(t.target)));
            let levels = if mip {
                width.max(height).ilog2() + 1
            } else {
                1
            };
            let target = texture(&g.device, [width, height, 1], COLOR, 1, levels);
            view.capture(g, enc, images, illum, &level(&target, 0, 0), t.channels)?;
            mipmaps(g, enc, &target);
            images.insert(t.target, target);
        }
        // All generated cubes see the previous set of cube images.
        let mut cubes = Vec::new();
        for c in self.cubes.iter().filter(|c| wants(c.target)) {
            let Some(base) = layers
                .iter()
                .find(|l| self.lights.uses(c.target, l.layer.data.ordinal))
                .or_else(|| {
                    layers
                        .iter()
                        .find(|l| l.items.iter().any(|it| Some(&it.id) == c.users.first()))
                })
                .or_else(|| layers.first())
            else {
                continue;
            };
            let side = c.side;
            let target = texture(&g.device, [side, side, 6], COLOR, 1, 1);
            let mut view = View {
                scene: self,
                layer: base.layer,
                region: Rect::full(side, side),
                width: side,
                height: side,
                camera: base.camera,
                samples: 1,
                bounds_items: Some(&base.items),
                items: base
                    .items
                    .iter()
                    .copied()
                    .filter(|it| !c.users.contains(&it.id))
                    .collect(),
                capture: true,
                overlay: false,
            };
            for (i, m) in cube_views(c.origin).into_iter().enumerate() {
                view.camera = base.camera.cube(m);
                view.capture(g, enc, images, illum, &level(&target, i as _, 0), 3)?;
            }
            cubes.push((c.target, target));
        }
        let drawn = !cubes.is_empty();
        images.extend(cubes);
        Ok(drawn)
    }

    /// The RenderedTexture and cube passes in `wanted`, for retained drawing.
    /// True when cube maps were drawn.
    pub(crate) fn draw_captures(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        images: &mut Captures,
        illum: &Illumination,
        host: Option<(Mat4, Mat4)>,
        size: [u32; 2],
        wanted: &Requests,
    ) -> Result<bool> {
        let mut layers = Vec::new();
        for layer in &self.layers {
            layers.extend(self.layer_view(g, layer, size, 1, host)?);
        }
        self.captures_into(g, enc, images, illum, &layers, Some(wanted))
    }

    /// Finish a retained eye: the first layer's volumes and splats over its
    /// surfaces, then the later layers. `color` holds TARGET values.
    pub(crate) fn draw_over(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        images: &Captures,
        illum: &Illumination,
        host: Option<(Mat4, Mat4)>,
        targets: (&TextureView, &TextureView),
        times: &mut Times,
    ) -> Result<()> {
        let size = [targets.0.texture().width(), targets.0.texture().height()];
        let samples = targets.0.texture().sample_count();
        for (i, layer) in self.layers.iter().enumerate() {
            let Some(mut view) = self.layer_view(g, layer, size, samples, host)? else {
                continue;
            };
            if i == 0 {
                view.items
                    .retain(|it| !matches!(it.content, Content::Surface(_)));
                if view.items.is_empty() {
                    continue;
                }
                view.overlay = true;
            }
            view.draw(g, enc, images, illum, targets, None, Some(times))?;
        }
        Ok(())
    }

    pub fn pixels(
        &self,
        g: &Gpu,
        w: u32,
        h: u32,
        n: u32,
        host: Option<(Mat4, Mat4)>,
        images: &mut Captures,
        mut times: Option<&mut Times>,
    ) -> Result<Vec<u8>> {
        let output = texture(&g.device, [w, h, 1], COLOR, 1, 1);
        let depth = texture(&g.device, [w, h, 1], DEPTH, n, 1);
        let enc = self.record(
            g,
            n,
            host,
            images,
            times.as_deref_mut(),
            &level(&output, 0, 0),
            &level(&depth, 0, 0),
        )?;
        if let Some(stats) = times {
            Self::submit(g, enc, stats)?;
            return Ok(Vec::new());
        }
        Self::readback(g, enc, &output)
    }

    /// Full-renderer fallback for a host eye, with the depth texture's 1 or 4
    /// samples per pixel. May query the session. Volumes and splats also
    /// sample the supplied depth texture.
    pub fn draw_into(
        &self,
        g: &Gpu,
        eye: &Eye,
        images: &mut Captures,
        times: &mut Times,
        output: &TextureView,
        depth: &TextureView,
    ) -> Result<wgpu::SubmissionIndex> {
        let samples = depth.texture().sample_count();
        ensure!(matches!(samples, 1 | 4), "expected 1 or 4 samples");
        validate_targets(eye.size, output.texture().format(), output, samples, depth)?;
        ensure!(
            g.device.features().contains(Gpu::FEATURES),
            "full rendering needs blendable float targets"
        );
        let host = self.session.host_camera(eye);
        let enc = self.record(g, samples, host, images, Some(times), output, depth)?;
        Self::submit(g, enc, times)
    }

    fn submit(g: &Gpu, enc: CommandEncoder, times: &mut Times) -> Result<wgpu::SubmissionIndex> {
        let cmd = enc.finish();
        let start = cpu();
        let submission = g.queue.submit([cmd]);
        times.submit += cpu() - start;
        submission.context("submission did not start")
    }

    fn record(
        &self,
        g: &Gpu,
        n: u32,
        host: Option<(Mat4, Mat4)>,
        images: &mut Captures,
        mut times: Option<&mut Times>,
        output: &TextureView,
        depth_view: &TextureView,
    ) -> Result<CommandEncoder> {
        let (w, h) = (output.texture().width(), output.texture().height());
        let mut enc = g.device.create_command_encoder(&Default::default());
        let mut layers = Vec::new();
        for layer in &self.layers {
            layers.extend(self.layer_view(g, layer, [w, h], n, host)?);
        }
        let mut illum = self.lights.prepare(g, &mut enc, images)?;
        if self.captures_into(g, &mut enc, images, &illum, &layers, None)? {
            illum = self.lights.prepare(g, &mut enc, images)?;
        }
        let color_tex = texture(&g.device, [w, h, 1], TARGET, n, 1);
        let color_view = level(&color_tex, 0, 0);
        if layers.is_empty() {
            enc.begin_render_pass(&RenderPassDescriptor {
                color_attachments: &[Some(color(&color_view, Some(Color::BLACK)))],
                depth_stencil_attachment: Some(depth(depth_view, Some(0.), false)),
                ..Default::default()
            });
        }
        for (i, layer) in layers.iter().enumerate() {
            layer.draw(
                g,
                &mut enc,
                images,
                &illum,
                (&color_view, depth_view),
                (i == 0).then_some(Color::BLACK),
                times.as_deref_mut(),
            )?;
        }
        g.fullscreen(
            &mut enc,
            if n == 4 { Kind::Resolve } else { Kind::Encode },
            output,
            &[Tex(&color_view)],
        );
        Ok(enc)
    }
    pub fn readback(g: &Gpu, enc: CommandEncoder, resolved: &wgpu::Texture) -> Result<Vec<u8>> {
        let texels = Self::texels(g, enc, resolved)?;
        Ok(texels.iter().flat_map(|p| [p[0], p[1], p[2]]).collect())
    }
    // Rows from top to bottom, four bytes per texel.
    pub(crate) fn texels(
        g: &Gpu,
        mut enc: CommandEncoder,
        resolved: &wgpu::Texture,
    ) -> Result<Vec<[u8; 4]>> {
        let (w, h) = (resolved.width(), resolved.height());
        let row = (w * 4).next_multiple_of(wgpu::COPY_BYTES_PER_ROW_ALIGNMENT);
        let size = row as u64 * h as u64;
        ensure!(
            size <= g.device.limits().max_buffer_size,
            "readback too large"
        );
        crate::gpu::record_creation();
        let readback = g.device.create_buffer(&wgpu::BufferDescriptor {
            label: None,
            size,
            usage: BufferUsages::MAP_READ | BufferUsages::COPY_DST,
            mapped_at_creation: false,
        });
        enc.copy_texture_to_buffer(
            resolved.as_image_copy(),
            wgpu::TexelCopyBufferInfo {
                buffer: &readback,
                layout: wgpu::TexelCopyBufferLayout {
                    offset: 0,
                    bytes_per_row: Some(row),
                    rows_per_image: None,
                },
            },
            resolved.size(),
        );
        g.queue.submit([enc.finish()]);
        let (tx, rx) = std::sync::mpsc::sync_channel(1);
        readback.slice(..).map_async(wgpu::MapMode::Read, move |r| {
            let _ = tx.send(r);
        });
        g.device.poll(wgpu::PollType::wait_indefinitely())?;
        rx.recv()??;
        let mut texels = Vec::with_capacity((w * h) as usize);
        for line in readback
            .slice(..)
            .get_mapped_range()?
            .chunks_exact(row as usize)
        {
            texels.extend(line.as_chunks::<4>().0.iter().take(w as usize));
        }
        readback.unmap();
        Ok(texels)
    }
}
impl View<'_> {
    fn capture(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        images: &Captures,
        illum: &Illumination,
        target: &TextureView,
        channels: u32,
    ) -> Result<()> {
        let size = [self.width, self.height, 1];
        let color = level(&texture(&g.device, size, TARGET, 1, 1), 0, 0);
        let depth = level(&texture(&g.device, size, DEPTH, 1, 1), 0, 0);
        self.draw(
            g,
            enc,
            images,
            illum,
            (&color, &depth),
            Some(if target.texture().depth_or_array_layers() == 6 {
                Color::BLACK
            } else {
                Color::TRANSPARENT
            }),
            None,
        )?;
        let params = g.uniform(&[
            self.camera.near as _,
            self.camera.far as _,
            channels as _,
            if self.camera.ortho {
                1.
            } else if self.camera.far_limited {
                0.
            } else {
                -1.
            },
        ]);
        g.fullscreen(
            enc,
            Kind::Store,
            target,
            &[Tex(&color), Tex(&depth), params.as_entire_binding()],
        );
        Ok(())
    }
}
