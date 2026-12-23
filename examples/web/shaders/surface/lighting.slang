implementing surface;
// §17.2.2.3 attenuation and §17.4.3 spot factor; false when the light misses.
bool resolveLight(Light L, float3 posEye, out float3 Lout, out float att) {
  att = 0.0;
  if (L.kind == 0.0) {
    Lout = select(length(L.dir) > 1e-12, normalize(-L.dir), float3(0.0));
    att = 1.0;
    return true;
  }
  let toLight = L.pos - posEye;
  let dist = length(toLight);
  Lout = select(dist > 1e-6, toLight * (1.0 / dist), float3(0.0, 0.0, 1.0));
  let fromLight = mul(-toLight, L.eyeToFalloff);
  let d = length(fromLight);
  if (d > L.radius) { return false; }
  att = 1.0 / max(L.atten.x + L.atten.y * d + L.atten.z * d * d, 1.0);
  if (L.kind == 2.0 && d > 0.0) {
    let ang = spotAngle(mul(L.dir, L.eyeToFalloff), fromLight, d);
    if (ang >= L.cutoff) { return false; }
    if (ang > L.beam && L.cutoff > L.beam) { att *= (L.cutoff - ang) / (L.cutoff - L.beam); }
  }
  return true;
}

// First face in the closed clip volume wins, including at cube seams. The
// receiver moves one texel along its unit normal, then the 3 x 3 texel block
// around its texel votes (ShadowMap.hpp occlusion).
float visibility(uint first, uint count, float intensity, float3 posEye, float3 normalEye) {
  for (uint i = first; i < first + count; i++) {
    let M = F.shadowClip[i];
    var c = mul(float4(posEye, 1.0), M);
    if (!(c.w > 0.0 && all(abs(c.xy) <= c.ww) && c.z >= 0.0 && c.z <= c.w)) { continue; }
    let texelSize = 2.0 * c.w / (float(SHADOW_SIDE) * length(float3(M[0].x, M[1].x, M[2].x)));
    let n = length(normalEye);
    if (n > 0.5 && n < 2.0) {
      c = mul(float4(posEye + normalEye * texelSize, 1.0), M);
      if (!(c.w > 0.0)) { return 1.0; }
    }
    let uv = float2(0.5) + float2(0.5, -0.5) * (c.xy / c.w);
    let texel = clamp(int2(floor(uv * float(SHADOW_SIDE))), int2(0), int2(SHADOW_SIDE - 1));
    let z = c.z / c.w - 0x1p-20;
    uint hits = 0u;
    for (int dy = -1; dy <= 1; dy++) {
      for (int dx = -1; dx <= 1; dx++) {
        let t = clamp(texel + int2(dx, dy), int2(0), int2(SHADOW_SIDE - 1));
        if (z > shadowDepth.Load(int4(t, i, 0))) { hits++; }
      }
    }
    return 1.0 - intensity * (float(hits) * (1.0 / 9.0));
  }
  return 1.0;
}

// §42.3.1: offset the ray in layer-diagonal units. Only a perspective
// projector has an endpoint. Projector near/far planes clip receivers only.
float projectorVisibility(Projector P, float3 posEye, float3 dir, float dist) {
  let epsilon = 1e-5;
  let origin = posEye * P.inverseScale + dir * epsilon;
  let limit = dist * P.inverseScale - epsilon;
  // No infinities, which shaders need not keep. The host pads the boxes by more
  // than this and the rounding move a distance.
  let inverse = 1.0 / select(abs(dir) < float3(1e-20), float3(1e-20), dir);
  let count = elements(projectorNodes);
  for (uint i = 0u; i < count;) {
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
