// Rasterizer::stamp: a square of whole pixels centred on each rounded DDA step or point.
override wideLine : bool = false;
@group(3) @binding(0) var<storage, read> verts : array<f32>;
@group(3) @binding(1) var<storage, read> indices : array<u32>;
// §12.4.4 linetype: (linetype, run unit, then each segment's pattern offset in pixels), as Rasterizer drawLines
// carries the pattern along a chain of segments; linetype 1 draws solid.
@group(3) @binding(2) var<storage, read> dash : array<f32>;
// Rasterizer linetypeOn: Table 12.3 runs in units of the line width.
fn linetypeOn(lt : u32, along : f32, unit : f32) -> bool {
  var runs = array<f32, 6>(0.0, 0.0, 0.0, 0.0, 0.0, 0.0); var n = 0;
  switch lt {
    case 2u: { runs = array<f32, 6>(8.0, 4.0, 0.0, 0.0, 0.0, 0.0); n = 2; }
    case 3u: { runs = array<f32, 6>(2.0, 3.0, 0.0, 0.0, 0.0, 0.0); n = 2; }
    case 4u: { runs = array<f32, 6>(8.0, 3.0, 2.0, 3.0, 0.0, 0.0); n = 4; }
    case 5u: { runs = array<f32, 6>(8.0, 3.0, 2.0, 3.0, 2.0, 3.0); n = 6; }
    default: { return true; }
  }
  var period = 0.0;
  for (var i = 0; i < n; i++) { period += runs[i] * unit; }
  var at = max(0.0, along) - floor(max(0.0, along) / period) * period;
  for (var i = 0; i < n; i++) {
    if (at < runs[i] * unit) { return i % 2 == 0; }
    at -= runs[i] * unit;
  }
  return true;
}
struct Prim { clip : vec4f, posEye : vec3f, normalEye : vec3f, color : vec4f, fog : f32, world : vec3f };
fn primVertex(i : u32) -> Prim {
  let o = i * STRIDE;
  let p = vec3f(verts[o], verts[o + 1u], verts[o + 2u]);
  let n = vec3f(verts[o + 3u], verts[o + 4u], verts[o + 5u]);
  var r : Prim;
  let world = I.model * vec4f(p, 1.0);
  let eye = F.view * world;
  r.world = world.xyz; r.posEye = eye.xyz; r.clip = F.proj * eye;
  r.normalEye = eyeNormal(n);
  r.color = vec4f(verts[o + 6u], verts[o + 7u], verts[o + 8u], verts[o + 9u]);
  r.fog = verts[o + 10u];
  return r;
}
fn lround(x : f32) -> f32 { return select(-floor(-x + 0.5), floor(x + 0.5), x >= 0.0); }
fn screen(c : vec4f) -> vec3f { let n = c.xyz * (1.0 / c.w); return vec3f((n.xy * 0.5 + vec2f(0.5)) * F.viewport, n.z); }
fn primOut(px : vec2f, z : f32, a : Prim, b : Prim, t : f32) -> VOut {
  var o : VOut;
  o.clip = vec4f(px / F.viewport * 2.0 - vec2f(1.0), z, 1.0);
  o.posEye = mix(a.posEye, b.posEye, t); o.normalEye = mix(a.normalEye, b.normalEye, t);
  o.color = mix(a.color, b.color, t); o.fogDepth = mix(a.fog, b.fog, t); o.posWorld = mix(a.world, b.world, t);
  o.normalLocal = vec3f(0.0, 0.0, 1.0);
  return o;
}
fn culled() -> VOut { var o : VOut; o.clip = vec4f(2.0, 2.0, 2.0, 1.0); return o; }
fn lerpPrim(a : Prim, b : Prim, t : f32) -> Prim {
  var r : Prim;
  r.clip = mix(a.clip, b.clip, t); r.posEye = mix(a.posEye, b.posEye, t); r.normalEye = mix(a.normalEye, b.normalEye, t);
  r.color = mix(a.color, b.color, t); r.fog = mix(a.fog, b.fog, t); r.world = mix(a.world, b.world, t);
  return r;
}
fn stampSide(size : f32) -> f32 {
  return floor(clamp(size, 1.0, 2.0 * max(F.viewport.x, F.viewport.y) + 1.0) + 0.5);
}
fn corner(i : u32) -> vec2f { return vec2f(f32(i & 1u), f32(i >> 1u)); }

@vertex fn vsLine(@builtin(vertex_index) vertex : u32, @builtin(instance_index) seg : u32) -> VOut {
  let a = primVertex(indices[2u * seg]); let b = primVertex(indices[2u * seg + 1u]);
  var enter = 0.0; var leave = 1.0;
  for (var k = 0; k < 6; k++) {                 // x, y against w; z against [0, w]
    var da : f32; var db : f32;
    let axis = k / 2; let sg = select(-1.0, 1.0, (k & 1) == 1);
    if (axis < 2) { da = a.clip.w + sg * a.clip[axis]; db = b.clip.w + sg * b.clip[axis]; }
    else if (sg < 0.0) { da = a.clip.z; db = b.clip.z; }
    else { da = a.clip.w - a.clip.z; db = b.clip.w - b.clip.z; }
    if (da < 0.0 && db < 0.0) { leave = -1.0; }
    else if (da < 0.0) { enter = max(enter, da / (da - db)); }
    else if (db < 0.0) { leave = min(leave, da / (da - db)); }
  }
  if (enter > leave) { return culled(); }
  let fa = lerpPrim(a, b, enter); let fb = lerpPrim(a, b, leave);
  if (!(fa.clip.w > 0.0 && fb.clip.w > 0.0)) { return culled(); }
  let sa = screen(fa.clip); let sb = screen(fb.clip);
  let steps = max(1u, u32(ceil(max(abs(sb.x - sa.x), abs(sb.y - sa.y)))));
  let step = select(vertex, vertex / 6u, wideLine);
  if (step > steps) { return culled(); }
  let t = f32(step) / f32(steps);
  let lt = u32(dash[0]);
  if (lt > 1u && !linetypeOn(lt, dash[2u + seg] + t * length(sb.xy - sa.xy), dash[1])) { return culled(); }
  let pz = sa.z + (sb.z - sa.z) * t;
  if (pz <= 0.0 || pz > 1.0) { return culled(); }
  let centre = vec2f(lround(sa.x + (sb.x - sa.x) * t), lround(sa.y + (sb.y - sa.y) * t));
  var px = centre + 0.5;
  if (wideLine) {
    let side = stampSide(I.lineWidth);
    let corners = array<u32, 6>(0, 1, 2, 2, 1, 3);
    px = centre - floor(side * 0.5) + corner(corners[vertex % 6u]) * side;
  }
  return primOut(px, pz, fa, fb, t);
}
@vertex fn vsPoint(@builtin(vertex_index) vertex : u32, @builtin(instance_index) i : u32) -> VOut {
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
    size = select(min(scaled, I.pointMax), I.pointMin, scaled < I.pointMin);
  }
  if (!(size > 0.0)) { return culled(); }
  let side = stampSide(size);
  let lower = vec2f(lround(s.x), lround(s.y)) - floor(side * 0.5);
  var o = primOut(lower + corner(vertex) * side, s.z, a, a, 0.0);
  // Constant across both triangles, including when a viewport clips the footprint.
  if (I.pointSprite != 0u) { o.uv01 = vec4f(lower + F.origin, 1.0 / side, 0.0); }
  return o;
}
