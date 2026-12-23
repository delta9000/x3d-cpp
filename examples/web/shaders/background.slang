import shared.cube;
import shared.fullscreen;
struct Bg {
  float4x4 eyeToBg;
  float projX; float projY; uint ortho; float opacity;
  uint nSky; uint nSkyAng; uint nGround; uint nGroundAng;
  float4 sky[16];  // rgb; .w of entry i + 1 holds angle i
  float4 ground[16];
  float4 faces[6];  // CubeFace order: atlas row, width, height, bound
  uint4 faceWrap[6];  // wrap s, wrap t, mag filter
  uint capture; uint opaquePanorama; float2 offset;
};
[[vk::binding(0, 0)]] ConstantBuffer<Bg> B;
[[vk::binding(1, 0)]] Texture2D<float4> atlas;
struct VOut { float4 pos : SV_Position; [[vk::location(0)]] float2 ndc; };
[shader("vertex")]
VOut vs(uint i : SV_VertexID) {
  let p = fullscreen(i);
  return { p, p.xy };
}
// The gradient colour at an angle from the zenith, or from the nadir for the ground.
float3 ramp(float ang, bool ground) {
  let nc = select(ground, B.nGround, B.nSky); let na = select(ground, B.nGroundAng, B.nSkyAng);
  float4 c[16] = B.sky;
  if (ground) { c = B.ground; }
  if (nc <= 1u || na == 0u) { return c[0].xyz; }
  let a0 = c[1].w;
  if (ang <= a0) { return lerp(c[0].xyz, c[1].xyz, select(a0 > 1e-6, ang / a0, 0.0)); }
  for (uint i = 1u; i < na && i + 1u < nc; i++) {
    if (ang <= c[i + 1u].w) {
      let span = c[i + 1u].w - c[i].w;
      return c[i].xyz + (c[i + 1u].xyz - c[i].xyz) * select(span > 1e-6, (ang - c[i].w) / span, 0.0);
    }
  }
  return c[nc - 1u].xyz;
}
int wrapIndex(int x, int n, uint m) {
  if (m == 1u) { return ((x % n) + n) % n; }
  return clamp(x, 0, n - 1);
}
float4 faceTexel(uint f, int x, int y) {
  let r = B.faces[f]; let w = B.faceWrap[f];
  return atlas.Load(int3(int2(wrapIndex(x, int(r.y), w.x), wrapIndex(y, int(r.z), w.y) + int(r.x)), 0));
}
float wrapf(float c, uint m, float n) {
  if (m == 1u) { return c - floor(c); }
  let edge = 0.5 / n; return clamp(c, edge, 1.0 - edge);
}
[shader("fragment")]
float4 fs(VOut v) : SV_Target {
  let ray = select(B.ortho != 0u, float3(0.0, 0.0, -1.0), float3((v.ndc.x + B.offset.x) / B.projX, (v.ndc.y + B.offset.y) / B.projY, -1.0));
  let dir = normalize(mul(float4(ray, 0.0), B.eyeToBg).xyz);
  var angle = acos(clamp(dir.y, -1.0, 1.0));
  if (B.capture != 0u) { angle = atan2(length(dir.xz), dir.y); }
  var color = float3(0.0);
  if (B.nSky > 0u) { color = ramp(angle, false); }
  if (B.nGround > 0u) {
    let maxGround = select(B.nGroundAng > 0u, B.ground[B.nGroundAng].w, 0.0);
    if (3.14159265358979323846 - angle <= maxGround) { color = ramp(3.14159265358979323846 - angle, true); }
  }
  let hit = cubeFaceUv(dir);
  let face = hit.face; let uv = hit.uv;
  var image = float4(0.0);
  let r = B.faces[face];
  if (r.w != 0.0) {
    let wm = B.faceWrap[face];
    let fx = wrapf(uv.x, wm.x, r.y) * r.y - 0.5; let fy = wrapf(uv.y, wm.y, r.z) * r.z - 0.5;
    if (wm.z == 3u || wm.z == 4u) { image = faceTexel(face, int(floor(fx + 0.5)), int(floor(fy + 0.5))); }
    else {
      let x0 = int(floor(fx)); let y0 = int(floor(fy)); let tx = fx - float(x0); let ty = fy - float(y0);
      image = lerp(lerp(faceTexel(face, x0, y0), faceTexel(face, x0 + 1, y0), tx), lerp(faceTexel(face, x0, y0 + 1), faceTexel(face, x0 + 1, y0 + 1), tx), ty);
    }
  }
  // Premultiplied: the gradient at the Background's opacity, then the face texel over it by its alpha.
  let ta = clamp(image.w, 0.0, 1.0);
  let alpha = select(B.opaquePanorama != 0u, 1.0, 1.0 - (1.0 - B.opacity) * (1.0 - ta));
  return float4(color * B.opacity * (1.0 - ta) + image.xyz * ta, alpha);
}
