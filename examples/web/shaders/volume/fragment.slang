implementing volume;
[shader("vertex")]
float4 vs(uint i : SV_VertexID) : SV_Position { return fullscreen(i); }
#ifdef SHADER_BLEND
// The host cannot rely on fixed-function blending to round as the CPU
// framebuffer does, so it binds the stored colour and blends here.
#ifdef MULTISAMPLED
[[vk::binding(8, 0)]] Texture2DMS<float4> previous;
float4 stored(int2 pixel, int k) { return previous.Load(pixel, k); }
#else
[[vk::binding(8, 0)]] Texture2D<float4> previous;
float4 stored(int2 pixel, int k) { return previous.Load(int3(pixel, 0)); }
#endif
#endif
#ifdef MULTISAMPLED
float storedDepth(int2 pixel, int k) { return depthTex.Load(pixel, k); }
#else
float storedDepth(int2 pixel, int k) { return depthTex.Load(int3(pixel, 0)); }
#endif
float4 shade(float2 pos) {
  let R = V.region;
  let nx = (pos.x - R.x) / R.z * 2.0 - 1.0;
  let ny = (R.y + R.w - pos.y) / R.w * 2.0 - 1.0;
  let depth = storedDepth(int2(pos), 0);
  if (depth >= 1.0) { discard; }
  let start = mul(float4(nx, ny, 1.0, 1.0), V.invVP);
  let end = mul(float4(nx, ny, depth, 1.0), V.invVP);
  let o = mul(float4(start.xyz / start.w, 1.0), V.invWorld).xyz;
  // At infinity the homogeneous endpoint is a direction. Only the box
  // bounds the ray in that case, even for a translated volume or camera.
  var direction = mul(end, V.invWorld).xyz;
  if (end.w != 0.0) { direction = mul(float4(end.xyz / end.w, 1.0), V.invWorld).xyz - o; }
  gSpacing = V.dims.xyz / float3(textures[voxelsId()].dims);
  gRefStep = max(1e-6, min(abs(gSpacing.x), min(abs(gSpacing.y), abs(gSpacing.z))));
  gStep = gRefStep;
  gDir = safeNormalize(direction); gOrigin = o; gDensity = -1;
  float t0 = 0.0; float t1 = 0.0;
  if (!rayBox(o, gDir, t0, t1)) { discard; }
  t0 = max(t0, 0.0);
  if (end.w != 0.0) { t1 = min(t1, length(direction)); }
  if (t1 <= t0) { discard; }
  gView = -gDir;
  var c = float4(0.0);
  if (V.dims.w == 2.0) { c = isoSurfaces(t0, t1); }
  else if (V.dims.w == 1.0 && uint(sv(0, 0u).x) == 6u && sv(0, 0u).y > 0.0) { c = project(0, t0, t1); }
  else { c = composite(t0, t1); }
  if (c.a < 1.0 / 255.0) { discard; }
  return c;
}
#ifdef SHADER_BLEND
#ifdef MULTISAMPLED
[shader("fragment")]
float4 fs(float4 pos : SV_Position, uint k : SV_SampleIndex) : SV_Target {
#else
static const uint k = 0u;
[shader("fragment")]
float4 fs(float4 pos : SV_Position) : SV_Target {
#endif
  let pixel = floor(pos.xy);
  let under = stored(int2(pixel), int(k));
  let c = shade(pixel + 0.5);
  return float4(under.rgb + (c.rgb - under.rgb) * c.a, under.a + c.a * (1.0 - under.a));
}
#else
[SpecializationConstant] const bool byteTarget = true;
[shader("fragment")]
float4 fs(float4 pos : SV_Position) : SV_Target {
  let c = shade(pos.xy);
  // As for opaque triangles, a transfer table can land exactly on a half step.
  return select(byteTarget && c.a == 1.0, floor(c * 255.0 + 0.5) / 255.0, c);
}
#endif
