implementing surface;
float3 irradiance(uint i, float3 direction) {
  let len = length(direction);
  let basis = shBasis(select(len > 1e-12, direction / len, float3(0.0)));
  var e = float3(0.0);
  for (uint k = 0u; k < 9u; k++) { e += environment[i].sh[k].xyz * basis[k]; }
  return max(e, float3(0.0));
}
float3 envTexel(int2 p, int layer, bool physical) {
  let c = specularAtlas.Load(int4(p, layer, 0));
  return select(physical, decode(c).xyz, c.xyz);
}
float3 envSpecular(uint i, float3 direction, bool physical) {
  if (all(direction == float3(0.0))) { return float3(1.0); }
  let lookup = cubeFaceUv(direction);
  let face = lookup.face;
  let size = int2(environment[i].faceSize[face]);
  if (size.x == 0) { return float3(1.0); }
  let inset = float2(0.5) / float2(size);
  let p = clamp(lookup.uv, inset, float2(1.0) - inset) * float2(size) - 0.5;
  let region = environment[i].region;
  let offset = int2(0, int(region.x));
  let layer = int(region.y + face);
  if ((environment[i].nearestMask & (1u << face)) != 0u) {
    return envTexel(int2(floor(p + 0.5)) + offset, layer, physical);
  }
  let lo = max(int2(floor(p)), int2(0)) + offset;
  let hi = min(int2(floor(p)) + 1, size - 1) + offset;
  let t = frac(p);
  let c00 = envTexel(lo, layer, physical);
  let c01 = envTexel(int2(lo.x, hi.y), layer, physical);
  let a = c00 + (envTexel(int2(hi.x, lo.y), layer, physical) - c00) * t.x;
  let b = c01 + (envTexel(hi, layer, physical) - c01) * t.x;
  return a + (b - a) * t.y;
}
float3 environmentTerm(uint i, Surface S, float roughness, float3 N, float3 R) {
  let rotation = transpose(environment[i].environmentToWorld);
  let localR = mul(R, rotation);
  let worldSH = environment[i].diffuseWorld != 0u;
  let diffuse = irradiance(i, select(worldSH, N, mul(N, rotation)));
  let hasSpecular = environment[i].hasSpecular != 0u;
  var specular = float3(0.0);
  if (hasSpecular) {
    specular = envSpecular(i, select(environment[i].specularWorld != 0u, R, localR), S.physical);
  }
  let direct = environment[i].direct;
  let ambient = environment[i].ambient;
  if (S.physical) {
    var radiance = irradiance(i, select(worldSH, R, localR));
    if (hasSpecular) { radiance = specular + (radiance - specular) * roughness; }
    // The dielectric's specular layer takes its share before the diffuse base.
    let diffuseShare = 1.0 - envBRDF(float3(0.04), roughness, S.NdV).x;
    return S.diffColor * ambient + (S.diffColor * diffuseShare * diffuse + radiance * envBRDF(S.F0, roughness, S.NdV)) * direct;
  }
  return S.ambient * ambient + S.base * linearToSrgbUnbounded(diffuse) * direct + S.specCol * specular * direct;
}
