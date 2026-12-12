#include "detail/FrameDetail.hpp"

#include "../LayerRender.hpp"

#include <algorithm>
#include <cmath>

namespace poc::detail {

namespace {

using x3d::runtime::Mat4;
using x3d::runtime::Aabb;
using namespace x3d::core;
using ex::lookAt;
using ex::perspective;

// Minimal vec3 helpers + a right-handed, Y-up, column-major lookAt (GL convention,
// camera looks down its -Z). Used to frame a scene that authors no Viewpoint —
// X3DExecutionContext::viewMatrix() returns identity in that case (eye at origin),
// so a large/offset model would sit mostly behind or far from the camera. A real
// browser "views all"; we do the same: place the eye back along a 3/4 direction at
// a distance that fits the scene's bounding sphere in the FOV, looking at its center.
SFVec3f v3sub(const SFVec3f &a, const SFVec3f &b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
SFVec3f v3add(const SFVec3f &a, const SFVec3f &b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
SFVec3f v3mul(const SFVec3f &a, float s) { return {a.x*s, a.y*s, a.z*s}; }
float v3dot(const SFVec3f &a, const SFVec3f &b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
SFVec3f v3norm(const SFVec3f &a) {
  float L = std::sqrt(v3dot(a, a));
  return L > 1e-9f ? v3mul(a, 1.0f/L) : SFVec3f{0,0,1};
}
// Orthographic projection over [-r,r]^2 and [zNear,zFar] (GL clip-z [-1,1]).
Mat4 orthographic(float r, float zNear, float zFar) {
  Mat4 m = Mat4::identity();
  m.m[0] = 1.0f / r;
  m.m[5] = 1.0f / r;
  m.m[10] = -2.0f / (zFar - zNear);
  m.m[14] = -(zFar + zNear) / (zFar - zNear);
  return m;
}

// §17.3.1 shadows (shadow.glsl): the world view-projection of each depth-map
// layer for one shadow-enabled light, framed on the scene's bounding sphere.
// A DirectionalLight gets one orthographic layer; a SpotLight one perspective
// layer over its cone (or the six cube faces when the cone is too wide for a
// single frustum); a PointLight six 92-degree faces (slight overlap, so every
// direction lands in one).
std::vector<Mat4> shadowLayers(const ex::LightDesc &L, const SFVec3f &center,
                               float radius) {
  const auto upFor = [](const SFVec3f &d) {
    return std::fabs(d.y) > 0.99f ? SFVec3f{1, 0, 0} : SFVec3f{0, 1, 0};
  };
  if (L.type == ex::LightDesc::Type::Directional) {
    const SFVec3f dir = v3norm(L.worldDirection);
    const SFVec3f eye = v3sub(center, v3mul(dir, 2.0f * radius));
    return {orthographic(radius, 0.5f * radius, 3.5f * radius) *
            lookAt(eye, center, upFor(dir))};
  }
  const SFVec3f at = L.worldLocation;
  const float zFar = std::sqrt(v3dot(v3sub(at, center), v3sub(at, center))) +
                     radius * 1.01f;
  const float zNear = (std::max)(zFar * 1e-3f, 1e-4f);
  if (L.type == ex::LightDesc::Type::Spot && L.cutOffAngle < 1.4f) {
    const SFVec3f dir = v3norm(L.worldDirection);
    return {perspective(2.0f * L.cutOffAngle + 0.02f, 1.0f, zNear, zFar) *
            lookAt(at, v3add(at, dir), upFor(dir))};
  }
  const Mat4 proj = perspective(92.0f * 3.14159265f / 180.0f, 1.0f, zNear, zFar);
  const SFVec3f axes[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0},
                           {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  std::vector<Mat4> out;
  for (const SFVec3f &a : axes) out.push_back(proj * lookAt(at, v3add(at, a), upFor(a)));
  return out;
}

} // namespace

void ShadowMaps::init(const std::string &shaderDir, GLuint phongProg, GLuint pbrProg) {
  // §17.3.1 shadows (shadow.glsl): the light depth pass reuses unlit.vert
  // (skinning, model/view/projection) with a depth-only fragment stage. The
  // depth array texture grows on demand. The lit programs sample it on unit 5,
  // set once so the sampler never aliases unit 0's sampler2D.
  {
    GLuint svs = compileShader(GL_VERTEX_SHADER, readTextFile(shaderDir + "/unlit.vert"),
                               "unlit.vert(shadow)");
    GLuint sfs = compileShader(GL_FRAGMENT_SHADER,
                               readTextFile(shaderDir + "/shadow_depth.frag"),
                               "shadow_depth.frag");
    shadowProg = (svs && sfs) ? linkProgram(svs, sfs) : 0;
    if (svs) glDeleteShader(svs);
    if (sfs) glDeleteShader(sfs);
  }
  for (GLuint p : {phongProg, pbrProg}) {
    const GLint loc = p ? glGetUniformLocation(p, "uShadowMaps") : -1;
    if (loc < 0) continue;
    glUseProgram(p);
    glUniform1i(loc, 5);
  }
}

void ShadowMaps::draw(const View &viewParams, ex::SceneExtractor &extractor,
                      const GpuMeshes &gpuMeshes, const GpuSkins &gpuSkins,
                      int litLightCount, const std::vector<int> &projectorSlot,
                      ShadowUniforms &uniforms) {
  const auto &[pass, camera, region, w, h, exclude, fixedRegion] = viewParams;
  const Mat4 &view = camera.viewMatrix;
  const auto &lights = pass.lights;
  const auto &projectors = pass.projectors;
  const bool headlightOn = pass.layer.headlight;
  auto &[shadowBase, shadowCount, shadowIntensity, shadowMatrices] = uniforms;

  // §17.3.1 shadows: render each shadow-enabled scene light's and
  // projector's depth layers (shadowLayers) before the scene pass. Shapes with castShadow
  // TRUE occlude, as in the CPU host; the headlight casts none.
  std::fill(std::begin(shadowBase), std::end(shadowBase), -1);
  std::fill(std::begin(shadowCount), std::end(shadowCount), 0);
  std::fill(std::begin(shadowIntensity), std::end(shadowIntensity), 0.0f);
  const auto shadowing = [](const auto &l) { return l.shadows; };
  const bool castsShadows =
      shadowProg && (std::any_of(lights.begin(), lights.end(), shadowing) ||
                     std::any_of(projectors.begin(), projectors.end(), shadowing));
  const Aabb shadowBounds = castsShadows ? x3d::examples::layerBounds(extractor, pass) : Aabb{};
  if (!shadowBounds.empty) {
    const SFVec3f c{(shadowBounds.min.x + shadowBounds.max.x) * 0.5f,
                    (shadowBounds.min.y + shadowBounds.max.y) * 0.5f,
                    (shadowBounds.min.z + shadowBounds.max.z) * 0.5f};
    const SFVec3f sz = shadowBounds.size();
    const float radius =
        (std::max)(0.5f * std::sqrt(v3dot(sz, sz)), 1e-3f) * 1.01f;
    const int sceneLights = litLightCount - (headlightOn ? 1 : 0);
    std::vector<Mat4> layers;
    for (int i = 0; i < sceneLights && i < static_cast<int>(lights.size()); ++i) {
      if (!lights[i].shadows) continue;
      std::vector<Mat4> mine = shadowLayers(lights[i], c, radius);
      if (layers.size() + mine.size() > kMaxShadowLayers) break;
      shadowBase[i] = static_cast<int>(layers.size());
      shadowCount[i] = static_cast<int>(mine.size());
      shadowIntensity[i] = std::clamp(lights[i].shadowIntensity, 0.0f, 1.0f);
      layers.insert(layers.end(), mine.begin(), mine.end());
    }
    // Projector shadows (§42.3.1 shadows/shadowIntensity) apply as a
    // light's: one layer through the projector's own projection, with a
    // depth range fitted to the scene bounds (occluders anywhere between
    // a fragment and the projector count, as in the CPU host).
    for (std::size_t p = 0; p < projectors.size(); ++p) {
      const ex::ProjectorDesc &P = projectors[p];
      if (!P.shadows || projectorSlot[p] < 0 || layers.size() >= kMaxShadowLayers) continue;
      const int i = litLightCount + projectorSlot[p];
      const float d = v3dot(v3sub(c, P.worldLocation), v3norm(P.worldDirection));
      Mat4 depth = P.projection;
      if (P.type == ex::ProjectorDesc::Type::Perspective) {
        const float zFar = std::sqrt(v3dot(v3sub(P.worldLocation, c),
                                           v3sub(P.worldLocation, c))) + radius;
        const float zNear = (std::max)(zFar * 1e-3f, 1e-4f);
        depth.m[10] = -(zFar + zNear) / (zFar - zNear);
        depth.m[14] = -2.0f * zFar * zNear / (zFar - zNear);
      } else {
        const float zNear = d - radius, zFar = d + radius;
        depth.m[10] = -2.0f / (zFar - zNear);
        depth.m[14] = -(zFar + zNear) / (zFar - zNear);
      }
      shadowBase[i] = static_cast<int>(layers.size());
      shadowCount[i] = 1;
      shadowIntensity[i] = std::clamp(P.shadowIntensity, 0.0f, 1.0f);
      layers.push_back(depth * P.view);
    }
    if (!layers.empty()) {
      const int n = static_cast<int>(layers.size());
      if (n > shadowLayersAllocated) {
        if (shadowTex) glDeleteTextures(1, &shadowTex);
        glGenTextures(1, &shadowTex);
        glBindTexture(GL_TEXTURE_2D_ARRAY, shadowTex);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, kShadowSize,
                     kShadowSize, n, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE,
                        GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        shadowLayersAllocated = n;
      }
      if (!shadowFbo) glGenFramebuffers(1, &shadowFbo);
      GLint previousFbo = 0;
      glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
      glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
      glDrawBuffer(GL_NONE);
      glReadBuffer(GL_NONE);
      setRegion({0, 0, kShadowSize, kShadowSize});
      glUseProgram(shadowProg);
      glEnable(GL_DEPTH_TEST);
      glDepthMask(GL_TRUE);
      glDisable(GL_BLEND);
      glDisable(GL_CULL_FACE);
      glEnable(GL_POLYGON_OFFSET_FILL);
      glPolygonOffset(2.0f, 4.0f);
      for (int ci = 0; ci < static_cast<int>(ex::ClipPlaneList::kMaxClipPlanes); ++ci)
        glDisable(GL_CLIP_DISTANCE0 + ci);
      glUniform1i(glGetUniformLocation(shadowProg, "uNumClipPlanes"), 0);
      glUniform1i(glGetUniformLocation(shadowProg, "uInfluences"), 6);
      glUniform1i(glGetUniformLocation(shadowProg, "uPalette"), 7);
      glUniform1i(glGetUniformLocation(shadowProg, "uTexture"), 0);
      const GLint locModel = glGetUniformLocation(shadowProg, "uModel");
      const GLint locView = glGetUniformLocation(shadowProg, "uView");
      const GLint locProj = glGetUniformLocation(shadowProg, "uProjection");
      const GLint locSkin = glGetUniformLocation(shadowProg, "uSkinEnabled");
      const Mat4 identity = Mat4::identity();
      const Mat4 invView = view.inverse();
      for (int layer = 0; layer < n; ++layer) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowTex, 0,
                                  layer);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUniformMatrix4fv(locView, 1, GL_FALSE, identity.m.data());
        glUniformMatrix4fv(locProj, 1, GL_FALSE, layers[layer].m.data());
        const Mat4 eyeToLight = layers[layer] * invView;
        shadowMatrices.insert(shadowMatrices.end(), eyeToLight.m.begin(),
                              eyeToLight.m.end());
        for (ex::RenderItemId id : pass.items) {
          const ex::RenderItem &item = extractor.item(id);
          if (!item.castShadow || usesGeneratedCube(item, exclude)) continue;
          auto mit = gpuMeshes.find(item.geometry);
          if (mit == gpuMeshes.end()) continue;
          auto sit = gpuSkins.find(id);
          const GpuMesh &mesh = sit == gpuSkins.end() ? mit->second : sit->second.mesh;
          if (mesh.topology != ex::Topology::Triangles) continue;
          const bool skinned = sit != gpuSkins.end() && !sit->second.cpuFallback;
          if (locSkin >= 0) glUniform1i(locSkin, skinned ? 1 : 0);
          if (skinned) {
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_BUFFER, sit->second.influences);
            glActiveTexture(GL_TEXTURE7);
            glBindTexture(GL_TEXTURE_BUFFER, sit->second.palette);
            glActiveTexture(GL_TEXTURE0);
          }
          glUniformMatrix4fv(locModel, 1, GL_FALSE, item.worldTransform.m.data());
          glBindVertexArray(mesh.vao);
          glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
        }
      }
      glDisable(GL_POLYGON_OFFSET_FILL);
      glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFbo));
      setRegion(region);
      glUseProgram(0);
      glActiveTexture(GL_TEXTURE5);
      glBindTexture(GL_TEXTURE_2D_ARRAY, shadowTex);
      glActiveTexture(GL_TEXTURE0);
    }
  }
}

void ShadowUniforms::upload(GLuint program) const {
  // shadow.glsl: every slot is written, so unused ones read base -1.
  const GLint locBase = glGetUniformLocation(program, "uLightShadowBase");
  if (locBase < 0) return;
  glUniform1iv(locBase, kMaxLights, shadowBase);
  glUniform1iv(glGetUniformLocation(program, "uLightShadowCount"), kMaxLights, shadowCount);
  glUniform1fv(glGetUniformLocation(program, "uLightShadowIntensity"), kMaxLights,
               shadowIntensity);
  if (!shadowMatrices.empty())
    glUniformMatrix4fv(glGetUniformLocation(program, "uShadowMatrix"),
                       static_cast<GLsizei>(shadowMatrices.size() / 16), GL_FALSE,
                       shadowMatrices.data());
}

} // namespace poc::detail
