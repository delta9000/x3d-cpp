implementing surface;
// §24.4.2 fog; §24.4.3 an authored FogCoordinate depth replaces the distance.
float3 applyFog(float3 c, float3 posEye, float fogDepth) {
  let V = I.fogRange;
  if (I.fogType == 0.0 || V <= 0.0) { return c; }
  if (fogDepth >= 0.0) { return lerp(c, I.fogColor, min(fogDepth, 1.0)); }
  let d = length(posEye);
  float f = 0.0;
  if (d < V) { f = select(I.fogType == 2.0, exp(-d / (V - d)), (V - d) / V); }
  return c * f + I.fogColor * (1.0 - f);
}

// §11.4.1 ClipPlane, and the coverage of a glyph quad.
bool cutAway(VOut v) {
  if (fullCoverage) { return false; }
  for (uint k = 0u; k < I.clipCount; k++) {
    if (dot(I.clip[k], float4(v.posWorld, 1.0)) < 0.0) { return true; }
  }
  return !smoothText && I.glyph != 0u && glyphCoverage(v.uv23.zw) < 0.5;
}
float4 shade(VOut v, bool front, bool sprite) {
#ifdef LATE_DISCARD
  // llvmpipe faults on a partial discard before derivatives (Mesa 25.2 and 26.0).
  let color = surfaceColor(v, front, sprite);
  if (cutAway(v)) { discard; }
  return color;
#else
  if (cutAway(v)) { discard; }
  return surfaceColor(v, front, sprite);
#endif
}
// Whether an optional map is bound.
bool mapped(uint slot) { return !classicSurface && T.t[slot].bound != 0u; }
float4 surfaceColor(VOut v, bool front, bool sprite) {
  if (shadowPass && I.alphaMode != 2u) { return float4(0.0); }
  // §33.4.5: the coordinates were interpolated times their weights.
  if ((I.coords3 & WEIGHTED_COORDS) != 0u) {
    let q = select(v.weights != 0.0, v.weights, float4(1.0));
    v.uv01 /= q.xxyy; v.uv23 /= q.zzww;
    v.tc3aFog.xyz /= q.x; v.tc3b /= q.y; v.tc3c /= q.z; v.tc3d /= q.w;
  }
  // Coordinates and their screen derivatives, in uniform control flow.
  let ddx01 = ddx_fine(v.uv01); let ddy01 = ddy_fine(v.uv01); let ddx23 = ddx_fine(v.uv23); let ddy23 = ddy_fine(v.uv23);
  let dPx = ddx_fine(v.posEye); let dPy = ddy_fine(v.posEye);
  float2 uvs[4] = { v.uv01.xy, v.uv01.zw, v.uv23.xy, v.uv23.zw };
  float2 dxs[4] = { ddx01.xy, ddx01.zw, ddx23.xy, ddx23.zw };
  float2 dys[4] = { ddy01.xy, ddy01.zw, ddy23.xy, ddy23.zw };
  if (sprite) {
    let pixel = float2(v.clip.x, float(I.framebufferHeight) - v.clip.y);
    let step = v.uv01.z;
    for (uint k = 0u; k < 4u; k++) {
      uvs[k] = (pixel - v.uv01.xy) * step;
      dxs[k] = float2(step, 0.0); dys[k] = float2(0.0, step);
    }
  }
  let dNx = ddx_fine(v.normalEye); let dNy = ddy_fine(v.normalEye);
  let dLx = ddx_fine(v.posLocal); let dLy = ddy_fine(v.posLocal);
  let dMx = ddx_fine(v.normalLocal); let dMy = ddy_fine(v.normalLocal);
  var eyeToWorld = transpose(float3x3(F.view[0].xyz, F.view[1].xyz, F.view[2].xyz));
  if (shadowPass) { eyeToWorld = F.eyeToWorld; }
  float3 tc3[4] = { v.tc3aFog.xyz, v.tc3b, v.tc3c, v.tc3d };
  float4 texels[SLOTS] = {};
  let nc = min(T.t[4].channel, 3u);
  var duvx = dxs[nc]; var duvy = dys[nc];         // of the normal texture's coordinates
  for (uint k = 0u; !classicSurface && k < SLOTS; k++) {
    let c = min(T.t[k].channel, 3u);
    let mode = T.t[k].genMode;
    let authored3 = (I.coords3 >> c & 1u) != 0u;
    if (!plainTextures && T.t[k].kind == 1u) {                       // Texture3D.hpp cubeLookupDirection
      float3 d;
      if (mode != 0u) {
        d = genVec(mode, k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front);
        if (eyeSpaceGen(mode)) { d = mul(d, eyeToWorld); }
      } else if (authored3) { d = tc3[c]; }
      else { d = mul(genVec(4u, k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front), eyeToWorld); }
      let m = mul(float4(d, 1.0), T.t[k].m3d);
      texels[k] = sampleCube(k, m.xyz / select(m.w != 0.0, m.w, 1.0));
    } else if (!plainTextures && T.t[k].kind == 2u) {                // MaterialShader volumeTextureCoordinate
      var str = float3(uvs[c], 0.0);
      if (authored3 || I.coords3 == BOX_COORDS) { str = tc3[c]; }
      else if (mode != 0u) { str = float3(genUv(k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front), 0.0); }
      texels[k] = sample3D(k, str);
    } else {                                       // MaterialShader textureCoordinates
      var uv = uvs[c]; var ux = dxs[c]; var uy = dys[c];
      if (sprite) {
        uv = transformUv(k, uvs[c]);
        ux = transformUv(k, uvs[c] + ux) - uv;
        uy = transformUv(k, uvs[c] + uy) - uv;
      } else if (!plainTextures && mode != 0u) {
        uv = genUv(k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front);
        ux = genUv(k, v.posEye + dPx, v.normalEye + dNx, v.posLocal + dLx, v.normalLocal + dMx, front) - uv;
        uy = genUv(k, v.posEye + dPy, v.normalEye + dNy, v.posLocal + dLy, v.normalLocal + dMy, front) - uv;
      }
      texels[k] = sampleTex(k, uv, ux, uy);
      if (k == 4u) { duvx = ux; duvy = uy; }
    }
  }

  var m = I.material;
  if (!front && I.hasBack != 0u) { m = I.backMaterial; }
  let unlit = I.shading == 1u;
  let physical = !classicSurface && I.shading == 2u;
  // Unlit colour is the emissive colour (UnlitMaterial, no material, lines, points).
  let surface = select(unlit, m.emissive, m.diffuse.rgb);
  var base = select(I.hasColors != 0u, v.color.rgb, surface);
  var alpha = select(I.hasColors == 2u, v.color.a, m.diffuse.a);
  // §18.4.3: fold each base-colour stage into the surface colour.
  let initial = float4(base, alpha);
  var acc = initial;
  if (classicSurface && T.stages != 0u) {
    acc = clamp(at(0u, 0u, v.uv01.xy, false) * initial, float4(0.0), float4(1.0));
  }
  for (uint k = 0u; !classicSurface && k < T.stages; k++) {
    let st = T.t[k];
    var a2 = acc;
    if (st.source == 1u) { a2 = float4(base, initial.w); }
    else if (st.source == 2u) { a2 = float4(select(I.shading != 0u, float3(1.0), m.specular), initial.w); }
    else if (st.source == 3u) { a2 = st.factor; }
    let rgb = combine(st.modeRGB, texels[k], a2, acc, initial.w, st.factor.w);
    let al = combine(st.modeA, texels[k], a2, acc, initial.w, st.factor.w);
    acc = float4(rgb.xyz, al.w);
    // The function applies to what the colour and alpha modes gave together.
    if (st.func == 1u) { acc = float4(1.0) - acc; } else if (st.func == 2u) { acc = float4(acc.w); }
  }
  base = acc.rgb; alpha = acc.a;
  if (!fullCoverage && I.alphaMode == 2u && alpha < I.alphaCutoff) { discard; }    // §12.4.2 MASK
  if (shadowPass) { return float4(0.0); }
  if (unlit) {
    return float4(clamp(applyFog(base, v.posEye, v.tc3aFog.w), float3(0.0), float3(1.0)), alpha);
  }
  var Ngeo = normalize(v.normalEye);
  if (!front) { Ngeo = -Ngeo; }
  // The facet's own normal. Pixel rows go down, so this order faces the viewer on both sides.
  if (I.hasNormals == 0u) { Ngeo = normalize(cross(dPy, dPx)); }
  var N = Ngeo;
  if (mapped(4u)) {                     // tangent-space normal map, derivative TBN
    var tsN = texels[4].xyz * 2.0 - float3(1.0);
    tsN = normalize(float3(tsN.xy * m.normalScale, tsN.z));
    let det = duvx.x * duvy.y - duvx.y * duvy.x;
    // The four-channel layout samples set 3 for higher indices. In that
    // case derive the frame from the same clamped coordinates.
    if (T.t[4].channel == nc && any(v.frame != 0.0)) {
      if (v.frame.x <= 1.0) {
        let raw = decodeOct(v.frame.xy);
        let projected = raw - dot(raw, Ngeo) * Ngeo;
        if (dot(projected, projected) > 0.0) {
          let T = normalize(projected);
          let B = cross(Ngeo, T) * sign(dot(Ngeo, decodeOct(v.frame.zw)));
          N = normalize(T * tsN.x + B * tsN.y + Ngeo * tsN.z);
        }
      }
    } else if (abs(det) > 1e-6) {
      var Tg = normalize((dPx * duvy.y - dPy * duvx.y) / det);
      Tg = normalize(Tg - dot(Tg, Ngeo) * Ngeo);
      let uvB = (dPy * duvx.x - dPx * duvy.x) / det;
      var B = cross(Ngeo, Tg);
      if (dot(B, uvB) < 0.0) { B = -B; }
      N = normalize(Tg * tsN.x + B * tsN.y + Ngeo * tsN.z);
    }
  }
  let V = normalize(-v.posEye);
  var emissive = m.emissive;
  if (mapped(5u)) { emissive *= texels[5].xyz; }
  Surface S = {};
  S.N = N; S.V = V; S.base = base; S.physical = physical;
  S.specCol = m.specular;
  if (!physical && mapped(6u)) { S.specCol *= texels[6].xyz; }
  S.ambient = m.ambientIntensity * base;
  if (mapped(8u)) { S.ambient *= texels[8].xyz; }
  float shin = 1.0;
  if (mapped(9u)) { shin = texels[9].w; }
  S.expo = m.shininess * shin * 128.0;
  // §12.4.6 PhysicalMaterial (MaterialShader makePbrShader): metallic-roughness texture in slot 6.
  var metallic = m.metallic; var roughness = m.roughness;
  if (physical && mapped(6u)) { roughness *= texels[6].y; metallic *= texels[6].z; }
  let a2r = max(roughness * roughness, 0.001);
  S.alpha2 = a2r * a2r;
  S.NdV = max(dot(N, V), 0.0);
  S.F0 = lerp(float3(0.04), base, metallic);
  S.diffColor = (1.0 - metallic) * base;
  var lit = float3(0.0);
  let count = lightIndices[I.lightStart];
  for (uint j = 0u; j < count + F.headlight; j++) {
    var i = F.numLights; // headlight follows the authored lights
    if (j < count) { i = lightIndices[I.lightStart + 1u + j]; }
    let Lt = lights[i];
    float3 L; float att = 1.0;
    if (!resolveLight(Lt, v.posEye, L, att)) { continue; }
    if (Lt.faceCount != 0u) { att *= visibility(Lt.firstFace, Lt.faceCount, Lt.shadowIntensity, v.posEye, Ngeo); }
    lit += lightTerm(S, L, Lt.color * att, Lt.ambient * att);
  }
  for (uint p = 0u; !classicSurface && !plainTextures && p < F.numProjectors; p++) {     // §42 projectors as lights, no attenuation
    if ((I.projectorMask & (1u << p)) == 0u) { continue; }
    let P = F.projectors[p];
    float3 filt;
    if (!projected(P, v.posWorld, filt)) { continue; }
    let delta = select(P.parallel != 0u, -P.at.xyz, P.at.xyz - v.posEye);
    let dist = length(delta);
    let dir = select(dist > 1e-12, delta / dist, float3(0.0));
    if (P.shadowIntensity > 0.0) { filt *= projectorVisibility(P, v.posEye, dir, dist); }
    let toLight = select(dist > 1e-6, delta * (1.0 / dist), float3(0.0, 0.0, 1.0));
    let L = select(P.parallel != 0u, dir, toLight);
    lit += lightTerm(S, L, P.color.xyz * filt, P.ambient.xyz * filt);
  }
  if (environmentLighting) {
    let worldN = mul(N, F.eyeToWorld);
    let worldR = mul(reflect(-V, N), F.eyeToWorld);
    for (uint j = 0u; j < I.envCount; j++) {
      lit += environmentTerm(envIndices[I.envStart + j], S, roughness, worldN, worldR);
    }
  }
  // §17.2.2.3 occlusion(): scales the light sum, not the emissive term.
  if (mapped(7u)) { lit *= lerp(1.0, texels[7].x, m.occlusionStrength); }
  lit += emissive;
  if (physical) { lit = linearToSrgb(lit); }      // shaded in linear, written encoded
  lit = applyFog(lit, v.posEye, v.tc3aFog.w);
#ifndef FLOAT_TARGET
  lit = clamp(lit, float3(0.0), float3(1.0));
#endif
  return float4(lit, alpha);
}

// Rasterizer::hatchAt: one-pixel lines every eight pixels in the lower-left
// framebuffer coordinates, independent of the viewport and sample positions.
bool hatchAt(float2 pos, int height) {
  let x = int(pos.x);
  let y = height - 1 - int(pos.y);
  let vertical = x % 8 == 0;
  let horizontal = y % 8 == 0;
  let rising = (x - y) % 8 == 0;
  let falling = (x + y) % 8 == 0;
  switch (I.hatchStyle) {
    case 2: { return vertical; }
    case 3: { return rising; }
    case 4: { return falling; }
    case 5: { return vertical || horizontal; }
    case 6: { return rising || falling; }
    default: { return horizontal; }
  }
}
