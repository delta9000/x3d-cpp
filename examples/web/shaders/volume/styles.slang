implementing volume;
// RenderItem.hpp lightFalloff (world frame).
float falloff(VLight L, float3 w) {
  if (L.a.x == 0.0) { return 1.0; }
  let fl = mul(w - L.wpos.xyz, L.worldToFalloff);
  let d = length(fl);
  if (d > L.a.w) { return 0.0; }
  var f = 1.0 / max(L.atten.x + L.atten.y * d + L.atten.z * d * d, 1.0);
  if (L.a.x == 2.0 && d > 0.0) {
    let ang = spotAngle(mul(L.wdir.xyz, L.worldToFalloff), fl, d);
    let beam = L.color.w; let cutoff = L.ldir.w;
    if (ang >= cutoff) { return 0.0; }
    if (ang > beam && cutoff > beam) { f *= (ang - cutoff) / (beam - cutoff); }
  }
  return f;
}
float4 opacityMap(int s, float4 voxel, float4 c) {
  let tf = int(sv(s, 0u).w);
  if (!texOk(tf)) { return float4(c.rgb, voxel.r); }
  let comps = textures[voxelsId()].components;
  var comp = float3(voxel.r, 0.0, 0.0);
  if (comps == 2u) { comp.y = voxel.a; }
  if (comps >= 3u) { comp = float3(voxel.r, voxel.g, voxel.b); }
  let r = select(textures[tf].dims.z > 1u, comp.z, 0.5);
  let t = select(textures[tf].dims.y > 1u, comp.y, 0.5);
  return samp(tf, float3(comp.x, t, r), true);
}
float shadowTransmittance(VLight L, float3 p) {
  let l = toLight(L, p);
  float t0 = 0.0; float t1 = 0.0;
  if (!rayBox(p, l, t0, t1)) { return 1.0; }
  t1 = min(t1, lightDistance(L, p));
  let m = march(0.0, t1, gStep * 2.0);
  float trans = 1.0;
  for (int i = 1; i < int(m.y) && trans > 0.005; i++) {
    let q = p + l * (float(i) * m.x);
    let voxel = samp(voxelsId(), texCoord(q), true);
    var c = voxel;
    // Without an OpacityMap the voxels keep their own alpha; an iso-surface
    // has none, so the data around it takes the default ramp.
    if (gDensity >= 0) { c = opacityMap(gDensity, voxel, c); } else if (V.dims.w == 2.0) { c.a = voxel.r; }
    trans *= pow(1.0 - clamp(c.a, 0.0, 1.0), m.x / gRefStep);
  }
  return trans;
}
// §24.4.2 Table 17.5 at a world point, as applyFog in surface/shade.slang.
float3 fogged(float3 c, float3 world) {
  let range = V.eye.w;
  if (V.fog.w == 0.0 || range <= 0.0) { return c; }
  let d = length(world - V.eye.xyz);
  float f = 0.0;
  if (d < range) { f = select(V.fog.w == 2.0, exp(-d / (range - d)), (range - d) / range); }
  return c * f + V.fog.rgb * (1.0 - f);
}
// pow(0, 0) is undefined; the styles take it as 1.
float power(float x, float y) { return select(y == 0.0, 1.0, pow(x, y)); }
float weight(float f, float constant, int table, float o1, float o2) {
  if (f == 1.0) { return constant; }
  if (f == 2.0) { return o1; }
  if (f == 3.0) { return o2; }
  if (f == 4.0) { return 1.0 - o1; }
  if (f == 5.0) { return 1.0 - o2; }
  if (f == 6.0) { if (texOk(table)) { return samp(table, float3(o1, o2, 0.5), true).r; } return o1; }
  return constant;
}
float3 toHsv(float3 c) {
  let mx = max(c.r, max(c.g, c.b)); let mn = min(c.r, min(c.g, c.b)); let d = mx - mn;
  float h = 0.0;
  if (d > 0.0) {
    if (mx == c.r) { h = (c.g - c.b) / d; h = h - 6.0 * trunc(h / 6.0); }
    else if (mx == c.g) { h = (c.b - c.r) / d + 2.0; }
    else { h = (c.r - c.g) / d + 4.0; }
    h /= 6.0;
    if (h < 0.0) { h += 1.0; }
  }
  return float3(h, select(mx > 0.0, d / mx, 0.0), mx);
}
float3 fromHsv(float h, float s, float v) {
  let c = v * s; let hp = h * 6.0;
  let x = c * (1.0 - abs(hp - 2.0 * trunc(hp / 2.0) - 1.0));
  var rgb = float3(c, 0.0, x);
  if (hp < 1.0) { rgb = float3(c, x, 0.0); }
  else if (hp < 2.0) { rgb = float3(x, c, 0.0); }
  else if (hp < 3.0) { rgb = float3(0.0, c, x); }
  else if (hp < 4.0) { rgb = float3(0.0, x, c); }
  else if (hp < 5.0) { rgb = float3(x, 0.0, c); }
  return rgb + (v - c);
}
float4 cartoonMix(float4 par, float4 orth, float w) {
  var a = toHsv(par.rgb); var b = toHsv(orth.rgb);
  if (a.y == 0.0) { a.x = b.x; }
  if (b.y == 0.0) { b.x = a.x; }
  var dh = b.x - a.x;
  if (dh > 0.5) { dh -= 1.0; }
  if (dh < -0.5) { dh += 1.0; }
  var h = a.x + w * dh;
  if (h < 0.0) { h += 1.0; }
  if (h >= 1.0) { h -= 1.0; }
  return float4(fromHsv(h, a.y + w * (b.y - a.y), a.z + w * (b.z - a.z)), par.a + w * (orth.a - par.a));
}
// §41.4.4-§41.4.13 for every style but Composed and Blended.
float4 applyLeaf(int s, float3 p, float3 stp, float4 voxel, float4 cin) {
  var c = cin;
  if (sv(s, 0u).y == 0.0) { return c; }
  let kind = uint(sv(s, 0u).x);
  if (kind == 1u) { return opacityMap(s, voxel, c); }
  if (kind == 2u) {
    let d = 1.0 / float3(textures[voxelsId()].dims);
    let f = scalar(stp);
    let g = float3(scalar(stp + float3(d.x, 0.0, 0.0)) - f, scalar(stp + float3(0.0, d.y, 0.0)) - f, scalar(stp + float3(0.0, 0.0, d.z)) - f);
    let b = sv(s, 1u);
    c.a = c.a * (b.x + b.y * power(length(g), b.z));
    return c;
  }
  if (kind == 6u || kind == 4u || kind == 10u) { return c; }
  let lighting = sv(s, 6u).z; let hasMat = sv(s, 7u).x > 0.0;
  if (kind == 8u && lighting == 0.0) {
    if (hasMat) { c = float4(sv(s, 8u).xyz, c.a * (1.0 - sv(s, 7u).w)); }
    return c;
  }
  let n = normalAt(s, stp);
  if (length(n) == 0.0) { return c; }
  let nv = dot(n, gView);
  if (kind == 3u) {
    if (nv < 0.0) { c.a = 0.0; return c; }
    let theta = acos(min(1.0, nv));
    let steps = max(1, int(sv(s, 1u).w));
    var col = sv(s, 2u);
    if (steps != 1) {
      let i = min(steps - 1, int(theta / 1.5707963 * float(steps)));
      var w = 1.0 - (float(i) + 0.5) / float(steps);
      if (i == 0) { w = 1.0; } else if (i == steps - 1) { w = 0.0; }
      col = cartoonMix(sv(s, 3u), sv(s, 2u), w);
    }
    return float4(col.rgb, c.a * col.a);
  }
  if (kind == 5u) {
    let a = abs(nv);
    if (a >= cos(sv(s, 5u).x)) { return c; }
    return float4(c.rgb * a + sv(s, 4u).rgb * (1.0 - a), c.a);
  }
  if (kind == 7u) {
    c.a = c.a * (sv(s, 6u).x + sv(s, 5u).w * power(1.0 - abs(nv), sv(s, 6u).y));
    return c;
  }
  if (kind == 9u) {
    var rgb = float3(0.0);
    for (int k = 0; k < int(V.ids.w); k++) {
      let cc = (1.0 + dot(toLight(lights[k], p), n)) / 2.0;
      rgb += cc * sv(s, 12u).rgb + (1.0 - cc) * sv(s, 11u).rgb;
    }
    return float4(clamp(rgb, float3(0.0), float3(1.0)), c.a);
  }
  if (kind == 8u) {
    let om = select(hasMat, 1.0 - sv(s, 7u).w, 1.0);
    let cd = select(hasMat, sv(s, 8u).xyz, c.rgb);
    let cs = select(hasMat, sv(s, 9u).xyz, float3(0.0));
    let ce = select(hasMat, sv(s, 10u).xyz, float3(0.0));
    let ca = select(hasMat, sv(s, 7u).y, 0.0);
    let shin = select(hasMat, sv(s, 7u).z * 128.0, 0.0);
    var sum = ce;
    let world = mul(float4(p, 1.0), V.world).xyz;
    for (int k = 0; k < int(V.ids.w); k++) {
      let L = lights[k];
      let fall = falloff(L, world);
      if (fall <= 0.0) { continue; }
      let l = toLight(L, p);
      let h = safeNormalize(l + gView);
      let ndl = max(0.0, dot(n, l)); let ndh = max(0.0, dot(n, h));
      let spec = select(cs.x + cs.y + cs.z > 0.0, power(ndh, shin), 0.0);
      float shadow = 1.0;
      if (sv(s, 6u).w > 0.0) { shadow = shadowTransmittance(L, p); }
      let amb = L.a.z * L.color.rgb * cd * ca;
      let lit = L.a.y * L.color.rgb * (cd * ndl + cs * spec);
      sum += (amb + lit * shadow) * fall;
    }
    return float4(clamp(fogged(sum, world), float3(0.0), float3(1.0)), c.a * om);
  }
  return c;
}
float4 blended(int s, float4 c, float4 b) {
  let w = sv(s, 13u);
  let w1 = weight(w.x, sv(s, 9u).w, int(w.z), c.a, b.a);
  let w2 = weight(w.y, sv(s, 10u).w, int(w.w), c.a, b.a);
  return clamp(c * w1 + b * w2, float4(0.0), float4(1.0));
}
// §41.4.4 ComposedVolumeStyle and §41.4.13 BlendedVolumeStyle as the host's flattened op list.
float4 runStyle(int s, float3 p, float3 stp, float4 voxel) {
  let first = styles[s].first; let last = first + styles[s].count;
  var c = voxel; var vox = voxel;
  // Volume.hpp styleOf accepts the root and children through depth 16.
  float4 savedC[17] = {}; float4 savedV[17] = {}; int depth = 0;
  for (uint k = first; k < last; k++) {
    let op = ops[k];
    if (op.x == 0) { c = applyLeaf(op.y, p, stp, vox, c); }
    else if (op.x == 1) {
      savedC[depth] = c; savedV[depth] = vox; depth++;
      vox = samp(op.z, stp, true);
      // Second-data style: 0 none (default OpacityMap), 1 on, 2 disabled (draws nothing).
      c = vox;
      if (op.w == 0) { c.a = vox.r; } else if (op.w == 2) { c = float4(0.0); }
    } else {
      depth--;
      c = blended(op.y, savedC[depth], c); vox = savedV[depth];
    }
  }
  return c;
}
// A style index, or -1 for the default OpacityMap (opacity = the scalar). What a disabled
// style renders is not drawn (§41.3.3).
float4 applyStyle(int s, float3 p, float3 stp, float4 voxel) {
  if (s < 0) { return float4(voxel.rgb, voxel.r); }
  if (sv(s, 0u).y == 0.0) { return float4(0.0); }
  return runStyle(s, p, stp, voxel);
}
bool rayBox(float3 o, float3 d, inout float t0, inout float t1) {
  t0 = -1e30; t1 = 1e30;
  let lo = -V.dims.xyz / 2.0;
  for (int a = 0; a < 3; a++) {
    if (abs(d[a]) < 1e-12) { if (o[a] < lo[a] || o[a] > -lo[a]) { return false; } continue; }
    var ta = (lo[a] - o[a]) / d[a]; var tb = (-lo[a] - o[a]) / d[a];
    if (ta > tb) { let t = ta; ta = tb; tb = t; }
    t0 = max(t0, ta); t1 = min(t1, tb);
  }
  return t1 > t0;
}
// (step, count): VolumeTrace March, at most 65536 samples.
float2 march(float t0, float t1, float spacing) {
  let span = t1 - t0;
  if (!(span > 0.0) || !(spacing > 0.0)) { return float2(1.0, 0.0); }
  let n = ceil(span / spacing);
  if (!(n <= 65536.0)) { return float2(span / 65536.0, 65536.0); }
  return float2(spacing, n);
}
float4 over(float4 acc, float4 c, float alpha) {
  let w = (1.0 - acc.a) * clamp(alpha, 0.0, 1.0);
  return float4(acc.rgb + w * c.rgb, acc.a + w);
}
float4 finish(float4 acc) {
  if (acc.a <= 0.0) { return float4(0.0); }
  return clamp(float4(acc.rgb / acc.a, acc.a), float4(0.0), float4(1.0));
}
struct Proj { float best; float alpha; float sum; float alphaSum; float count; bool found; bool settled; };
void projectSample(int s, inout Proj pr, float4 voxel) {
  let I = (voxel.r + voxel.g + voxel.b) / 3.0;
  let comps = textures[voxelsId()].components;
  let a = select(comps == 2u || comps == 4u, voxel.a, 1.0);
  pr.count += 1.0; pr.sum += I; pr.alphaSum += a;
  if (pr.settled) { return; }
  let ptype = sv(s, 5u).y;
  if (ptype == 3.0) { return; }
  let isMax = ptype == 1.0;
  let thr = sv(s, 5u).z;
  let better = !pr.found || select(isMax, (I > pr.best), (I < pr.best));
  if (thr > 0.0) {
    let past = select(isMax, (pr.best > thr), (pr.best < thr));
    // A level stretch is no maximum yet; interpolation noise is not a fall.
    let turned = select(isMax, I < pr.best - 1e-4, I > pr.best + 1e-4);
    if (pr.found && past && turned) { pr.settled = true; return; }
  }
  if (better) { pr.best = I; pr.alpha = a; pr.found = true; }
}
float4 projectResult(int s, Proj pr) {
  if (pr.count == 0.0) { return float4(0.0); }
  if (sv(s, 5u).y == 3.0) { let I = pr.sum / pr.count; return float4(I, I, I, pr.alphaSum / pr.count); }
  return float4(pr.best, pr.best, pr.best, pr.alpha);
}
float3 at(float t) { return gOrigin + gDir * t; }
float4 project(int s, float t0, float t1) {
  Proj pr = {};
  pr.alpha = 1.0;
  let m = march(t0, t1, gStep);
  for (int i = 0; i < int(m.y) && t0 + (float(i) + 0.5) * m.x < t1; i++) {
    projectSample(s, pr, samp(voxelsId(), texCoord(at(t0 + (float(i) + 0.5) * m.x)), true));
  }
  return clamp(projectResult(s, pr), float4(0.0), float4(1.0));
}
int segmentAt(float3 stp) {
  let ids = int(V.ids.z);
  if (!texOk(ids)) { return 0; }
  if (any(textures[ids].dims != textures[voxelsId()].dims)) { return 0; }
  return int(round(samp(ids, stp, false).r * 255.0));
}
bool segmentOn(int id) {
  return (V.disabled[id / 128][(id / 32) % 4] & (1u << (uint(id) % 32u))) == 0u;
}
float4 composite(float t0, float t1) {
  var acc = float4(0.0);
  Proj projected[256] = {};
  int lastProjected = -1;
  let segmented = V.dims.w == 3.0;
  let m = march(t0, t1, gStep);
  for (int i = 0; i < int(m.y) && t0 + (float(i) + 0.5) * m.x < t1 && acc.a < 0.995; i++) {
    let p = at(t0 + (float(i) + 0.5) * m.x);
    let stp = texCoord(p);
    let voxel = samp(voxelsId(), stp, true);
    var style = select(V.iso.z > 0.0, 0, -1);
    if (segmented) {
      let id = segmentAt(stp);
      if (!segmentOn(id)) { continue; }
      style = select(id >= 0 && float(id) < V.iso.z, id, -1);
      if (style >= 0 && uint(sv(style, 0u).x) == 6u && sv(style, 0u).y > 0.0) {
        projectSample(style, projected[id], voxel);
        lastProjected = max(lastProjected, id);
        continue;
      }
    }
    gDensity = -1;
    if (style >= 0) { gDensity = styles[style].density; }
    let c = applyStyle(style, p, stp, voxel);
    acc = over(acc, c, 1.0 - pow(1.0 - clamp(c.a, 0.0, 1.0), m.x / gRefStep));
  }
  for (int k = 0; k <= lastProjected; k++) {
    if (projected[k].count > 0.0) { let r = projectResult(k, projected[k]); acc = over(acc, r, r.a); }
  }
  return finish(acc);
}
float4 isoSurfaces(float t0, float t1) {
  let nv = int(V.iso.y);
  if (nv == 0) { return float4(0.0); }
  var acc = float4(0.0);
  var prevT = t0;
  var prev = scalar(texCoord(at(t0)));
  let m = march(t0, t1, gStep);
  for (int i = 1; i <= max(1, int(m.y)) && acc.a < 0.995; i++) {
    let tc = min(t0 + float(i) * m.x, t1);
    let cur = scalar(texCoord(at(tc)));
    // Values are sorted. Traverse in the direction of the scalar change so
    // crossings are already in ray order, without a fixed-size hit list.
    for (int k = 0; k < nv; k++) {
      let crossing = surfaces[select(cur >= prev, k, nv - 1 - k)];
      let v = crossing.x;
      if (!((prev < v && cur >= v) || (prev > v && cur <= v))) { continue; }
      let p = at(prevT + (v - prev) / (cur - prev) * (tc - prevT));
      let stp = texCoord(p);
      let g = gradient(stp);
      if (!(length(g) > V.iso.x)) { continue; }
      var voxel = samp(voxelsId(), stp, true);
      voxel.a = 1.0;
      var c = voxel;
      let s = int(crossing.y);
      if (s >= 0 && sv(s, 0u).y == 0.0) { continue; }
      if (s >= 0) { gDensity = styles[s].density; c = runStyle(s, p, stp, voxel); }
      acc = over(acc, c, c.a);
    }
    prev = cur; prevT = tc;
    if (tc >= t1) { break; }
  }
  return finish(acc);
}
