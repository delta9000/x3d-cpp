// §24.4.2 fog; §24.4.3 an authored FogCoordinate depth replaces the distance.
fn applyFog(c : vec3f, posEye : vec3f, fogDepth : f32) -> vec3f {
  let V = I.fogRange;
  if (I.fogType == 0.0 || V <= 0.0) { return c; }
  if (fogDepth >= 0.0) { return mix(c, I.fogColor, min(fogDepth, 1.0)); }
  let d = length(posEye);
  var f = 0.0;
  if (d < V) { f = select((V - d) / V, exp(-d / (V - d)), I.fogType == 2.0); }
  return c * f + I.fogColor * (1.0 - f);
}

fn shade(v : VOut, front : bool, sprite : bool) -> vec4f {
  for (var k = 0u; k < I.clipCount; k++) {       // §11.4.1 ClipPlane
    if (dot(I.clip[k], vec4f(v.posWorld, 1.0)) < 0.0) { discard; }
  }
  if (I.glyph != 0u && glyphCoverage(v.uv23.zw) < 0.5) { discard; }
  if (shadowPass && I.alphaMode != 2u) { return vec4f(0.0); }
  // Coordinates and their screen derivatives, in uniform control flow.
  let ddx01 = dpdxFine(v.uv01); let ddy01 = dpdyFine(v.uv01); let ddx23 = dpdxFine(v.uv23); let ddy23 = dpdyFine(v.uv23);
  let dPx = dpdxFine(v.posEye); let dPy = dpdyFine(v.posEye);
  var uvs = array<vec2f, 4>(v.uv01.xy, v.uv01.zw, v.uv23.xy, v.uv23.zw);
  var dxs = array<vec2f, 4>(ddx01.xy, ddx01.zw, ddx23.xy, ddx23.zw);
  var dys = array<vec2f, 4>(ddy01.xy, ddy01.zw, ddy23.xy, ddy23.zw);
  if (sprite) {
    let pixel = vec2f(v.clip.x, f32(I.framebufferHeight) - v.clip.y);
    let step = v.uv01.z;
    for (var k = 0u; k < 4u; k++) {
      uvs[k] = (pixel - v.uv01.xy) * step;
      dxs[k] = vec2f(step, 0.0); dys[k] = vec2f(0.0, step);
    }
  }
  let dNx = dpdxFine(v.normalEye); let dNy = dpdyFine(v.normalEye);
  let dLx = dpdxFine(v.posLocal); let dLy = dpdyFine(v.posLocal);
  let dMx = dpdxFine(v.normalLocal); let dMy = dpdyFine(v.normalLocal);
  var eyeToWorld = transpose(mat3x3f(F.view[0].xyz, F.view[1].xyz, F.view[2].xyz));
  if (shadowPass) { eyeToWorld = F.eyeToWorld; }
  var texels : array<vec4f, SLOTS>;
  let nc = min(T.t[4].channel, 3u);
  var duvx = dxs[nc]; var duvy = dys[nc];         // of the normal texture's coordinates
  for (var k = 0u; k < SLOTS; k++) {
    let c = min(T.t[k].channel, 3u);
    let mode = T.t[k].genMode;
    if (T.t[k].kind == 1u) {                       // Texture3D.hpp cubeLookupDirection
      var d : vec3f;
      if (mode != 0u) {
        d = genVec(mode, k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front);
        if (eyeSpaceGen(mode)) { d = eyeToWorld * d; }
      } else if (I.hasTc3 == 1u) { d = v.tc3; }
      else { d = eyeToWorld * genVec(4u, k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front); }
      let m = T.t[k].m3d * vec4f(d, 1.0);
      texels[k] = sampleCube(k, m.xyz / select(1.0, m.w, m.w != 0.0));
    } else if (T.t[k].kind == 2u) {                // MaterialShader volumeTextureCoordinate
      var str = vec3f(uvs[c], 0.0);
      if (I.hasTc3 != 0u) { str = v.tc3; }
      else if (mode != 0u) { str = vec3f(genUv(k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front), 0.0); }
      texels[k] = sample3D(k, str);
    } else {                                       // MaterialShader textureCoordinates
      var uv = uvs[c]; var ux = dxs[c]; var uy = dys[c];
      if (sprite) {
        uv = transformUv(k, uvs[c]);
        ux = transformUv(k, uvs[c] + ux) - uv;
        uy = transformUv(k, uvs[c] + uy) - uv;
      } else if (mode != 0u) {
        uv = genUv(k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front);
        ux = genUv(k, v.posEye + dPx, v.normalEye + dNx, v.posLocal + dLx, v.normalLocal + dMx, front) - uv;
        uy = genUv(k, v.posEye + dPy, v.normalEye + dNy, v.posLocal + dLy, v.normalLocal + dMy, front) - uv;
      }
      texels[k] = sampleTex(k, uv, ux, uy);
      if (k == 4u) { duvx = ux; duvy = uy; }
    }
  }

  // A glyph quad draws where its atlas cell has ink: the material colour, or the textured material.
  if (!shadowPass && I.glyph != 0u && I.glyphTextured == 0u) { return I.ink; }
  var m = I.material;
  if (!front && I.hasBack != 0u) { m = I.backMaterial; }
  let unlit = I.shading == 1u;
  let physical = I.shading == 2u;
  // Unlit colour is the emissive colour (UnlitMaterial, no material, lines, points).
  let surface = select(m.diffuse.rgb, m.emissive, unlit);
  var base = select(surface, v.color.rgb, I.hasColors != 0u);
  var alpha = select(m.diffuse.a, v.color.a, I.hasColors == 2u);
  // §18.4.3: fold each base-colour stage into the surface colour.
  let initial = vec4f(base, alpha);
  var acc = initial;
  for (var k = 0u; k < T.stages; k++) {
    let st = T.t[k];
    var a2 = acc;
    if (st.source == 1u) { a2 = vec4f(base, initial.w); }
    else if (st.source == 2u) { a2 = vec4f(select(m.specular, vec3f(1.0), I.shading != 0u), initial.w); }
    else if (st.source == 3u) { a2 = st.factor; }
    let rgb = combine(st.modeRGB, texels[k], a2, acc, initial.w, st.factor.w);
    let al = combine(st.modeA, texels[k], a2, acc, initial.w, st.factor.w);
    acc = vec4f(rgb.xyz, al.w);
    // The function applies to what the colour and alpha modes gave together.
    if (st.func == 1u) { acc = vec4f(1.0) - acc; } else if (st.func == 2u) { acc = vec4f(acc.w); }
  }
  base = acc.rgb; alpha = acc.a;
  if (I.alphaMode == 2u && alpha < I.alphaCutoff) { discard; }    // §12.4.2 MASK
  if (shadowPass) { return vec4f(0.0); }
  if (unlit) {
    return vec4f(clamp(applyFog(base, v.posEye, v.fogDepth), vec3f(0.0), vec3f(1.0)), alpha);
  }
  var Ngeo = normalize(v.normalEye);
  if (I.hasNormals == 0u) { Ngeo = normalize(cross(dPx, dPy)); }
  if (!front) { Ngeo = -Ngeo; }
  var N = Ngeo;
  if (T.t[4].bound != 0u) {                     // tangent-space normal map, derivative TBN
    var tsN = texels[4].xyz * 2.0 - vec3f(1.0);
    tsN = normalize(vec3f(tsN.xy * m.normalScale, tsN.z));
    let det = duvx.x * duvy.y - duvx.y * duvy.x;
    if (abs(det) > 1e-6) {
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
  if (T.t[5].bound != 0u) { emissive *= texels[5].xyz; }
  var S : Surface;
  S.N = N; S.V = V; S.base = base; S.physical = physical;
  S.specCol = m.specular;
  if (!physical && T.t[6].bound != 0u) { S.specCol *= texels[6].xyz; }
  S.ambient = m.ambientIntensity * base;
  if (T.t[8].bound != 0u) { S.ambient *= texels[8].xyz; }
  var shin = 1.0;
  if (T.t[9].bound != 0u) { shin = texels[9].w; }
  S.expo = m.shininess * shin * 128.0;
  // §12.4.6 PhysicalMaterial (MaterialShader makePbrShader): metallic-roughness texture in slot 6.
  var metallic = m.metallic; var roughness = m.roughness;
  if (physical && T.t[6].bound != 0u) { roughness *= texels[6].y; metallic *= texels[6].z; }
  let a2r = max(roughness * roughness, 0.001);
  S.alpha2 = a2r * a2r;
  S.NdV = max(dot(N, V), 0.0);
  S.F0 = mix(vec3f(0.04), base, metallic);
  S.diffColor = (1.0 - metallic) * base;
  var lit = vec3f(0.0);
  let count = lightIndices[I.lightStart];
  for (var j = 0u; j < count + F.headlight; j++) {
    var i = F.numLights; // headlight follows the authored lights
    if (j < count) { i = lightIndices[I.lightStart + 1u + j]; }
    let Lt = lights[i];
    var L : vec3f; var att = 1.0;
    if (!resolveLight(Lt, v.posEye, &L, &att)) { continue; }
    if (Lt.faceCount != 0u) { att *= visibility(Lt.firstFace, Lt.faceCount, Lt.shadowIntensity, v.posEye, Ngeo); }
    lit += lightTerm(S, L, Lt.color * att, Lt.ambient * att);
  }
  for (var p = 0u; p < F.numProjectors; p++) {     // §42 projectors as lights, no attenuation
    if ((I.projectorMask & (1u << p)) == 0u) { continue; }
    let P = F.projectors[p];
    var filt : vec3f;
    if (!projected(P, v.posWorld, &filt)) { continue; }
    let delta = select(P.at.xyz - v.posEye, -P.at.xyz, P.parallel != 0u);
    let dist = length(delta);
    let dir = select(vec3f(0.0), delta / dist, dist > 1e-12);
    if (P.shadowIntensity > 0.0) { filt *= projectorVisibility(P, v.posEye, dir, dist); }
    let toLight = select(vec3f(0.0, 0.0, 1.0), delta * (1.0 / dist), dist > 1e-6);
    let L = select(toLight, dir, P.parallel != 0u);
    lit += lightTerm(S, L, P.color.xyz * filt, P.ambient.xyz * filt);
  }
  if (environmentLighting) {
    let worldN = F.eyeToWorld * N;
    let worldR = F.eyeToWorld * reflect(-V, N);
    for (var j = 0u; j < I.envCount; j++) {
      lit += environmentTerm(envIndices[I.envStart + j], S, roughness, worldN, worldR);
    }
  }
  // §17.2.2.3 occlusion(): scales the light sum, not the emissive term.
  if (T.t[7].bound != 0u) { lit *= mix(1.0, texels[7].x, m.occlusionStrength); }
  lit += emissive;
  if (physical) { lit = linearToSRGB(lit); }      // shaded in linear, written encoded
  return vec4f(clamp(applyFog(lit, v.posEye, v.fogDepth), vec3f(0.0), vec3f(1.0)), alpha);
}

// Rasterizer::hatchAt: one-pixel lines every eight pixels in the lower-left
// framebuffer coordinates, independent of the viewport and sample positions.
fn hatchAt(pos : vec2f, height : i32) -> bool {
  let x = i32(pos.x);
  let y = height - 1 - i32(pos.y);
  let vertical = x % 8 == 0;
  let horizontal = y % 8 == 0;
  let rising = (x - y) % 8 == 0;
  let falling = (x + y) % 8 == 0;
  switch I.hatchStyle {
    case 2: { return vertical; }
    case 3: { return rising; }
    case 4: { return falling; }
    case 5: { return vertical || horizontal; }
    case 6: { return rising || falling; }
    default: { return horizontal; }
  }
}
