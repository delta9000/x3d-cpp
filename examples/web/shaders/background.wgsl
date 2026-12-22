struct Bg {
  eyeToBg : mat4x4f,
  projX : f32, projY : f32, ortho : u32, opacity : f32,
  nSky : u32, nSkyAng : u32, nGround : u32, nGroundAng : u32,
  sky : array<vec4f, 16>,             // rgb; .w of entry i + 1 holds angle i
  ground : array<vec4f, 16>,
  faces : array<vec4f, 6>,            // CubeFace order: atlas row, width, height, bound
  faceWrap : array<vec4u, 6>,         // wrap s, wrap t, mag filter
  capture : u32, opaquePanorama : u32, offset : vec2f,
};
@group(0) @binding(0) var<uniform> B : Bg;
@group(0) @binding(1) var atlas : texture_2d<f32>;
struct VOut { @builtin(position) pos : vec4f, @location(0) ndc : vec2f };
@vertex fn vs(@builtin(vertex_index) i : u32) -> VOut {
  let p = vec2f(f32((i << 1u) & 2u), f32(i & 2u)) * 2.0 - vec2f(1.0);
  var o : VOut; o.pos = vec4f(p, 0.0, 1.0); o.ndc = p; return o;
}
fn ramp(ang : f32, ground : bool) -> vec3f {
  let nc = select(B.nSky, B.nGround, ground); let na = select(B.nSkyAng, B.nGroundAng, ground);
  var c : array<vec4f, 16> = B.sky;
  if (ground) { c = B.ground; }
  if (nc <= 1u || na == 0u) { return c[0].xyz; }
  let a0 = c[1].w;
  if (ang <= a0) { return mix(c[0].xyz, c[1].xyz, select(0.0, ang / a0, a0 > 1e-6)); }
  for (var i = 1u; i < na && i + 1u < nc; i++) {
    if (ang <= c[i + 1u].w) {
      let span = c[i + 1u].w - c[i].w;
      return c[i].xyz + (c[i + 1u].xyz - c[i].xyz) * select(0.0, (ang - c[i].w) / span, span > 1e-6);
    }
  }
  return c[nc - 1u].xyz;
}
fn wrapIndex(x : i32, n : i32, m : u32) -> i32 {
  if (m == 1u) { return ((x % n) + n) % n; }
  return clamp(x, 0, n - 1);
}
fn faceTexel(f : u32, x : i32, y : i32) -> vec4f {
  let r = B.faces[f]; let w = B.faceWrap[f];
  return textureLoad(atlas, vec2i(wrapIndex(x, i32(r.y), w.x), wrapIndex(y, i32(r.z), w.y) + i32(r.x)), 0);
}
fn wrapf(c : f32, m : u32, n : f32) -> f32 {
  if (m == 1u) { return c - floor(c); }
  let half = 0.5 / n; return clamp(c, half, 1.0 - half);
}
@fragment fn fs(v : VOut) -> @location(0) vec4f {
  let ray = select(vec3f((v.ndc.x + B.offset.x) / B.projX, (v.ndc.y + B.offset.y) / B.projY, -1.0), vec3f(0.0, 0.0, -1.0), B.ortho != 0u);
  let dir = normalize((B.eyeToBg * vec4f(ray, 0.0)).xyz);
  var angle = acos(clamp(dir.y, -1.0, 1.0));
  if (B.capture != 0u) { angle = atan2(length(dir.xz), dir.y); }
  var color = vec3f(0.0);
  if (B.nSky > 0u) { color = ramp(angle, false); }
  if (B.nGround > 0u) {
    let maxGround = select(0.0, B.ground[B.nGroundAng].w, B.nGroundAng > 0u);
    if (3.14159265358979323846 - angle <= maxGround) { color = ramp(3.14159265358979323846 - angle, true); }
  }
  // Texture.hpp cubeFaceUv
  let a = abs(dir);
  var face = 0u; var uv : vec2f;
  if (a.z >= a.x && a.z >= a.y) {
    let u = dir.x / a.z; let w = dir.y / a.z;
    if (dir.z < 0.0) { face = 0u; uv = vec2f(u, w); } else { face = 1u; uv = vec2f(-u, w); }
  } else if (a.x >= a.y) {
    let u = -dir.z / a.x; let w = dir.y / a.x;
    if (dir.x > 0.0) { face = 2u; uv = vec2f(-u, w); } else { face = 3u; uv = vec2f(u, w); }
  } else {
    let u = dir.x / a.y; let w = -dir.z / a.y;
    if (dir.y > 0.0) { face = 4u; uv = vec2f(u, -w); } else { face = 5u; uv = vec2f(u, w); }
  }
  uv = uv * 0.5 + vec2f(0.5);
  var texel = vec4f(0.0);
  let r = B.faces[face];
  if (r.w != 0.0) {
    let wm = B.faceWrap[face];
    let fx = wrapf(uv.x, wm.x, r.y) * r.y - 0.5; let fy = wrapf(uv.y, wm.y, r.z) * r.z - 0.5;
    if (wm.z == 3u || wm.z == 4u) { texel = faceTexel(face, i32(floor(fx + 0.5)), i32(floor(fy + 0.5))); }
    else {
      let x0 = i32(floor(fx)); let y0 = i32(floor(fy)); let tx = fx - f32(x0); let ty = fy - f32(y0);
      texel = mix(mix(faceTexel(face, x0, y0), faceTexel(face, x0 + 1, y0), tx), mix(faceTexel(face, x0, y0 + 1), faceTexel(face, x0 + 1, y0 + 1), tx), ty);
    }
  }
  // Premultiplied: the gradient at the Background's opacity, then the face texel over it by its alpha.
  let ta = clamp(texel.w, 0.0, 1.0);
  let alpha = select(1.0 - (1.0 - B.opacity) * (1.0 - ta), 1.0, B.opaquePanorama != 0u);
  return vec4f(color * B.opacity * (1.0 - ta) + texel.xyz * ta, alpha);
}
