implementing surface;
// Textures (examples/cpu_raster Texture.hpp, sampled texel by texel so that
// wrap, border and filter rules are the reference's, not the GPU sampler's).
// Slots 0-3: base-colour stages (§18.4.3); 4 normal, 5 emissive, 6 specular,
// 7 occlusion, 8 ambient, 9 shininess.
struct Tex {
  float2 size; uint levels; uint bound;
  uint2 wrap; uint mag; uint minf;  // x3d_boundary_mode, x3d_mag_filter, x3d_min_filter
  float4 border;
  uint channel; float aniso; uint modeRGB; uint modeA;
  uint source; uint func; uint genMode; uint kind;  // kind 1: a §34 cube map
  float4 factor;
  float4 gp0; float4 gp1;  // §18.4.8 generator parameters, defaults filled in
  float4 gx0; float4 gx1; float4 gx2;  // generated_transform rows on (s, t, 1)
  float4x4 m3d;  // texture3d_matrix on (s, t, r, 1)
  float4 faces[6];  // cube faces in CubeFace order: atlas row, width, height, array layer + 1 (0: unbound)
  uint srgb; uint pad0b; uint pad1b; uint pad2b;  // srgb: decode colour texels (PhysicalMaterial)
};
struct Texs { Tex t[SLOTS]; uint stages; uint pad0; uint pad1; uint pad2; };
[[vk::binding(0, 2)]] ConstantBuffer<Texs> T;
[[vk::binding(1, 2)]] Texture2DArray<float4> t0;
[[vk::binding(2, 2)]] Texture2DArray<float4> t1;
[[vk::binding(3, 2)]] Texture2DArray<float4> t2;
[[vk::binding(4, 2)]] Texture2DArray<float4> t3;
[[vk::binding(5, 2)]] Texture2DArray<float4> t4;
[[vk::binding(6, 2)]] Texture2DArray<float4> t5;
[[vk::binding(7, 2)]] Texture2DArray<float4> t6;
[[vk::binding(8, 2)]] Texture2DArray<float4> t7;
[[vk::binding(9, 2)]] Texture2DArray<float4> t8;
[[vk::binding(10, 2)]] Texture2DArray<float4> t9;

float4 load(uint slot, int2 p, uint level, uint layer) {
  switch (slot) {
    case 0u: { return t0.Load(int4(p, layer, level)); }
    case 1u: { return t1.Load(int4(p, layer, level)); }
    case 2u: { return t2.Load(int4(p, layer, level)); }
    case 3u: { return t3.Load(int4(p, layer, level)); }
    case 4u: { return t4.Load(int4(p, layer, level)); }
    case 5u: { return t5.Load(int4(p, layer, level)); }
    case 6u: { return t6.Load(int4(p, layer, level)); }
    case 7u: { return t7.Load(int4(p, layer, level)); }
    case 8u: { return t8.Load(int4(p, layer, level)); }
    case 9u: { return t9.Load(int4(p, layer, level)); }
    default: { return float4(1.0); }
  }
}
float4 decode(float4 c) { return float4(srgbToLinear(c.xyz), c.w); }
float4 fetch(uint slot, int2 p, uint level, uint layer) {
  let c = unormBytes(load(slot, p, level, layer));
  return select(T.t[slot].srgb != 0u, decode(c), c);
}
int2 levelSize(uint slot, uint level) {
  let s = int2(T.t[slot].size);
  return max(int2(1), int2(s.x >> level, s.y >> level));
}
// Integer wrap (Texture::wrapIndex); -1 marks a border read.
int wrapIndex(int x, int n, uint m) {
  if (m == 1u) { return ((x % n) + n) % n; }
  if (m == 5u) { let p = 2 * n; let k = ((x % p) + p) % p; return select(k < n, k, p - 1 - k); }
  if (m == 3u) { return clamp(x, 0, n - 1); }
  if (x < 0 || x >= n) { return -1; }
  return x;
}
float4 texel(uint slot, uint level, int x, int y) {
  let n = levelSize(slot, level); let w = T.t[slot].wrap;
  let ix = wrapIndex(x, n.x, w.x); let iy = wrapIndex(y, n.y, w.y);
  if (ix < 0 || iy < 0) { return T.t[slot].border; }
  return fetch(slot, int2(ix, iy), level, 0u);
}
// Coordinate into the mode's §18.4.9 Table 18.7 range (Texture::wrapf).
float wrapf(float c, uint m, int n) {
  let inset = 0.5 / float(n);
  if (m == 1u) { return c - floor(c); }
  if (m == 5u) { let f = c - floor(c); let i = int(floor(c)); return clamp(select((i & 1) != 0, 1.0 - f, f), inset, 1.0 - inset); }
  if (m == 2u) { return clamp(c, 0.0, 1.0); }
  if (m == 3u) { return clamp(c, inset, 1.0 - inset); }
  if (m == 4u) { return clamp(c, -inset, 1.0 + inset); }
  return clamp(c, 0.0, 1.0);
}
float4 nearestTexel(uint slot, uint level, float fx, float fy) {
  let n = levelSize(slot, level); let w = T.t[slot].wrap;
  var ix = int(floor(fx + 0.5)); var iy = int(floor(fy + 0.5));
  if (w.x == 2u && ix >= n.x) { ix = n.x - 1; }   // §18.2.3: CLAMP holds s = 1 on the last pixel
  if (w.y == 2u && iy >= n.y) { iy = n.y - 1; }
  return texel(slot, level, ix, iy);
}
// Equal neighbours interpolate exactly. The lerp intrinsic may compute
// a * (1 - t) + b * t, which moves half-byte ties.
float4 lerpTexel(float4 a, float4 b, float t) { return a + (b - a) * t; }
float4 bilinear(uint slot, uint level, float fx, float fy) {
  let x0 = int(floor(fx)); let y0 = int(floor(fy));
  let tx = fx - float(x0); let ty = fy - float(y0);
  let a = lerpTexel(texel(slot, level, x0, y0), texel(slot, level, x0 + 1, y0), tx);
  let b = lerpTexel(texel(slot, level, x0, y0 + 1), texel(slot, level, x0 + 1, y0 + 1), tx);
  return lerpTexel(a, b, ty);
}
float4 at(uint slot, uint level, float2 uv, bool nearest) {
  let n = levelSize(slot, level); let w = T.t[slot].wrap;
  let fx = wrapf(uv.x, w.x, n.x) * float(n.x) - 0.5; let fy = wrapf(uv.y, w.y, n.y) * float(n.y) - 0.5;
  if (nearest) { return nearestTexel(slot, level, fx, fy); }
  return bilinear(slot, level, fx, fy);
}
// Texture::sample(uv, dx, dy): magnification, or footprint-aware minification. at() has few
// callers, because compilers inline it and its texture reads at each.
float4 sampleTex(uint slot, float2 uv, float2 dx, float2 dy) {
  if (T.t[slot].bound == 0u) { return float4(1.0); }
  let s = T.t[slot].size;
  let lx = sqrt(dx.x * dx.x * s.x * s.x + dx.y * dx.y * s.y * s.y);
  let ly = sqrt(dy.x * dy.x * s.x * s.x + dy.y * dy.y * s.y * s.y);
  let major = max(lx, ly); let minor = max(min(lx, ly), 1.0);
  var nearest = T.t[slot].mag == 3u || T.t[slot].mag == 4u;
  int taps = 1;
  uint low = 0u; uint high = 0u; float between = 0.0;   // mip levels and the way from one to the other
  if (!(major <= 1.0)) {
    taps = int(ceil(min(major / minor, clamp(T.t[slot].aniso, 1.0, 16.0))));
    let f = T.t[slot].minf;
    nearest = f == 5u || f == 6u || f == 7u || f == 8u;
    let mip = f == 3u || f == 4u || f == 6u || f == 7u;
    let extra = T.t[slot].levels - 1u;
    if (mip && extra != 0u) {
      let lod = clamp(log2(max(major / float(taps), 1.0)), 0.0, float(extra));
      if (f == 3u || f == 6u) { low = uint(floor(lod)); high = min(low + 1u, extra); between = lod - float(low); }
      else { low = uint(floor(lod + 0.5)); }
    }
  }
  let axis = select(lx >= ly, dx, dy);
  var r = float4(0.0);
  for (int i = 0; i < taps; i++) {
    let p = uv + axis * ((float(i) + 0.5) / float(taps) - 0.5);
    var c = at(slot, low, p, nearest);
    if (between > 0.0) { c = lerp(c, at(slot, high, p, nearest), between); }
    r += c;
  }
  return r * (1.0 / float(taps));
}
// §34 cube map: six faces stacked in one atlas, each clamped to its edge (Texture::sampleCube).
float4 faceTexel(uint slot, float4 f, int x, int y) {
  let w = int(f.y); let h = int(f.z);
  return fetch(slot, int2(clamp(x, 0, w - 1), clamp(y, 0, h - 1) + int(f.x)), 0u, uint(f.w) - 1u);
}
float4 sampleCube(uint slot, float3 dir) {
  if (T.t[slot].bound == 0u || all(dir == float3(0.0))) { return float4(1.0); }
  let lookup = cubeFaceUv(dir);
  let uv = lookup.uv;
  let f = T.t[slot].faces[lookup.face];
  if (f.w == 0.0) { return float4(1.0); }
  let n = float2(f.y, f.z); let inset = float2(0.5) / n;
  let p = clamp(uv, inset, float2(1.0) - inset) * n - float2(0.5);
  let mag = T.t[slot].mag;
  if (mag == 3u || mag == 4u) { return faceTexel(slot, f, int(floor(p.x + 0.5)), int(floor(p.y + 0.5))); }
  let x0 = int(floor(p.x)); let y0 = int(floor(p.y)); let t = p - floor(p);
  // Texture::lerp uses a + (b - a) * t. The order matters at half-byte steps.
  let lo = faceTexel(slot, f, x0, y0); let hi = faceTexel(slot, f, x0, y0 + 1);
  let a = lo + (faceTexel(slot, f, x0 + 1, y0) - lo) * t.x;
  let b = hi + (faceTexel(slot, f, x0 + 1, y0 + 1) - hi) * t.x;
  return a + (b - a) * t.y;
}
// §33 3D texture: slices stacked in the layers of an atlas (faces[0] = width, height, depth, slices per layer;
// faces[1] = boundary mode of s, t, r, nearest). Texture3D.hpp volumeLookup and sampleVolume
// after texture3d_matrix.
float4 volTexel(uint slot, int3 i) {
  let d = int3(T.t[slot].faces[0].xyz); let r = T.t[slot].faces[1];
  var j = i;
  for (int a = 0; a < 3; a++) {
    if (r[a] == 1.0) { j[a] = ((i[a] % d[a]) + d[a]) % d[a]; } else { j[a] = clamp(i[a], 0, d[a] - 1); }
  }
  let perLayer = int(T.t[slot].faces[0].w);
  return load(slot, int2(j.x, j.y + j.z % perLayer * d.y), 0u, uint(j.z / perLayer));
}
float4 sample3D(uint slot, float3 strIn) {
  if (T.t[slot].bound == 0u) { return float4(1.0); }
  let m = mul(float4(strIn, 1.0), T.t[slot].m3d);
  let st = m.xyz / select(m.w != 0.0, m.w, 1.0);
  let d = T.t[slot].faces[0].xyz; let r = T.t[slot].faces[1];
  float3 c;
  float inside = 1.0;                              // the weight of taps within the image
  for (int a = 0; a < 3; a++) {
    var x = st[a];
    if (r[a] == 5.0) {
      let p = x - 2.0 * floor(x * 0.5);
      x = select(p > 1.0, 2.0 - p, p);
    } else if (r[a] == 2.0 || r[a] == 4.0) {
      if (r.w != 0.0) {
        if (r[a] == 4.0 && (x < 0.0 || x >= 1.0)) { inside = 0.0; }
      } else {
        let reach = select(r[a] == 4.0, 0.5 / d[a], 0.0);
        let at = clamp(x, -reach, 1.0 + reach) * d[a];
        if (at < 0.5) { inside *= 0.5 + at; } else if (at > d[a] - 0.5) { inside *= d[a] + 0.5 - at; }
      }
    }
    if (x != x || abs(x) > 3.4e38) { c[a] = 0.0; } else if (r[a] == 1.0) { c[a] = x - floor(x); } else { c[a] = clamp(x, -1.0, 2.0); }
  }
  if (r.w != 0.0) {
    let o = volTexel(slot, int3(floor(c * d)));
    return select(inside == 1.0, select(T.t[slot].srgb != 0u, decode(o), o), T.t[slot].border);
  }
  let u = c * d - float3(0.5); let i0 = int3(floor(u)); let f = u - floor(u);
  var sum = float4(0.0);
  for (int k = 0; k < 8; k++) {
    let b = int3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
    let w = select(b.x == 1, f.x, 1.0 - f.x) * select(b.y == 1, f.y, 1.0 - f.y) * select(b.z == 1, f.z, 1.0 - f.z);
    sum += volTexel(slot, i0 + b) * w;
  }
  sum = select(T.t[slot].srgb != 0u, decode(sum), sum);
  if (inside == 1.0) { return sum; }
  return lerp(T.t[slot].border, sum, inside);
}
// Deterministic gradient noise (MaterialShader perlinNoise; Table 18.6 names no seed).
float perlinGrad(int a, int b, int c, float dx, float dy, float dz, uint seed) {
  var h = ((uint(a) & 255u) * 374761393u) ^ ((uint(b) & 255u) * 668265263u) ^ ((uint(c) & 255u) * 2246822519u) ^ seed;
  h = (h ^ (h >> 13u)) * 1274126177u;
  h = (h ^ (h >> 16u)) & 15u;
  let u = select(h < 8u, dx, dy);
  let v = select(h < 4u, dy, select(h == 12u || h == 14u, dx, dz));
  return select((h & 1u) != 0u, -u, u) + select((h & 2u) != 0u, -v, v);
}
float perlinNoise(float3 p, uint seed) {
  let i = int3(floor(p % float3(256.0)));
  let q = p - floor(p);
  let fd = q * q * q * (q * (q * 6.0 - float3(15.0)) + float3(10.0));
  float a[2];
  for (int k = 0; k < 2; k++) {
    float b[2];
    for (int j = 0; j < 2; j++) {
      b[j] = lerp(perlinGrad(i.x, i.y + j, i.z + k, q.x, q.y - float(j), q.z - float(k), seed),
                 perlinGrad(i.x + 1, i.y + j, i.z + k, q.x - 1.0, q.y - float(j), q.z - float(k), seed), fd.x);
    }
    a[k] = lerp(b[0], b[1], fd.y);
  }
  return lerp(a[0], a[1], fd.z);
}
// §18.4.8 Table 18.6 (MaterialShader texCoordGenVec).
float3 genVec(uint mode, uint slot, float3 pe, float3 ne, float3 pl, float3 nlIn, bool front) {
  let n = select(front, normalize(ne), -normalize(ne));
  let nl = select(front, normalize(nlIn), -normalize(nlIn));
  let g0 = T.t[slot].gp0; let g1 = T.t[slot].gp1;
  switch (mode) {
    case 5u: { return nl * 0.5 + float3(0.5); }
    case 6u: { return pl; }
    case 8u: case 9u: {
      let p = select(mode == 8u, pl, pe) * g0.xyz + float3(g0.w, g1.x, g1.y);
      return float3(perlinNoise(p, 0u), perlinNoise(p, 1013u), perlinNoise(p, 2026u));
    }
    case 10u: case 11u: {
      let local = mode == 11u;
      let incident = normalize(select(local, pl - g0.yzw, pe));
      let nn = -select(local, nl, n);
      let eta = g0.x; let d = dot(nn, incident);
      let k = 1.0 - eta * eta * (1.0 - d * d);
      if (k < 0.0) { return float3(0.0); }
      return incident * eta - nn * (eta * d + sqrt(k));
    }
    case 2u: { return n; }
    case 3u: case 7u: { return pe; }
    case 4u: {
      // glsl::normalize divides by length. A reciprocal multiply can move a
      // filtered reflection across an 8-bit rounding boundary.
      return reflect(pe / max(length(pe), 1e-12), ne / max(length(ne), 1e-12));
    }
    default: { return n * 0.5 + float3(0.5); }
  }
}
float2 transformUv(uint slot, float2 uv) {
  let s = float3(uv, 1.0);
  let w = dot(T.t[slot].gx2.xyz, s);
  return float2(dot(T.t[slot].gx0.xyz, s), dot(T.t[slot].gx1.xyz, s)) / select(w != 0.0, w, 1.0);
}
float2 genUv(uint slot, float3 pe, float3 ne, float3 pl, float3 nl, bool front) {
  return transformUv(slot, genVec(T.t[slot].genMode, slot, pe, ne, pl, nl, front).xy);
}
bool eyeSpaceGen(uint mode) { return mode == 2u || mode == 3u || mode == 4u || mode == 7u || mode == 9u || mode == 10u; }

float4 projTexel(Projector P, int x, int y) {
  let n = int2(P.region.yz);
  let ix = wrapIndex(x, n.x, P.wrap.x); let iy = wrapIndex(y, n.y, P.wrap.y);
  if (ix < 0 || iy < 0) { return P.border; }
  return projectorAtlas.Load(int3(int2(ix, iy + int(P.region.x)), 0));
}
// The projected rgb x alpha at a world point (white when unresolved); false outside the volume.
bool projected(Projector P, float3 world, inout float3 rgb) {
  let e = mul(float4(world, 1.0), P.view);
  let d = -e.z;
  if (select(P.parallel != 0u, d < 0.0, d <= 0.0)) { return false; }
  if (P.near > 0.0 && d < P.near) { return false; }
  if (P.far > 0.0 && d > P.far) { return false; }
  let c = mul(e, P.proj);
  if (c.w <= 0.0 || c.x < -c.w || c.x > c.w || c.y < -c.w || c.y > c.w) { return false; }
  if (P.region.w == 0.0) { rgb = float3(1.0); return true; }
  let st = c.xy / c.w * 0.5 + float2(0.5);
  let n = int2(P.region.yz);
  let fx = wrapf(st.x, P.wrap.x, n.x) * float(n.x) - 0.5; let fy = wrapf(st.y, P.wrap.y, n.y) * float(n.y) - 0.5;
  float4 t;
  if (P.mag == 3u || P.mag == 4u) {
    var ix = int(floor(fx + 0.5)); var iy = int(floor(fy + 0.5));
    if (P.wrap.x == 2u && ix >= n.x) { ix = n.x - 1; }
    if (P.wrap.y == 2u && iy >= n.y) { iy = n.y - 1; }
    t = projTexel(P, ix, iy);
  } else {
    let x0 = int(floor(fx)); let y0 = int(floor(fy)); let tx = fx - float(x0); let ty = fy - float(y0);
    t = lerp(lerp(projTexel(P, x0, y0), projTexel(P, x0 + 1, y0), tx), lerp(projTexel(P, x0, y0 + 1), projTexel(P, x0 + 1, y0 + 1), tx), ty);
  }
  rgb = t.xyz * t.w;
  return true;
}

// §18.4.3 MultiTexture stage operator (MaterialShader multiCombine).
float4 combine(uint mode, float4 a1, float4 a2, float4 previous, float diffuseAlpha, float factorAlpha) {
  float4 r;
  switch (mode) {
    case 1u: { r = previous; break; }                 // OFF
    case 2u: { r = a1; break; }
    case 3u: { r = a2; break; }
    case 4u: { r = a1 * a2 * 2.0; break; }
    case 5u: { r = a1 * a2 * 4.0; break; }
    case 6u: { r = a1 + a2; break; }
    case 7u: { r = a1 + a2 - float4(0.5); break; }
    case 8u: { r = (a1 + a2 - float4(0.5)) * 2.0; break; }
    case 9u: { r = a1 - a2; break; }
    case 10u: { r = a1 + a2 - a1 * a2; break; }
    case 11u: case 12u: case 13u: case 14u: {
      var al = previous.w;
      if (mode == 11u) { al = diffuseAlpha; } else if (mode == 12u) { al = a1.w; } else if (mode == 13u) { al = factorAlpha; }
      r = a1 * al + a2 * (1.0 - al);
      break;
    }
    case 15u: { r = float4(a1.xyz + a2.xyz * a1.w, a1.w * a2.w); break; }
    case 16u: { r = float4(a1.xyz + a2.xyz * (1.0 - a1.w), a1.w * a2.w); break; }
    case 17u: { r = float4((float3(1.0) - a1.xyz) * a2.xyz + float3(a1.w), a1.w * a2.w); break; }
    case 18u: { r = float4(dot(a1.xyz * 2.0 - float3(1.0), a2.xyz * 2.0 - float3(1.0))); break; }
    default: { r = a1 * a2; }
  }
  return clamp(r, float4(0.0), float4(1.0));
}
