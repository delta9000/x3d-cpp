//! What to draw: the placements of the running world and what changed since the last frame.
use crate::{
    document::{text, view_text},
    error::{Result, Status, check, out, ptr_out, sized},
    nodes::Node,
    session::{Session, strings},
    sys::*,
};
use std::{marker::PhantomData, ops::Deref, ptr, slice};

/// What a tick changed for a renderer. An item is one placement of a Shape,
/// named by a number that a later item can have again. Take `removed` out before
/// putting `added` in.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Changes {
    pub added: Vec<u32>,
    pub removed: Vec<u32>,
    /// Items with another [`Session::item_transform`].
    pub updated_transform: Vec<u32>,
    /// Items with another [`Session::item_mesh`].
    pub updated_geometry: Vec<u32>,
    /// Skinned items with another [`Session::item_deformed_mesh`]. An item in
    /// `added` has a pose already and is not repeated here. One in
    /// `updated_geometry` can be.
    pub updated_skin_pose: Vec<u32>,
    /// Items with another [`Session::item_material`] or item info.
    pub updated_material: Vec<u32>,
    pub camera_changed: bool,
    pub background_changed: bool,
    pub fog_changed: bool,
    /// Read [`Session::lights`] and every item's [`Session::item_lights`] again.
    pub lights_changed: bool,
    /// The world is too big, and this is a part of it.
    pub truncated: bool,
    /// Why every item is in `removed` and again in `added`, one of
    /// `sys::X3D_REPLACEMENT_*`, else 0.
    pub replacement: x3d_replacement_reason,
}

/// One node on the way from a root node to a Shape.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Step {
    /// `None` inside a StaticGroup.
    pub node: Option<Node>,
    /// Its DEF name, or empty.
    pub def: String,
    /// The parent's field it is in, empty for a root node.
    pub field: String,
    /// Its place in that field or among the root nodes.
    pub index: usize,
    /// An Inline: the next step is a root node of its scene.
    pub enters_inline: bool,
    /// The PROTO it is an instance of, or empty.
    pub proto_name: String,
}

// Each owns what the library gave, and frees it.
macro_rules! owned {
    ($name:ident, $raw:ty, $free:ident) => {
        impl Drop for $name {
            fn drop(&mut self) {
                unsafe { $free(self.raw) }
            }
        }
        // SAFETY: a copy of its own that nothing changes.
        unsafe impl Send for $name {}
        unsafe impl Sync for $name {}
        impl $name {
            /// The handle for a `sys` call.
            pub fn as_ptr(&self) -> *const $raw {
                self.raw
            }
        }
    };
}

/// The vertices of an item, in its own coordinates. It outlives the item and
/// the session. The other members of `sys::x3d_mesh_data`, such as `topology`,
/// `ccw` and `solid`, can be read from it directly.
pub struct Mesh {
    raw: *mut x3d_mesh,
    data: x3d_mesh_data,
}
owned!(Mesh, x3d_mesh, x3d_mesh_free);
impl Deref for Mesh {
    type Target = x3d_mesh_data;
    fn deref(&self) -> &x3d_mesh_data {
        &self.data
    }
}
impl Mesh {
    /// SAFETY: a mesh that the library gave to its caller.
    unsafe fn new(raw: *mut x3d_mesh) -> Result<Self> {
        let mut mesh = Self {
            raw,
            data: Default::default(),
        };
        mesh.data = sized(|p, n| unsafe { x3d_mesh_view(raw, p, n) })?;
        Ok(mesh)
    }
    fn stream<const N: usize>(&self, data: *const f32) -> Option<&[[f32; N]]> {
        // SAFETY: a stream has N floats for each vertex and lives as long as the mesh.
        (!data.is_null())
            .then(|| unsafe { slice::from_raw_parts(data.cast(), self.data.vertex_count) })
    }
    pub fn positions(&self) -> &[[f32; 3]] {
        self.stream(self.data.positions).unwrap_or(&[])
    }
    pub fn normals(&self) -> Option<&[[f32; 3]]> {
        self.stream(self.data.normals)
    }
    /// Three for a triangle, two for a line, one for a point, as `topology` says.
    pub fn indices(&self) -> &[u32] {
        if self.data.indices.is_null() {
            return &[];
        }
        // SAFETY: as for a stream.
        unsafe { slice::from_raw_parts(self.data.indices, self.data.index_count) }
    }
    /// Set 0, or places in the glyph atlas where `glyph_mesh` is 1.
    pub fn texcoords(&self) -> Option<&[[f32; 2]]> {
        self.stream(self.data.texcoords)
    }
    /// The set that the `texcoord_set` of a [`Texture`] names.
    pub fn texcoord_set(&self, set: usize) -> Option<&[[f32; 2]]> {
        let mut data = ptr::null();
        check(unsafe { x3d_mesh_texcoord_set_at(self.raw, set, &mut data) }).ok()?;
        self.stream(data)
    }
    /// RGBA. The fourth number counts where `color_alpha` is 1.
    pub fn colors(&self) -> Option<&[[f32; 4]]> {
        self.stream(self.data.colors)
    }
    /// The direction, then the sign of the bitangent.
    pub fn tangents(&self) -> Option<&[[f32; 4]]> {
        self.stream(self.data.tangents)
    }
    /// How much of the fog's colour each vertex has.
    pub fn fog_depths(&self) -> Option<&[f32]> {
        Some(self.stream::<1>(self.data.fog_depths)?.as_flattened())
    }
}

/// A texture of a [`Material`], or a face of an [`Environment`]'s Background.
/// The members of `sys::x3d_texture_data`, such as `slot`, `texcoord_set` and
/// `boundary_mode`, can be read from it directly.
pub struct Texture<'a> {
    data: x3d_texture_data,
    owner: PhantomData<&'a ()>,
}
impl Deref for Texture<'_> {
    type Target = x3d_texture_data;
    fn deref(&self) -> &x3d_texture_data {
        &self.data
    }
}
impl<'a> Texture<'a> {
    fn new(data: x3d_texture_data) -> Self {
        let owner = PhantomData;
        Self { data, owner }
    }
    /// RGBA8, rows from the bottom up, of `width`, `height` and `depth`. `None`
    /// where the host loads [`Texture::urls`] itself.
    pub fn pixels(&self) -> Option<&'a [u8]> {
        let d = &self.data;
        let size = d.width as usize * d.height as usize * d.depth.max(1) as usize * 4;
        // SAFETY: the pixels live as long as what the texture came from.
        (!d.rgba.is_null()).then(|| unsafe { slice::from_raw_parts(d.rgba, size) })
    }
    /// The files of an ImageTexture or MovieTexture in order of preference,
    /// relative to [`Texture::base`].
    pub fn urls(&self) -> Vec<String> {
        // SAFETY: as for the pixels.
        unsafe { strings(self.data.urls, self.data.url_count) }
    }
    pub fn base(&self) -> String {
        // SAFETY: as for the pixels.
        unsafe { text(self.data.base_url) }
    }
    /// How a MultiTexture combines this stage, else empty.
    pub fn multi_mode(&self) -> String {
        // SAFETY: as for the pixels.
        unsafe { text(self.data.multi_mode) }
    }
}

/// The look of an item. It outlives the item and the session.
pub struct Material {
    raw: *mut x3d_material,
    data: x3d_material_data,
}
owned!(Material, x3d_material, x3d_material_free);
impl Deref for Material {
    type Target = x3d_material_data;
    fn deref(&self) -> &x3d_material_data {
        &self.data
    }
}
/// The other side of a [`Material`].
pub struct BackMaterial<'a> {
    raw: *const x3d_material,
    data: x3d_material_data,
    owner: PhantomData<&'a Material>,
}
impl Deref for BackMaterial<'_> {
    type Target = x3d_material_data;
    fn deref(&self) -> &x3d_material_data {
        &self.data
    }
}
// SAFETY: a live material.
unsafe fn textures<'a>(raw: *const x3d_material, count: usize) -> Result<Vec<Texture<'a>>> {
    let texture = |i| sized(|p, n| unsafe { x3d_material_texture_at(raw, i, p, n) });
    (0..count).map(|i| Ok(Texture::new(texture(i)?))).collect()
}
impl Material {
    pub fn textures(&self) -> Result<Vec<Texture<'_>>> {
        unsafe { textures(self.raw, self.data.texture_count) }
    }
    /// The faces of a composed cube map or the slices of a composed volume, for
    /// the texture at `index`.
    pub fn stages(&self, index: usize) -> Result<Vec<Texture<'_>>> {
        let whole = sized::<x3d_texture_data>(|p, n| unsafe {
            x3d_material_texture_at(self.raw, index, p, n)
        })?;
        let stage =
            |i| sized(|p, n| unsafe { x3d_material_texture_stage_at(self.raw, index, i, p, n) });
        (0..whole.stage_count)
            .map(|i| Ok(Texture::new(stage(i)?)))
            .collect()
    }
    /// `Appearance.backMaterial`, where there is one.
    pub fn back(&self) -> Result<Option<BackMaterial<'_>>> {
        if self.data.has_back_material == 0 {
            return Ok(None);
        }
        let mut raw = ptr::null();
        check(unsafe { x3d_material_back(self.raw, &mut raw) })?;
        Ok(Some(BackMaterial {
            raw,
            data: sized(|p, n| unsafe { x3d_material_view(raw, p, n) })?,
            owner: PhantomData,
        }))
    }
}
impl<'a> BackMaterial<'a> {
    pub fn textures(&self) -> Result<Vec<Texture<'a>>> {
        unsafe { textures(self.raw, self.data.texture_count) }
    }
}

/// The Background, Fog and headlight of a layer. The other members of
/// `sys::x3d_environment_data` can be read from it directly.
pub struct Environment {
    raw: *mut x3d_environment,
    data: x3d_environment_data,
}
owned!(Environment, x3d_environment, x3d_environment_free);
impl Deref for Environment {
    type Target = x3d_environment_data;
    fn deref(&self) -> &x3d_environment_data {
        &self.data
    }
}
impl Environment {
    fn new(raw: *mut x3d_environment) -> Result<Self> {
        let mut environment = Self {
            raw,
            data: Default::default(),
        };
        environment.data = sized(|p, n| unsafe { x3d_environment_view(raw, p, n) })?;
        Ok(environment)
    }
    fn list<T>(&self, data: *const f32, count: usize) -> &[T] {
        if data.is_null() {
            return &[];
        }
        // SAFETY: `count` colours or angles, which live as long as the environment.
        unsafe { slice::from_raw_parts(data.cast(), count) }
    }
    /// From straight up to straight down, with an angle for each colour but the
    /// first. The lengths are as authored, so either list can be too short.
    pub fn sky(&self) -> (&[[f32; 3]], &[f32]) {
        let d = &self.data;
        (
            self.list(d.sky_color, d.sky_color_count),
            self.list(d.sky_angle, d.sky_angle_count),
        )
    }
    /// From straight down up, with an angle for each colour but the
    /// first. The lengths are as authored, so either list can be too short.
    pub fn ground(&self) -> (&[[f32; 3]], &[f32]) {
        let d = &self.data;
        (
            self.list(d.ground_color, d.ground_color_count),
            self.list(d.ground_angle, d.ground_angle_count),
        )
    }
    /// The picture on a side of the Background, 0 to 5: front, back, left,
    /// right, top, bottom.
    pub fn face(&self, side: usize) -> Result<Option<Texture<'_>>> {
        let face = sized(|p, n| unsafe { x3d_environment_face(self.raw, side, p, n) });
        match face {
            Ok(data) => Ok(Some(Texture::new(data))),
            Err(e) if e.status == Status::NotFound => Ok(None),
            Err(e) => Err(e),
        }
    }
}

/// One layer to draw, over the ones before it.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Layer {
    /// What the `layer` of an [`Session::item_info`] says for its items.
    pub ordinal: i32,
    /// Left, right, bottom and top as parts of the surface.
    pub viewport: [f32; 4],
    /// The layer that navigation moves in.
    pub active: bool,
    /// Shine a light from the viewer.
    pub headlight: bool,
}

// A list that a call with room for none gives the length of.
fn all<T: Clone + Default>(
    call: impl Fn(*mut T, usize, *mut usize) -> x3d_status,
) -> Result<Vec<T>> {
    let mut list = Vec::new();
    loop {
        let count = out(|count| call(list.as_mut_ptr(), list.len(), count))?;
        if count <= list.len() {
            list.truncate(count);
            return Ok(list);
        }
        list.resize(count, T::default());
    }
}

impl Session {
    /// Every item of the world, in `added`. The first call, and one after the
    /// renderer has lost track.
    pub fn snapshot(&mut self) -> Result<Changes> {
        self.changes(x3d_session_snapshot)
    }
    /// What changed since the last snapshot or delta. Call it after each tick:
    /// one that is left out costs a `replacement`.
    pub fn delta(&mut self) -> Result<Changes> {
        self.changes(x3d_session_delta)
    }
    fn changes(
        &mut self,
        take: unsafe extern "C" fn(*mut x3d_session, u32, *mut *mut x3d_delta) -> x3d_status,
    ) -> Result<Changes> {
        struct Delta(*mut x3d_delta);
        impl Drop for Delta {
            fn drop(&mut self) {
                unsafe { x3d_delta_free(self.0) }
            }
        }
        let delta = Delta(ptr_out(|p| unsafe {
            take(self.as_ptr(), X3D_VIEW_NONE, p)
        })?);
        let c = sized::<x3d_render_changes>(|p, n| unsafe { x3d_delta_view(delta.0, p, n) })?;
        let ids = |ids: x3d_item_ids| {
            if ids.data.is_null() {
                return Vec::new();
            }
            // SAFETY: `count` numbers that live as long as the delta.
            unsafe { slice::from_raw_parts(ids.data, ids.count) }.to_vec()
        };
        Ok(Changes {
            added: ids(c.added),
            removed: ids(c.removed),
            updated_transform: ids(c.updated_transform),
            updated_geometry: ids(c.updated_geometry),
            updated_skin_pose: ids(c.updated_skin_pose),
            updated_material: ids(c.updated_material),
            camera_changed: c.camera_changed != 0,
            background_changed: c.background_changed != 0,
            fog_changed: c.fog_changed != 0,
            lights_changed: c.lights_changed != 0,
            truncated: c.truncated != 0,
            replacement: c.replacement,
        })
    }

    /// Every item in the order to draw them in. It changes with
    /// [`Changes::added`].
    pub fn item_order(&self) -> Result<Vec<u32>> {
        all(|p, n, count| unsafe { x3d_session_item_order(self.as_ptr(), p, n, count) })
    }
    /// The item's layer, bounds, clip planes and what else places it.
    pub fn item_info(&self, item: u32) -> Result<x3d_item_info> {
        sized(|p, n| unsafe { x3d_session_item_info(self.as_ptr(), item, p, n) })
    }
    /// The item's coordinates to the world's, column-major.
    pub fn item_transform(&self, item: u32) -> Result<[f32; 16]> {
        let mut matrix = [0.; 16];
        check(unsafe { x3d_session_item_transform(self.as_ptr(), item, matrix.as_mut_ptr()) })?;
        Ok(matrix)
    }
    /// The item's vertices. Items with equal `mesh_source` and `mesh_version`
    /// in [`Session::item_info`] have the same. It is
    /// not in the pose of an H-Anim skeleton, and has no vertices for
    /// particles, and is the box of a volume: see `kind` in [`Session::item_info`].
    pub fn item_mesh(&self, item: u32) -> Result<Mesh> {
        let mesh = ptr_out(|p| unsafe { x3d_session_item_mesh(self.as_ptr(), item, p) })?;
        unsafe { Mesh::new(mesh) }
    }
    /// Whether the item has a skin on an H-Anim skeleton: draw its
    /// [`Session::item_deformed_mesh`], which no other item shares.
    pub fn item_skinned(&self, item: u32) -> Result<bool> {
        match ptr_out(|p| unsafe { x3d_session_item_skin(self.as_ptr(), item, p) }) {
            Ok(skin) => {
                // SAFETY: just made, and used nowhere else.
                unsafe { x3d_skin_free(skin) };
                Ok(true)
            }
            Err(e) if e.status == Status::Argument => Ok(false),
            Err(e) => Err(e),
        }
    }
    /// The item's vertices in the pose of its H-Anim skeleton, else
    /// [`Session::item_mesh`].
    pub fn item_deformed_mesh(&self, item: u32) -> Result<Mesh> {
        let mesh = ptr_out(|p| unsafe { x3d_session_item_deformed_mesh(self.as_ptr(), item, p) })?;
        unsafe { Mesh::new(mesh) }
    }
    pub fn item_material(&self, item: u32) -> Result<Material> {
        let raw = ptr_out(|p| unsafe { x3d_session_item_material(self.as_ptr(), item, p) })?;
        let mut material = Material {
            raw,
            data: Default::default(),
        };
        material.data = sized(|p, n| unsafe { x3d_material_view(raw, p, n) })?;
        Ok(material)
    }
    /// The nodes an item comes from, from a root node to its Shape.
    /// [`Status::Detached`] when an edit since the last snapshot or delta moved
    /// one of them.
    pub fn item_path(&self, item: u32) -> Result<Vec<Step>> {
        let mut path = ptr::null();
        let count =
            out(|count| unsafe { x3d_session_item_path(self.as_ptr(), item, &mut path, count) })?;
        // SAFETY: the steps last until the next call that asks for a path or
        // changes the world.
        Ok(unsafe { self.steps(path, count) })
    }
    /// SAFETY: `count` live steps of this session.
    pub(crate) unsafe fn steps(&self, path: *const x3d_pick_step, count: usize) -> Vec<Step> {
        if path.is_null() {
            return Vec::new();
        }
        let step = |s: &x3d_pick_step| unsafe {
            Step {
                node: (!s.node.is_null()).then(|| self.node(s.node)),
                def: view_text(s.def),
                field: view_text(s.field),
                index: s.index,
                enters_inline: s.enters_inline != 0,
                proto_name: view_text(s.proto_name),
            }
        };
        unsafe { slice::from_raw_parts(path, count) }
            .iter()
            .map(step)
            .collect()
    }

    /// The lights of the world. The headlight is apart: [`Layer::headlight`].
    pub fn lights(&self) -> Result<Vec<x3d_light_data>> {
        struct Lights(*mut x3d_lights);
        impl Drop for Lights {
            fn drop(&mut self) {
                unsafe { x3d_lights_free(self.0) }
            }
        }
        let lights = Lights(ptr_out(|p| unsafe {
            x3d_session_lights(self.as_ptr(), p)
        })?);
        let count = out(|p| unsafe { x3d_lights_count(lights.0, p) })?;
        (0..count)
            .map(|i| sized(|p, n| unsafe { x3d_lights_at(lights.0, i, p, n) }))
            .collect()
    }
    /// Which of [`Session::lights`] reach an item.
    pub fn item_lights(&self, item: u32) -> Result<Vec<u32>> {
        all(|p, n, count| unsafe { x3d_session_item_lights(self.as_ptr(), item, p, n, count) })
    }

    /// The layers to draw, from back to front. There is one without a LayerSet.
    pub fn layers(&self) -> Result<Vec<Layer>> {
        let count = out(|p| unsafe { x3d_session_layer_count(self.as_ptr(), p) })?;
        (0..count)
            .map(|i| {
                let l = sized::<x3d_layer_data>(|p, n| unsafe {
                    x3d_session_layer_at(self.as_ptr(), i, p, n)
                })?;
                Ok(Layer {
                    ordinal: l.ordinal,
                    viewport: l.viewport,
                    active: l.active != 0,
                    headlight: l.headlight != 0,
                })
            })
            .collect()
    }
    /// The camera of the layer at `index` of [`Session::layers`].
    pub fn layer_camera(&self, index: usize) -> Result<x3d_camera_data> {
        sized(|p, n| unsafe { x3d_session_layer_camera(self.as_ptr(), index, p, n) })
    }
    /// The Background and Fog of the layer at `index` of [`Session::layers`].
    pub fn layer_environment(&self, index: usize) -> Result<Environment> {
        Environment::new(ptr_out(|p| unsafe {
            x3d_session_layer_environment(self.as_ptr(), index, p)
        })?)
    }
}

/// The projection of a camera, column-major: the near plane is at depth 1 and the
/// far plane at 0, as wgpu, Vulkan, Metal and Direct3D take depth.
pub fn projection(camera: &x3d_camera_data, aspect: f32) -> Result<[f32; 16]> {
    let mut matrix = [0.; 16];
    let size = size_of::<x3d_camera_data>();
    check(unsafe { x3d_reverse_projection(camera, size, aspect, matrix.as_mut_ptr()) })?;
    Ok(matrix)
}
