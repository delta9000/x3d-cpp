// HAnim skinning on the GPU (ADR-0055): the formula in x3d_c.h's
// x3d_session_item_skin, one invocation per vertex, written into the
// placement's own vertex buffer. `indices` holds the corner sources, then the
// source_count + 1 influence offsets, then (joint, weight bits) pairs;
// `bindData` the bind positions, then the corner normals; `pose` the palette,
// the normal palette, then the pre and post displacer offsets.
struct Params { uint vertexCount; uint stride; uint jointCount; uint sourceCount; uint flags;
                // Zero. Set only where SPLIT_PRODUCTS reads it.
                uint zero; };
[[vk::binding(0, 0)]] ConstantBuffer<Params> params;
[[vk::binding(1, 0)]] RWStructuredBuffer<float> vertices;
[[vk::binding(2, 0)]] StructuredBuffer<uint> indices;
[[vk::binding(3, 0)]] StructuredBuffer<float> bindData;
[[vk::binding(4, 0)]] StructuredBuffer<float> pose;
float3 vec3At(uint base) { return float3(pose[base], pose[base + 1u], pose[base + 2u]); }
#ifdef SPLIT_PRODUCTS
// Vulkan drivers may fuse a multiply and an add, and Mesa does. Round every
// product through an opaque integer OR with a uniform zero, so that positions
// and normals keep the CPU skinner's rounding.
float3 exact(float3 v) { return asfloat(asuint(v) | uint3(params.zero)); }
#else
float3 exact(float3 v) { return v; }
#endif
// Matrix j of the palette applied to v, summed in the order of Mat4::transformPoint.
float3 linearPart(uint j, float3 v) {
  let b = 16u * j;
  return exact(vec3At(b) * v.x) + exact(vec3At(b + 4u) * v.y) + exact(vec3At(b + 8u) * v.z);
}
float3 translation(uint j) { return vec3At(16u * j + 12u); }
[shader("compute")] [numthreads(64, 1, 1)]
void skin(uint3 id : SV_DispatchThreadID) {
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
  var q = float3(bindData[3u * s], bindData[3u * s + 1u], bindData[3u * s + 2u]);
  let displacers = 32u * joints;
  if (displaced) { q += vec3At(displacers + 3u * s); }
  let nb = 3u * (params.sourceCount + i);
  let n0 = select(normals, float3(bindData[nb], bindData[nb + 1u], bindData[nb + 2u]), float3(0.0));
  var p = q;
  var n = float3(0.0);
  if (first < last) {
    p = float3(0.0);
    for (uint k = first; k < last; k++) {
      let j = indices[pairs + 2u * k];
      if (j >= joints) { continue; }
      let w = asfloat(indices[pairs + 2u * k + 1u]);
      p += exact((linearPart(j, q) + translation(j)) * w);
      n += exact(linearPart(joints + j, n0) * w);
    }
  }
  if (displaced) { p += vec3At(displacers + 3u * (params.sourceCount + s)); }
  let v = i * params.stride;
  vertices[v] = p.x; vertices[v + 1u] = p.y; vertices[v + 2u] = p.z;
  if (normals) {
    var unit = n0;
    let squares = exact(n * n); let l = sqrt(squares.x + squares.y + squares.z);
    if (first < last && l > 0.0 && (asuint(l) & 0x7f800000u) != 0x7f800000u) { unit = n * (1.0 / l); }
    vertices[v + 3u] = unit.x; vertices[v + 4u] = unit.y; vertices[v + 5u] = unit.z;
  }
}
