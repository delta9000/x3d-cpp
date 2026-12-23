module color;
// sRGB and linear light, IEC 61966-2-1.
public float3 srgbToLinear(float3 c) {
  return select(c <= float3(0.04045), c / 12.92, pow((c + 0.055) / 1.055, float3(2.4)));
}
public float3 linearToSrgb(float3 c) {
  let curve = 1.055 * pow(clamp(c, float3(0.0), float3(1.0)), float3(1.0 / 2.4)) - 0.055;
  return select(c < float3(0.0031308), c * 12.92, curve);
}
// For light that a colour still multiplies: not cut off at 1.
public float3 linearToSrgbUnbounded(float3 c) {
  return select(c < float3(0.0031308), c * 12.92, 1.055 * pow(c, float3(1.0 / 2.4)) - 0.055);
}
// What an 8-bit target stores, with half steps rounded up as the CPU framebuffer does.
public float4 storedBytes(float4 c) {
  return floor(clamp(c, float4(0.0), float4(1.0)) * 255.0 + 0.5) / 255.0;
}
// A unorm8 texel as the CPU's byte / 255. 1 / 255 is split into a high and a low
// part, because its rounded reciprocal moves values at MASK and shadow edges.
public float4 unormBytes(float4 texel) {
  let bytes = round(texel * 255.0);
#ifdef FOLDS_CONSTANT_PRODUCTS
  // Mesa folds the two products back into bytes * (1 / 255). Form the exact high
  // term by shifting the integer: 204 / 255 must round to 0x3f4ccccd.
  return (float4(uint4(bytes) << 8u) + bytes * (256.0 / 255.0)) * (1.0 / 65536.0);
#else
  return bytes * (1.0 / 256.0) + bytes * (1.0 / 65280.0);
#endif
}
