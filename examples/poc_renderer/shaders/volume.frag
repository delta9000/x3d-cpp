#version 330 core
// volume.frag — X3D §41 volume rendering by ray marching, following the SDK's
// reference evaluator (runtime/extract/VolumeTrace.hpp) step for step: one
// sample per voxel spacing, the render style chain per sample, front-to-back
// compositing with opacity corrected for the step, rays stopped at the scene
// depth. Every texture of the volume is a 3D texture (2D transfer and weight
// functions are uploaded as one slice). The host flattens the style tree into
// the uS* arrays: a chain is a range of entries; a ComposedVolumeStyle's
// children are flattened in place; a BlendedVolumeStyle entry names the range
// of its second-data style (uSR.yzw), which may not itself hold a Blended.
out vec4 fragColor;

const int MAX_TEX = 12;
const int MAX_STYLES = 24;
const int MAX_CHAINS = 8;
const int MAX_LIGHTS = 8;

uniform sampler3D uTex0, uTex1, uTex2, uTex3, uTex4, uTex5, uTex6, uTex7, uTex8, uTex9,
    uTex10, uTex11;
uniform ivec3 uTexSize[MAX_TEX];
uniform sampler2D uSceneDepth;
uniform vec4 uViewport;     // x, y, width, height in pixels
uniform mat4 uInvViewProj;  // clip -> world
uniform mat4 uWorld;        // volume local -> world
uniform mat4 uInvWorld;     // world -> volume local

uniform int uKind;          // 0 VolumeData, 1 IsoSurfaceVolumeData, 2 SegmentedVolumeData
uniform vec3 uDims;
uniform int uVoxels;        // texture index
uniform int uVoxComponents;
uniform int uGradients;     // texture index or -1
uniform int uSegIds;        // texture index or -1 (ignored when sized unlike the voxels)
uniform float uStepScale;

// Styles: kind, enabled, parameters, textures and ranges.
//  kind: 0 OpacityMap 1 Boundary 2 Cartoon 3 Composed(unused) 4 Edge 5 Projection
//        6 Silhouette 7 Shaded 8 ToneMapped 9 Blended 10 default OpacityMap
uniform int uSKind[MAX_STYLES];
uniform vec4 uSP0[MAX_STYLES];
uniform vec4 uSP1[MAX_STYLES];
uniform vec4 uSP2[MAX_STYLES];
uniform vec4 uSP3[MAX_STYLES];
uniform ivec4 uST[MAX_STYLES];  // surfaceNormals, texture A, texture B, texture C
uniform ivec4 uSR[MAX_STYLES];  // enabled, second-data style (0 none 1 on 2 disabled), its range
// Chains: VolumeData chain 0; IsoSurface chain per style; Segmented per segment.
uniform int uChainStart[MAX_CHAINS];
uniform int uChainCount[MAX_CHAINS];  // 0 = the default OpacityMap, -1 = draws nothing
uniform int uNumChains;
uniform int uSegEnabled[MAX_CHAINS];
// Iso surfaces (ascending) and the chain of each.
uniform float uIso[MAX_CHAINS];
uniform int uIsoChain[MAX_CHAINS];
uniform int uNumIso;
uniform float uSurfaceTolerance;

uniform vec4 uFog;          // colour, visibilityRange (0 = no fog)
uniform int uFogExponential;
uniform mat3 uWorldToFog;   // world -> the fog's distances
uniform vec3 uEye;          // world position of the viewer

uniform int uNumLights;
uniform int uLType[MAX_LIGHTS];        // 0 directional 1 point 2 spot
uniform vec3 uLColor[MAX_LIGHTS];
uniform vec2 uLIntensity[MAX_LIGHTS];  // intensity, ambientIntensity
uniform vec3 uLDir[MAX_LIGHTS];        // world direction (directional, spot)
uniform vec3 uLPos[MAX_LIGHTS];        // world location (point, spot)
uniform vec3 uLAtten[MAX_LIGHTS];
uniform vec3 uLCone[MAX_LIGHTS];       // radius, beamWidth, cutOffAngle

vec4 tex(int i, vec3 c) {
  if (i == 0) return texture(uTex0, c);
  if (i == 1) return texture(uTex1, c);
  if (i == 2) return texture(uTex2, c);
  if (i == 3) return texture(uTex3, c);
  if (i == 4) return texture(uTex4, c);
  if (i == 5) return texture(uTex5, c);
  if (i == 6) return texture(uTex6, c);
  if (i == 7) return texture(uTex7, c);
  if (i == 8) return texture(uTex8, c);
  if (i == 9) return texture(uTex9, c);
  if (i == 10) return texture(uTex10, c);
  if (i == 11) return texture(uTex11, c);
  return vec4(1.0);
}
ivec3 texSize(int i) { return i >= 0 && i < MAX_TEX ? uTexSize[i] : ivec3(0); }

// Set at the top of main(); initialized so the GLSL compiler can see they are
// never read uninitialized from the helper functions.
vec3 gOrigin = vec3(0.0), gDir = vec3(0.0), gView = vec3(0.0), gSpacing = vec3(1.0);
float gStep = 1.0, gRefStep = 1.0;
int gDensity = -1;  // style index of the shadow-opacity OpacityMap, -1 = none

vec3 stpOf(vec3 p) { return p / uDims + 0.5; }
float scalarAt(vec3 stp) { return tex(uVoxels, stp).r; }

vec3 gradientAt(vec3 stp) {
  if (uGradients >= 0) return tex(uGradients, stp).rgb * 2.0 - 1.0;
  vec3 d = 1.0 / vec3(texSize(uVoxels));
  return 0.5 * vec3(scalarAt(stp + vec3(d.x, 0, 0)) - scalarAt(stp - vec3(d.x, 0, 0)),
                    scalarAt(stp + vec3(0, d.y, 0)) - scalarAt(stp - vec3(0, d.y, 0)),
                    scalarAt(stp + vec3(0, 0, d.z)) - scalarAt(stp - vec3(0, 0, d.z)));
}

vec3 normalAt(int s, vec3 stp) {
  if (uST[s].x >= 0) {
    vec3 n = tex(uST[s].x, stp).rgb * 2.0 - 1.0;
    return length(n) > 0.0 ? normalize(n) : vec3(0.0);
  }
  vec3 g = gradientAt(stp);
  if (length(g) < 1e-6) return vec3(0.0);
  return -normalize(g / gSpacing);
}

vec4 opacityMap(int s, vec4 voxel, vec4 c) {
  int tf = s >= 0 ? uST[s].y : -1;
  if (tf < 0) return vec4(c.rgb, voxel.r);
  vec4 comp = vec4(voxel.r, 0.0, 0.0, 0.0);
  if (uVoxComponents == 2) comp.y = voxel.a;
  if (uVoxComponents >= 3) comp.yz = voxel.gb;
  ivec3 size = texSize(tf);
  return tex(tf, vec3(comp.x, size.y > 1 ? comp.y : 0.5, size.z > 1 ? comp.z : 0.5));
}

vec3 toLight(int i, vec3 p) {
  if (uLType[i] == 0) return normalize((uInvWorld * vec4(-uLDir[i], 0.0)).xyz);
  return normalize((uInvWorld * vec4(uLPos[i], 1.0)).xyz - p);
}

// RenderItem.hpp lightFalloff: on x attenuation x spot at a world point.
float falloff(int i, vec3 world) {
  if (uLType[i] == 0) return 1.0;
  vec3 d = world - uLPos[i];
  float dist = length(d);
  if (dist > uLCone[i].x) return 0.0;
  float att = 1.0 / max(uLAtten[i].x + uLAtten[i].y * dist + uLAtten[i].z * dist * dist, 1.0);
  if (uLType[i] == 2) {
    float angle = acos(clamp(dot(normalize(d), normalize(uLDir[i])), -1.0, 1.0));
    float beam = uLCone[i].y, cutoff = uLCone[i].z;
    if (angle >= cutoff) return 0.0;
    if (angle > beam) att *= (angle - cutoff) / (beam - cutoff);
  }
  return att;
}

bool rayBox(vec3 o, vec3 d, out float t0, out float t1) {
  vec3 inv = 1.0 / d;
  vec3 ta = (-0.5 * uDims - o) * inv, tb = (0.5 * uDims - o) * inv;
  vec3 lo = min(ta, tb), hi = max(ta, tb);
  t0 = max(max(lo.x, lo.y), lo.z);
  t1 = min(min(hi.x, hi.y), hi.z);
  return t1 > t0;
}

float shadowTransmittance(int li, vec3 p) {
  vec3 l = toLight(li, p);
  float t0, t1;
  if (!rayBox(p, l, t0, t1)) return 1.0;
  if (uLType[li] != 0) t1 = min(t1, length((uInvWorld * vec4(uLPos[li], 1.0)).xyz - p));
  float h = gStep * 2.0, trans = 1.0;
  for (int k = 1; k < 512; ++k) {
    float t = float(k) * h;
    if (t >= t1 || trans <= 0.005) break;
    vec3 stp = stpOf(p + l * t);
    vec4 voxel = tex(uVoxels, stp);
    float a = gDensity < 0 && uKind != 1 ? voxel.a : opacityMap(gDensity, voxel, voxel).a;
    trans *= pow(1.0 - clamp(a, 0.0, 1.0), h / gRefStep);
  }
  return trans;
}

vec3 hsv(vec3 c) {
  float mx = max(c.r, max(c.g, c.b)), mn = min(c.r, min(c.g, c.b)), d = mx - mn, h = 0.0;
  if (d > 0.0) {
    if (mx == c.r) h = mod((c.g - c.b) / d, 6.0);
    else if (mx == c.g) h = (c.b - c.r) / d + 2.0;
    else h = (c.r - c.g) / d + 4.0;
    h /= 6.0;
    if (h < 0.0) h += 1.0;
  }
  return vec3(h, mx > 0.0 ? d / mx : 0.0, mx);
}
vec3 rgb(vec3 c) {
  float ch = c.z * c.y, hp = c.x * 6.0, x = ch * (1.0 - abs(mod(hp, 2.0) - 1.0));
  vec3 r = hp < 1.0 ? vec3(ch, x, 0) : hp < 2.0 ? vec3(x, ch, 0) : hp < 3.0 ? vec3(0, ch, x)
         : hp < 4.0 ? vec3(0, x, ch) : hp < 5.0 ? vec3(x, 0, ch) : vec3(ch, 0, x);
  return r + (c.z - ch);
}
vec4 cartoonMix(vec4 par, vec4 orth, float w) {
  vec3 a = hsv(par.rgb), b = hsv(orth.rgb);
  if (a.y == 0.0) a.x = b.x;
  if (b.y == 0.0) b.x = a.x;
  float dh = b.x - a.x;
  if (dh > 0.5) dh -= 1.0;
  if (dh < -0.5) dh += 1.0;
  float h = fract(a.x + w * dh);
  return vec4(rgb(vec3(h, mix(a.y, b.y, w), mix(a.z, b.z, w))), mix(par.a, orth.a, w));
}

// Table 17.5: the share of its own colour that fog leaves at a world point.
float fogInterpolant(vec3 world) {
  float range = uFog.w, dist = length(uWorldToFog * (world - uEye));
  if (range <= 0.0) return 1.0;
  if (dist >= range) return 0.0;
  return uFogExponential != 0 ? exp(-dist / (range - dist)) : (range - dist) / range;
}

// pow(0, 0) is undefined in GLSL; the styles take it as 1.
float power(float x, float y) { return y == 0.0 ? 1.0 : pow(x, y); }

float weightOf(int f, float constant, int table, float o1, float o2) {
  if (f == 1) return o1;
  if (f == 2) return o2;
  if (f == 3) return 1.0 - o1;
  if (f == 4) return 1.0 - o2;
  if (f == 5) return table >= 0 ? tex(table, vec3(o1, o2, 0.5)).r : o1;
  return constant;
}

// One style that is not Blended (Composed is flattened by the host).
vec4 applyBasic(int s, vec3 p, vec3 stp, vec4 voxel, vec4 c) {
  int kind = uSKind[s];
  if (uSR[s].x == 0) return c;  // disabled
  if (kind == 0 || kind == 10) return opacityMap(kind == 10 ? -1 : s, voxel, c);
  if (kind == 1) {
    float f = scalarAt(stp);
    vec3 d = 1.0 / vec3(texSize(uVoxels));
    vec3 g = vec3(scalarAt(stp + vec3(d.x, 0, 0)), scalarAt(stp + vec3(0, d.y, 0)),
                  scalarAt(stp + vec3(0, 0, d.z))) - f;
    c.a *= uSP0[s].x + uSP0[s].y * power(length(g), uSP0[s].z);
    return c;
  }
  if (kind == 5) return c;
  if (kind == 7 && uSP0[s].x < 0.5) {  // Shaded, lighting FALSE
    if (uSP0[s].z > 0.5) c = vec4(uSP1[s].rgb, c.a * (1.0 - uSP3[s].y));
    return c;
  }
  vec3 n = normalAt(s, stp);
  if (length(n) == 0.0) return c;
  float nv = dot(n, gView);
  if (kind == 2) {  // Cartoon: P0 orthogonal, P1 parallel, P2.x steps
    if (nv < 0.0) return vec4(c.rgb, 0.0);
    float theta = acos(min(1.0, nv));
    int steps = max(1, int(uSP2[s].x));
    vec4 col;
    if (steps == 1) col = uSP0[s];
    else {
      int i = min(steps - 1, int(theta / 1.5707963 * float(steps)));
      float w = i == 0 ? 1.0 : i == steps - 1 ? 0.0 : 1.0 - (float(i) + 0.5) / float(steps);
      col = cartoonMix(uSP1[s], uSP0[s], w);
    }
    return vec4(col.rgb, c.a * col.a);
  }
  if (kind == 4) {  // Edge: P0 edge colour, P1.x threshold
    float a = abs(nv);
    if (a >= cos(uSP1[s].x)) return c;
    return vec4(c.rgb * a + uSP0[s].rgb * (1.0 - a), c.a);
  }
  if (kind == 6) {  // Silhouette: P0 boundary, retained, sharpness
    c.a *= uSP0[s].y + uSP0[s].x * power(1.0 - abs(nv), uSP0[s].z);
    return c;
  }
  if (kind == 8) {  // ToneMapped: P0 cool, P1 warm
    vec3 sum = vec3(0.0);
    for (int i = 0; i < MAX_LIGHTS; ++i) {
      if (i >= uNumLights) break;
      float cc = (1.0 + dot(toLight(i, p), n)) * 0.5;
      sum += cc * uSP1[s].rgb + (1.0 - cc) * uSP0[s].rgb;
    }
    return vec4(clamp(sum, 0.0, 1.0), c.a);
  }
  if (kind == 7) {  // Shaded: P0 lighting, shadows, hasMaterial; P1 diffuse, emissive.r;
                    // P2 specular, emissive.g; P3 ambientIntensity, transparency,
                    // shininess, emissive.b
    bool hasMat = uSP0[s].z > 0.5;
    vec3 cd = hasMat ? uSP1[s].rgb : c.rgb;
    vec3 cs = hasMat ? uSP2[s].rgb : vec3(0.0);
    vec3 ce = hasMat ? vec3(uSP1[s].a, uSP2[s].a, uSP3[s].w) : vec3(0.0);
    float ca = hasMat ? uSP3[s].x : 0.0;
    float shin = hasMat ? uSP3[s].z * 128.0 : 0.0;
    float om = hasMat ? 1.0 - uSP3[s].y : 1.0;
    vec3 sum = ce;
    vec3 world = (uWorld * vec4(p, 1.0)).xyz;
    for (int i = 0; i < MAX_LIGHTS; ++i) {
      if (i >= uNumLights) break;
      float fall = falloff(i, world);
      if (fall <= 0.0) continue;
      vec3 l = toLight(i, p);
      vec3 h = normalize(l + gView);
      float ndl = max(0.0, dot(n, l)), ndh = max(0.0, dot(n, h));
      float spec = (cs.r + cs.g + cs.b) > 0.0 ? power(ndh, shin) : 0.0;
      float shadow = uSP0[s].y > 0.5 ? shadowTransmittance(i, p) : 1.0;
      vec3 col = uLColor[i];
      vec3 amb = uLIntensity[i].y * col * cd * ca;
      vec3 lit = uLIntensity[i].x * col * (cd * ndl + cs * spec);
      sum += (amb + lit * shadow) * fall;
    }
    sum = mix(uFog.rgb, sum, fogInterpolant(world));
    return vec4(clamp(sum, 0.0, 1.0), c.a * om);
  }
  return c;
}

vec4 applyStyle(int s, vec3 p, vec3 stp, vec4 voxel, vec4 c) {
  if (uSKind[s] != 9) return applyBasic(s, p, stp, voxel, c);
  if (uSR[s].x == 0) return c;
  // Blended: P0 = weightConstant1, weightConstant2, weightFunction1, weightFunction2;
  // textures: A second voxels, B weightTransferFunction1, C weightTransferFunction2.
  if (uST[s].y < 0) return c;
  vec4 voxel2 = tex(uST[s].y, stp);
  vec4 b = vec4(voxel2.rgb, voxel2.r);
  if (uSR[s].y == 2) {
    b = vec4(0.0);  // as though the second data set were not provided
  } else if (uSR[s].y == 1) {
    b = voxel2;
    for (int k = 0; k < MAX_STYLES; ++k) {
      if (k >= uSR[s].w) break;
      b = applyBasic(uSR[s].z + k, p, stp, voxel2, b);
    }
  }
  float w1 = weightOf(int(uSP0[s].z), uSP0[s].x, uST[s].z, c.a, b.a);
  float w2 = weightOf(int(uSP0[s].w), uSP0[s].y, uST[s].w, c.a, b.a);
  return clamp(c * w1 + b * w2, 0.0, 1.0);
}

vec4 applyChain(int chain, vec3 p, vec3 stp, vec4 voxel) {
  vec4 c = voxel;
  if (chain < 0 || chain >= uNumChains || uChainCount[chain] == 0)
    return vec4(voxel.rgb, voxel.r);  // the default OpacityMap
  for (int k = 0; k < MAX_STYLES; ++k) {
    if (k >= uChainCount[chain]) break;
    c = applyStyle(uChainStart[chain] + k, p, stp, voxel, c);
  }
  return c;
}

int densityOf(int chain) {
  if (chain < 0 || chain >= uNumChains) return -1;
  for (int k = 0; k < MAX_STYLES; ++k) {
    if (k >= uChainCount[chain]) break;
    int s = uChainStart[chain] + k;
    if (uSKind[s] == 0 && uSR[s].x != 0) return s;
  }
  return -1;
}

// Projection of chain's first style over the samples' intensities.
struct Proj { float best, alpha, sum, alphaSum, count; bool found, settled; };
Proj projSample(int s, Proj pr, vec4 voxel) {
  float I = (voxel.r + voxel.g + voxel.b) / 3.0;
  float a = (uVoxComponents == 2 || uVoxComponents == 4) ? voxel.a : 1.0;
  pr.count += 1.0;
  pr.sum += I;
  pr.alphaSum += a;
  if (pr.settled) return pr;
  int type = int(uSP0[s].x);  // 0 MAX 1 MIN 2 AVERAGE
  if (type == 2) return pr;
  bool isMax = type == 0;
  float thr = uSP0[s].y;
  bool better = !pr.found || (isMax ? I > pr.best : I < pr.best);
  if (thr > 0.0) {
    bool past = isMax ? pr.best > thr : pr.best < thr;
    // A level stretch is no maximum yet; interpolation noise is not a fall.
    bool turned = isMax ? I < pr.best - 1e-4 : I > pr.best + 1e-4;
    if (pr.found && past && turned) { pr.settled = true; return pr; }
  }
  if (better) { pr.best = I; pr.alpha = a; pr.found = true; }
  return pr;
}
vec4 projResult(int s, Proj pr) {
  if (pr.count == 0.0) return vec4(0.0);
  if (int(uSP0[s].x) == 2) return vec4(vec3(pr.sum / pr.count), pr.alphaSum / pr.count);
  return vec4(vec3(pr.best), pr.alpha);
}

void over(inout vec4 acc, vec3 c, float alpha) {
  float w = (1.0 - acc.a) * clamp(alpha, 0.0, 1.0);
  acc.rgb += w * c;
  acc.a += w;
}

int segmentAt(vec3 stp) {
  if (uSegIds < 0 || texSize(uSegIds) != texSize(uVoxels)) return 0;
  ivec3 size = texSize(uSegIds);
  ivec3 i = clamp(ivec3(floor(stp * vec3(size))), ivec3(0), size - 1);
  vec3 c = (vec3(i) + 0.5) / vec3(size);
  return int(floor(tex(uSegIds, c).r * 255.0 + 0.5));
}

void main() {
  vec2 ndc = (gl_FragCoord.xy - uViewport.xy) / uViewport.zw * 2.0 - 1.0;
  float depth = texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r * 2.0 - 1.0;
  vec4 nearW = uInvViewProj * vec4(ndc, -1.0, 1.0);
  vec4 endW = uInvViewProj * vec4(ndc, depth, 1.0);
  vec3 o = (uInvWorld * vec4(nearW.xyz / nearW.w, 1.0)).xyz;
  vec3 e = (uInvWorld * vec4(endW.xyz / endW.w, 1.0)).xyz;
  float limit = length(e - o);
  gDir = normalize(e - o);
  gOrigin = o;
  gView = -gDir;
  float t0, t1;
  if (!rayBox(o, gDir, t0, t1)) discard;
  t0 = max(t0, 0.0);
  t1 = min(t1, limit);
  if (t1 <= t0) discard;
  gSpacing = uDims / vec3(texSize(uVoxels));
  gRefStep = max(1e-6, min(abs(gSpacing.x), min(abs(gSpacing.y), abs(gSpacing.z))));
  gStep = gRefStep * max(0.05, uStepScale);
  vec4 acc = vec4(0.0);
  gDensity = -1;

  if (uKind == 1) {  // iso-surfaces
    float prevT = t0, prev = scalarAt(stpOf(o + gDir * t0));
    for (int k = 1; k < 4096; ++k) {
      if (acc.a >= 0.995) break;
      float tc = min(t0 + float(k) * gStep, t1);
      float cur = scalarAt(stpOf(o + gDir * tc));
      // Crossings within the step, nearest first (values ascend, so a rising
      // ray meets them in order and a falling one in reverse).
      for (int j = 0; j < MAX_CHAINS; ++j) {
        if (j >= uNumIso) break;
        int idx = cur >= prev ? j : uNumIso - 1 - j;
        float v = uIso[idx];
        if (!((prev < v && cur >= v) || (prev > v && cur <= v))) continue;
        float th = prevT + (v - prev) / (cur - prev) * (tc - prevT);
        vec3 p = o + gDir * th;
        vec3 stp = stpOf(p);
        if (!(length(gradientAt(stp)) > uSurfaceTolerance)) continue;
        vec4 voxel = vec4(tex(uVoxels, stp).rgb, 1.0);
        vec4 c = voxel;
        int chain = uIsoChain[idx];
        if (chain >= 0 && uChainCount[chain] < 0) continue;
        if (chain >= 0) {
          gDensity = densityOf(chain);
          c = voxel;
          for (int m = 0; m < MAX_STYLES; ++m) {
            if (m >= uChainCount[chain]) break;
            c = applyStyle(uChainStart[chain] + m, p, stp, voxel, c);
          }
        }
        over(acc, c.rgb, c.a);
      }
      prev = cur;
      prevT = tc;
      if (tc >= t1) break;
    }
  } else if (uKind == 0 && uChainCount[0] > 0 && uSKind[uChainStart[0]] == 5 &&
             uSR[uChainStart[0]].x != 0) {
    int s = uChainStart[0];
    Proj pr = Proj(0.0, 1.0, 0.0, 0.0, 0.0, false, false);
    for (int k = 0; k < 4096; ++k) {
      float t = t0 + (float(k) + 0.5) * gStep;
      if (t >= t1) break;
      pr = projSample(s, pr, tex(uVoxels, stpOf(o + gDir * t)));
    }
    vec4 r = projResult(s, pr);
    acc = vec4(r.rgb * r.a, r.a);
  } else {
    Proj proj[MAX_CHAINS];
    for (int j = 0; j < MAX_CHAINS; ++j) proj[j] = Proj(0.0, 1.0, 0.0, 0.0, 0.0, false, false);
    gDensity = densityOf(0);
    for (int k = 0; k < 4096; ++k) {
      float t = t0 + (float(k) + 0.5) * gStep;
      if (t >= t1 || acc.a >= 0.995) break;
      vec3 p = o + gDir * t;
      vec3 stp = stpOf(p);
      vec4 voxel = tex(uVoxels, stp);
      int chain = 0;
      if (uKind == 2) {
        int id = segmentAt(stp);
        if (id >= 0 && id < MAX_CHAINS && uSegEnabled[id] == 0) continue;
        chain = id < uNumChains ? id : -1;
        if (chain >= 0 && uChainCount[chain] < 0) continue;
        if (chain >= 0 && uChainCount[chain] > 0 && uSKind[uChainStart[chain]] == 5 &&
            uSR[uChainStart[chain]].x != 0) {
          proj[chain] = projSample(uChainStart[chain], proj[chain], voxel);
          continue;
        }
        gDensity = densityOf(chain);
      }
      vec4 c = applyChain(chain, p, stp, voxel);
      over(acc, c.rgb, 1.0 - pow(1.0 - clamp(c.a, 0.0, 1.0), gStep / gRefStep));
    }
    if (uKind == 2)
      for (int j = 0; j < MAX_CHAINS; ++j) {
        if (j >= uNumChains || proj[j].count == 0.0) continue;
        vec4 r = projResult(uChainStart[j], proj[j]);
        over(acc, r.rgb, r.a);
      }
  }
  if (acc.a < 1.0 / 255.0) discard;
  fragColor = vec4(clamp(acc.rgb / acc.a, 0.0, 1.0), clamp(acc.a, 0.0, 1.0));
}
