//! §31 author shaders. The runtime rewrites a program's GLSL to one form
//! (x3d_shader_translate) and naga compiles that. A program is drawn with bind
//! groups of its own: group 0 the uniforms, group 1 the textures and samplers,
//! group 2 the glyph atlas for Text.
use crate::{
    camera::{Camera, Rect},
    feed::*,
    ffi::*,
    gpu::*,
    images::*,
    material::{Captures, wrap},
    mesh::Mesh,
};
use anyhow::{Context, Result, anyhow};
use std::{
    borrow::Cow,
    cell::RefCell,
    collections::HashMap,
    ffi::{CStr, CString, c_char, c_void},
    panic::{AssertUnwindSafe, catch_unwind},
    sync::{Arc, Mutex},
};
use wgpu::*;

/// Compiled programs kept per device. An item holds the one it draws with.
const MAX_PROGRAMS: usize = 256;
/// First floats of a vertex's glyph atlas and 3D texture coordinates.
const GLYPH_UV: u32 = 17;

// Sources are untrusted. The front end recurses over them, so it gets a stack
// that holds the nesting a translation allows, whichever thread the host ticks
// on. A panic in it rejects the program.
fn compile(text: &str, stage: naga::ShaderStage) -> Result<naga::Module> {
    let parse = || {
        let module = naga::front::glsl::Frontend::default()
            .parse(&stage.into(), text)
            .map_err(|e| anyhow!("{e}"))?;
        let flags = naga::valid::ValidationFlags::all();
        naga::valid::Validator::new(flags, naga::valid::Capabilities::empty())
            .validate(&module)
            .map_err(|e| anyhow!("{}", e.into_inner()))?;
        Ok(module)
    };
    std::thread::scope(|scope| {
        std::thread::Builder::new()
            .stack_size(64 << 20)
            .spawn_scoped(scope, parse)?
            .join()
            .unwrap_or_else(|_| Err(anyhow!("the GLSL front end failed")))
    })
}

thread_local! { static ERROR: RefCell<CString> = RefCell::default(); }
fn verdict(error: *mut *const c_char, check: impl FnOnce() -> Result<()>) -> u8 {
    let failure = match catch_unwind(AssertUnwindSafe(check)) {
        Ok(Ok(())) => return X3D_SHADER_CHECK_VALID as u8,
        Ok(Err(e)) => format!("{e:#}").replace('\0', " "),
        Err(_) => "the shader check failed".into(),
    };
    // The session copies the message when the callback returns.
    ERROR.with_borrow_mut(|kept| {
        *kept = CString::new(failure).unwrap_or_default();
        unsafe { *error = kept.as_ptr() };
    });
    X3D_SHADER_CHECK_INVALID as u8
}
/// The session's shader_validator.
pub(crate) unsafe extern "C" fn validate(
    _: *mut c_void,
    shader: *const x3d_shader,
    error: *mut *const c_char,
) -> u8 {
    verdict(error, || {
        Translation::new(|p| unsafe { x3d_shader_translate(shader, p) })?.check()
    })
}
/// The session's shader_stage_compiler.
pub(crate) unsafe extern "C" fn validate_stage(
    _: *mut c_void,
    stage: *const x3d_shader_stage_data,
    error: *mut *const c_char,
) -> u8 {
    verdict(error, || {
        Translation::new(|p| unsafe { x3d_shader_stage_translate(stage, p) })?.check()
    })
}

struct Translation(Owned<x3d_shader_translation>);
// SAFETY: the library does not change a translation after making it.
unsafe impl Send for Translation {}
unsafe impl Sync for Translation {}
impl Translation {
    fn new(call: impl FnOnce(*mut *mut x3d_shader_translation) -> x3d_status) -> Result<Self> {
        let mut raw = std::ptr::null_mut();
        check(call(&mut raw))?;
        Ok(Self(Owned(raw, x3d_shader_translation_free)))
    }
    fn view(&self) -> Result<x3d_shader_translation_data> {
        sized(|p, n| unsafe { x3d_shader_translation_view(self.0.0, p, n) })
    }
    // SAFETY: `text` belongs to this translation.
    unsafe fn text(&self, text: x3d_string) -> Result<&str> {
        Ok(std::str::from_utf8(unsafe {
            slice(self, text.data.cast(), text.size)
        })?)
    }
    fn check(&self) -> Result<()> {
        let view = self.view()?;
        for (text, stage) in [
            (view.vertex, naga::ShaderStage::Vertex),
            (view.fragment, naga::ShaderStage::Fragment),
        ] {
            let text = unsafe { self.text(text)? };
            if !text.is_empty() {
                compile(text, stage).with_context(|| format!("{stage:?} stage"))?;
            }
        }
        Ok(())
    }
}

struct Attribute {
    name: String,
    data: x3d_shader_attribute_data,
}
// SAFETY: nothing reads `data.name`, its only pointer.
unsafe impl Send for Attribute {}
unsafe impl Sync for Attribute {}

#[derive(Clone, Copy, PartialEq, Eq, Hash)]
enum Stage {
    Vertex,
    Fragment,
    PointVertex,
    GlyphVertex,
    GlyphFragment,
}
/// The attributes read from the mesh's vertices, from its named attributes,
/// and from a buffer of zeros.
type Streams = [Vec<VertexAttribute>; 3];
#[derive(Clone, PartialEq, Eq, Hash)]
struct State {
    streams: Streams,
    stride: u64,
    named_stride: u64,
    topology: PrimitiveTopology,
    format: TextureFormat,
    samples: u32,
    cull: bool,
    ccw: bool,
    blend: bool,
    glyph: bool,
    polygons: Polygons,
}
/// The compiled form of one program on one device.
struct Program {
    texts: [String; 5],
    glyph_location: u32,
    attributes: Vec<Attribute>,
    textures: BindGroupLayout,
    modules: Mutex<HashMap<Stage, ShaderModule>>,
    // None for a pipeline the device refused.
    pipelines: Mutex<HashMap<State, Option<RenderPipeline>>>,
}

/// What the programs of a device share.
struct Common {
    uniforms: BindGroupLayout,
    glyph_layout: BindGroupLayout,
    glyphs: BindGroup,
    linear: Sampler,
    white_volume: Texture,
    white_cube: Texture,
    zeros: Buffer,
}
#[derive(Default)]
pub(crate) struct Programs {
    common: Option<Arc<Common>>,
    compiled: HashMap<String, Arc<Program>>,
    samplers: HashMap<[u32; 7], Sampler>,
}

const STAGES: ShaderStages = ShaderStages::VERTEX_FRAGMENT;
fn entry(binding: u32, ty: BindingType) -> BindGroupLayoutEntry {
    BindGroupLayoutEntry {
        binding,
        visibility: STAGES,
        ty,
        count: None,
    }
}
fn sampled(binding: u32, view_dimension: TextureViewDimension) -> [BindGroupLayoutEntry; 2] {
    let texture = BindingType::Texture {
        sample_type: TextureSampleType::Float { filterable: true },
        view_dimension,
        multisampled: false,
    };
    let sampler = BindingType::Sampler(SamplerBindingType::Filtering);
    [entry(binding, texture), entry(binding + 1, sampler)]
}
fn dimension(kind: x3d_shader_sampler_kind) -> TextureViewDimension {
    match kind {
        X3D_SHADER_SAMPLER_3D => TextureViewDimension::D3,
        X3D_SHADER_SAMPLER_CUBE => TextureViewDimension::Cube,
        _ => TextureViewDimension::D2,
    }
}

impl Common {
    fn new(g: &Gpu) -> Self {
        let layout = |label, entries: &[_]| {
            g.device
                .create_bind_group_layout(&BindGroupLayoutDescriptor {
                    label: Some(label),
                    entries,
                })
        };
        let glyph_layout = layout("author glyphs", &sampled(0, TextureViewDimension::D2));
        let linear = g.device.create_sampler(&SamplerDescriptor {
            mag_filter: FilterMode::Linear,
            min_filter: FilterMode::Linear,
            ..Default::default()
        });
        let white = |dimension, layers| {
            let t = image_texture(g, [1, 1, layers], dimension, 1, false);
            let data = vec![255; 4 * layers as usize];
            write(&g.queue, &t, [0; 3], [1, 1, layers], &data);
            t
        };
        Self {
            uniforms: layout(
                "author uniforms",
                &[entry(
                    0,
                    BindingType::Buffer {
                        ty: BufferBindingType::Storage { read_only: true },
                        has_dynamic_offset: false,
                        min_binding_size: None,
                    },
                )],
            ),
            glyphs: g.group(
                &glyph_layout,
                &[
                    BindingResource::TextureView(&level(&g.glyphs, 0, 0)),
                    BindingResource::Sampler(&linear),
                ],
            ),
            glyph_layout,
            linear,
            white_volume: white(TextureDimension::D3, 1),
            white_cube: white(TextureDimension::D2, 6),
            zeros: g.buffer(&[0f32; 4], BufferUsages::VERTEX),
        }
    }
}

impl Programs {
    fn common(&mut self, g: &Gpu) -> Arc<Common> {
        let common = self.common.get_or_insert_with(|| Arc::new(Common::new(g)));
        common.clone()
    }
    fn program(&mut self, g: &Gpu, t: &Translation) -> Result<Arc<Program>> {
        let view = t.view()?;
        let kinds = (0..view.sampler_count)
            .map(|i| Ok(sampler_data(t, i)?.kind))
            .collect::<Result<Vec<_>>>()?;
        let texts = unsafe {
            [
                t.text(view.vertex)?,
                t.text(view.fragment)?,
                t.text(view.point_vertex)?,
                t.text(view.glyph_vertex)?,
                t.text(view.glyph_fragment)?,
            ]
        };
        let key = format!("{}\0{}\0{kinds:?}", texts[0], texts[1]);
        if let Some(program) = self.compiled.get(&key) {
            return Ok(program.clone());
        }
        let attributes = (0..view.attribute_count).map(|i| {
            let data =
                sized(|p, n| unsafe { x3d_shader_translation_attribute_at(t.0.0, i, p, n) })?;
            let name = unsafe { string(data.name) };
            Ok(Attribute { name, data })
        });
        let entries: Vec<_> = (0..)
            .step_by(2)
            .zip(&kinds)
            .flat_map(|(binding, &kind)| sampled(binding, dimension(kind)))
            .collect();
        let program = Arc::new(Program {
            texts: texts.map(str::to_owned),
            glyph_location: view.glyph_location,
            attributes: attributes.collect::<Result<_>>()?,
            textures: g
                .device
                .create_bind_group_layout(&BindGroupLayoutDescriptor {
                    label: Some("author textures"),
                    entries: &entries,
                }),
            modules: Mutex::default(),
            pipelines: Mutex::default(),
        });
        // An item keeps its own program, so dropping one costs at most a new compile.
        if self.compiled.len() >= MAX_PROGRAMS {
            self.compiled.clear();
        }
        self.compiled.insert(key, program.clone());
        Ok(program)
    }
    fn sampler(&mut self, g: &Gpu, t: &x3d_texture_data, kind: x3d_shader_sampler_kind) -> Sampler {
        let wrap = if kind == X3D_SHADER_SAMPLER_CUBE {
            [X3D_BOUNDARY_CLAMP; 3]
        } else {
            wrap(t)
        };
        let nearest = matches!(
            t.min_filter,
            X3D_MIN_NEAREST_PIXEL
                | X3D_MIN_NEAREST_PIXEL_AVG_MIPMAP
                | X3D_MIN_NEAREST_PIXEL_NEAREST_MIPMAP
                | X3D_MIN_FASTEST
        );
        let magnified = matches!(t.mag_filter, X3D_MAG_NEAREST_PIXEL | X3D_MAG_FASTEST);
        let mips = matches!(
            t.min_filter,
            X3D_MIN_AVG_PIXEL_AVG_MIPMAP | X3D_MIN_NEAREST_PIXEL_AVG_MIPMAP
        );
        let anisotropy = if !nearest && !magnified && mips {
            t.anisotropic_degree.clamp(1., 16.) as u32
        } else {
            1
        };
        let [u, v, w] = wrap;
        let key = [
            u,
            v,
            w,
            nearest.into(),
            magnified.into(),
            mips.into(),
            anisotropy,
        ];
        let filter = |nearest| match nearest {
            true => FilterMode::Nearest,
            false => FilterMode::Linear,
        };
        // Clamp to the edge for CLAMP_TO_BOUNDARY, as in the browser: WebGPU has no border.
        let address = |mode| match mode {
            X3D_BOUNDARY_REPEAT => AddressMode::Repeat,
            X3D_BOUNDARY_MIRRORED_REPEAT => AddressMode::MirrorRepeat,
            _ => AddressMode::ClampToEdge,
        };
        let sampler = self.samplers.entry(key).or_insert_with(|| {
            g.device.create_sampler(&SamplerDescriptor {
                address_mode_u: address(u),
                address_mode_v: address(v),
                address_mode_w: address(w),
                mag_filter: filter(magnified),
                min_filter: filter(nearest),
                mipmap_filter: match mips {
                    true => MipmapFilterMode::Linear,
                    false => MipmapFilterMode::Nearest,
                },
                anisotropy_clamp: anisotropy as u16,
                ..Default::default()
            })
        });
        sampler.clone()
    }
}

fn sampler_data(t: &Translation, i: usize) -> Result<x3d_shader_sampler_data> {
    sized(|p, n| unsafe { x3d_shader_translation_sampler_at(t.0.0, i, p, n) })
}

impl Program {
    fn module(&self, g: &Gpu, stage: Stage) -> Result<ShaderModule> {
        let mut modules = self.modules.lock().unwrap();
        if let Some(module) = modules.get(&stage) {
            return Ok(module.clone());
        }
        let kind = match stage {
            Stage::Fragment | Stage::GlyphFragment => naga::ShaderStage::Fragment,
            _ => naga::ShaderStage::Vertex,
        };
        let code = compile(&self.texts[stage as usize], kind)?;
        record_creation();
        let module = g.device.create_shader_module(ShaderModuleDescriptor {
            label: Some("author"),
            source: ShaderSource::Naga(Cow::Owned(code)),
        });
        modules.insert(stage, module.clone());
        Ok(module)
    }
    fn pipeline(&self, g: &Gpu, common: &Common, state: State) -> Option<RenderPipeline> {
        let mut pipelines = self.pipelines.lock().unwrap();
        if let Some(pipeline) = pipelines.get(&state) {
            return pipeline.clone();
        }
        // An error here must not reach the device's handler, which aborts.
        let scope = g.device.push_error_scope(ErrorFilter::Validation);
        let pipeline = self.make_pipeline(g, common, &state);
        let error = pollster::block_on(scope.pop());
        let pipeline = match (pipeline, error) {
            (Ok(pipeline), None) => Some(pipeline),
            (Err(e), _) => {
                eprintln!("shader program: {e:#}");
                None
            }
            (_, Some(e)) => {
                eprintln!("shader program: {e}");
                None
            }
        };
        pipelines.insert(state, pipeline.clone());
        pipeline
    }
    fn make_pipeline(&self, g: &Gpu, common: &Common, s: &State) -> Result<RenderPipeline> {
        let (vertex, fragment) = if s.topology == PrimitiveTopology::TriangleStrip {
            (Stage::PointVertex, Stage::Fragment)
        } else if s.glyph {
            (Stage::GlyphVertex, Stage::GlyphFragment)
        } else {
            (Stage::Vertex, Stage::Fragment)
        };
        let step_mode = if vertex == Stage::PointVertex {
            VertexStepMode::Instance
        } else {
            VertexStepMode::Vertex
        };
        let strides = [s.stride, s.named_stride, 0];
        let buffers: Vec<_> = (s.streams.iter().zip(strides))
            .map(|(attributes, array_stride)| {
                (!attributes.is_empty()).then_some(VertexBufferLayout {
                    array_stride,
                    step_mode,
                    attributes,
                })
            })
            .collect();
        let mut groups = vec![Some(&common.uniforms), Some(&self.textures)];
        if s.glyph {
            groups.push(Some(&common.glyph_layout));
        }
        let (vertex, fragment) = (self.module(g, vertex)?, self.module(g, fragment)?);
        record_creation();
        let layout = g.device.create_pipeline_layout(&PipelineLayoutDescriptor {
            bind_group_layouts: &groups,
            ..Default::default()
        });
        let mut primitive = PrimitiveState {
            topology: s.topology,
            cull_mode: s.cull.then_some(Face::Back),
            front_face: if s.ccw { FrontFace::Ccw } else { FrontFace::Cw },
            ..Default::default()
        };
        s.polygons.outline(&mut primitive);
        record_creation();
        Ok(g.device.create_render_pipeline(&RenderPipelineDescriptor {
            label: Some("author"),
            layout: Some(&layout),
            vertex: VertexState {
                module: &vertex,
                entry_point: Some("main"),
                compilation_options: Default::default(),
                buffers: &buffers,
            },
            fragment: Some(FragmentState {
                module: &fragment,
                entry_point: Some("main"),
                compilation_options: Default::default(),
                targets: &[Some(ColorTargetState {
                    format: s.format,
                    blend: s.blend.then_some(BlendState::ALPHA_BLENDING),
                    write_mask: ColorWrites::ALL,
                })],
            }),
            primitive,
            depth_stencil: Some(DepthStencilState {
                format: DEPTH,
                depth_write_enabled: Some(!s.blend),
                depth_compare: Some(CompareFunction::Greater),
                stencil: Default::default(),
                bias: Default::default(),
            }),
            multisample: MultisampleState {
                count: s.samples,
                ..Default::default()
            },
            multiview_mask: None,
            cache: g.pipeline_cache.as_ref(),
        }))
    }
    // Where each input comes from: the mesh's attribute of its name, the
    // stream the name stands for, or zeros.
    fn streams(&self, mesh: &Mesh) -> Streams {
        use VertexFormat::*;
        let format = |scalar, n: u32| match scalar {
            X3D_SHADER_SCALAR_INT => [Sint32, Sint32x2, Sint32x3, Sint32x4][n as usize - 1],
            X3D_SHADER_SCALAR_UINT => [Uint32, Uint32x2, Uint32x3, Uint32x4][n as usize - 1],
            _ => [Float32, Float32x2, Float32x3, Float32x4][n as usize - 1],
        };
        let mut streams = Streams::default();
        for Attribute { name, data: a } in &self.attributes {
            let float = a.scalar == X3D_SHADER_SCALAR_FLOAT;
            let named = mesh.attributes.as_ref().and_then(|m| m.find(name));
            let named = named.filter(|&(_, n)| {
                float
                    && if a.columns == 1 {
                        n <= 4
                    } else {
                        n == a.columns * a.rows
                    }
            });
            let set = a.texcoord_set;
            let own = match a.stream {
                _ if !float || a.columns != 1 => None,
                X3D_SHADER_STREAM_POSITION => Some((0, 3)),
                X3D_SHADER_STREAM_NORMAL if mesh.normals => Some((3, 3)),
                X3D_SHADER_STREAM_COLOR if mesh.colors > 0 => Some((6, 4)),
                X3D_SHADER_STREAM_FOG_DEPTH if mesh.fog_depths => Some((10, 1)),
                X3D_SHADER_STREAM_TEXCOORD if set < 4 && mesh.coords3 >> set & 1 != 0 => {
                    Some((TC3 as u32 + if mesh.wide() { 3 * set } else { 0 }, 3))
                }
                X3D_SHADER_STREAM_TEXCOORD if set < if mesh.glyph { 3 } else { 4 } => {
                    Some((11 + 2 * set, 2))
                }
                _ => None,
            };
            for column in 0..a.columns {
                let (slot, offset, n) = match (named, own) {
                    (Some((offset, n)), _) if a.columns == 1 => (1, offset, n),
                    (Some((offset, _)), _) => (1, offset + column * a.rows, a.rows),
                    (_, Some((offset, n))) => (0, offset, n),
                    _ => (2, 0, 4),
                };
                streams[slot].push(VertexAttribute {
                    format: format(a.scalar, n),
                    offset: 4 * offset as u64,
                    shader_location: a.location + column,
                });
            }
        }
        if mesh.glyph {
            streams[0].push(VertexAttribute {
                format: Float32x2,
                offset: 4 * GLYPH_UV as u64,
                shader_location: self.glyph_location,
            });
        }
        streams
    }
}

struct Source {
    kind: x3d_shader_sampler_kind,
    /// Colours are stored sRGB: a PhysicalMaterial's base and emissive textures.
    srgb: bool,
    image: Option<Arc<Shared>>,
    target: u64,
    mip: bool,
    sampler: Sampler,
}
/// The program of one placement and the images it samples.
pub struct Author {
    translation: Translation,
    program: Arc<Program>,
    common: Arc<Common>,
    uniform_bytes: usize,
    sources: Vec<Source>,
}
/// The pass a program draws in. `rect` starts at the bottom of `height` rows.
pub(crate) struct Pass<'a> {
    pub layer: &'a Layer,
    pub camera: Camera,
    pub rect: Rect,
    pub height: u32,
    pub headlight: bool,
    pub format: TextureFormat,
    pub samples: u32,
    pub blend: bool,
}
/// One draw of a program.
pub struct Prepared {
    pipeline: RenderPipeline,
    uniforms: BindGroup,
    textures: BindGroup,
    common: Arc<Common>,
    squares: bool,
}

impl Author {
    /// The program that replaces the material of a placement, if any.
    pub(crate) fn read(
        g: &Gpu,
        s: &Session,
        id: u32,
        m: &x3d_material_data,
    ) -> Result<Option<Self>> {
        let mut raw = std::ptr::null_mut();
        let status = unsafe { x3d_session_item_shader(s.raw, id, &mut raw) };
        if status == X3D_ERR_NOT_FOUND as x3d_status {
            return Ok(None);
        }
        check(status)?;
        let shader = Owned(raw, x3d_shader_free);
        // A host's own validator can accept a program that has no rewritten form.
        let Ok(translation) = Translation::new(|p| unsafe { x3d_shader_translate(shader.0, p) })
        else {
            return Ok(None);
        };
        let mut programs = g.programs.borrow_mut();
        let common = programs.common(g);
        let program = programs.program(g, &translation)?;
        let view = translation.view()?;
        let mut sources = Vec::new();
        for i in 0..view.sampler_count {
            let d = sampler_data(&translation, i)?;
            let mut source = Source {
                kind: d.kind,
                srgb: false,
                image: None,
                target: 0,
                mip: false,
                sampler: common.linear.clone(),
            };
            if d.has_texture != 0 {
                let raw = translation.0.0;
                let stage = |j| {
                    let read =
                        |p, n| unsafe { x3d_shader_translation_texture_stage(raw, i, j, p, n) };
                    sized(read).ok()
                };
                let mut t: x3d_texture_data =
                    sized(|p, n| unsafe { x3d_shader_translation_texture(raw, i, p, n) })?;
                if t.source == X3D_TEXTURE_SOURCE_MULTI
                    && let Some(first) = stage(0)
                {
                    t = first;
                }
                source.srgb = d.from_field == 0
                    && m.model == X3D_MATERIAL_PHYSICAL
                    && matches!(
                        t.slot,
                        X3D_TEXTURE_SLOT_BASE_COLOR | X3D_TEXTURE_SLOT_EMISSIVE
                    );
                source.target = t.target;
                source.mip = d.kind == X3D_SHADER_SAMPLER_2D
                    && t.generate_mipmaps != 0
                    && matches!(t.min_filter, 3 | 4 | 6 | 7);
                source.sampler = programs.sampler(g, &t, d.kind);
                source.image = load(g, s, d.kind, &t, source.mip, stage)?;
            }
            sources.push(source);
        }
        Ok(Some(Self {
            uniform_bytes: view.uniform_bytes,
            translation,
            program,
            common,
            sources,
        }))
    }
    pub(crate) fn images(&self) -> impl Iterator<Item = Arc<Shared>> + '_ {
        self.sources.iter().filter_map(|s| s.image.clone())
    }
    pub(crate) fn uses_mips(&self, target: u64) -> bool {
        self.sources.iter().any(|s| s.target == target && s.mip)
    }
    /// What draws `mesh` with this program, or None to draw its material.
    pub(crate) fn prepare(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        s: &Session,
        it: &Item,
        mesh: &Mesh,
        images: &Captures,
        pass: Pass,
    ) -> Result<Option<Prepared>> {
        let triangles = mesh.topology == X3D_TOPOLOGY_TRIANGLES;
        let has = |stage: Stage| !self.program.texts[stage as usize].is_empty();
        if mesh.glyph && !has(Stage::GlyphVertex) {
            return Ok(None);
        }
        if mesh.whole(g).is_none() {
            return Ok(None);
        }
        let squares = mesh.topology == X3D_TOPOLOGY_POINTS && has(Stage::PointVertex);
        let state = State {
            streams: self.program.streams(mesh),
            stride: 4 * mesh.vertices.stride as u64,
            named_stride: mesh.attributes.as_ref().map_or(0, |a| a.stride()),
            topology: match mesh.topology {
                X3D_TOPOLOGY_LINES => PrimitiveTopology::LineList,
                X3D_TOPOLOGY_POINTS if squares => PrimitiveTopology::TriangleStrip,
                X3D_TOPOLOGY_POINTS => PrimitiveTopology::PointList,
                _ => PrimitiveTopology::TriangleList,
            },
            format: pass.format,
            samples: pass.samples,
            cull: triangles && mesh.solid,
            ccw: !triangles || (mesh.ccw != (it.model.determinant() < 0.)),
            blend: pass.blend,
            glyph: mesh.glyph,
            polygons: mesh.polygons(g),
        };
        let Some(pipeline) = self.program.pipeline(g, &self.common, state) else {
            return Ok(None);
        };
        let fog = pass.layer.env.fog;
        let r = pass.rect;
        let frame = x3d_shader_frame {
            struct_size: size_of::<x3d_shader_frame>() as _,
            view: pass.camera.view.to_cols_array(),
            projection: pass.camera.projection(r).to_cols_array(),
            model: it.model.to_cols_array(),
            viewport: [r.x, r.y, r.w, r.h].map(|x| x as f32),
            target_height: pass.height as _,
            near_plane: pass.camera.near as _,
            far_plane: pass.camera.far as _,
            headlight: pass.headlight.into(),
            fog_color: fog.color,
            fog_type: fog.fog_type,
            fog_visibility_range: fog.visibility_range,
            ..Default::default()
        };
        let mut data = vec![0u32; self.uniform_bytes.div_ceil(4).max(1)];
        check(unsafe {
            x3d_session_shader_uniforms(
                s.raw,
                it.id,
                self.translation.0.0,
                &frame,
                data.as_mut_ptr().cast(),
                4 * data.len(),
            )
        })?;
        let views: Vec<_> = (self.sources.iter())
            .map(|source| self.view(g, enc, source, images))
            .collect();
        let resources: Vec<_> = (views.iter().zip(&self.sources))
            .flat_map(|(view, source)| {
                [
                    BindingResource::TextureView(view),
                    BindingResource::Sampler(&source.sampler),
                ]
            })
            .collect();
        let uniforms = g.buffer(&data, BufferUsages::STORAGE);
        Ok(Some(Prepared {
            pipeline,
            uniforms: g.group(&self.common.uniforms, &[uniforms.as_entire_binding()]),
            textures: g.group(&self.program.textures, &resources),
            common: self.common.clone(),
            squares,
        }))
    }
    fn view(
        &self,
        g: &Gpu,
        enc: &mut CommandEncoder,
        s: &Source,
        images: &Captures,
    ) -> TextureView {
        let captured = images.get(&s.target);
        let cube = s.kind == X3D_SHADER_SAMPLER_CUBE;
        let drawn;
        let texture = match (captured, &s.image) {
            (Some(layers), _) if cube => {
                let [w, h] = [layers.width(), layers.height()];
                drawn = cube_texture(g, enc, layers, [[w, h]; 6]);
                &drawn
            }
            (Some(texture), _) => texture,
            (None, Some(image)) => &image.texture,
            (None, None) => match s.kind {
                X3D_SHADER_SAMPLER_3D => &self.common.white_volume,
                X3D_SHADER_SAMPLER_CUBE => &self.common.white_cube,
                _ => &g.white,
            },
        };
        let srgb = s.srgb && captured.is_none() && s.image.is_some();
        record_creation();
        texture.create_view(&TextureViewDescriptor {
            format: Some(if srgb { COLOR.add_srgb_suffix() } else { COLOR }),
            dimension: Some(dimension(s.kind)),
            ..Default::default()
        })
    }
}

impl Prepared {
    pub(crate) fn draw(&self, g: &Gpu, pass: &mut RenderPass, mesh: &Mesh) {
        let Some(whole) = mesh.whole(g) else { return };
        pass.set_pipeline(&self.pipeline);
        pass.set_bind_group(0, &self.uniforms, &[]);
        pass.set_bind_group(1, &self.textures, &[]);
        if mesh.glyph {
            pass.set_bind_group(2, &self.common.glyphs, &[]);
        }
        let zeros = &self.common.zeros;
        let named = mesh.attributes.as_ref().map_or(zeros, |a| &a.buffer);
        for (slot, buffer) in (0..).zip([&whole.vb, named, zeros]) {
            pass.set_vertex_buffer(slot, buffer.slice(..));
        }
        if self.squares {
            // One instance per point, for each run of consecutive vertices.
            for run in mesh.indices.chunk_by(|a, b| a.checked_add(1) == Some(*b)) {
                pass.draw(0..4, run[0]..run[0] + run.len() as u32);
            }
        } else if let Some(ib) = &whole.ib {
            pass.set_index_buffer(ib.slice(..), IndexFormat::Uint32);
            pass.draw_indexed(0..mesh.count(), 0, 0..1);
        } else {
            pass.draw(0..mesh.count(), 0..1);
        }
    }
}

fn image_texture(
    g: &Gpu,
    [width, height, depth_or_array_layers]: [u32; 3],
    dimension: TextureDimension,
    mip_level_count: u32,
    drawn: bool,
) -> Texture {
    let mut usage = TextureUsages::TEXTURE_BINDING | TextureUsages::COPY_DST;
    if drawn {
        usage |= TextureUsages::RENDER_ATTACHMENT;
    }
    record_creation();
    g.device.create_texture(&TextureDescriptor {
        label: Some("author image"),
        size: Extent3d {
            width,
            height,
            depth_or_array_layers,
        },
        mip_level_count,
        sample_count: 1,
        dimension,
        format: COLOR,
        usage,
        view_formats: &[COLOR.add_srgb_suffix()],
        texture_binding_view_dimension: None,
    })
}

// The images of a sampler in its own dimension, bottom row first like every
// texture of the feed. The surface shader's textures have other layouts.
fn load(
    g: &Gpu,
    s: &Session,
    kind: x3d_shader_sampler_kind,
    t: &x3d_texture_data,
    mip: bool,
    stage: impl Fn(usize) -> Option<x3d_texture_data>,
) -> Result<Option<Arc<Shared>>> {
    let limits = g.device.limits();
    let limit = if kind == X3D_SHADER_SAMPLER_3D {
        limits.max_texture_dimension_3d
    } else {
        limits.max_texture_dimension_2d
    };
    let mut key = b"author".to_vec();
    key.extend((s.raw as usize).to_le_bytes());
    key.extend([kind as u8, mip.into()]);
    unsafe { identify(s, &mut key, t) };
    let composed = kind != X3D_SHADER_SAMPLER_2D && t.rgba.is_null();
    let stages = if composed { t.stage_count } else { 0 };
    for i in 0..stages {
        match stage(i) {
            Some(t) => unsafe { identify(s, &mut key, &t) },
            None => key.push(0),
        }
    }
    let read = |i| stage(i).and_then(|t| unsafe { image(s, &t, limit) });
    let single = || unsafe { image(s, t, limit) };
    let store = |im: &Image, dimension, drawn| {
        let size = [im.w, im.h, im.d];
        let levels = if mip { im.w.max(im.h).ilog2() + 1 } else { 1 };
        let texture = image_texture(g, size, dimension, levels, drawn);
        write(&g.queue, &texture, [0; 3], size, &im.data);
        texture
    };
    g.images.get(s, key, || {
        let mut enc = g.device.create_command_encoder(&Default::default());
        let texture = match kind {
            X3D_SHADER_SAMPLER_3D => {
                let volume = if stages > 0 {
                    stacked(&(0..stages).map(read).collect::<Vec<_>>(), u32::MAX)
                } else {
                    single()
                };
                volume
                    .filter(|im| im.w.max(im.h).max(im.d) <= limit)
                    .map(|im| Arc::new(store(&im, TextureDimension::D3, false)))
            }
            X3D_SHADER_SAMPLER_CUBE => {
                let faces = if stages > 0 {
                    FACES.map(read)
                } else {
                    single()
                        .filter(|im| im.d == 6)
                        .map(split)
                        .unwrap_or_default()
                };
                faces.iter().any(Option::is_some).then(|| {
                    let sizes = faces
                        .each_ref()
                        .map(|f| f.as_ref().map_or([0; 2], |f| [f.w, f.h]));
                    let widest = |i: usize| sizes.iter().map(|size| size[i]).max().unwrap();
                    let size = [widest(0), widest(1), 6];
                    let layers = image_texture(g, size, TextureDimension::D2, 1, false);
                    for (i, face) in (0..).zip(&faces) {
                        if let Some(f) = face {
                            write(&g.queue, &layers, [0, 0, i], [f.w, f.h, 1], &f.data);
                        }
                    }
                    Arc::new(cube_texture(g, &mut enc, &layers, sizes))
                })
            }
            _ => single().filter(|im| im.d == 1).map(|im| {
                let texture = Arc::new(store(&im, TextureDimension::D2, mip));
                im.keep_playing(g, &texture, [0; 3]);
                mipmaps(g, &mut enc, &texture);
                texture
            }),
        };
        g.queue.submit([enc.finish()]);
        Ok(texture.map(|texture| Shared {
            texture,
            alpha: false,
            channel: false,
            size: [0; 3],
            rects: Vec::new(),
        }))
    })
}
fn split(im: Image) -> [Option<Image>; 6] {
    let mut faces = im.data.chunks_exact((im.w * im.h * 4) as usize);
    std::array::from_fn(|_| {
        faces.next().map(|data| Image {
            w: im.w,
            h: im.h,
            d: 1,
            data: data.to_vec(),
            alpha: im.alpha,
            channel: im.channel,
            components: im.components,
            movie: None,
        })
    })
}
// A samplerCube's form of six layers, each with its image in the first
// `sizes` texels. A face of size zero is white.
fn cube_texture(
    g: &Gpu,
    enc: &mut CommandEncoder,
    layers: &Texture,
    sizes: [[u32; 2]; 6],
) -> Texture {
    let side = layers.width().max(layers.height());
    let cube = image_texture(g, [side, side, 6], TextureDimension::D2, 1, true);
    let pipeline = g.pipeline(Kind::Cube, 1);
    let sizes = sizes.map(|[w, h]| [w as f32, h as f32, (w > 0) as u32 as f32, 0.]);
    let group = g.group(
        &pipeline.get_bind_group_layout(0),
        &[
            BindingResource::TextureView(&array_view(layers)),
            g.uniform(sizes.as_flattened()).as_entire_binding(),
        ],
    );
    for face in 0..6 {
        let view = level(&cube, face, 0);
        let mut pass = enc.begin_render_pass(&RenderPassDescriptor {
            color_attachments: &[Some(color(&view, Some(Color::TRANSPARENT)))],
            ..Default::default()
        });
        pass.set_pipeline(&pipeline);
        pass.set_bind_group(0, &group, &[]);
        pass.draw(0..3, face..face + 1);
    }
    cube
}

/// A mesh's §31.4.2 vertex attributes, interleaved.
pub struct Attributes {
    names: Vec<(String, u32, u32)>,
    floats: u32,
    buffer: Buffer,
}
impl Attributes {
    /// # Safety
    /// `view` describes the live `mesh`.
    pub(crate) unsafe fn read(
        g: &Gpu,
        mesh: &Owned<x3d_mesh>,
        view: &x3d_mesh_data,
    ) -> Result<Option<Self>> {
        let limit = g.device.limits().max_vertex_buffer_array_stride / 4;
        let mut names: Vec<(String, u32, u32)> = Vec::new();
        let (mut floats, mut streams) = (0, Vec::new());
        for i in 0..view.vertex_attribute_count {
            let a = sized(|p, n| unsafe { x3d_mesh_vertex_attribute_at(mesh.0, i, p, n) })?;
            let name = unsafe { CStr::from_ptr(a.name) }
                .to_string_lossy()
                .into_owned();
            // One past the device's vertex size reads as zeros, like one that is missing.
            if floats + a.components > limit || names.iter().any(|n| n.0 == name) {
                continue;
            }
            let n = a.components as usize;
            streams.push((n, unsafe { slice(mesh, a.values, view.vertex_count * n) }));
            names.push((name, floats, a.components));
            floats += a.components;
        }
        let bytes = view.vertex_count as u64 * floats as u64 * 4;
        if bytes == 0 || bytes > g.device.limits().max_buffer_size {
            return Ok(None);
        }
        let mut data = Vec::with_capacity(bytes as usize / 4);
        for i in 0..view.vertex_count {
            for (n, values) in &streams {
                data.extend_from_slice(&values[i * n..][..*n]);
            }
        }
        Ok(Some(Self {
            names,
            floats,
            buffer: g.buffer(&data, BufferUsages::VERTEX),
        }))
    }
    fn find(&self, name: &str) -> Option<(u32, u32)> {
        let found = self.names.iter().find(|n| n.0 == name);
        found.map(|&(_, offset, components)| (offset, components))
    }
    fn stride(&self) -> u64 {
        4 * self.floats as u64
    }
}
