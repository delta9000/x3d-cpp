fn irradiance(i : u32, direction : vec3f) -> vec3f {
  let len = length(direction);
  let basis = shBasis(select(vec3f(0.0), direction / len, len > 1e-12));
  var e = vec3f(0.0);
  for (var k = 0u; k < 9u; k++) { e += environment[i].sh[k].xyz * basis[k]; }
  return max(e, vec3f(0.0));
}
fn envTexel(p : vec2i, layer : i32, physical : bool) -> vec3f {
  let c = textureLoad(specularAtlas, p, layer, 0);
  return select(c.xyz, decode(c).xyz, physical);
}
fn envSpecular(i : u32, direction : vec3f, physical : bool) -> vec3f {
  if (all(direction == vec3f(0.0))) { return vec3f(1.0); }
  let lookup = cubeFaceUv(direction);
  let face = u32(lookup.z);
  let size = vec2i(environment[i].faceSize[face]);
  if (size.x == 0) { return vec3f(1.0); }
  let half = vec2f(0.5) / vec2f(size);
  let p = clamp(lookup.xy, half, vec2f(1.0) - half) * vec2f(size) - 0.5;
  let region = environment[i].region;
  let offset = vec2i(0, i32(region.x));
  let layer = i32(region.y + face);
  if ((environment[i].nearestMask & (1u << face)) != 0u) {
    return envTexel(vec2i(floor(p + 0.5)) + offset, layer, physical);
  }
  let lo = max(vec2i(floor(p)), vec2i(0)) + offset;
  let hi = min(vec2i(floor(p)) + 1, size - 1) + offset;
  let t = fract(p);
  let c00 = envTexel(lo, layer, physical);
  let c01 = envTexel(vec2i(lo.x, hi.y), layer, physical);
  let a = c00 + (envTexel(vec2i(hi.x, lo.y), layer, physical) - c00) * t.x;
  let b = c01 + (envTexel(hi, layer, physical) - c01) * t.x;
  return a + (b - a) * t.y;
}
fn envBRDF(F0 : vec3f, roughness : f32, NdV : f32) -> vec3f {
  let r = vec4f(-1.0, -0.0275, -0.572, 0.022) * roughness + vec4f(1.0, 0.0425, 1.04, -0.04);
  let a = min(r.x*r.x, exp2(-9.28*NdV)) * r.x + r.y;
  return F0 * (-1.04*a + r.z) + (1.04*a + r.w);
}
// linearToSRGB for light a colour still multiplies: not cut off at 1.
fn encodeIrradiance(E : vec3f) -> vec3f {
  return select(1.055 * pow(E, vec3f(1.0 / 2.4)) - vec3f(0.055), E * 12.92, E < vec3f(0.0031308));
}
fn environmentTerm(i : u32, S : Surface, roughness : f32, N : vec3f, R : vec3f) -> vec3f {
  let rotation = transpose(environment[i].environmentToWorld);
  let localR = rotation * R;
  let worldSH = environment[i].diffuseWorld != 0u;
  let diffuse = irradiance(i, select(rotation * N, N, worldSH));
  let hasSpecular = environment[i].hasSpecular != 0u;
  var specular = vec3f(0.0);
  if (hasSpecular) {
    specular = envSpecular(i, select(localR, R, environment[i].specularWorld != 0u), S.physical);
  }
  let direct = environment[i].direct;
  let ambient = environment[i].ambient;
  if (S.physical) {
    var radiance = irradiance(i, select(localR, R, worldSH));
    if (hasSpecular) { radiance = specular + (radiance - specular) * roughness; }
    // The dielectric's specular layer takes its share before the diffuse base.
    let diffuseShare = 1.0 - envBRDF(vec3f(0.04), roughness, S.NdV).x;
    return S.diffColor * ambient + (S.diffColor * diffuseShare * diffuse + radiance * envBRDF(S.F0, roughness, S.NdV)) * direct;
  }
  return S.ambient * ambient + S.base * encodeIrradiance(diffuse) * direct + S.specCol * specular * direct;
}
