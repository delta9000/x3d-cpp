fn toLinear(c : vec3f) -> vec3f { return linear(c); }
fn toStored(c : vec3f) -> vec3f {
  return select(1.055 * pow(c, vec3f(1.0 / 2.4)) - 0.055, 12.92 * c, c < vec3f(0.0031308));
}
