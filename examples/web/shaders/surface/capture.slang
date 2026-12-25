implementing surface;
// Capture lookups magnify interpolation errors. Keep hardware coverage, but
// evaluate the original triangle as Rasterizer::rasterTriangle does. At a
// silhouette the nearest face at a sample can differ from the one at the centre.
struct Triangle {
  float4 clip : SV_Position;
  [[vk::location(0)]] nointerpolation uint3 ids;
  [[vk::location(1)]] nointerpolation uint sampleIndex;
#ifdef INSTANCE_SLOTS
  [[vk::location(7)]] nointerpolation uint slot;
#endif
#ifdef SNAPPED_COVERAGE
  // Each corner is on the edge from vertex ids to vertex ends, at weights.
  [[vk::location(2)]] nointerpolation uint3 ends;
  [[vk::location(3)]] nointerpolation float3 weights;
  [[vk::location(4)]] nointerpolation float4 screen0;
  [[vk::location(5)]] nointerpolation float4 screen1;
  [[vk::location(6)]] nointerpolation float4 screen2;
#endif
};
[shader("vertex")]
Triangle vsCapture(uint i : SV_VertexID, uint instance : SV_InstanceID) {
  Triangle t = {};
#ifdef INSTANCE_SLOTS
  // One draw covers many placements, in a single-sampled target.
  placement = slots[instance];
  t.slot = placement;
#else
  t.sampleIndex = instance;
#endif
#ifdef SNAPPED_COVERAGE
  let first = (i / 6u) * 3u;
#else
  let first = i - i % 3u;
#endif
  var ids = uint3(first, first + 1u, first + 2u);
  if (I.indexed != 0u) { ids = uint3(indices[ids.x], indices[ids.y], indices[ids.z]); }
#ifdef SNAPPED_COVERAGE
  clipTriangle(ids, i, t);
#else
  t.ids = ids;
  t.clip = captureVertex(ids[i % 3u]).clip;
#endif
  return t;
}
// Where float k of vertex i is. One set of 3D coordinates stands for all four.
uint vertexFloat(uint i, uint k) {
  if (wideVertex) { return i * WIDE_STRIDE + k; }
  return i * STRIDE + select(k < STRIDE, k, TC3 + (k - TC3) % 3u);
}
// Float k of vertex i, a texture coordinate times its weight.
float vertexValue(uint i, uint k) {
  let value = verts[vertexFloat(i, k)];
  if (!wideVertex || (I.coords3 & WEIGHTED_COORDS) == 0u || k < 11u || k >= TC_WEIGHTS) { return value; }
  return value * verts[vertexFloat(i, TC_WEIGHTS + select(k < TC3, (k - 11u) / 2u, (k - TC3) / 3u))];
}
#ifdef SNAPPED_COVERAGE
// The vertex at t on the edge from vertex i to vertex j.
VOut edgeVertex(uint i, uint j, float t) {
  float d[WIDE_STRIDE];
  for (uint k = 0u; k < WIDE_STRIDE; k++) {
    let a = vertexValue(i, k);
    d[k] = a + (vertexValue(j, k) - a) * t;
  }
  return unpackVertex(d);
}
#endif
VOut captureVertex(uint i) {
  float d[WIDE_STRIDE];
  for (uint k = 0u; k < WIDE_STRIDE; k++) { d[k] = vertexValue(i, k); }
  return unpackVertex(d);
}
VOut unpackVertex(float d[WIDE_STRIDE]) {
  float3 tc3[4];
  for (uint k = 0u; k < 4u; k++) { let at = TC3 + 3u * k; tc3[k] = float3(d[at], d[at + 1u], d[at + 2u]); }
  return triangleVertex(float3(d[0], d[1], d[2]), float3(d[3], d[4], d[5]), float4(d[6], d[7], d[8], d[9]), d[10],
    float4(d[11], d[12], d[13], d[14]), float4(d[15], d[16], d[17], d[18]), tc3, float4(d[31], d[32], d[33], d[34]));
}
#ifdef CORNER_SQUARES
// A square of cornerSide pixels around each vertex of a mesh of triangles.
[shader("vertex")]
VOut vsCorner(uint i : SV_VertexID, uint instance : SV_InstanceID) {
#ifdef INSTANCE_SLOTS
  placement = slots[instance];
#endif
  var o = captureVertex(i / 6u);
#ifdef INSTANCED
  o.slot = placement;
#endif
  static const uint corners[6] = { 0u, 1u, 2u, 2u, 1u, 3u };
  o.clip.xy += (corner(corners[i % 6u]) - 0.5) * 2.0 * cornerSide / F.viewport * o.clip.w;
  return o;
}
#endif
float4 captureScreen(float4 c) {
  let iw = 1.0 / select(c.w != 0.0, c.w, 1e-12);
  let n = c.xyz * iw;
  return float4(F.origin + (n.xy * 0.5 + 0.5) * F.viewport, n.z, iw);
}
float edge(float2 a, float2 b, float2 p) {
  return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}
float3 edges(float2 a, float2 b, float2 c, float2 p) {
  return float3(edge(b, c, p), edge(c, a, p), edge(a, b, p));
}
// Draw one instance per sample. PER_SAMPLE_CAPTURE shades at the sample rate and
// keeps the instance's own sample: naga's SPIR-V writer declares a sample mask as
// a scalar, which Vulkan rejects (VUID-SampleMask-SampleMask-04359).
struct Fragment {
  [[vk::location(0)]] float4 color;
  float depth : SV_Depth;
#ifndef PER_SAMPLE_CAPTURE
  uint mask : SV_Coverage;
#endif
};
#ifdef PER_SAMPLE_CAPTURE
[shader("fragment")]
Fragment fsCapture(Triangle t, bool front : SV_IsFrontFace, uint sampleIndex : SV_SampleIndex) {
  let r = capture(t, front);
  // Discard after shading, as shade does for LATE_DISCARD.
  if (msaa && sampleIndex != t.sampleIndex) { discard; }
  return r;
}
#else
[shader("fragment")]
Fragment fsCapture(Triangle t, bool front : SV_IsFrontFace) {
  var r = capture(t, front);
  r.mask = 1u << t.sampleIndex;
  return r;
}
#endif
Fragment capture(Triangle t, bool front) {
#ifdef INSTANCE_SLOTS
  placement = t.slot;
#endif
#ifdef SNAPPED_COVERAGE
  let A = edgeVertex(t.ids.x, t.ends.x, t.weights.x);
  let B = edgeVertex(t.ids.y, t.ends.y, t.weights.y);
  let C = edgeVertex(t.ids.z, t.ends.z, t.weights.z);
  let a = t.screen0; let b = t.screen1; let c = t.screen2;
#else
  let A = captureVertex(t.ids.x); let B = captureVertex(t.ids.y); let C = captureVertex(t.ids.z);
  let a = captureScreen(A.clip); let b = captureScreen(B.clip); let c = captureScreen(C.clip);
#endif
  let area = edge(a.xy, b.xy, c.xy);
  if (abs(area) < 1e-9) { discard; }
  let inv = 1.0 / area;
  let pixel = floor(t.clip.xy) + 0.5;
  let p = float2(pixel.x, float(I.framebufferHeight) - pixel.y);
  let r = edges(a.xy, b.xy, c.xy, p) * inv * float3(a.w, b.w, c.w);
  let iw = r.x + r.y + r.z;
  let w = select(abs(iw) > 1e-12, 1.0 / iw, 0.0);
  VOut v = {};
  v.clip = float4(pixel, t.clip.zw);
  v.posEye = (A.posEye * r.x + B.posEye * r.y + C.posEye * r.z) * w;
  v.normalEye = (A.normalEye * r.x + B.normalEye * r.y + C.normalEye * r.z) * w;
  v.color = (A.color * r.x + B.color * r.y + C.color * r.z) * w;
  v.posWorld = (A.posWorld * r.x + B.posWorld * r.y + C.posWorld * r.z) * w;
  v.fogDepth = (A.fogDepth * r.x + B.fogDepth * r.y + C.fogDepth * r.z) * w;
  v.uv01 = (A.uv01 * r.x + B.uv01 * r.y + C.uv01 * r.z) * w;
  v.uv23 = (A.uv23 * r.x + B.uv23 * r.y + C.uv23 * r.z) * w;
  v.posLocal = (A.posLocal * r.x + B.posLocal * r.y + C.posLocal * r.z) * w;
  v.normalLocal = (A.normalLocal * r.x + B.normalLocal * r.y + C.normalLocal * r.z) * w;
  v.tc3a = (A.tc3a * r.x + B.tc3a * r.y + C.tc3a * r.z) * w;
  v.tc3b = (A.tc3b * r.x + B.tc3b * r.y + C.tc3b * r.z) * w;
  v.tc3c = (A.tc3c * r.x + B.tc3c * r.y + C.tc3c * r.z) * w;
  v.tc3d = (A.tc3d * r.x + B.tc3d * r.y + C.tc3d * r.z) * w;
  v.weights = (A.weights * r.x + B.weights * r.y + C.weights * r.z) * w;
  // Framebuffer::kOffsets4 relative to the centre, in bottom-up coordinates.
  static const float2 offsets[4] = { float2(-0.125, 0.375), float2(0.375, 0.125), float2(-0.375, -0.125), float2(0.125, -0.375) };
  let s = edges(a.xy, b.xy, c.xy, p + select(msaa, offsets[t.sampleIndex], float2(0.0))) * inv;
  // Affine z/w in screen space. Constant planes stay exact on shared samples.
  let depth = a.z + s.y * (b.z - a.z) + s.z * (c.z - a.z);
  Fragment o = {};
  o.color = primColor(triangleColor(v, front));
  o.depth = depth;
  return o;
}
