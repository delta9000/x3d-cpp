// Both surface and volume lighting measure the spot angle in the falloff
// frame. SwiftShader's acos loses precision in a narrow beam-to-cutoff ramp.
fn spotAngle(axis : vec3f, fromLight : vec3f, d : f32) -> f32 {
  let n = length(axis);
  let unit = axis / select(1.0, n, n > 1e-12);
  let c = clamp(dot(unit, fromLight) / d, -1.0, 1.0);
  return atan2(sqrt((1.0 - c) * (1.0 + c)), c);
}
