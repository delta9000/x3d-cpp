@group(0) @binding(1) var<storage, read> splats : array<Splat>;
@group(0) @binding(2) var<storage, read> masks : array<u32>;
@vertex fn vs(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
  return vec4f(vec2f(f32((i << 1u) & 2u), f32(i & 2u)) * 2.0 - 1.0, 0.0, 1.0);
}
// SplatRender.hpp gaussian: native exp can disagree at byte boundaries.
fn gaussian(power : f32) -> f32 {
  const ln2 = 0.69314718056f;
  let k = u32(0.5 - power / ln2);
  let r = power + f32(k) * ln2;
  var p = 1.0f / 5040.0;
  p = p * r + 1.0 / 720.0;
  p = p * r + 1.0 / 120.0;
  p = p * r + 1.0 / 24.0;
  p = p * r + 1.0 / 6.0;
  p = p * r + 0.5;
  p = p * r + 1.0;
  return (p * r + 1.0) / f32(1u << k);
}
fn composite(pos : vec2f, bg : vec4f, depth : f32) -> vec4f {
  let xy = floor(pos) + 0.5 - F.viewport.zw;
  let pixel = vec2f(xy.x, F.viewport.y - xy.y);
  if (any(pixel < vec2f(0)) || any(pixel >= F.viewport.xy)) { return bg; }
  var dst = vec4f(toLinear(bg.rgb), bg.a);
  let count = arrayLength(&splats);
  let base = tileBase(vec2u(pixel), count);
  for (var j = 0u; j < (count + 31u) / 32u; j++) {
    var bits = masks[base + j];
    while (bits != 0u) {
      let v = splats[32u * j + firstTrailingBit(bits)];
      bits &= bits - 1u;
      let d = pixel - v.centre;
      if (v.depth <= depth || any(abs(d) > vec2f(v.radius))) { continue; }
      let p = -0.5 * (v.conic.x * d.x * d.x + 2.0 * v.conic.y * d.x * d.y + v.conic.z * d.y * d.y);
      if (p > 0.0 || p < -4.5) { continue; }
      let a = min(0.99, v.color.a * gaussian(p));
      if (a >= 1.0 / 255.0) { dst = vec4f(v.color.rgb, 1) * a + dst * (1.0 - a); }
    }
  }
  return floor(vec4f(toStored(dst.rgb), dst.a) * 255.0 + 0.5) / 255.0;
}
