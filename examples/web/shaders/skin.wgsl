// HAnim skinning on the GPU (ADR-0055): the formula in x3d_c.h's
// x3d_session_item_skin, one invocation per vertex, written into the
// placement's own vertex buffer. `indices` holds the corner sources, then the
// source_count + 1 influence offsets, then (joint, weight bits) pairs;
// `bindData` the bind positions, then the corner normals; `pose` the palette,
// the normal palette, then the pre and post displacer offsets.
struct Params { vertexCount : u32, stride : u32, jointCount : u32, sourceCount : u32, flags : u32 };
@group(0) @binding(0) var<uniform> params : Params;
@group(0) @binding(1) var<storage, read_write> vertices : array<f32>;
@group(0) @binding(2) var<storage, read> indices : array<u32>;
@group(0) @binding(3) var<storage, read> bindData : array<f32>;
@group(0) @binding(4) var<storage, read> pose : array<f32>;
fn vec3At(base : u32) -> vec3f { return vec3f(pose[base], pose[base + 1u], pose[base + 2u]); }
fn matrix(j : u32) -> mat4x4f {
  let b = 16u * j;
  return mat4x4f(pose[b], pose[b + 1u], pose[b + 2u], pose[b + 3u], pose[b + 4u], pose[b + 5u], pose[b + 6u], pose[b + 7u],
                 pose[b + 8u], pose[b + 9u], pose[b + 10u], pose[b + 11u], pose[b + 12u], pose[b + 13u], pose[b + 14u], pose[b + 15u]);
}
@compute @workgroup_size(64) fn skin(@builtin(global_invocation_id) id : vec3u) {
  let i = id.x;
  if (i >= params.vertexCount) { return; }
  let s = indices[i];
  if (s == 0xffffffffu) { return; }
  let joints = params.jointCount;
  let normals = (params.flags & 1u) != 0u;
  let displaced = (params.flags & 2u) != 0u;
  let offsets = params.vertexCount;
  let first = indices[offsets + s];
  let last = indices[offsets + s + 1u];
  let pairs = offsets + params.sourceCount + 1u;
  var q = vec3f(bindData[3u * s], bindData[3u * s + 1u], bindData[3u * s + 2u]);
  let displacers = 32u * joints;
  if (displaced) { q += vec3At(displacers + 3u * s); }
  let nb = 3u * (params.sourceCount + i);
  let n0 = select(vec3f(0.0), vec3f(bindData[nb], bindData[nb + 1u], bindData[nb + 2u]), normals);
  var p = q;
  var n = vec3f(0.0);
  if (first < last) {
    p = vec3f(0.0);
    for (var k = first; k < last; k++) {
      let j = indices[pairs + 2u * k];
      if (j >= joints) { continue; }
      let w = bitcast<f32>(indices[pairs + 2u * k + 1u]);
      p += (matrix(j) * vec4f(q, 1.0)).xyz * w;
      n += (matrix(joints + j) * vec4f(n0, 0.0)).xyz * w;
    }
  }
  if (displaced) { p += vec3At(displacers + 3u * (params.sourceCount + s)); }
  let v = i * params.stride;
  vertices[v] = p.x; vertices[v + 1u] = p.y; vertices[v + 2u] = p.z;
  if (normals) {
    var out = n0;
    let l = length(n);
    if (first < last && l > 0.0 && (bitcast<u32>(l) & 0x7f800000u) != 0x7f800000u) { out = n * (1.0 / l); }
    vertices[v + 3u] = out.x; vertices[v + 4u] = out.y; vertices[v + 5u] = out.z;
  }
}
