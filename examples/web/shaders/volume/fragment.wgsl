override byteTarget : bool = true;
@vertex fn vs(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
  return vec4f(vec2f(f32((i << 1u) & 2u), f32(i & 2u)) * 2.0 - vec2f(1.0), 0.0, 1.0);
}
@fragment fn fs(@builtin(position) pos : vec4f) -> @location(0) vec4f {
  let R = V.region;
  let nx = (pos.x - R.x) / R.z * 2.0 - 1.0;
  let ny = (R.y + R.w - pos.y) / R.w * 2.0 - 1.0;
  let depth = textureLoad(depthTex, vec2i(pos.xy), 0);
  if (depth >= 1.0) { discard; }
  let start = V.invVP * vec4f(nx, ny, 1.0, 1.0);
  let end = V.invVP * vec4f(nx, ny, depth, 1.0);
  let o = (V.invWorld * vec4f(start.xyz / start.w, 1.0)).xyz;
  // At infinity the homogeneous endpoint is a direction. Only the box
  // bounds the ray in that case, even for a translated volume or camera.
  var direction = (V.invWorld * end).xyz;
  if (end.w != 0.0) { direction = (V.invWorld * vec4f(end.xyz / end.w, 1.0)).xyz - o; }
  gSpacing = V.dims.xyz / vec3f(textures[voxelsId()].dims);
  gRefStep = max(1e-6, min(abs(gSpacing.x), min(abs(gSpacing.y), abs(gSpacing.z))));
  gStep = gRefStep;
  gDir = safeNormalize(direction); gOrigin = o; gDensity = -1;
  var t0 = 0.0; var t1 = 0.0;
  if (!rayBox(o, gDir, &t0, &t1)) { discard; }
  t0 = max(t0, 0.0);
  if (end.w != 0.0) { t1 = min(t1, length(direction)); }
  if (t1 <= t0) { discard; }
  gView = -gDir;
  var c = vec4f(0.0);
  if (V.dims.w == 2.0) { c = isoSurfaces(t0, t1); }
  else if (V.dims.w == 1.0 && u32(sv(0, 0u).x) == 6u && sv(0, 0u).y > 0.0) { c = project(0, t0, t1); }
  else { c = composite(t0, t1); }
  if (c.a < 1.0 / 255.0) { discard; }
  // As for opaque triangles, a transfer table can land exactly on a half step.
  if (byteTarget && c.a == 1.0) { return floor(c * 255.0 + 0.5) / 255.0; }
  return c;
}
