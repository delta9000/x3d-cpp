module blend;
// How a splat blends over the scene, in linear light. SPLAT_LOD transfers
// colours as the CPU's level of detail path does.
import shared.color;
import splats.frame;
#ifdef SPLAT_LOD
import splats.lod_encode;
#endif
#ifdef SPLAT_LOD
public float3 decoded(float3 c) { return lodLinear(c); }
public float3 encoded(float3 c) { return lodEncode(c); }
#else
public float3 decoded(float3 c) { return toLinear(c); }
public float3 encoded(float3 c) { return linearToSrgbUnbounded(c); }
#endif
// SplatRender.hpp gaussian: native exp can disagree at byte boundaries.
public float gaussian(float power) {
  let ln2 = 0.69314718056f;
  let k = uint(0.5 - power / ln2);
  let r = power + float(k) * ln2;
  var p = 1.0f / 5040.0;
  p = p * r + 1.0 / 720.0;
  p = p * r + 1.0 / 120.0;
  p = p * r + 1.0 / 24.0;
  p = p * r + 1.0 / 6.0;
  p = p * r + 0.5;
  p = p * r + 1.0;
  return (p * r + 1.0) / float(1u << k);
}
// The opacity at offset d from the centre, or zero where the splat is not drawn.
public float opacity(Splat v, float2 d) {
  let p = -0.5 * (v.conic.x * d.x * d.x + 2.0 * v.conic.y * d.x * d.y + v.conic.z * d.y * d.y);
  if (p > 0.0 || p < -4.5) { return 0.0; }
  let a = min(0.99, v.color.a * gaussian(p));
  return select(a >= 1.0 / 255.0, a, 0.0);
}
// The bytes of a pixel whose linear colour is c.
public float4 displayed(float4 c) { return floor(float4(encoded(c.rgb), c.a) * 255.0 + 0.5) / 255.0; }
