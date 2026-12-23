// RenderItem.hpp lightFalloff (world frame).
fn falloff(L : VLight, w : vec3f) -> f32 {
  if (L.a.x == 0.0) { return 1.0; }
  let fl = L.worldToFalloff * (w - L.wpos.xyz);
  let d = length(fl);
  if (d > L.a.w) { return 0.0; }
  var f = 1.0 / max(L.atten.x + L.atten.y * d + L.atten.z * d * d, 1.0);
  if (L.a.x == 2.0 && d > 0.0) {
    let ang = spotAngle(L.worldToFalloff * L.wdir.xyz, fl, d);
    let beam = L.color.w; let cutoff = L.ldir.w;
    if (ang >= cutoff) { return 0.0; }
    if (ang > beam && cutoff > beam) { f *= (ang - cutoff) / (beam - cutoff); }
  }
  return f;
}
fn opacityMap(s : i32, voxel : vec4f, c : vec4f) -> vec4f {
  let tf = i32(sv(s, 0u).w);
  if (!texOk(tf)) { return vec4f(c.rgb, voxel.r); }
  let comps = textures[voxelsId()].components;
  var comp = vec3f(voxel.r, 0.0, 0.0);
  if (comps == 2u) { comp.y = voxel.a; }
  if (comps >= 3u) { comp = vec3f(voxel.r, voxel.g, voxel.b); }
  let r = select(0.5, comp.z, textures[tf].dims.z > 1u);
  let t = select(0.5, comp.y, textures[tf].dims.y > 1u);
  return samp(tf, vec3f(comp.x, t, r), true);
}
fn shadowTransmittance(L : VLight, p : vec3f) -> f32 {
  let l = toLight(L, p);
  var t0 = 0.0; var t1 = 0.0;
  if (!rayBox(p, l, &t0, &t1)) { return 1.0; }
  t1 = min(t1, lightDistance(L, p));
  let m = march(0.0, t1, gStep * 2.0);
  var trans = 1.0;
  for (var i = 1; i < i32(m.y) && trans > 0.005; i++) {
    let q = p + l * (f32(i) * m.x);
    let voxel = samp(voxelsId(), texCoord(q), true);
    var c = voxel;
    // Without an OpacityMap the voxels keep their own alpha; an iso-surface
    // has none, so the data around it takes the default ramp.
    if (gDensity >= 0) { c = opacityMap(gDensity, voxel, c); } else if (V.dims.w == 2.0) { c.a = voxel.r; }
    trans *= pow(1.0 - clamp(c.a, 0.0, 1.0), m.x / gRefStep);
  }
  return trans;
}
// §24.4.2 Table 17.5 at a world point, as shade.wgsl applyFog.
fn fogged(c : vec3f, world : vec3f) -> vec3f {
  let range = V.eye.w;
  if (V.fog.w == 0.0 || range <= 0.0) { return c; }
  let d = length(world - V.eye.xyz);
  var f = 0.0;
  if (d < range) { f = select((range - d) / range, exp(-d / (range - d)), V.fog.w == 2.0); }
  return c * f + V.fog.rgb * (1.0 - f);
}
// pow(0, 0) is undefined in WGSL; the styles take it as 1.
fn power(x : f32, y : f32) -> f32 { return select(pow(x, y), 1.0, y == 0.0); }
fn weight(f : f32, constant : f32, table : i32, o1 : f32, o2 : f32) -> f32 {
  if (f == 1.0) { return constant; }
  if (f == 2.0) { return o1; }
  if (f == 3.0) { return o2; }
  if (f == 4.0) { return 1.0 - o1; }
  if (f == 5.0) { return 1.0 - o2; }
  if (f == 6.0) { if (texOk(table)) { return samp(table, vec3f(o1, o2, 0.5), true).r; } return o1; }
  return constant;
}
fn toHsv(c : vec3f) -> vec3f {
  let mx = max(c.r, max(c.g, c.b)); let mn = min(c.r, min(c.g, c.b)); let d = mx - mn;
  var h = 0.0;
  if (d > 0.0) {
    if (mx == c.r) { h = (c.g - c.b) / d; h = h - 6.0 * trunc(h / 6.0); }
    else if (mx == c.g) { h = (c.b - c.r) / d + 2.0; }
    else { h = (c.r - c.g) / d + 4.0; }
    h /= 6.0;
    if (h < 0.0) { h += 1.0; }
  }
  return vec3f(h, select(0.0, d / mx, mx > 0.0), mx);
}
fn fromHsv(h : f32, s : f32, v : f32) -> vec3f {
  let c = v * s; let hp = h * 6.0;
  let x = c * (1.0 - abs(hp - 2.0 * trunc(hp / 2.0) - 1.0));
  var rgb = vec3f(c, 0.0, x);
  if (hp < 1.0) { rgb = vec3f(c, x, 0.0); }
  else if (hp < 2.0) { rgb = vec3f(x, c, 0.0); }
  else if (hp < 3.0) { rgb = vec3f(0.0, c, x); }
  else if (hp < 4.0) { rgb = vec3f(0.0, x, c); }
  else if (hp < 5.0) { rgb = vec3f(x, 0.0, c); }
  return rgb + (v - c);
}
fn cartoonMix(par : vec4f, orth : vec4f, w : f32) -> vec4f {
  var a = toHsv(par.rgb); var b = toHsv(orth.rgb);
  if (a.y == 0.0) { a.x = b.x; }
  if (b.y == 0.0) { b.x = a.x; }
  var dh = b.x - a.x;
  if (dh > 0.5) { dh -= 1.0; }
  if (dh < -0.5) { dh += 1.0; }
  var h = a.x + w * dh;
  if (h < 0.0) { h += 1.0; }
  if (h >= 1.0) { h -= 1.0; }
  return vec4f(fromHsv(h, a.y + w * (b.y - a.y), a.z + w * (b.z - a.z)), par.a + w * (orth.a - par.a));
}
// §41.4.4-§41.4.13 for every style but Composed and Blended.
fn applyLeaf(s : i32, p : vec3f, stp : vec3f, voxel : vec4f, cin : vec4f) -> vec4f {
  var c = cin;
  if (sv(s, 0u).y == 0.0) { return c; }
  let kind = u32(sv(s, 0u).x);
  if (kind == 1u) { return opacityMap(s, voxel, c); }
  if (kind == 2u) {
    let d = 1.0 / vec3f(textures[voxelsId()].dims);
    let f = scalar(stp);
    let g = vec3f(scalar(stp + vec3f(d.x, 0.0, 0.0)) - f, scalar(stp + vec3f(0.0, d.y, 0.0)) - f, scalar(stp + vec3f(0.0, 0.0, d.z)) - f);
    let b = sv(s, 1u);
    c.a = c.a * (b.x + b.y * power(length(g), b.z));
    return c;
  }
  if (kind == 6u || kind == 4u || kind == 10u) { return c; }
  let lighting = sv(s, 6u).z; let hasMat = sv(s, 7u).x > 0.0;
  if (kind == 8u && lighting == 0.0) {
    if (hasMat) { c = vec4f(sv(s, 8u).xyz, c.a * (1.0 - sv(s, 7u).w)); }
    return c;
  }
  let n = normalAt(s, stp);
  if (length(n) == 0.0) { return c; }
  let nv = dot(n, gView);
  if (kind == 3u) {
    if (nv < 0.0) { c.a = 0.0; return c; }
    let theta = acos(min(1.0, nv));
    let steps = max(1, i32(sv(s, 1u).w));
    var col = sv(s, 2u);
    if (steps != 1) {
      let i = min(steps - 1, i32(theta / 1.5707963 * f32(steps)));
      var w = 1.0 - (f32(i) + 0.5) / f32(steps);
      if (i == 0) { w = 1.0; } else if (i == steps - 1) { w = 0.0; }
      col = cartoonMix(sv(s, 3u), sv(s, 2u), w);
    }
    return vec4f(col.rgb, c.a * col.a);
  }
  if (kind == 5u) {
    let a = abs(nv);
    if (a >= cos(sv(s, 5u).x)) { return c; }
    return vec4f(c.rgb * a + sv(s, 4u).rgb * (1.0 - a), c.a);
  }
  if (kind == 7u) {
    c.a = c.a * (sv(s, 6u).x + sv(s, 5u).w * power(1.0 - abs(nv), sv(s, 6u).y));
    return c;
  }
  if (kind == 9u) {
    var rgb = vec3f(0.0);
    for (var k = 0; k < i32(V.ids.w); k++) {
      let cc = (1.0 + dot(toLight(V.lights[k], p), n)) / 2.0;
      rgb += cc * sv(s, 12u).rgb + (1.0 - cc) * sv(s, 11u).rgb;
    }
    return vec4f(clamp(rgb, vec3f(0.0), vec3f(1.0)), c.a);
  }
  if (kind == 8u) {
    let om = select(1.0, 1.0 - sv(s, 7u).w, hasMat);
    let cd = select(c.rgb, sv(s, 8u).xyz, hasMat);
    let cs = select(vec3f(0.0), sv(s, 9u).xyz, hasMat);
    let ce = select(vec3f(0.0), sv(s, 10u).xyz, hasMat);
    let ca = select(0.0, sv(s, 7u).y, hasMat);
    let shin = select(0.0, sv(s, 7u).z * 128.0, hasMat);
    var sum = ce;
    let world = (V.world * vec4f(p, 1.0)).xyz;
    for (var k = 0; k < i32(V.ids.w); k++) {
      let L = V.lights[k];
      let fall = falloff(L, world);
      if (fall <= 0.0) { continue; }
      let l = toLight(L, p);
      let h = safeNormalize(l + gView);
      let ndl = max(0.0, dot(n, l)); let ndh = max(0.0, dot(n, h));
      let spec = select(0.0, power(ndh, shin), cs.x + cs.y + cs.z > 0.0);
      var shadow = 1.0;
      if (sv(s, 6u).w > 0.0) { shadow = shadowTransmittance(L, p); }
      let amb = L.a.z * L.color.rgb * cd * ca;
      let lit = L.a.y * L.color.rgb * (cd * ndl + cs * spec);
      sum += (amb + lit * shadow) * fall;
    }
    return vec4f(clamp(fogged(sum, world), vec3f(0.0), vec3f(1.0)), c.a * om);
  }
  return c;
}
fn blended(s : i32, c : vec4f, b : vec4f) -> vec4f {
  let w = sv(s, 13u);
  let w1 = weight(w.x, sv(s, 9u).w, i32(w.z), c.a, b.a);
  let w2 = weight(w.y, sv(s, 10u).w, i32(w.w), c.a, b.a);
  return clamp(c * w1 + b * w2, vec4f(0.0), vec4f(1.0));
}
// §41.4.4 ComposedVolumeStyle and §41.4.13 BlendedVolumeStyle as the host's flattened op list.
fn runStyle(s : i32, p : vec3f, stp : vec3f, voxel : vec4f) -> vec4f {
  let first = styles[s].first; let count = styles[s].count;
  var c = voxel; var vox = voxel;
  // Volume.hpp styleOf accepts the root and children through depth 16.
  var savedC : array<vec4f, 17>; var savedV : array<vec4f, 17>; var depth = 0;
  for (var k = 0u; k < count; k++) {
    let op = ops[first + k];
    if (op.x == 0) { c = applyLeaf(op.y, p, stp, vox, c); }
    else if (op.x == 1) {
      savedC[depth] = c; savedV[depth] = vox; depth++;
      vox = samp(op.z, stp, true);
      // Second-data style: 0 none (default OpacityMap), 1 on, 2 disabled (draws nothing).
      c = vox;
      if (op.w == 0) { c.a = vox.r; } else if (op.w == 2) { c = vec4f(0.0); }
    } else {
      depth--;
      c = blended(op.y, savedC[depth], c); vox = savedV[depth];
    }
  }
  return c;
}
// A style index, or -1 for the default OpacityMap (opacity = the scalar). What a disabled
// style renders is not drawn (§41.3.3).
fn applyStyle(s : i32, p : vec3f, stp : vec3f, voxel : vec4f) -> vec4f {
  if (s < 0) { return vec4f(voxel.rgb, voxel.r); }
  if (sv(s, 0u).y == 0.0) { return vec4f(0.0); }
  return runStyle(s, p, stp, voxel);
}
fn rayBox(o : vec3f, d : vec3f, t0 : ptr<function, f32>, t1 : ptr<function, f32>) -> bool {
  *t0 = -1e30; *t1 = 1e30;
  let lo = -V.dims.xyz / 2.0;
  for (var a = 0; a < 3; a++) {
    if (abs(d[a]) < 1e-12) { if (o[a] < lo[a] || o[a] > -lo[a]) { return false; } continue; }
    var ta = (lo[a] - o[a]) / d[a]; var tb = (-lo[a] - o[a]) / d[a];
    if (ta > tb) { let t = ta; ta = tb; tb = t; }
    *t0 = max(*t0, ta); *t1 = min(*t1, tb);
  }
  return *t1 > *t0;
}
// (step, count): VolumeTrace March, at most 65536 samples.
fn march(t0 : f32, t1 : f32, step : f32) -> vec2f {
  let span = t1 - t0;
  if (!(span > 0.0) || !(step > 0.0)) { return vec2f(1.0, 0.0); }
  let n = ceil(span / step);
  if (!(n <= 65536.0)) { return vec2f(span / 65536.0, 65536.0); }
  return vec2f(step, n);
}
fn over(acc : vec4f, c : vec4f, alpha : f32) -> vec4f {
  let w = (1.0 - acc.a) * clamp(alpha, 0.0, 1.0);
  return vec4f(acc.rgb + w * c.rgb, acc.a + w);
}
fn finish(acc : vec4f) -> vec4f {
  if (acc.a <= 0.0) { return vec4f(0.0); }
  return clamp(vec4f(acc.rgb / acc.a, acc.a), vec4f(0.0), vec4f(1.0));
}
struct Proj { best : f32, alpha : f32, sum : f32, alphaSum : f32, count : f32, found : bool, settled : bool };
fn projectSample(s : i32, pr : ptr<function, Proj>, voxel : vec4f) {
  let I = (voxel.r + voxel.g + voxel.b) / 3.0;
  let comps = textures[voxelsId()].components;
  let a = select(1.0, voxel.a, comps == 2u || comps == 4u);
  (*pr).count += 1.0; (*pr).sum += I; (*pr).alphaSum += a;
  if ((*pr).settled) { return; }
  let ptype = sv(s, 5u).y;
  if (ptype == 3.0) { return; }
  let isMax = ptype == 1.0;
  let thr = sv(s, 5u).z;
  let better = !(*pr).found || select((I < (*pr).best), (I > (*pr).best), isMax);
  if (thr > 0.0) {
    let past = select(((*pr).best < thr), ((*pr).best > thr), isMax);
    // A level stretch is no maximum yet; interpolation noise is not a fall.
    let turned = select(I > (*pr).best + 1e-4, I < (*pr).best - 1e-4, isMax);
    if ((*pr).found && past && turned) { (*pr).settled = true; return; }
  }
  if (better) { (*pr).best = I; (*pr).alpha = a; (*pr).found = true; }
}
fn projectResult(s : i32, pr : Proj) -> vec4f {
  if (pr.count == 0.0) { return vec4f(0.0); }
  if (sv(s, 5u).y == 3.0) { let I = pr.sum / pr.count; return vec4f(I, I, I, pr.alphaSum / pr.count); }
  return vec4f(pr.best, pr.best, pr.best, pr.alpha);
}
fn at(t : f32) -> vec3f { return gOrigin + gDir * t; }
fn project(s : i32, t0 : f32, t1 : f32) -> vec4f {
  var pr = Proj(0.0, 1.0, 0.0, 0.0, 0.0, false, false);
  let m = march(t0, t1, gStep);
  for (var i = 0; i < i32(m.y) && t0 + (f32(i) + 0.5) * m.x < t1; i++) {
    projectSample(s, &pr, samp(voxelsId(), texCoord(at(t0 + (f32(i) + 0.5) * m.x)), true));
  }
  return clamp(projectResult(s, pr), vec4f(0.0), vec4f(1.0));
}
fn segmentAt(stp : vec3f) -> i32 {
  let ids = i32(V.ids.z);
  if (!texOk(ids)) { return 0; }
  if (any(textures[ids].dims != textures[voxelsId()].dims)) { return 0; }
  return i32(round(samp(ids, stp, false).r * 255.0));
}
fn segmentOn(id : i32) -> bool {
  return (V.disabled[id / 128][(id / 32) % 4] & (1u << (u32(id) % 32u))) == 0u;
}
fn composite(t0 : f32, t1 : f32) -> vec4f {
  var acc = vec4f(0.0);
  var projected : array<Proj, 256>;
  var lastProjected = -1;
  let segmented = V.dims.w == 3.0;
  let m = march(t0, t1, gStep);
  for (var i = 0; i < i32(m.y) && t0 + (f32(i) + 0.5) * m.x < t1 && acc.a < 0.995; i++) {
    let p = at(t0 + (f32(i) + 0.5) * m.x);
    let stp = texCoord(p);
    let voxel = samp(voxelsId(), stp, true);
    var style = select(-1, 0, V.iso.z > 0.0);
    if (segmented) {
      let id = segmentAt(stp);
      if (!segmentOn(id)) { continue; }
      style = select(-1, id, id >= 0 && f32(id) < V.iso.z);
      if (style >= 0 && u32(sv(style, 0u).x) == 6u && sv(style, 0u).y > 0.0) {
        projectSample(style, &projected[id], voxel);
        lastProjected = max(lastProjected, id);
        continue;
      }
    }
    gDensity = -1;
    if (style >= 0) { gDensity = styles[style].density; }
    let c = applyStyle(style, p, stp, voxel);
    acc = over(acc, c, 1.0 - pow(1.0 - clamp(c.a, 0.0, 1.0), m.x / gRefStep));
  }
  for (var k = 0; k <= lastProjected; k++) {
    if (projected[k].count > 0.0) { let r = projectResult(k, projected[k]); acc = over(acc, r, r.a); }
  }
  return finish(acc);
}
fn isoSurfaces(t0 : f32, t1 : f32) -> vec4f {
  let nv = i32(V.iso.y);
  if (nv == 0) { return vec4f(0.0); }
  var acc = vec4f(0.0);
  var prevT = t0;
  var prev = scalar(texCoord(at(t0)));
  let m = march(t0, t1, gStep);
  for (var i = 1; i <= max(1, i32(m.y)) && acc.a < 0.995; i++) {
    let tc = min(t0 + f32(i) * m.x, t1);
    let cur = scalar(texCoord(at(tc)));
    // Values are sorted. Traverse in the direction of the scalar change so
    // crossings are already in ray order, without a fixed-size hit list.
    for (var k = 0; k < nv; k++) {
      let surface = surfaces[select(nv - 1 - k, k, cur >= prev)];
      let v = surface.x;
      if (!((prev < v && cur >= v) || (prev > v && cur <= v))) { continue; }
      let p = at(prevT + (v - prev) / (cur - prev) * (tc - prevT));
      let stp = texCoord(p);
      let g = gradient(stp);
      if (!(length(g) > V.iso.x)) { continue; }
      var voxel = samp(voxelsId(), stp, true);
      voxel.a = 1.0;
      var c = voxel;
      let s = i32(surface.y);
      if (s >= 0 && sv(s, 0u).y == 0.0) { continue; }
      if (s >= 0) { gDensity = styles[s].density; c = runStyle(s, p, stp, voxel); }
      acc = over(acc, c, c.a);
    }
    prev = cur; prevT = tc;
    if (tc >= t1) { break; }
  }
  return finish(acc);
}
