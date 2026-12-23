implementing surface;
// Coverage on the CPU rasterizer's 1/16 pixel grid, for a host whose driver snaps
// vertices differently. Interpolation and depth use the unsnapped coordinates.
#ifdef SNAPPED_COVERAGE
float4 coveragePosition(float4 c) {
  let xy = captureScreen(c).xy - F.origin;
  let rounded = sign(xy) * floor(abs(xy) * 16.0 + 0.5) / 16.0;
  return float4((rounded / F.viewport * 2.0 - 1.0) * c.w, c.zw);
}
// The same grid for a shadow map.
float4 snappedPosition(float4 c) {
  if (c.w <= 0.0) { return c; }
  let grid = 8.0 * F.viewport;
  let snapped = floor((c.xy / c.w + 1.0) * grid + 0.5);
  return float4((snapped / grid - 1.0) * c.w, c.zw);
}
// Keep the column accumulation order of the CPU reference. Canonicalize
// signed zero at product boundaries so Mesa cannot fuse a multiply into
// the following add and move a vertex across a subpixel tie.
float4 product(float4 a, float b) {
  let v = a * b;
  return select(v == float4(0.0), float4(0.0), v);
}
float4 transformColumn(float4x4 m, float4 v) {
  return product(m[0], v.x) + product(m[1], v.y) + product(m[2], v.z) + product(m[3], v.w);
}
float4 clipColumn(float4 v) { return transformColumn(F.proj, transformColumn(F.view, v)); }
float4 captureClip(float3 p) {
  let model = itemModel();
  let m = float4x4(clipColumn(model[0]), clipColumn(model[1]), clipColumn(model[2]), clipColumn(model[3]));
  return transformColumn(m, float4(p, 1.0));
}
// A triangle clipped against reverse-Z near produces at most two triangles.
// Pass edge endpoints and parameters flat so fsCapture can reconstruct the
// same object-space inputs as a mesh clipped before shading.
struct Corner { uint a; uint b; float t; float4 clip; };
void clipTriangle(uint3 ids, uint i, inout Triangle t) {
  float4 c[3] = { captureVertex(ids.x).clip, captureVertex(ids.y).clip, captureVertex(ids.z).clip };
  Corner polygon[4] = {};
  uint count = 0u;
  for (uint k = 0u; k < 3u; k++) {
    let j = (k + 1u) % 3u;
    let da = c[k].w - c[k].z;
    let db = c[j].w - c[j].z;
    if (da >= 0.0) {
      polygon[count] = { ids[k], ids[k], 0.0, c[k] };
      count++;
    }
    if ((da >= 0.0) != (db >= 0.0)) {
      let s = da / (da - db);
      polygon[count] = { ids[k], ids[j], s, c[k] + product(c[j] - c[k], s) };
      count++;
    }
  }
  let fan = (i / 3u) % 2u;
  if (count < 3u + fan) {
    t.clip = float4(2.0, 2.0, 2.0, 1.0);
    return;
  }
  Corner corners[3] = { polygon[0], polygon[1u + fan], polygon[2u + fan] };
  t.clip = coveragePosition(corners[i % 3u].clip);
  t.ids = uint3(corners[0].a, corners[1].a, corners[2].a);
  t.ends = uint3(corners[0].b, corners[1].b, corners[2].b);
  t.weights = float3(corners[0].t, corners[1].t, corners[2].t);
  t.screen0 = captureScreen(corners[0].clip);
  t.screen1 = captureScreen(corners[1].clip);
  t.screen2 = captureScreen(corners[2].clip);
}
#endif
