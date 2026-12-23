implementing surface;
float4 primColor(float4 c) {
#ifdef FLOAT_TARGET
  // An 8-bit target clamps the blend source. Premultiplying here keeps the float
  // target's source-over unclamped, since any product above one also stores as one.
  if (premultiply && I.primitiveBlend != 0u) { return float4(c.rgb * c.a, c.a); }
#endif
  if (!byteTarget || I.primitiveBlend != 0u) { return c; }
  return storedBytes(c);
}
[shader("fragment")]
float4 fsStamp(VOut v) : SV_Target {
  if (I.hasNormals != 0u || I.pointSprite != 0u) {
    return primColor(shade(v, true, I.pointSprite != 0u));
  }
  return primColor(float4(select(I.hasColors != 0u, v.color.rgb, I.material.emissive),
                         select(I.hasColors == 2u, v.color.a, I.material.diffuse.a)));
}
float4 triangleColor(VOut v, bool front) {
  let color = shade(v, front, false);
  if (I.hatched != 0u && hatchAt(v.clip.xy, I.framebufferHeight)) {
    return float4(applyFog(I.hatchColor, v.posEye, v.fogDepth), color.a);
  }
  if (!fullCoverage && I.filled == 0u) { discard; }
  return color;
}
[shader("fragment")]
float4 fs(VOut v, bool front : SV_IsFrontFace) : SV_Target {
#ifdef INSTANCED
  placement = v.slot;
#endif
  return primColor(triangleColor(v, front));
}
[shader("fragment")]
void fsShadow(VOut v, bool front : SV_IsFrontFace) {
#ifdef INSTANCED
  placement = v.slot;
#endif
  if (I.filled == 0u && (I.hatched == 0u || !hatchAt(v.clip.xy, SHADOW_SIDE))) { discard; }
  shade(v, front, false);
}
