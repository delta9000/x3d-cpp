// Textures (examples/cpu_raster Texture.hpp, sampled texel by texel so that
// wrap, border and filter rules are the reference's, not the GPU sampler's).
// Slots 0-3: base-colour stages (§18.4.3); 4 normal, 5 emissive, 6 specular,
// 7 occlusion, 8 ambient, 9 shininess.
struct Tex {
  size : vec2f, levels : u32, bound : u32,
  wrap : vec2u, mag : u32, minf : u32,       // x3d_boundary_mode, x3d_mag_filter, x3d_min_filter
  border : vec4f,
  channel : u32, aniso : f32, modeRGB : u32, modeA : u32,
  source : u32, func : u32, genMode : u32, kind : u32,   // kind 1: a §34 cube map
  factor : vec4f,
  gp0 : vec4f, gp1 : vec4f,                  // §18.4.8 generator parameters, defaults filled in
  gx0 : vec4f, gx1 : vec4f, gx2 : vec4f,     // generated_transform rows on (s, t, 1)
  m3d : mat4x4f,                             // texture3d_matrix on (s, t, r, 1)
  faces : array<vec4f, 6>,                   // cube faces in CubeFace order: atlas row, width, height, array layer + 1 (0: unbound)
  srgb : u32, pad0b : u32, pad1b : u32, pad2b : u32,   // srgb: decode colour texels (PhysicalMaterial)
};
struct Texs { t : array<Tex, SLOTS>, stages : u32, pad0 : u32, pad1 : u32, pad2 : u32 };
@group(2) @binding(0) var<uniform> T : Texs;
@group(2) @binding(1) var t0 : texture_2d_array<f32>;
@group(2) @binding(2) var t1 : texture_2d_array<f32>;
@group(2) @binding(3) var t2 : texture_2d_array<f32>;
@group(2) @binding(4) var t3 : texture_2d_array<f32>;
@group(2) @binding(5) var t4 : texture_2d_array<f32>;
@group(2) @binding(6) var t5 : texture_2d_array<f32>;
@group(2) @binding(7) var t6 : texture_2d_array<f32>;
@group(2) @binding(8) var t7 : texture_2d_array<f32>;
@group(2) @binding(9) var t8 : texture_2d_array<f32>;
@group(2) @binding(10) var t9 : texture_2d_array<f32>;

fn load(slot : u32, p : vec2i, level : u32, layer : u32) -> vec4f {
  switch slot {
    case 0u: { return textureLoad(t0, p, layer, level); }
    case 1u: { return textureLoad(t1, p, layer, level); }
    case 2u: { return textureLoad(t2, p, layer, level); }
    case 3u: { return textureLoad(t3, p, layer, level); }
    case 4u: { return textureLoad(t4, p, layer, level); }
    case 5u: { return textureLoad(t5, p, layer, level); }
    case 6u: { return textureLoad(t6, p, layer, level); }
    case 7u: { return textureLoad(t7, p, layer, level); }
    case 8u: { return textureLoad(t8, p, layer, level); }
    case 9u: { return textureLoad(t9, p, layer, level); }
    default: { return vec4f(1.0); }
  }
}
fn decode(c : vec4f) -> vec4f {                // Texture::srgbToLinear
  let lo = c.xyz / 12.92; let hi = pow((c.xyz + vec3f(0.055)) / 1.055, vec3f(2.4));
  return vec4f(select(hi, lo, c.xyz <= vec3f(0.04045)), c.w);
}
fn fetch(slot : u32, p : vec2i, level : u32, layer : u32) -> vec4f {
  // Texture::texel divides the byte by 255. Split 1/255 into high and low
  // parts to avoid a rounded reciprocal at MASK and captured shadow edges.
  let bytes = round(load(slot, p, level, layer) * 255.0);
  let c = bytes * (1.0 / 256.0) + bytes * (1.0 / 65280.0);
  return select(c, decode(c), T.t[slot].srgb != 0u);
}
fn levelSize(slot : u32, level : u32) -> vec2i {
  let s = vec2i(T.t[slot].size);
  return max(vec2i(1), vec2i(s.x >> level, s.y >> level));
}
// Integer wrap (Texture::wrapIndex); -1 marks a border read.
fn wrapIndex(x : i32, n : i32, m : u32) -> i32 {
  if (m == 1u) { return ((x % n) + n) % n; }
  if (m == 5u) { let p = 2 * n; let k = ((x % p) + p) % p; return select(p - 1 - k, k, k < n); }
  if (m == 3u) { return clamp(x, 0, n - 1); }
  if (x < 0 || x >= n) { return -1; }
  return x;
}
fn texel(slot : u32, level : u32, x : i32, y : i32) -> vec4f {
  let n = levelSize(slot, level); let w = T.t[slot].wrap;
  let ix = wrapIndex(x, n.x, w.x); let iy = wrapIndex(y, n.y, w.y);
  if (ix < 0 || iy < 0) { return T.t[slot].border; }
  return fetch(slot, vec2i(ix, iy), level, 0u);
}
// Coordinate into the mode's §18.4.9 Table 18.7 range (Texture::wrapf).
fn wrapf(c : f32, m : u32, n : i32) -> f32 {
  let half = 0.5 / f32(n);
  if (m == 1u) { return c - floor(c); }
  if (m == 5u) { let f = c - floor(c); let i = i32(floor(c)); return clamp(select(f, 1.0 - f, (i & 1) != 0), half, 1.0 - half); }
  if (m == 2u) { return clamp(c, 0.0, 1.0); }
  if (m == 3u) { return clamp(c, half, 1.0 - half); }
  if (m == 4u) { return clamp(c, -half, 1.0 + half); }
  return clamp(c, 0.0, 1.0);
}
fn nearestTexel(slot : u32, level : u32, fx : f32, fy : f32) -> vec4f {
  let n = levelSize(slot, level); let w = T.t[slot].wrap;
  var ix = i32(floor(fx + 0.5)); var iy = i32(floor(fy + 0.5));
  if (w.x == 2u && ix >= n.x) { ix = n.x - 1; }   // §18.2.3: CLAMP holds s = 1 on the last pixel
  if (w.y == 2u && iy >= n.y) { iy = n.y - 1; }
  return texel(slot, level, ix, iy);
}
fn bilinear(slot : u32, level : u32, fx : f32, fy : f32) -> vec4f {
  let x0 = i32(floor(fx)); let y0 = i32(floor(fy));
  let tx = fx - f32(x0); let ty = fy - f32(y0);
  let a = mix(texel(slot, level, x0, y0), texel(slot, level, x0 + 1, y0), tx);
  let b = mix(texel(slot, level, x0, y0 + 1), texel(slot, level, x0 + 1, y0 + 1), tx);
  return mix(a, b, ty);
}
fn at(slot : u32, level : u32, uv : vec2f, nearest : bool) -> vec4f {
  let n = levelSize(slot, level); let w = T.t[slot].wrap;
  let fx = wrapf(uv.x, w.x, n.x) * f32(n.x) - 0.5; let fy = wrapf(uv.y, w.y, n.y) * f32(n.y) - 0.5;
  if (nearest) { return nearestTexel(slot, level, fx, fy); }
  return bilinear(slot, level, fx, fy);
}
fn sampleMinified(slot : u32, uv : vec2f, lodIn : f32) -> vec4f {
  let f = T.t[slot].minf;
  let nearest = f == 5u || f == 6u || f == 7u || f == 8u;
  let mip = f == 3u || f == 4u || f == 6u || f == 7u;
  let linearMip = f == 3u || f == 6u;
  let extra = T.t[slot].levels - 1u;
  if (!mip || extra == 0u) { return at(slot, 0u, uv, nearest); }
  let lod = clamp(lodIn, 0.0, f32(extra));
  if (!linearMip) { return at(slot, u32(floor(lod + 0.5)), uv, nearest); }
  let low = u32(floor(lod));
  return mix(at(slot, low, uv, nearest), at(slot, min(low + 1u, extra), uv, nearest), lod - f32(low));
}
// Texture::sample(uv, dx, dy): magnification, or footprint-aware minification.
fn sampleTex(slot : u32, uv : vec2f, dx : vec2f, dy : vec2f) -> vec4f {
  if (T.t[slot].bound == 0u) { return vec4f(1.0); }
  let s = T.t[slot].size;
  let lx = sqrt(dx.x * dx.x * s.x * s.x + dx.y * dx.y * s.y * s.y);
  let ly = sqrt(dy.x * dy.x * s.x * s.x + dy.y * dy.y * s.y * s.y);
  let major = max(lx, ly); let minor = max(min(lx, ly), 1.0);
  if (major <= 1.0) { return at(slot, 0u, uv, T.t[slot].mag == 3u || T.t[slot].mag == 4u); }
  let taps = i32(ceil(min(major / minor, clamp(T.t[slot].aniso, 1.0, 16.0))));
  let lod = log2(max(major / f32(taps), 1.0));
  let axis = select(dy, dx, lx >= ly);
  var r = vec4f(0.0);
  for (var i = 0; i < taps; i++) { r += sampleMinified(slot, uv + axis * ((f32(i) + 0.5) / f32(taps) - 0.5), lod); }
  return r * (1.0 / f32(taps));
}
// §34 cube map: six faces stacked in one atlas, each clamped to its edge (Texture::sampleCube).
fn faceTexel(slot : u32, f : vec4f, x : i32, y : i32) -> vec4f {
  let w = i32(f.y); let h = i32(f.z);
  return fetch(slot, vec2i(clamp(x, 0, w - 1), clamp(y, 0, h - 1) + i32(f.x)), 0u, u32(f.w) - 1u);
}
fn cubeFaceUv(dir : vec3f) -> vec3f {
  let a = abs(dir);
  var face = 0u; var uv : vec2f;                 // Texture.hpp cubeFaceUv
  if (a.z >= a.x && a.z >= a.y) {
    let u = dir.x / a.z; let v = dir.y / a.z;
    if (dir.z < 0.0) { face = 0u; uv = vec2f(u, v); } else { face = 1u; uv = vec2f(-u, v); }
  } else if (a.x >= a.y) {
    let u = -dir.z / a.x; let v = dir.y / a.x;
    if (dir.x > 0.0) { face = 2u; uv = vec2f(-u, v); } else { face = 3u; uv = vec2f(u, v); }
  } else {
    let u = dir.x / a.y; let v = -dir.z / a.y;
    if (dir.y > 0.0) { face = 4u; uv = vec2f(u, -v); } else { face = 5u; uv = vec2f(u, v); }
  }
  return vec3f(uv * 0.5 + vec2f(0.5), f32(face));
}
fn sampleCube(slot : u32, dir : vec3f) -> vec4f {
  if (T.t[slot].bound == 0u || all(dir == vec3f(0.0))) { return vec4f(1.0); }
  let lookup = cubeFaceUv(dir);
  let uv = lookup.xy;
  let f = T.t[slot].faces[u32(lookup.z)];
  if (f.w == 0.0) { return vec4f(1.0); }
  let n = vec2f(f.y, f.z); let half = vec2f(0.5) / n;
  let p = clamp(uv, half, vec2f(1.0) - half) * n - vec2f(0.5);
  let mag = T.t[slot].mag;
  if (mag == 3u || mag == 4u) { return faceTexel(slot, f, i32(floor(p.x + 0.5)), i32(floor(p.y + 0.5))); }
  let x0 = i32(floor(p.x)); let y0 = i32(floor(p.y)); let t = p - floor(p);
  // Texture::lerp uses a + (b - a) * t. The order matters at half-byte steps.
  let lo = faceTexel(slot, f, x0, y0); let hi = faceTexel(slot, f, x0, y0 + 1);
  let a = lo + (faceTexel(slot, f, x0 + 1, y0) - lo) * t.x;
  let b = hi + (faceTexel(slot, f, x0 + 1, y0 + 1) - hi) * t.x;
  return a + (b - a) * t.y;
}
// §33 3D texture: slices stacked in one atlas (faces[0] = width, height, depth, bound;
// faces[1] = boundary mode of s, t, r, nearest). Texture3D.hpp volumeLookup and sampleVolume
// after texture3d_matrix.
fn volTexel(slot : u32, i : vec3i) -> vec4f {
  let d = vec3i(T.t[slot].faces[0].xyz); let r = T.t[slot].faces[1];
  var j = i;
  for (var a = 0; a < 3; a++) {
    if (r[a] == 1.0) { j[a] = ((i[a] % d[a]) + d[a]) % d[a]; } else { j[a] = clamp(i[a], 0, d[a] - 1); }
  }
  return load(slot, vec2i(j.x, j.y + j.z * d.y), 0u, 0u);
}
fn sample3D(slot : u32, strIn : vec3f) -> vec4f {
  if (T.t[slot].bound == 0u) { return vec4f(1.0); }
  let m = T.t[slot].m3d * vec4f(strIn, 1.0);
  let st = m.xyz / select(1.0, m.w, m.w != 0.0);
  let d = T.t[slot].faces[0].xyz; let r = T.t[slot].faces[1];
  var c : vec3f;
  var inside = 1.0;                              // the weight of taps within the image
  for (var a = 0; a < 3; a++) {
    var x = st[a];
    if (r[a] == 5.0) {
      let p = x - 2.0 * floor(x * 0.5);
      x = select(p, 2.0 - p, p > 1.0);
    } else if (r[a] == 2.0 || r[a] == 4.0) {
      if (r.w != 0.0) {
        if (r[a] == 4.0 && (x < 0.0 || x >= 1.0)) { inside = 0.0; }
      } else {
        let reach = select(0.0, 0.5 / d[a], r[a] == 4.0);
        let at = clamp(x, -reach, 1.0 + reach) * d[a];
        if (at < 0.5) { inside *= 0.5 + at; } else if (at > d[a] - 0.5) { inside *= d[a] + 0.5 - at; }
      }
    }
    if (x != x || abs(x) > 3.4e38) { c[a] = 0.0; } else if (r[a] == 1.0) { c[a] = x - floor(x); } else { c[a] = clamp(x, -1.0, 2.0); }
  }
  if (r.w != 0.0) {
    let o = volTexel(slot, vec3i(floor(c * d)));
    return select(T.t[slot].border, select(o, decode(o), T.t[slot].srgb != 0u), inside == 1.0);
  }
  let u = c * d - vec3f(0.5); let i0 = vec3i(floor(u)); let f = u - floor(u);
  var out = vec4f(0.0);
  for (var k = 0; k < 8; k++) {
    let b = vec3i(k & 1, (k >> 1) & 1, (k >> 2) & 1);
    let w = select(1.0 - f.x, f.x, b.x == 1) * select(1.0 - f.y, f.y, b.y == 1) * select(1.0 - f.z, f.z, b.z == 1);
    out += volTexel(slot, i0 + b) * w;
  }
  out = select(out, decode(out), T.t[slot].srgb != 0u);
  if (inside == 1.0) { return out; }
  return mix(T.t[slot].border, out, inside);
}
// Deterministic gradient noise (MaterialShader perlinNoise; Table 18.6 names no seed).
fn perlinGrad(a : i32, b : i32, c : i32, dx : f32, dy : f32, dz : f32, seed : u32) -> f32 {
  var h = ((u32(a) & 255u) * 374761393u) ^ ((u32(b) & 255u) * 668265263u) ^ ((u32(c) & 255u) * 2246822519u) ^ seed;
  h = (h ^ (h >> 13u)) * 1274126177u;
  h = (h ^ (h >> 16u)) & 15u;
  let u = select(dy, dx, h < 8u);
  let v = select(select(dz, dx, h == 12u || h == 14u), dy, h < 4u);
  return select(u, -u, (h & 1u) != 0u) + select(v, -v, (h & 2u) != 0u);
}
fn perlinNoise(p : vec3f, seed : u32) -> f32 {
  let i = vec3i(floor(p % vec3f(256.0)));
  let q = p - floor(p);
  let fd = q * q * q * (q * (q * 6.0 - vec3f(15.0)) + vec3f(10.0));
  var a : array<f32, 2>;
  for (var k = 0; k < 2; k++) {
    var b : array<f32, 2>;
    for (var j = 0; j < 2; j++) {
      b[j] = mix(perlinGrad(i.x, i.y + j, i.z + k, q.x, q.y - f32(j), q.z - f32(k), seed),
                 perlinGrad(i.x + 1, i.y + j, i.z + k, q.x - 1.0, q.y - f32(j), q.z - f32(k), seed), fd.x);
    }
    a[k] = mix(b[0], b[1], fd.y);
  }
  return mix(a[0], a[1], fd.z);
}
// §18.4.8 Table 18.6 (MaterialShader texCoordGenVec).
fn genVec(mode : u32, slot : u32, pe : vec3f, ne : vec3f, pl : vec3f, nlIn : vec3f, front : bool) -> vec3f {
  let n = select(-normalize(ne), normalize(ne), front);
  let nl = select(-normalize(nlIn), normalize(nlIn), front);
  let g0 = T.t[slot].gp0; let g1 = T.t[slot].gp1;
  switch mode {
    case 5u: { return nl * 0.5 + vec3f(0.5); }
    case 6u: { return pl; }
    case 8u, 9u: {
      let p = select(pe, pl, mode == 8u) * g0.xyz + vec3f(g0.w, g1.x, g1.y);
      return vec3f(perlinNoise(p, 0u), perlinNoise(p, 1013u), perlinNoise(p, 2026u));
    }
    case 10u, 11u: {
      let local = mode == 11u;
      let incident = normalize(select(pe, pl - g0.yzw, local));
      let nn = -select(n, nl, local);
      let eta = g0.x; let d = dot(nn, incident);
      let k = 1.0 - eta * eta * (1.0 - d * d);
      if (k < 0.0) { return vec3f(0.0); }
      return incident * eta - nn * (eta * d + sqrt(k));
    }
    case 2u: { return n; }
    case 3u, 7u: { return pe; }
    case 4u: {
      // glsl::normalize divides by length. A reciprocal multiply can move a
      // filtered reflection across an 8-bit rounding boundary.
      return reflect(pe / max(length(pe), 1e-12), ne / max(length(ne), 1e-12));
    }
    default: { return n * 0.5 + vec3f(0.5); }
  }
}
fn transformUv(slot : u32, uv : vec2f) -> vec2f {
  let s = vec3f(uv, 1.0);
  let w = dot(T.t[slot].gx2.xyz, s);
  return vec2f(dot(T.t[slot].gx0.xyz, s), dot(T.t[slot].gx1.xyz, s)) / select(1.0, w, w != 0.0);
}
fn genUv(slot : u32, pe : vec3f, ne : vec3f, pl : vec3f, nl : vec3f, front : bool) -> vec2f {
  return transformUv(slot, genVec(T.t[slot].genMode, slot, pe, ne, pl, nl, front).xy);
}
fn eyeSpaceGen(mode : u32) -> bool { return mode == 2u || mode == 3u || mode == 4u || mode == 7u || mode == 9u || mode == 10u; }

fn projTexel(P : Projector, x : i32, y : i32) -> vec4f {
  let n = vec2i(P.region.yz);
  let ix = wrapIndex(x, n.x, P.wrap.x); let iy = wrapIndex(y, n.y, P.wrap.y);
  if (ix < 0 || iy < 0) { return P.border; }
  return textureLoad(projectorAtlas, vec2i(ix, iy + i32(P.region.x)), 0);
}
// The projected rgb x alpha at a world point (white when unresolved); false outside the volume.
fn projected(P : Projector, world : vec3f, rgb : ptr<function, vec3f>) -> bool {
  let e = P.view * vec4f(world, 1.0);
  let d = -e.z;
  if (select(d <= 0.0, d < 0.0, P.parallel != 0u)) { return false; }
  if (P.near > 0.0 && d < P.near) { return false; }
  if (P.far > 0.0 && d > P.far) { return false; }
  let c = P.proj * e;
  if (c.w <= 0.0 || c.x < -c.w || c.x > c.w || c.y < -c.w || c.y > c.w) { return false; }
  if (P.region.w == 0.0) { *rgb = vec3f(1.0); return true; }
  let st = c.xy / c.w * 0.5 + vec2f(0.5);
  let n = vec2i(P.region.yz);
  let fx = wrapf(st.x, P.wrap.x, n.x) * f32(n.x) - 0.5; let fy = wrapf(st.y, P.wrap.y, n.y) * f32(n.y) - 0.5;
  var t : vec4f;
  if (P.mag == 3u || P.mag == 4u) {
    var ix = i32(floor(fx + 0.5)); var iy = i32(floor(fy + 0.5));
    if (P.wrap.x == 2u && ix >= n.x) { ix = n.x - 1; }
    if (P.wrap.y == 2u && iy >= n.y) { iy = n.y - 1; }
    t = projTexel(P, ix, iy);
  } else {
    let x0 = i32(floor(fx)); let y0 = i32(floor(fy)); let tx = fx - f32(x0); let ty = fy - f32(y0);
    t = mix(mix(projTexel(P, x0, y0), projTexel(P, x0 + 1, y0), tx), mix(projTexel(P, x0, y0 + 1), projTexel(P, x0 + 1, y0 + 1), tx), ty);
  }
  *rgb = t.xyz * t.w;
  return true;
}

// §18.4.3 MultiTexture stage operator (MaterialShader multiCombine).
fn combine(mode : u32, a1 : vec4f, a2 : vec4f, previous : vec4f, diffuseAlpha : f32, factorAlpha : f32) -> vec4f {
  var r : vec4f;
  switch mode {
    case 1u: { r = previous; }                 // OFF
    case 2u: { r = a1; }
    case 3u: { r = a2; }
    case 4u: { r = a1 * a2 * 2.0; }
    case 5u: { r = a1 * a2 * 4.0; }
    case 6u: { r = a1 + a2; }
    case 7u: { r = a1 + a2 - vec4f(0.5); }
    case 8u: { r = (a1 + a2 - vec4f(0.5)) * 2.0; }
    case 9u: { r = a1 - a2; }
    case 10u: { r = a1 + a2 - a1 * a2; }
    case 11u, 12u, 13u, 14u: {
      var al = previous.w;
      if (mode == 11u) { al = diffuseAlpha; } else if (mode == 12u) { al = a1.w; } else if (mode == 13u) { al = factorAlpha; }
      r = a1 * al + a2 * (1.0 - al);
    }
    case 15u: { r = vec4f(a1.xyz + a2.xyz * a1.w, a1.w * a2.w); }
    case 16u: { r = vec4f(a1.xyz + a2.xyz * (1.0 - a1.w), a1.w * a2.w); }
    case 17u: { r = vec4f((vec3f(1.0) - a1.xyz) * a2.xyz + vec3f(a1.w), a1.w * a2.w); }
    case 18u: { r = vec4f(dot(a1.xyz * 2.0 - vec3f(1.0), a2.xyz * 2.0 - vec3f(1.0))); }
    default: { r = a1 * a2; }
  }
  return clamp(r, vec4f(0.0), vec4f(1.0));
}
