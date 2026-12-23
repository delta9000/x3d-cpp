module lighting;
// The angle in radians between a spotlight's axis and the direction to a point at
// distance d. SwiftShader's acos loses precision in a narrow beam-to-cutoff ramp.
public float spotAngle(float3 axis, float3 fromLight, float d) {
  let n = length(axis);
  let unit = axis / select(n > 1e-12, n, 1.0);
  let c = clamp(dot(unit, fromLight) / d, -1.0, 1.0);
  return atan2(sqrt((1.0 - c) * (1.0 + c)), c);
}

// What the lighting equations need of a shaded point. N and V are unit vectors.
public struct Surface {
  public float3 N; public float3 V; public float3 base; public float3 ambient; public float3 specCol; public float expo;
  // Metallic-roughness GGX instead of Phong.
  public bool physical; public float NdV; public float3 F0; public float3 diffColor; public float alpha2;
};
public static const float PI = 3.14159265358979323846;
// One light's contribution: direct = its colour x intensity x attenuation, amb = colour x ambientIntensity x attenuation.
public float3 lightTerm(Surface S, float3 L, float3 direct, float3 amb) {
  if (S.physical) {
    var r = S.diffColor * amb;
    let NdL = max(dot(S.N, L), 0.0);
    if (NdL <= 0.0 || S.NdV <= 0.0) { return r; }
    // Match glsl::normalize's division. A rounded inverse length can
    // move a GGX highlight across an 8-bit colour boundary.
    let h = L + S.V;
    let len = length(h);
    let H = select(len > 1e-12, h / len, float3(0.0));
    let NdH = max(dot(S.N, H), 0.0); let VdH = max(dot(S.V, H), 0.0);
    let den = NdH * NdH * (S.alpha2 - 1.0) + 1.0;
    let D = S.alpha2 / (PI * den * den);
    let GV = NdL * sqrt(S.NdV * S.NdV * (1.0 - S.alpha2) + S.alpha2);
    let GL = S.NdV * sqrt(NdL * NdL * (1.0 - S.alpha2) + S.alpha2);
    let Vis = 0.5 / max(GV + GL, 1e-5);
    let f = 1.0 - VdH; let grazing = f * f * f * f * f;
    let F = S.F0 + (float3(1.0) - S.F0) * grazing;
    let diffuse = S.diffColor * (0.96 * (1.0 - grazing) / PI);
    return r + (diffuse + D * Vis * F) * direct * NdL;
  }
  var r = S.ambient * amb + S.base * direct * max(dot(S.N, L), 0.0);
  let H = L + S.V;
  let hl = length(H);
  let ndh = select(hl > 1e-6, max(dot(S.N, H) / hl, 0.0), 0.0);
  return r + S.specCol * direct * select(S.expo > 0.0, pow(ndh, S.expo), 1.0);
}
// The split-sum environment term, as a fit without a lookup table.
public float3 envBRDF(float3 F0, float roughness, float NdV) {
  let r = float4(-1.0, -0.0275, -0.572, 0.022) * roughness + float4(1.0, 0.0425, 1.04, -0.04);
  let a = min(r.x*r.x, exp2(-9.28*NdV)) * r.x + r.y;
  return F0 * (-1.04*a + r.z) + (1.04*a + r.w);
}
