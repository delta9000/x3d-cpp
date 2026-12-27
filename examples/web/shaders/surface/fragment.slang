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
#ifdef LINE_QUADS
[shader("fragment")]
float4 fsSegment(VOut v) : SV_Target {
  let on = v.uv23.y < 1.5 || segmentOn(v);
  v.uv01 = float4(0.0); v.uv23 = float4(0.0);
  let color = fsStamp(v);
  if (!on) { discard; }
  return color;
}
#endif
float4 triangleColor(VOut v, bool front) {
  let color = shade(v, front, false);
  if (I.hatched != 0u && hatchAt(v.clip.xy, I.framebufferHeight)) {
    return float4(applyFog(I.hatchColor, v.posEye, v.tc3aFog.w), color.a);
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
#ifdef CORNER_SQUARES
// The square faces the viewer. The normal tells which side of the surface does.
[shader("fragment")]
float4 fsCorner(VOut v) : SV_Target {
#ifdef INSTANCED
  placement = v.slot;
#endif
  return primColor(triangleColor(v, dot(v.normalEye, v.posEye) <= 0.0));
}
#endif
#ifdef SMOOTH_TEXT
// A glyph quad on a target of four samples: each sample tests the ink where it lies.
[shader("fragment")]
float4 fsText(VOut v, bool front : SV_IsFrontFace, uint k : SV_SampleIndex) : SV_Target {
#ifdef INSTANCED
  placement = v.slot;
#endif
  static const float2 samples[4] = {
    float2(-0.125, -0.375), float2(0.375, -0.125), float2(-0.375, 0.125), float2(0.125, 0.375)
  };
  let at = samples[k & 3u];
  let uv = v.uv23.zw + ddx_fine(v.uv23.zw) * at.x + ddy_fine(v.uv23.zw) * at.y;
  // Discard after shading, as shade does for LATE_DISCARD.
  let color = primColor(triangleColor(v, front));
  if (glyphCoverage(uv) < 0.5) { discard; }
  return color;
}
#endif
[shader("fragment")]
void fsShadow(VOut v, bool front : SV_IsFrontFace) {
#ifdef INSTANCED
  placement = v.slot;
#endif
  if (I.filled == 0u && (I.hatched == 0u || !hatchAt(v.clip.xy, SHADOW_SIDE))) { discard; }
  shade(v, front, false);
}
