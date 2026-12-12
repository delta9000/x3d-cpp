#include "detail/FrameDetail.hpp"

#include "../LayerRender.hpp"

#include <algorithm>
#include <optional>

namespace poc::detail {

namespace {

using x3d::runtime::Mat4;
using namespace x3d::core;

// Transform a world-space direction into eye space by the view matrix (w=0).
SFVec3f toEyeDir(const Mat4 &view, const SFVec3f &worldDir) {
  return view.transformDirection(worldDir);
}

// An extracted light in eye space, with RGB color premultiplied by intensity.
struct EyeLight {
  SFVec3f dirEye{0.0f, 0.0f, -1.0f};
  SFColor color{1.0f, 1.0f, 1.0f};
  float intensity = 1.0f;        // §17.2.2.5: scales the diffuse and specular terms.
  float ambientIntensity = 0.0f; // §17.2.2.5: scales the ambient term alone.
  bool positional = false;
  SFVec3f posEye{0.0f, 0.0f, 0.0f};
  Mat4 eyeToFalloff = Mat4::identity();
  SFVec3f attenuation{1.0f, 0.0f, 0.0f};
  float radius = 100.0f;
  bool spot = false;
  float beamWidth = 1.5708f;
  float cutOffAngle = 0.7854f;
};


// §23.4.4 adds the headlight independently of authored lights.
// All authored lights of the layer are included, in order; each draw then
// masks the ones out of its scope (§17.2.1.2, uLightMask).
std::vector<EyeLight> buildEyeLights(const std::vector<ex::LightDesc> &lights,
                                     const Mat4 &view, bool headlightOn) {
  const Mat4 eyeToWorld = view.inverse();
  std::vector<EyeLight> out;
  // Reserve a slot for the headlight so it is never dropped by the cap.
  const std::size_t cap = headlightOn ? static_cast<std::size_t>(kMaxLights - 1)
                                      : static_cast<std::size_t>(kMaxLights);
  for (const ex::LightDesc &L : lights) {
    if (out.size() >= cap) break;
    EyeLight e;
    e.dirEye = toEyeDir(view, L.worldDirection);
    if (L.type != ex::LightDesc::Type::Directional) {
      e.positional = true;
      e.posEye = view.transformPoint(L.worldLocation);
      e.eyeToFalloff = L.worldToFalloff * eyeToWorld;
      e.attenuation = L.attenuation;
      e.radius = L.radius;
      e.spot = L.type == ex::LightDesc::Type::Spot;
      e.beamWidth = L.beamWidth;
      e.cutOffAngle = L.cutOffAngle;
    }
    e.color = L.color;
    e.intensity = L.intensity;
    e.ambientIntensity = L.ambientIntensity;
    out.push_back(e);
  }

  // §23.4.4: headlight TRUE => a headlight regardless of scene lights.
  if (headlightOn) {
    EyeLight head;
    head.dirEye = SFVec3f{0.0f, 0.0f, -1.0f}; // straight down the camera's -Z.
    head.color = SFColor{1.0f, 1.0f, 1.0f};
    // §23.4.4 pins the headlight exactly: intensity 1, color (1 1 1),
    // ambientIntensity 0.0, direction (0 0 -1).
    head.ambientIntensity = 0.0f;
    out.push_back(head);
  }
  return out;
}

} // namespace

ViewLights::ViewLights(const View &viewParams, ex::SceneExtractor &extractor,
                       const GpuMeshes &gpuMeshes, const GpuSkins &gpuSkins,
                       MaterialTextures &textures, CubeTextures &cubes, ShadowMaps &shadows)
    : pass(viewParams.pass), projectorSlot(pass.projectors.size(), -1) {
  const Mat4 &view = viewParams.camera.viewMatrix;
  const void *exclude = viewParams.exclude;
  auto &[assetResolver, texCache, movieState, cubeMaps, whiteTex] = textures;
  auto &[generatedCubes, generatedIrradiance, irradianceByTex] = cubes;

  // Resolve the active lights to eye space (world-resolved LightDescs from
  // the extractor + the §23.4.4 NavigationInfo headlight when headlight is on).
  const auto &lights = pass.lights;
  const bool headlightOn = pass.layer.headlight;
  std::vector<EyeLight> eyeLights = buildEyeLights(lights, view, headlightOn);
  const int litLightCount = static_cast<int>(eyeLights.size());
  // §42 texture projectors (ADR-0061, projector.glsl): each joins the
  // light arrays as a positional (perspective) or directional (parallel)
  // light with no attenuation; uLightProjector names its projector slot,
  // whose matrices gate the volume and whose texture (units 13-15) filters
  // the light colour. Scope is a per-draw mask (uProjectorMask).
  const auto &projectors = pass.projectors;
  {
    const Mat4 invView = view.inverse();
    int slot = 0;
    for (std::size_t p = 0; p < projectors.size() && slot < kMaxProjectors &&
                            eyeLights.size() < static_cast<std::size_t>(kMaxLights);
         ++p) {
      const ex::ProjectorDesc &P = projectors[p];
      EyeLight e;
      if (P.type == ex::ProjectorDesc::Type::Perspective) {
        e.positional = true;
        e.posEye = view.transformPoint(P.worldLocation);
        e.radius = 1e30f;
      } else {
        e.dirEye = toEyeDir(view, P.worldDirection);
      }
      e.color = P.color;
      e.intensity = P.intensity;
      e.ambientIntensity = P.ambientIntensity;
      lightProjector[eyeLights.size()] = slot + 1;
      eyeLights.push_back(e);
      const Mat4 eyeToProjector = P.view * invView;
      std::copy(eyeToProjector.m.begin(), eyeToProjector.m.end(),
                projectorMatrix + slot * 16);
      std::copy(P.projection.m.begin(), P.projection.m.end(),
                projectorProjection + slot * 16);
      projectorRange[slot * 2] = P.nearDistance;
      projectorRange[slot * 2 + 1] = P.farDistance;
      projectorParallel[slot] = P.type == ex::ProjectorDesc::Type::Parallel ? 1 : 0;
      const GLuint tex = resolveTexRef(&P.texture, texCache, assetResolver,
                                       /*srgb=*/false, &movieState);
      projectorHasTex[slot] = tex ? 1 : 0;
      glActiveTexture(static_cast<GLenum>(GL_TEXTURE13 + slot));
      glBindTexture(GL_TEXTURE_2D, tex ? tex : whiteTex);
      projectorSlot[p] = slot++;
    }
    glActiveTexture(GL_TEXTURE0);
  }
  {
    const Mat4 invView = view.inverse();
    for (const ex::EnvironmentLightDesc &L : pass.environmentLights) {
      EnvGl e;
      std::optional<std::array<SFVec3f, 9>> c;
      if (L.hasDiffuseCoefficients()) {
        c = ex::irradianceCoefficients(L);
      } else if (const void *gen = L.diffuseTexture.generatedCube.node) {
        if (auto f = generatedIrradiance.find(gen); f != generatedIrradiance.end())
          c = f->second;
      } else if (const GLuint t = resolveCubeTex(L.diffuseTexture, texCache, assetResolver,
                                                 /*srgb=*/true)) {
        if (auto f = irradianceByTex.find(t); f != irradianceByTex.end()) {
          c = f->second;
        } else if ((c = ex::irradianceCoefficients(L))) {
          irradianceByTex[t] = *c;
        }
      }
      if (c)
        for (int k = 0; k < 9; ++k) {
          e.sh[k * 3] = (*c)[k].x;
          e.sh[k * 3 + 1] = (*c)[k].y;
          e.sh[k * 3 + 2] = (*c)[k].z;
        }
      // eye -> frame = frameToWorld^T * (view^-1 rotation), column-major. The
      // coefficients and each cube use the environment frame, except a
      // generated cube, which is drawn along the world axes (ADR-0108):
      // ex::irradianceDirection and ex::environmentDirection.
      auto eyeToFrame = [&](bool worldAxes, std::array<float, 9> &out) {
        const Mat4 frame = worldAxes ? Mat4::identity() : L.environmentToWorld;
        const auto &m = frame.m;
        const auto &iv = invView.m;
        for (int col = 0; col < 3; ++col)
          for (int row = 0; row < 3; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 3; ++k) sum += m[row * 4 + k] * iv[col * 4 + k];
            out[col * 3 + row] = sum;
          }
      };
      eyeToFrame(!L.hasDiffuseCoefficients() && L.diffuseTexture.generatedCube.node,
                 e.eyeToEnv);
      eyeToFrame(L.specularTexture.generatedCube.node != nullptr, e.eyeToEnvSpecular);
      const ex::TextureRef &spec = L.specularTexture;
      if (gMaxStages == 8) {
        if (const void *gen = spec.generatedCube.node) {
          if (gen != exclude)
            if (auto f = generatedCubes.find(gen); f != generatedCubes.end()) {
              e.specular = f->second.tex;
              e.specularLinear = f->second.srgb;
            }
        } else {
          e.specular = resolveCubeTex(spec, texCache, assetResolver, /*srgb=*/true);
          e.specularLinear = true;
        }
      }
      envGl.push_back(e);
    }
  }
  numLights = static_cast<int>(eyeLights.size());
  for (int i = 0; i < numLights && i < kMaxLights; ++i) {
    lightDir[i * 3 + 0] = eyeLights[i].dirEye.x;
    lightDir[i * 3 + 1] = eyeLights[i].dirEye.y;
    lightDir[i * 3 + 2] = eyeLights[i].dirEye.z;
    // §17.2.2.5: the diffuse and specular terms take colour x intensity,
    // the ambient term colour x ambientIntensity.
    const float rgb[3] = {eyeLights[i].color.r, eyeLights[i].color.g, eyeLights[i].color.b};
    for (int c = 0; c < 3; ++c) {
      lightCol[i * 3 + c] = rgb[c] * eyeLights[i].intensity;
      lightAmb[i * 3 + c] = rgb[c] * eyeLights[i].ambientIntensity;
    }
    lightType[i] = eyeLights[i].positional ? (eyeLights[i].spot ? 2 : 1) : 0;
    lightPos[i * 3 + 0] = eyeLights[i].posEye.x;
    lightPos[i * 3 + 1] = eyeLights[i].posEye.y;
    lightPos[i * 3 + 2] = eyeLights[i].posEye.z;
    lightAtt[i * 3 + 0] = eyeLights[i].attenuation.x;
    lightAtt[i * 3 + 1] = eyeLights[i].attenuation.y;
    lightAtt[i * 3 + 2] = eyeLights[i].attenuation.z;
    for (int col = 0; col < 3; ++col)
      for (int row = 0; row < 3; ++row)
        lightEyeToFalloff[9 * i + 3 * col + row] = eyeLights[i].eyeToFalloff.m[4 * col + row];
    lightRadius[i] = eyeLights[i].radius;
    lightCone[i * 2 + 0] = eyeLights[i].beamWidth;
    lightCone[i * 2 + 1] = eyeLights[i].cutOffAngle;
  }

  shadows.draw(viewParams, extractor, gpuMeshes, gpuSkins, litLightCount, projectorSlot, shadow);

  // §17.2.1.2 scope: authored lights fill the first light slots in
  // pass.lights order, and a light with global FALSE lights only the
  // descendants of its parent group (ex::lightApplies). The headlight and
  // projector slots follow; the headlight is not scoped and a projector
  // has its own mask.
  authoredLightSlots = litLightCount - (headlightOn ? 1 : 0);
}

// Helper: upload standard eye-space lights to a program (already bound).
void ViewLights::uploadLights(GLuint program, GLint locNum, GLint locDir,
                              GLint locCol, GLint locAmb) const {
  if (locNum >= 0) glUniform1i(locNum, numLights);
  if (numLights > 0) {
    if (locDir >= 0) glUniform3fv(locDir, numLights, lightDir);
    if (locCol >= 0) glUniform3fv(locCol, numLights, lightCol);
    if (locAmb >= 0) glUniform3fv(locAmb, numLights, lightAmb);
    glUniform1iv(glGetUniformLocation(program, "uLightType"), numLights, lightType);
    glUniform3fv(glGetUniformLocation(program, "uLightPosEye"), numLights, lightPos);
    glUniform3fv(glGetUniformLocation(program, "uLightAttenuation"), numLights, lightAtt);
    glUniform1fv(glGetUniformLocation(program, "uLightRadius"), numLights, lightRadius);
    glUniformMatrix3fv(glGetUniformLocation(program, "uLightEyeToFalloff"),
                       numLights, GL_FALSE, lightEyeToFalloff);
    glUniform2fv(glGetUniformLocation(program, "uLightCone"), numLights, lightCone);
  }
  // projector.glsl: every slot is written, so ordinary lights read 0.
  if (const GLint locProjector = glGetUniformLocation(program, "uLightProjector");
      locProjector >= 0) {
    glUniform1iv(locProjector, kMaxLights, lightProjector);
    glUniformMatrix4fv(glGetUniformLocation(program, "uProjectorMatrix"),
                       kMaxProjectors, GL_FALSE, projectorMatrix);
    glUniformMatrix4fv(glGetUniformLocation(program, "uProjectorProjection"),
                       kMaxProjectors, GL_FALSE, projectorProjection);
    glUniform2fv(glGetUniformLocation(program, "uProjectorRange"), kMaxProjectors,
                 projectorRange);
    glUniform1iv(glGetUniformLocation(program, "uProjectorParallel"),
                 kMaxProjectors, projectorParallel);
    glUniform1iv(glGetUniformLocation(program, "uProjectorHasTex"), kMaxProjectors,
                 projectorHasTex);
    for (int slot = 0; slot < kMaxProjectors; ++slot)
      glUniform1i(glGetUniformLocation(
                      program, ("uProjectorTex" + std::to_string(slot)).c_str()),
                  13 + slot);
  }
  shadow.upload(program);
}

bool ViewLights::lightSlotInScope(int slot, const ex::RenderItem &item) const {
  const auto &lights = pass.lights;
  return slot >= authoredLightSlots ||
         ex::lightApplies(lights[static_cast<std::size_t>(slot)], item);
}

// The lights (§17.2.1.2) and projectors (§42) that light this draw, as
// slot bit masks.
void ViewLights::uploadLightScope(GLuint program, const ex::RenderItem &item) const {
  const auto &projectors = pass.projectors;
  if (const GLint locLights = glGetUniformLocation(program, "uLightMask");
      locLights >= 0) {
    int lightMask = 0;
    for (int i = 0; i < numLights && i < kMaxLights; ++i)
      if (lightSlotInScope(i, item)) lightMask |= 1 << i;
    glUniform1i(locLights, lightMask);
  }
  const GLint loc = glGetUniformLocation(program, "uProjectorMask");
  if (loc < 0) return;
  int mask = 0;
  for (std::size_t p = 0; p < projectors.size(); ++p)
    if (projectorSlot[p] >= 0 && ex::projectorApplies(projectors[p], item))
      mask |= 1 << projectorSlot[p];
  glUniform1i(loc, mask);
}

int ViewLights::copyScopedLights(const ex::RenderItem &it, float (&scopedDir)[kMaxLights * 3],
                                float (&scopedCol)[kMaxLights * 3]) const {
  int scopedCount = 0;
  for (int i = 0; i < numLights && i < kMaxLights; ++i) {
    if (!lightSlotInScope(i, it)) continue;
    std::copy(lightDir + i * 3, lightDir + i * 3 + 3, scopedDir + scopedCount * 3);
    std::copy(lightCol + i * 3, lightCol + i * 3 + 3, scopedCol + scopedCount * 3);
    ++scopedCount;
  }
  return scopedCount;
}

// X3D 4.1 EnvironmentLight scope: the first kMaxEnvLights lights that
// apply to this draw (env.glsl).
void ViewLights::uploadEnvironment(GLuint program, const ex::RenderItem &item) const {
  const GLint locNum = glGetUniformLocation(program, "uNumEnv");
  if (locNum < 0) return;
  float sh[kMaxEnvLights * 27] = {0}, color[kMaxEnvLights * 3] = {0},
        ambient[kMaxEnvLights * 3] = {0}, rotation[kMaxEnvLights * 9] = {0},
        rotationSpecular[kMaxEnvLights * 9] = {0};
  int hasSpecular[kMaxEnvLights] = {0}, specularLinear[kMaxEnvLights] = {0};
  int n = 0;
  for (std::size_t i = 0; i < pass.environmentLights.size() && n < kMaxEnvLights; ++i) {
    const ex::EnvironmentLightDesc &L = pass.environmentLights[i];
    if (!ex::environmentLightApplies(L, item)) continue;
    const EnvGl &e = envGl[i];
    std::copy(e.sh.begin(), e.sh.end(), sh + n * 27);
    std::copy(e.eyeToEnv.begin(), e.eyeToEnv.end(), rotation + n * 9);
    std::copy(e.eyeToEnvSpecular.begin(), e.eyeToEnvSpecular.end(),
              rotationSpecular + n * 9);
    const float rgb[3] = {L.color.r, L.color.g, L.color.b};
    for (int k = 0; k < 3; ++k) {
      color[n * 3 + k] = rgb[k] * L.intensity;
      ambient[n * 3 + k] = rgb[k] * L.ambientIntensity;
    }
    hasSpecular[n] = e.specular ? 1 : 0;
    specularLinear[n] = e.specularLinear ? 1 : 0;
    if (gMaxStages == 8) {
      glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + kEnvSpecularUnit + n));
      glBindTexture(GL_TEXTURE_2D_ARRAY, e.specular);
    }
    ++n;
  }
  glActiveTexture(GL_TEXTURE0);
  glUniform1i(locNum, n);
  glUniform3fv(glGetUniformLocation(program, "uEnvSH"), kMaxEnvLights * 9, sh);
  glUniform3fv(glGetUniformLocation(program, "uEnvColor"), kMaxEnvLights, color);
  glUniform3fv(glGetUniformLocation(program, "uEnvAmbient"), kMaxEnvLights, ambient);
  glUniformMatrix3fv(glGetUniformLocation(program, "uEyeToEnv"), kMaxEnvLights, GL_FALSE,
                     rotation);
  glUniformMatrix3fv(glGetUniformLocation(program, "uEyeToEnvSpecular"), kMaxEnvLights,
                     GL_FALSE, rotationSpecular);
  glUniform1iv(glGetUniformLocation(program, "uEnvHasSpecular"), kMaxEnvLights,
               hasSpecular);
  glUniform1iv(glGetUniformLocation(program, "uEnvSpecularLinear"), kMaxEnvLights,
               specularLinear);
}

} // namespace poc::detail
