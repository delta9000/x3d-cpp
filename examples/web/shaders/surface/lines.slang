implementing surface;
// Rasterizer::stamp: a square of whole pixels centred on each rounded DDA step or point.
[[vk::binding(0, 3)]] StructuredBuffer<float> verts;
[[vk::binding(1, 3)]] StructuredBuffer<uint> indices;
// §12.4.4 linetype: (linetype, run unit), as Rasterizer drawLines carries the pattern along a chain
// of segments; linetype 1 draws solid. Without LINE_PATTERN_WALK the host appends each segment's
// pattern offset in pixels.
[[vk::binding(2, 3)]] StructuredBuffer<float> dash;
// Rasterizer linetypeOn: Table 12.3 runs in units of the line width.
bool linetypeOn(uint lt, float along, float unit) {
  float runs[6] = {}; int n = 0;
  switch (lt) {
    case 2u: { runs = { 8.0, 4.0, 0.0, 0.0, 0.0, 0.0 }; n = 2; break; }
    case 3u: { runs = { 2.0, 3.0, 0.0, 0.0, 0.0, 0.0 }; n = 2; break; }
    case 4u: { runs = { 8.0, 3.0, 2.0, 3.0, 0.0, 0.0 }; n = 4; break; }
    case 5u: { runs = { 8.0, 3.0, 2.0, 3.0, 2.0, 3.0 }; n = 6; break; }
    default: { return true; }
  }
  float period = 0.0;
  for (int i = 0; i < n; i++) { period += runs[i] * unit; }
  var at = max(0.0, along) - floor(max(0.0, along) / period) * period;
  for (int i = 0; i < n; i++) {
    if (at < runs[i] * unit) { return i % 2 == 0; }
    at -= runs[i] * unit;
  }
  return true;
}
struct Prim { float4 clip; float3 posEye; float3 normalEye; float4 color; float fog; float3 world; };
Prim primVertex(uint i) {
  let o = i * STRIDE;
  let p = float3(verts[o], verts[o + 1u], verts[o + 2u]);
  let n = float3(verts[o + 3u], verts[o + 4u], verts[o + 5u]);
  Prim r;
  let world = mul(float4(p, 1.0), itemModel());
  let eye = mul(world, F.view);
  r.world = world.xyz; r.posEye = eye.xyz; r.clip = mul(eye, F.proj);
  r.normalEye = eyeNormal(n);
  r.color = float4(verts[o + 6u], verts[o + 7u], verts[o + 8u], verts[o + 9u]);
  r.fog = verts[o + 10u];
  return r;
}
float lround(float x) { return select(x >= 0.0, floor(x + 0.5), -floor(-x + 0.5)); }
float3 screen(float4 c) { let n = c.xyz * (1.0 / c.w); return float3((n.xy * 0.5 + float2(0.5)) * F.viewport, n.z); }
VOut primOut(float2 px, float z, Prim a, Prim b, float t) {
  VOut o = {};
  o.clip = float4(px / F.viewport * 2.0 - float2(1.0), z, 1.0);
  o.posEye = lerp(a.posEye, b.posEye, t); o.normalEye = lerp(a.normalEye, b.normalEye, t);
  o.color = lerp(a.color, b.color, t); o.fogDepth = lerp(a.fog, b.fog, t); o.posWorld = lerp(a.world, b.world, t);
  o.normalLocal = float3(0.0, 0.0, 1.0);
  return o;
}
VOut culled() { VOut o = {}; o.clip = float4(2.0, 2.0, 2.0, 1.0); return o; }
Prim lerpPrim(Prim a, Prim b, float t) {
  Prim r;
  r.clip = lerp(a.clip, b.clip, t); r.posEye = lerp(a.posEye, b.posEye, t); r.normalEye = lerp(a.normalEye, b.normalEye, t);
  r.color = lerp(a.color, b.color, t); r.fog = lerp(a.fog, b.fog, t); r.world = lerp(a.world, b.world, t);
  return r;
}
float stampSide(float size) {
  return floor(clamp(size, 1.0, 2.0 * max(F.viewport.x, F.viewport.y) + 1.0) + 0.5);
}
float2 corner(uint i) { return float2(float(i & 1u), float(i >> 1u)); }

// Clip a segment to the view volume and take its ends to the screen.
bool clipSegment(uint seg, out Prim fa, out Prim fb, out float3 sa, out float3 sb) {
  fa = {}; fb = {}; sa = float3(0.0); sb = float3(0.0);
  let a = primVertex(indices[2u * seg]); let b = primVertex(indices[2u * seg + 1u]);
  float enter = 0.0; float leave = 1.0;
  for (int k = 0; k < 6; k++) {                 // x, y against w; z against [0, w]
    float da; float db;
    let axis = k / 2; let sg = select((k & 1) == 1, 1.0, -1.0);
    if (axis < 2) { da = a.clip.w + sg * a.clip[axis]; db = b.clip.w + sg * b.clip[axis]; }
    else if (sg < 0.0) { da = a.clip.z; db = b.clip.z; }
    else { da = a.clip.w - a.clip.z; db = b.clip.w - b.clip.z; }
    if (da < 0.0 && db < 0.0) { leave = -1.0; }
    else if (da < 0.0) { enter = max(enter, da / (da - db)); }
    else if (db < 0.0) { leave = min(leave, da / (da - db)); }
  }
  if (enter > leave) { return false; }
  fa = lerpPrim(a, b, enter); fb = lerpPrim(a, b, leave);
  if (!(fa.clip.w > 0.0 && fb.clip.w > 0.0)) { return false; }
  sa = screen(fa.clip); sb = screen(fb.clip);
  return true;
}
#ifdef LINE_PATTERN_WALK
// The length in pixels of the segments before this one in its connected run.
float patternOffset(uint seg) {
  uint first = seg;
  while (first > 0u && indices[2u * first - 1u] == indices[2u * first]) { first--; }
  float distance = 0.0;
  for (uint i = first; i < seg; i++) {
    Prim fa; Prim fb; float3 sa; float3 sb;
    if (clipSegment(i, fa, fb, sa, sb)) { distance += length(sb.xy - sa.xy); }
  }
  return distance;
}
#else
float patternOffset(uint seg) { return dash[2u + seg]; }
#endif
[shader("vertex")]
VOut vsLine(uint vertex : SV_VertexID, uint seg : SV_InstanceID) {
  Prim fa; Prim fb; float3 sa; float3 sb;
  if (!clipSegment(seg, fa, fb, sa, sb)) { return culled(); }
  let steps = max(1u, uint(ceil(max(abs(sb.x - sa.x), abs(sb.y - sa.y)))));
  let step = select(wideLine, vertex / 6u, vertex);
  if (step > steps) { return culled(); }
  let t = float(step) / float(steps);
  let lt = uint(dash[0]);
  if (lt > 1u && !linetypeOn(lt, patternOffset(seg) + t * length(sb.xy - sa.xy), dash[1])) { return culled(); }
  let pz = sa.z + (sb.z - sa.z) * t;
  if (pz <= 0.0 || pz > 1.0) { return culled(); }
  let centre = float2(lround(sa.x + (sb.x - sa.x) * t), lround(sa.y + (sb.y - sa.y) * t));
  var px = centre + 0.5;
  if (wideLine) {
    let side = stampSide(I.lineWidth);
    static const uint corners[6] = { 0u, 1u, 2u, 2u, 1u, 3u };
    px = centre - floor(side * 0.5) + corner(corners[vertex % 6u]) * side;
  }
  return primOut(px, pz, fa, fb, t);
}
[shader("vertex")]
VOut vsPoint(uint vertex : SV_VertexID, uint i : SV_InstanceID) {
  let a = primVertex(indices[i]);
  let c = a.clip;
  if (!(c.w > 0.0) || abs(c.x) > c.w || abs(c.y) > c.w) { return culled(); }
  let s = screen(c);
  if (s.z <= 0.0 || s.z > 1.0) { return culled(); }
  let d = length(a.posEye);
  let att = I.pointAttenuation;
  let denom = att.x + att.y * d + att.z * d * d;
  var size = I.pointMax;
  if (denom > 0.0) {
    let scaled = I.pointScale / denom;
    size = select(scaled < I.pointMin, I.pointMin, min(scaled, I.pointMax));
  }
  if (!(size > 0.0)) { return culled(); }
  let side = stampSide(size);
  let lower = float2(lround(s.x), lround(s.y)) - floor(side * 0.5);
  var o = primOut(lower + corner(vertex) * side, s.z, a, a, 0.0);
  // Constant across both triangles, including when a viewport clips the footprint.
  if (I.pointSprite != 0u) { o.uv01 = float4(lower + F.origin, 1.0 / side, 0.0); }
  return o;
}
