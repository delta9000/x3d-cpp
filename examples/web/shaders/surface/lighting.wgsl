// §17.2.2.3 attenuation and §17.4.3 spot factor; false when the light misses.
fn resolveLight(L : Light, posEye : vec3f, Lout : ptr<function, vec3f>, att : ptr<function, f32>) -> bool {
  if (L.kind == 0.0) {
    *Lout = select(vec3f(0.0), normalize(-L.dir), length(L.dir) > 1e-12);
    *att = 1.0;
    return true;
  }
  let toLight = L.pos - posEye;
  let dist = length(toLight);
  *Lout = select(vec3f(0.0, 0.0, 1.0), toLight * (1.0 / dist), dist > 1e-6);
  let fromLight = L.eyeToFalloff * -toLight;
  let d = length(fromLight);
  if (d > L.radius) { return false; }
  *att = 1.0 / max(L.atten.x + L.atten.y * d + L.atten.z * d * d, 1.0);
  if (L.kind == 2.0 && d > 0.0) {
    let ang = spotAngle(L.eyeToFalloff * L.dir, fromLight, d);
    if (ang >= L.cutoff) { return false; }
    if (ang > L.beam && L.cutoff > L.beam) { *att *= (L.cutoff - ang) / (L.cutoff - L.beam); }
  }
  return true;
}

// First face in the closed clip volume wins, including at cube seams. The
// receiver moves one texel along its unit normal, then the 3 x 3 texel block
// around its texel votes (ShadowMap.hpp occlusion).
fn visibility(first : u32, count : u32, intensity : f32, posEye : vec3f, normalEye : vec3f) -> f32 {
  for (var i = first; i < first + count; i++) {
    let M = F.shadowClip[i];
    var c = M * vec4f(posEye, 1.0);
    if (!(c.w > 0.0 && all(abs(c.xy) <= c.ww) && c.z >= 0.0 && c.z <= c.w)) { continue; }
    let texelSize = 2.0 * c.w / (f32(SHADOW_SIDE) * length(vec3f(M[0].x, M[1].x, M[2].x)));
    let n = length(normalEye);
    if (n > 0.5 && n < 2.0) {
      c = M * vec4f(posEye + normalEye * texelSize, 1.0);
      if (!(c.w > 0.0)) { return 1.0; }
    }
    let uv = vec2f(0.5) + vec2f(0.5, -0.5) * (c.xy / c.w);
    let texel = clamp(vec2i(floor(uv * f32(SHADOW_SIDE))), vec2i(0), vec2i(SHADOW_SIDE - 1));
    let z = c.z / c.w - 0x1p-20;
    var hits = 0u;
    for (var dy = -1; dy <= 1; dy++) {
      for (var dx = -1; dx <= 1; dx++) {
        let t = clamp(texel + vec2i(dx, dy), vec2i(0), vec2i(SHADOW_SIDE - 1));
        if (z > textureLoad(shadowDepth, t, i, 0)) { hits++; }
      }
    }
    return 1.0 - intensity * (f32(hits) * (1.0 / 9.0));
  }
  return 1.0;
}

// §42.3.1: offset the ray in layer-diagonal units. Only a perspective
// projector has an endpoint. Projector near/far planes clip receivers only.
fn projectorVisibility(P : Projector, posEye : vec3f, dir : vec3f, dist : f32) -> f32 {
  const epsilon = 1e-5;
  let origin = posEye * P.inverseScale + dir * epsilon;
  let limit = dist * P.inverseScale - epsilon;
  // No infinities, which WGSL need not keep. The host pads the boxes by more
  // than this and the rounding move a distance.
  let inverse = 1.0 / select(dir, vec3f(1e-20), abs(dir) < vec3f(1e-20));
  let count = arrayLength(&projectorNodes);
  for (var i = 0u; i < count;) {
    let node = projectorNodes[i];
    i++;
    if (node.skip != 0u) {
      let t0 = (node.a - origin) * inverse; let t1 = (node.b - origin) * inverse;
      let lo = min(t0, t1); let hi = max(t0, t1);
      let near = max(max(lo.x, lo.y), lo.z); let far = min(min(hi.x, hi.y), hi.z);
      if (!(near <= far && far >= 0.0 && (P.parallel != 0u || near <= limit))) { i = node.skip; }
      continue;
    }
    // Intersect.hpp rayTriangleBary: two-sided, with a relative determinant
    // threshold of four times binary64 epsilon (2^-50).
    let e1 = node.b - node.a; let e2 = node.c - node.a;
    let p = cross(dir, e2);
    let det = dot(e1, p);
    if (abs(det) <= 0x1p-50 * dot(abs(e1), abs(p))) { continue; }
    let tv = origin - node.a;
    let q = cross(tv, e1);
    let b = dot(tv, p) / det; let c = dot(dir, q) / det;
    let hit = dot(e2, q) / det;
    if (b >= 0.0 && c >= 0.0 && b + c <= 1.0 && hit > epsilon && (P.parallel != 0u || hit < limit)) {
      return 1.0 - P.shadowIntensity;
    }
  }
  return 1.0;
}

struct Surface {
  N : vec3f, V : vec3f, base : vec3f, ambient : vec3f, specCol : vec3f, expo : f32,
  physical : bool, NdV : f32, F0 : vec3f, diffColor : vec3f, alpha2 : f32,
};
const PI = 3.14159265358979323846;
// One light's contribution: direct = its colour x intensity x attenuation, amb = colour x ambientIntensity x attenuation.
fn lightTerm(S : Surface, L : vec3f, direct : vec3f, amb : vec3f) -> vec3f {
  if (S.physical) {
    var r = S.diffColor * amb;
    let NdL = max(dot(S.N, L), 0.0);
    if (NdL <= 0.0 || S.NdV <= 0.0) { return r; }
    // Match glsl::normalize's division. A rounded inverse length can
    // move a GGX highlight across an 8-bit colour boundary.
    let h = L + S.V;
    let len = length(h);
    let H = select(vec3f(0.0), h / len, len > 1e-12);
    let NdH = max(dot(S.N, H), 0.0); let VdH = max(dot(S.V, H), 0.0);
    let den = NdH * NdH * (S.alpha2 - 1.0) + 1.0;
    let D = S.alpha2 / (PI * den * den);
    let GV = NdL * sqrt(S.NdV * S.NdV * (1.0 - S.alpha2) + S.alpha2);
    let GL = S.NdV * sqrt(NdL * NdL * (1.0 - S.alpha2) + S.alpha2);
    let Vis = 0.5 / max(GV + GL, 1e-5);
    let f = 1.0 - VdH; let grazing = f * f * f * f * f;
    let F = S.F0 + (vec3f(1.0) - S.F0) * grazing;
    let diffuse = S.diffColor * (0.96 * (1.0 - grazing) / PI);
    return r + (diffuse + D * Vis * F) * direct * NdL;
  }
  var r = S.ambient * amb + S.base * direct * max(dot(S.N, L), 0.0);
  let H = L + S.V;
  let hl = length(H);
  let ndh = select(0.0, max(dot(S.N, H) / hl, 0.0), hl > 1e-6);
  return r + S.specCol * direct * select(1.0, pow(ndh, S.expo), S.expo > 0.0);
}
fn linearToSRGB(c : vec3f) -> vec3f {
  let hi = 1.055 * pow(clamp(c, vec3f(0.0), vec3f(1.0)), vec3f(1.0 / 2.4)) - vec3f(0.055);
  return select(hi, c * 12.92, c < vec3f(0.0031308));
}
