struct VLight { a : vec4f, color : vec4f, ldir : vec4f, lpos : vec4f, wpos : vec4f, wdir : vec4f, atten : vec4f, worldToFalloff : mat3x3f };
struct VTex { dims : vec3u, base : u32, components : u32 };
struct VStyle { v : array<vec4f, 14>, density : i32, first : u32, count : u32 };
struct Vol {
  invVP : mat4x4f, invWorld : mat4x4f, world : mat4x4f,
  region : vec4f,                 // framebuffer x, top y, width, height
  dims : vec4f,                   // box size, kind
  ids : vec4f,                    // voxels, gradients, segment identifiers, light count
  iso : vec4f,                    // surface tolerance, iso value count, top-level style count
  disabled : array<vec4u, 2>,     // one bit per 8-bit segment identifier
  fog : vec4f,                    // colour, type (0 none, 1 LINEAR, 2 EXPONENTIAL)
  eye : vec4f,                    // world position, fog visibilityRange
  lights : array<VLight>,
};
@group(0) @binding(0) var<storage, read> V : Vol;
@group(0) @binding(1) var atlas : texture_2d_array<f32>;
