// Device-wide shader modules and pipelines. The explicit surface layouts are
// shared across vertex entry points, including the depth-only shadow pass.
use anyhow::{Result, ensure};
use std::{
    cell::{Cell, RefCell},
    collections::HashMap,
    hash::Hash,
    sync::{
        Arc, Mutex, OnceLock, PoisonError,
        atomic::{AtomicBool, AtomicUsize, Ordering},
    },
};
use wgpu::{util::DeviceExt, *};

include!("../generated/shaders.rs");
include!("../generated/layout.rs");
pub const COLOR: TextureFormat = TextureFormat::Rgba8Unorm;
pub const TARGET: TextureFormat = TextureFormat::Rgba32Float;

/// The graphics interface that every system has a driver for.
pub const BACKENDS: Backends = if cfg!(windows) {
    Backends::DX12
} else if cfg!(target_vendor = "apple") {
    Backends::METAL
} else {
    Backends::VULKAN
};
pub const DEPTH: TextureFormat = TextureFormat::Depth32Float;

#[derive(Clone, Copy, Hash, PartialEq, Eq, Debug)]
pub enum Kind {
    Surface {
        retained: bool,
        shape: Shape,
        polygons: Polygons,
        solid: bool,
        ccw: bool,
        blend: bool,
        env: bool,
        /// A mesh with several sets of 3D texture coordinates.
        wide: bool,
    },
    Background,
    Clear,
    Volume,
    Splat {
        lod: bool,
    },
    Resolve,
    Quantize,
    Encode,
    Store,
    Mip,
    Cube,
}
/// How the triangles of surfaces are drawn. Lines and points show both sides.
#[derive(Clone, Copy, Default, Hash, PartialEq, Eq, Debug)]
pub enum Polygons {
    #[default]
    Filled,
    /// Their edges. The device needs [`Gpu::OUTLINES`].
    Lines,
    /// Their corners, as squares with sides of so many pixels. An author's
    /// program draws one pixel each.
    Points(u32),
}
impl Polygons {
    /// The far side shows through lines and points.
    pub(crate) fn outline(self, primitive: &mut PrimitiveState) {
        match self {
            Polygons::Filled => return,
            Polygons::Lines => primitive.polygon_mode = PolygonMode::Line,
            // Only Vulkan has a polygon mode for points.
            Polygons::Points(_) => primitive.topology = PrimitiveTopology::PointList,
        }
        primitive.cull_mode = None;
    }
}
#[derive(Clone, Copy, Hash, PartialEq, Eq, Debug)]
pub enum Shape {
    Capture,
    /// A square with this side for each vertex of a triangle mesh.
    Corners(u32),
    // Live vertex-buffer triangles drawn with the browser's vs and fs.
    Triangles {
        mapped: bool,
        classic: bool,
        full_coverage: bool,
        // Glyph quads whose ink is tested for each of a pixel's four samples.
        smooth_text: bool,
    },
    /// Every pixel step of a segment, as the CPU rasterizer draws it.
    Lines(bool),
    /// One polygon for each segment.
    Segments(bool),
    Points,
    Shadow,
    Depth,
}

impl Shape {
    /// Whether it draws a mesh of triangles, many placements at once.
    pub fn surface(self) -> bool {
        matches!(
            self,
            Shape::Capture | Shape::Corners(_) | Shape::Triangles { .. }
        )
    }
}

// Count resource creation on the host thread, including resources dropped
// before the end of the frame. Command recording is single-use in WebGPU.
thread_local! {static CREATED: std::cell::Cell<u64> = const {std::cell::Cell::new(0)};}
pub fn created() -> u64 {
    CREATED.get()
}
pub fn record_creation() {
    CREATED.set(created() + 1);
}

// What is made once for each key, on the thread that asks first. The others wait
// for it.
struct Made<K, V>(Mutex<HashMap<K, Arc<OnceLock<V>>>>);
impl<K, V> Default for Made<K, V> {
    fn default() -> Self {
        Self(Mutex::default())
    }
}
impl<K: Eq + Hash, V: Clone> Made<K, V> {
    fn get(&self, key: K, make: impl FnOnce() -> V) -> V {
        let mut made = self.0.lock().unwrap_or_else(PoisonError::into_inner);
        let slot = made.entry(key).or_default().clone();
        drop(made);
        slot.get_or_init(make).clone()
    }
}

/// The shader modules and pipelines of one device, each made when it is first
/// needed. All [`Gpu`]s on the device can share them, on any thread.
#[derive(Default)]
pub struct Shaders {
    modules: Made<&'static str, ShaderModule>,
    render: Made<(Kind, u32, TextureFormat), RenderPipeline>,
    compute: Made<(&'static str, &'static str), ComputePipeline>,
}

pub struct Gpu {
    /// Set before creating pipelines. The host owns persistence and reuse.
    pub pipeline_cache: Option<PipelineCache>,
    /// For the pipelines and draws made next. Text stays filled.
    pub polygons: Cell<Polygons>,
    pub device: Device,
    pub queue: Queue,
    shaders: Arc<Shaders>,
    pub frame: BindGroupLayout,
    pub item: BindGroupLayout,
    pub retained: BindGroupLayout,
    pub instances: BindGroupLayout,
    pub material: BindGroupLayout,
    pub prim: BindGroupLayout,
    pub sort: BindGroupLayout,
    pub tiles: BindGroupLayout,
    /// cut.slang: the group of every entry, then those of measure and emit.
    pub cut: [BindGroupLayout; 3],
    pub white: Texture,
    pub glyphs: Texture,
    pub empty_depth: Texture,
    pub empty: Buffer,
    /// Material images by source, shared while any material holds one.
    pub(crate) images: crate::images::Images,
    /// Mesh buffers by content, shared while any mesh holds one.
    pub(crate) uploads: RefCell<crate::mesh::Uploads>,
    pub(crate) splats: RefCell<crate::splats::Cache>,
    pub(crate) programs: RefCell<crate::program::Programs>,
}

fn layout(device: &Device, name: &str, entries: &[(ShaderStages, BindingType)]) -> BindGroupLayout {
    device.create_bind_group_layout(&BindGroupLayoutDescriptor {
        label: Some(name),
        entries: &entries
            .iter()
            .enumerate()
            .map(|(i, &(visibility, ty))| BindGroupLayoutEntry {
                binding: i as _,
                visibility,
                ty,
                count: None,
            })
            .collect::<Vec<_>>(),
    })
}

// X3D_VULKAN_VALIDATION=1 enables the Khronos validation layer. Its errors
// go to stderr and are counted, so a render that raised one fails. Naga's
// WGSL validation does not see the SPIR-V it emits for the driver.
static VALIDATION_ERRORS: AtomicUsize = AtomicUsize::new(0);
static VALIDATION_LOG: ValidationLog = ValidationLog;
struct ValidationLog;
impl log::Log for ValidationLog {
    fn enabled(&self, m: &log::Metadata) -> bool {
        m.level() <= log::Level::Warn && m.target().starts_with("wgpu")
    }
    fn log(&self, r: &log::Record) {
        if !self.enabled(r.metadata()) {
            return;
        }
        let text = r.args().to_string();
        eprintln!("{} {}: {text}", r.level(), r.target());
        // A missing layer would otherwise pass every render unchecked.
        if r.level() == log::Level::Error || text.contains("unable to find layer") {
            VALIDATION_ERRORS.fetch_add(1, Ordering::Relaxed);
        }
    }
    fn flush(&self) {}
}

pub fn validation_errors() -> usize {
    VALIDATION_ERRORS.load(Ordering::Relaxed)
}

impl Gpu {
    pub fn new() -> Result<Self> {
        Self::request(Features::empty(), |_| {})
    }

    pub(crate) fn request(optional: Features, lower: impl Fn(&mut Limits)) -> Result<Self> {
        let validate = std::env::var_os("X3D_VULKAN_VALIDATION").is_some();
        let mut flags = InstanceFlags::default();
        if validate {
            // Tests create several devices in one process; one logger serves them.
            let _ = log::set_logger(&VALIDATION_LOG);
            log::set_max_level(log::LevelFilter::Warn);
            flags = InstanceFlags::VALIDATION | InstanceFlags::DEBUG;
        }
        let instance = Instance::new(InstanceDescriptor {
            backends: BACKENDS,
            flags,
            ..InstanceDescriptor::new_without_display_handle()
        });
        let adapter = pollster::block_on(instance.request_adapter(&Default::default()))?;
        let info = adapter.get_info();
        eprintln!("{:?}: {} ({})", info.backend, info.name, info.driver_info);
        if std::env::var_os("X3D_REQUIRE_LAVAPIPE").is_some() {
            ensure!(
                info.device_type == DeviceType::Cpu
                    && info.name.to_lowercase().contains("llvmpipe"),
                "expected Mesa lavapipe"
            );
        }
        let mut required_limits = adapter.limits();
        lower(&mut required_limits);
        let (device, queue) = pollster::block_on(adapter.request_device(&DeviceDescriptor {
            required_limits,
            required_features: Self::FEATURES | (optional & adapter.features()),
            ..Default::default()
        }))?;
        Self::from_device(device, queue)
    }

    // Features for exact rendering: float targets that blend and, at four
    // samples, multisample. Live drawing into 8-bit targets needs neither.
    pub const FEATURES: Features =
        Features::FLOAT32_BLENDABLE.union(Features::TEXTURE_ADAPTER_SPECIFIC_FORMAT_FEATURES);

    /// The feature for drawing surfaces as lines. Optional: ask an adapter
    /// whether it has it.
    pub const OUTLINES: Features = Features::POLYGON_MODE_LINE;

    // Use a device and queue the host already owns, for example one shared
    // with its compositor. Shader modules, layouts and pipelines are created
    // on it; the host keeps ownership of both.
    pub fn from_device(device: Device, queue: Queue) -> Result<Self> {
        Self::with_shaders(device, queue, Arc::default())
    }

    /// As [`Gpu::from_device`], with shaders that other `Gpu`s on the same device
    /// use too.
    pub fn with_shaders(device: Device, queue: Queue, shaders: Arc<Shaders>) -> Result<Self> {
        let v = ShaderStages::VERTEX;
        let f = ShaderStages::FRAGMENT;
        let c = ShaderStages::COMPUTE;
        let buf = |ty| BindingType::Buffer {
            ty,
            has_dynamic_offset: false,
            min_binding_size: None,
        };
        let uniform = buf(BufferBindingType::Uniform);
        let read = buf(BufferBindingType::Storage { read_only: true });
        let writable = buf(BufferBindingType::Storage { read_only: false });
        let tex = |view_dimension, sample_type| BindingType::Texture {
            view_dimension,
            sample_type,
            multisampled: false,
        };
        let float = TextureSampleType::Float { filterable: false };
        let image = tex(TextureViewDimension::D2, float);
        let array = tex(TextureViewDimension::D2Array, float);
        let depth = tex(TextureViewDimension::D2Array, TextureSampleType::Depth);
        let frame = layout(
            &device,
            "frame",
            &[
                (v | f, uniform),
                (f, image),
                (f, image),
                (f, read),
                (f, read),
                (f, array),
                (f, depth),
                (f, read),
                (f, read),
                (f, read),
            ],
        );
        let retained = layout(&device, "retained", &[(v | f, uniform), (v | f, read)]);
        let instances = layout(
            &device,
            "instances",
            &[(v | f, read), (v | f, read), (v, read)],
        );
        let item = layout(&device, "item", &[(v | f, uniform)]);
        let mut slots = [(f, array); SLOTS + 1];
        slots[0] = (f, uniform);
        let material = layout(&device, "material", &slots);
        let prim = layout(
            &device,
            "primitive",
            &[(v | f, read), (v, read), (v | f, read)],
        );
        let sort = layout(
            &device,
            "sort",
            &[
                (c, uniform),
                (c, uniform),
                (c, read),
                (c, writable),
                (c, writable),
                (c, writable),
                (c, writable),
                (c, writable),
                (c, writable),
            ],
        );
        let tiles = layout(
            &device,
            "tiles",
            &[
                (c, uniform),
                (c, uniform),
                (c, read),
                (c, writable),
                (c, writable),
                (c, writable),
                (c, writable),
            ],
        );
        let cut = [
            layout(
                &device,
                "cut",
                &[
                    (c, uniform),
                    (c, read),
                    (c, read),
                    (c, writable),
                    (c, writable),
                ],
            ),
            layout(&device, "cut nodes", &[(c, read), (c, read)]),
            layout(
                &device,
                "cut splats",
                &[(c, read), (c, read), (c, writable), (c, writable)],
            ),
        ];
        let upload = |w, h, data: &[u8]| {
            let tex = texture(&device, [w, h, 1], COLOR, 1, 1);
            write(&queue, &tex, [0, 0, 0], [w, h, 1], data);
            tex
        };
        let white = upload(1, 1, &[255; 4]);
        let glyphs = upload(256, 128, include_bytes!("../generated/atlas.rgba"));
        let empty_depth = texture(&device, [1; 3], DEPTH, 1, 1);
        let empty = device.create_buffer(&BufferDescriptor {
            label: None,
            size: ENV_BYTES as _,
            usage: BufferUsages::STORAGE,
            mapped_at_creation: false,
        });
        Ok(Self {
            pipeline_cache: None,
            polygons: Cell::default(),
            device,
            queue,
            shaders,
            frame,
            item,
            instances,
            retained,
            material,
            prim,
            sort,
            tiles,
            cut,
            white,
            glyphs,
            empty_depth,
            empty,
            images: Default::default(),
            uploads: Default::default(),
            splats: Default::default(),
            programs: Default::default(),
        })
    }

    pub fn buffer<T: bytemuck::NoUninit>(&self, data: &[T], usage: BufferUsages) -> Buffer {
        record_creation();
        self.device.create_buffer_init(&util::BufferInitDescriptor {
            label: None,
            contents: bytemuck::cast_slice(data),
            usage,
        })
    }
    pub fn writable(&self, size: u64, usage: BufferUsages) -> Buffer {
        record_creation();
        self.device.create_buffer(&BufferDescriptor {
            label: None,
            size,
            usage: usage | BufferUsages::COPY_DST,
            mapped_at_creation: false,
        })
    }
    pub fn storage<T: bytemuck::NoUninit>(&self, data: &[T]) -> Buffer {
        if data.is_empty() {
            return self.empty.clone();
        }
        self.buffer(data, BufferUsages::STORAGE)
    }
    pub fn uniform(&self, data: &[f32]) -> Buffer {
        self.buffer(data, BufferUsages::UNIFORM)
    }
    pub fn group(&self, layout: &BindGroupLayout, resources: &[BindingResource]) -> BindGroup {
        self.group_from(layout, 0, resources)
    }
    pub fn group_from(
        &self,
        layout: &BindGroupLayout,
        first: u32,
        resources: &[BindingResource],
    ) -> BindGroup {
        record_creation();
        self.device.create_bind_group(&BindGroupDescriptor {
            label: None,
            layout,
            entries: &resources
                .iter()
                .enumerate()
                .map(|(i, r)| BindGroupEntry {
                    binding: first + i as u32,
                    resource: r.clone(),
                })
                .collect::<Vec<_>>(),
        })
    }
    pub fn pipeline(&self, kind: Kind, samples: u32) -> RenderPipeline {
        use Kind::*;
        let format = if matches!(kind, Splat { .. } | Resolve | Encode | Store | Mip | Cube) {
            COLOR
        } else {
            TARGET
        };
        self.pipeline_for(kind, samples, format)
    }
    // The key holds the colour format and every shader specialization:
    // Kind selects the module, entry points and override constants.
    pub fn pipeline_for(&self, kind: Kind, samples: u32, format: TextureFormat) -> RenderPipeline {
        let key = (kind, samples, format);
        self.shaders
            .render
            .get(key, || self.make_pipeline(kind, samples, format))
    }
    fn module(&self, name: &'static str) -> ShaderModule {
        self.shaders.modules.get(name, || {
            let (_, code) = SHADERS.iter().find(|(known, _)| *known == name).unwrap();
            self.device.create_shader_module(ShaderModuleDescriptor {
                label: Some(name),
                source: ShaderSource::Wgsl((*code).into()),
            })
        })
    }
    /// Makes the shaders that most worlds need in a window, unless `stop` is set
    /// before the next one. They take the driver long to compile, so a host calls
    /// this on a thread of its own and shares them. `samples` and `format` are
    /// those of [`Mode::samples`](crate::cave::Mode::samples) and the target.
    pub fn warm_up(&self, samples: u32, format: TextureFormat, stop: &AtomicBool) {
        let surface = |classic| Kind::Surface {
            retained: true,
            shape: Shape::Triangles {
                mapped: false,
                classic,
                full_coverage: true,
                smooth_text: false,
            },
            polygons: Polygons::Filled,
            solid: true,
            ccw: true,
            blend: false,
            env: false,
            wide: false,
        };
        let going = || !stop.load(Ordering::Relaxed);
        if going() {
            self.compute("scatter", "scatter");
        }
        for kind in [Kind::Clear, surface(true), Kind::Background, surface(false)] {
            if going() {
                self.pipeline_for(kind, samples, format);
            }
        }
    }
    fn make_pipeline(&self, kind: Kind, n: u32, format: TextureFormat) -> RenderPipeline {
        use Kind::*;
        use Shape::*;
        let mut vert = "vs";
        let mut frag = "fs";
        let mut primitive = PrimitiveState::default();
        let mut attrs = 0;
        let (mut stride, mut sets) = (STRIDE, 0);
        let mut groups = Vec::new();
        let mut constants = Vec::new();
        let mut blend = None;
        let mut shadow = false;
        let module = match kind {
            Kind::Surface {
                retained,
                shape,
                polygons,
                solid,
                ccw,
                blend: alpha,
                env,
                wide,
            } => {
                if wide {
                    (stride, sets) = (WIDE_STRIDE, 3);
                }
                if matches!(shape, Capture | Corners(_) | Triangles { mapped: true, .. }) {
                    constants.push(("wideVertex", wide as u8 as f64));
                }
                shadow = matches!(shape, Depth | Shadow);
                let instanced = retained && (shadow || shape.surface()) && !alpha;
                groups.extend([
                    Some(&self.frame),
                    Some(if instanced {
                        &self.instances
                    } else if retained {
                        &self.retained
                    } else {
                        &self.item
                    }),
                ]);
                if shape != Depth {
                    groups.push(Some(&self.material));
                }
                if matches!(
                    shape,
                    Capture
                        | Corners(_)
                        | Lines(_)
                        | Segments(_)
                        | Points
                        | Triangles { mapped: true, .. }
                ) {
                    groups.push(Some(&self.prim));
                }
                let bytes = matches!(
                    format,
                    TextureFormat::Rgba8Unorm | TextureFormat::Bgra8Unorm
                );
                if alpha && bytes {
                    blend = Some(BlendState::PREMULTIPLIED_ALPHA_BLENDING);
                    constants.push(("premultiply", 1.));
                } else if alpha {
                    blend = Some(BlendState::ALPHA_BLENDING);
                }
                if solid {
                    primitive.cull_mode = Some(Face::Back);
                }
                if !ccw {
                    primitive.front_face = FrontFace::Cw;
                }
                if matches!(shape, Capture | Triangles { .. }) {
                    polygons.outline(&mut primitive);
                }
                match shape {
                    Capture => {
                        vert = "vsCapture";
                        frag = "fsCapture";
                    }
                    Corners(side) => {
                        vert = "vsCorner";
                        frag = "fsCorner";
                        primitive.cull_mode = None;
                        constants.push(("cornerSide", side as f64));
                    }
                    Triangles {
                        mapped,
                        classic,
                        full_coverage,
                        smooth_text,
                    } => {
                        if smooth_text {
                            constants.push(("smoothText", 1.));
                            frag = "fsText";
                        }
                        if retained {
                            constants.push(("classicSurface", classic as u8 as f64));
                            constants.push(("fullCoverage", full_coverage as u8 as f64));
                        }
                        if mapped {
                            vert = "vsMapped";
                        } else {
                            attrs = 11;
                            if instanced {
                                vert = "vsLive";
                            }
                        }
                    }
                    Lines(wide) => {
                        vert = "vsLine";
                        frag = "fsStamp";
                        if !wide {
                            primitive.topology = PrimitiveTopology::PointList;
                        }
                        constants.push(("wideLine", wide as u8 as f64));
                    }
                    Segments(wide) => {
                        vert = "vsSegment";
                        frag = "fsSegment";
                        constants.push(("wideLine", wide as u8 as f64));
                    }
                    Points => {
                        vert = "vsPoint";
                        frag = "fsStamp";
                        primitive.topology = PrimitiveTopology::TriangleStrip;
                    }
                    Shadow => {
                        attrs = 11;
                        if instanced {
                            vert = "vsLive";
                        }
                        frag = "fsShadow";
                    }
                    Depth => {
                        attrs = 1;
                        vert = "vsDepth";
                        frag = "";
                    }
                }
                constants.extend([
                    ("environmentLighting", env as u8 as f64),
                    ("msaa", (n == 4) as u8 as f64),
                    ("shadowPass", shadow as u8 as f64),
                    ("byteTarget", (!shadow) as u8 as f64),
                ]);
                if instanced {
                    "instances"
                } else if retained {
                    "retained"
                } else {
                    "surface"
                }
            }
            Clear => "clear",
            Background => {
                blend = Some(BlendState::PREMULTIPLIED_ALPHA_BLENDING);
                "background"
            }
            Volume => {
                if n == 4 {
                    "volume-msaa"
                } else {
                    "volume"
                }
            }
            Splat { lod } => match (lod, n == 4) {
                (false, false) => "splat-composite",
                (false, true) => "splat-composite-msaa",
                (true, false) => "splat-composite-lod",
                (true, true) => "splat-composite-lod-msaa",
            },
            Resolve => "resolve",
            Encode | Quantize => {
                frag = "quantize";
                if n == 4 { "resolve" } else { "capture" }
            }
            Store => {
                frag = "store";
                "capture"
            }
            Mip => {
                frag = "mip";
                "capture"
            }
            Cube => "cube",
        };
        record_creation();
        let module = &self.module(module);
        let layout = (!groups.is_empty()).then(|| {
            record_creation();
            self.device
                .create_pipeline_layout(&PipelineLayoutDescriptor {
                    bind_group_layouts: &groups,
                    ..Default::default()
                })
        });
        let mut attributes = vertex_attr_array![0=>Float32x3,1=>Float32x3,2=>Float32x4,3=>Float32,4=>Float32x4,5=>Float32x4,6=>Float32x3,7=>Float32x3,8=>Float32x3,9=>Float32x3,10=>Float32x4];
        // Every set reads the same coordinates in a mesh with one.
        for (k, a) in attributes[6..10].iter_mut().enumerate() {
            a.offset = 4 * (TC3 + k * sets) as u64;
        }
        attributes[10].offset = if stride == WIDE_STRIDE {
            4 * TC_WEIGHTS as u64
        } else {
            0
        };
        let buffers = [Some(VertexBufferLayout {
            array_stride: (stride * 4) as _,
            step_mode: VertexStepMode::Vertex,
            attributes: &attributes[..attrs],
        })];
        let targets = [Some(ColorTargetState {
            format,
            blend,
            write_mask: if kind == Clear {
                ColorWrites::empty()
            } else {
                ColorWrites::ALL
            },
        })];
        let options = || PipelineCompilationOptions {
            constants: &constants,
            ..Default::default()
        };
        self.device
            .create_render_pipeline(&RenderPipelineDescriptor {
                label: Some(vert),
                layout: layout.as_ref(),
                vertex: VertexState {
                    module,
                    entry_point: Some(vert),
                    compilation_options: options(),
                    buffers: if attrs > 0 { &buffers } else { &[] },
                },
                fragment: (!frag.is_empty()).then(|| FragmentState {
                    module,
                    entry_point: Some(frag),
                    compilation_options: options(),
                    targets: if shadow { &[] } else { &targets },
                }),
                primitive,
                multisample: MultisampleState {
                    count: n,
                    ..Default::default()
                },
                depth_stencil: (!matches!(
                    kind,
                    Splat { .. } | Resolve | Encode | Store | Mip | Cube | Quantize
                ))
                .then_some(DepthStencilState {
                    format: DEPTH,
                    depth_write_enabled: Some(blend.is_none() && kind != Volume),
                    depth_compare: Some(if matches!(kind, Clear | Volume | Background) {
                        CompareFunction::Always
                    } else if shadow {
                        CompareFunction::Less
                    } else {
                        CompareFunction::Greater
                    }),
                    stencil: Default::default(),
                    bias: DepthBiasState {
                        slope_scale: if shadow { 1. } else { 0. },
                        ..Default::default()
                    },
                }),
                multiview_mask: None,
                cache: self.pipeline_cache.as_ref(),
            })
    }
    pub fn compute(&self, module: &'static str, entry: &'static str) -> ComputePipeline {
        self.shaders.compute.get((module, entry), || {
            record_creation();
            let [cut, measured, emitted] = self.cut.each_ref().map(Some);
            let shared: Option<&[_]> = match (module, entry) {
                ("splat-sort", _) => Some(&[Some(&self.sort)]),
                ("splat-tiles", _) => Some(&[Some(&self.tiles)]),
                ("splat-cut", "measure") => Some(&[cut, measured]),
                ("splat-cut", "emit") => Some(&[cut, emitted]),
                ("splat-cut", _) => Some(&[cut]),
                _ => None,
            };
            let layout = shared.map(|groups| {
                record_creation();
                self.device
                    .create_pipeline_layout(&PipelineLayoutDescriptor {
                        bind_group_layouts: groups,
                        ..Default::default()
                    })
            });
            self.device
                .create_compute_pipeline(&ComputePipelineDescriptor {
                    label: Some(entry),
                    layout: layout.as_ref(),
                    module: &self.module(module),
                    entry_point: Some(entry),
                    compilation_options: Default::default(),
                    cache: self.pipeline_cache.as_ref(),
                })
        })
    }
    pub fn fullscreen(
        &self,
        enc: &mut CommandEncoder,
        kind: Kind,
        target: &TextureView,
        bindings: &[BindingResource],
    ) {
        let pipe = self.pipeline_for(
            kind,
            target.texture().sample_count(),
            target.texture().format(),
        );
        let group = self.group(&pipe.get_bind_group_layout(0), bindings);
        let mut pass = enc.begin_render_pass(&RenderPassDescriptor {
            color_attachments: &[Some(color(target, Some(Color::TRANSPARENT)))],
            ..Default::default()
        });
        pass.set_pipeline(&pipe);
        pass.set_bind_group(0, &group, &[]);
        pass.draw(0..3, 0..1);
    }
}

pub(crate) fn validate_targets(
    size: [u32; 2],
    format: TextureFormat,
    color: &TextureView,
    depth_samples: u32,
    depth: &TextureView,
) -> Result<()> {
    ensure!(
        matches!(format, COLOR | TextureFormat::Bgra8Unorm),
        "expected a byte colour target"
    );
    for (view, expected, samples) in [(color, format, 1), (depth, DEPTH, depth_samples)] {
        let t = view.texture();
        ensure!(
            t.format() == expected
                && t.sample_count() == samples
                && [t.width(), t.height()] == size,
            "expected a {size:?} {expected:?} target of {samples} samples"
        );
    }
    Ok(())
}

pub fn color(view: &TextureView, clear: Option<Color>) -> RenderPassColorAttachment<'_> {
    RenderPassColorAttachment {
        view,
        depth_slice: None,
        resolve_target: None,
        ops: Operations {
            load: clear.map_or(LoadOp::Load, LoadOp::Clear),
            store: StoreOp::Store,
        },
    }
}
pub fn depth(
    view: &TextureView,
    clear: Option<f32>,
    read_only: bool,
) -> RenderPassDepthStencilAttachment<'_> {
    RenderPassDepthStencilAttachment {
        view,
        stencil_ops: None,
        depth_ops: (!read_only).then_some(Operations {
            load: clear.map_or(LoadOp::Load, LoadOp::Clear),
            store: StoreOp::Store,
        }),
    }
}
pub fn texture(
    device: &Device,
    size: [u32; 3],
    format: TextureFormat,
    samples: u32,
    levels: u32,
) -> Texture {
    let mut usage = TextureUsages::TEXTURE_BINDING | TextureUsages::RENDER_ATTACHMENT;
    if samples == 1 && format != DEPTH {
        usage |= TextureUsages::COPY_DST | TextureUsages::COPY_SRC;
    }
    record_creation();
    device.create_texture(&TextureDescriptor {
        label: None,
        size: extent(size),
        mip_level_count: levels,
        sample_count: samples,
        dimension: TextureDimension::D2,
        format,
        usage,
        view_formats: &[],
        texture_binding_view_dimension: None,
    })
}
pub fn write(queue: &Queue, tex: &Texture, origin: [u32; 3], size: [u32; 3], data: &[u8]) {
    queue.write_texture(
        TexelCopyTextureInfo {
            origin: origin3d(origin),
            ..tex.as_image_copy()
        },
        data,
        TexelCopyBufferLayout {
            offset: 0,
            bytes_per_row: Some(size[0] * 4),
            rows_per_image: Some(size[1]),
        },
        extent(size),
    );
}
pub fn array_view(tex: &Texture) -> TextureView {
    record_creation();
    tex.create_view(&TextureViewDescriptor {
        dimension: Some(TextureViewDimension::D2Array),
        ..Default::default()
    })
}
pub fn level(tex: &Texture, layer: u32, mip: u32) -> TextureView {
    record_creation();
    tex.create_view(&TextureViewDescriptor {
        dimension: Some(TextureViewDimension::D2),
        base_array_layer: layer,
        array_layer_count: Some(1),
        base_mip_level: mip,
        mip_level_count: Some(1),
        ..Default::default()
    })
}
pub fn put(buf: &mut [f32], offset: usize, data: &[f32]) {
    buf[offset..offset + data.len()].copy_from_slice(data);
}
pub fn uint(buf: &mut [f32], offset: usize, data: &[u32]) {
    put(buf, offset, bytemuck::cast_slice(data));
}

fn extent([width, height, depth_or_array_layers]: [u32; 3]) -> Extent3d {
    Extent3d {
        width,
        height,
        depth_or_array_layers,
    }
}
pub fn origin3d([x, y, z]: [u32; 3]) -> Origin3d {
    Origin3d { x, y, z }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Some shaders are only compiled when a scene needs them.
    #[test]
    fn shaders_are_valid() {
        for (name, code) in SHADERS {
            let module = naga::front::wgsl::parse_str(code)
                .unwrap_or_else(|e| panic!("{name}: {}", e.emit_to_string(code)));
            naga::valid::Validator::new(
                naga::valid::ValidationFlags::all(),
                naga::valid::Capabilities::default(),
            )
            .validate(&module)
            .unwrap_or_else(|e| panic!("{name}: {}", e.emit_to_string(code)));
        }
    }
}
