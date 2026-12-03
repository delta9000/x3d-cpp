#version 330 core
// splat.frag — the KHR_gaussian_splatting ellipse kernel: alpha =
// opacity * exp(-0.5 dᵀ C d), cut at 3 sigma. LIN_REC709_DISPLAY colours are
// encoded to sRGB per splat, as the CPU reference renderer does.
in vec2 vOffset;
in vec4 vConic;
in vec4 vColor;
out vec4 fragColor;
vec3 toSrgb(vec3 c) {
  c = clamp(c, 0.0, 1.0);
  return mix(12.92 * c, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}
void main() {
  vec2 d = vOffset;
  float power = -0.5 * (vConic.x * d.x * d.x + 2.0 * vConic.y * d.x * d.y + vConic.z * d.y * d.y);
  if (power > 0.0 || power < -4.5) discard;
  float alpha = min(0.99, vColor.a * exp(power));
  if (alpha < 1.0 / 255.0) discard;
  vec3 rgb = vConic.w > 0.5 ? toSrgb(vColor.rgb) : vColor.rgb;
  fragColor = vec4(rgb, alpha);
}
