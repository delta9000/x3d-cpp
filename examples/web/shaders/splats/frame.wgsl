// Project in sorted order. Each bit in a tile marks one candidate in that
// order, so overlapping ellipses never race to update a colour sample.
struct Frame { view : mat4x4f, proj : mat4x4f, counts : vec4u, viewport : vec4f };
@group(0) @binding(0) var<uniform> F : Frame;
struct Splat { centre : vec2f, depth : f32, radius : f32, conic : vec3f, color : vec4f };
fn linear(c : vec3f) -> vec3f {
  // x^2.4 = x² fifthRoot(x²). Refine the native pow estimate once
  // because its error can move a final sRGB byte across a half step.
  let x = (c + 0.055) / 1.055;
  let y = pow(x, vec3f(0.4));
  let root = y + (x * x / (y * y * y * y) - y) * 0.2;
  return select(x * x * root, c / 12.92, c <= vec3f(0.04045));
}
// Match the CPU LOD path without a device-dependent pow seed.
fn lodLinear(c : vec3f) -> vec3f {
  let x = (c + 0.055) * (1.0f / 1.055f);
  let root = sqrt(x);
  var y = (root + sqrt(root)) * 0.5;
  for (var i = 0; i < 4; i++) {
    y += (x * x / (y * y * y * y) - y) * 0.2;
  }
  return select(x * x * y, c / 12.92, c <= vec3f(0.04045));
}
fn tileBase(xy : vec2u, count : u32) -> u32 {
  let tile = xy / F.counts.w;
  let columns = (u32(F.viewport.x) + F.counts.w - 1u) / F.counts.w;
  return (tile.y * columns + tile.x) * ((count + 31u) / 32u);
}
