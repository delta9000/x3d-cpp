// The CPU framebuffer rounds half steps up when storing opaque colour.
override byteTarget : bool = true;
fn primColor(c : vec4f) -> vec4f {
  if (!byteTarget || I.primitiveBlend != 0u) { return c; }
  return floor(clamp(c, vec4f(0.0), vec4f(1.0)) * 255.0 + 0.5) / 255.0;
}
@fragment fn fsStamp(v : VOut) -> @location(0) vec4f {
  if (I.hasNormals != 0u || I.pointSprite != 0u) {
    return primColor(shade(v, true, I.pointSprite != 0u));
  }
  return primColor(vec4f(select(I.material.emissive, v.color.rgb, I.hasColors != 0u),
                         select(I.material.diffuse.a, v.color.a, I.hasColors == 2u)));
}
fn triangleColor(v : VOut, front : bool) -> vec4f {
  let color = shade(v, front, false);
  if (I.hatched != 0u && hatchAt(v.clip.xy, I.framebufferHeight)) {
    return vec4f(applyFog(I.hatchColor, v.posEye, v.fogDepth), color.a);
  }
  if (I.filled == 0u) { discard; }
  return color;
}
@fragment fn fs(v : VOut, @builtin(front_facing) front : bool) -> @location(0) vec4f {
  return primColor(triangleColor(v, front));
}
@fragment fn fsShadow(v : VOut, @builtin(front_facing) front : bool) {
  if (I.filled == 0u && (I.hatched == 0u || !hatchAt(v.clip.xy, SHADOW_SIDE))) { discard; }
  _ = shade(v, front, false);
}
