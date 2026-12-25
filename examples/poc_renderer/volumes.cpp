#include "detail/FrameDetail.hpp"

#include "../LayerRender.hpp"
#include "VolumeTrace.hpp"

#include <algorithm>
#include <cstdio>

namespace poc::detail {

using x3d::runtime::Mat4;

VolumePass::VolumePass(const std::string &shaderDir) {
  // §41 volume rendering: a full-viewport ray march per volume (volume.frag),
  // stopped at the scene depth copied into volumeDepthTex.
  GLuint vvs = compileShader(GL_VERTEX_SHADER, readTextFile(shaderDir + "/volume.vert"),
                             "volume.vert");
  GLuint vfs = compileShader(GL_FRAGMENT_SHADER, readTextFile(shaderDir + "/volume.frag"),
                             "volume.frag");
  volumeProg = (vvs && vfs) ? linkProgram(vvs, vfs) : 0;
  if (vvs) glDeleteShader(vvs);
  if (vfs) glDeleteShader(vfs);
  glGenVertexArrays(1, &volumeVao);
  glGenTextures(1, &volumeDepthTex);
  glBindTexture(GL_TEXTURE_2D, volumeDepthTex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glBindTexture(GL_TEXTURE_2D, 0);
}

VolumePass::GpuVolume *VolumePass::gpuVolumeFor(const std::shared_ptr<const ex::VolumeDesc> &desc) {
  auto found = gpuVolumes.find(desc.get());
  if (found != gpuVolumes.end()) return &found->second;
  const ex::PreparedVolume prep = ex::prepareVolume(*desc);
  if (!prep.ready()) return nullptr; // still loading: retry next frame
  GpuVolume g;
  g.desc = desc;
  g.flat = x3d::poc::flattenVolume(*desc);
  for (auto &style : g.flat.entries)
    if (!prep.vectorTexture(style.tex[0])) style.tex[0] = -1;
  if (desc->gradients < x3d::poc::VolumeGl::kMaxTextures && prep.vectorTexture(desc->gradients))
    g.gradients = desc->gradients;
  if (g.flat.truncated)
    std::fprintf(stderr, "[poc] volume exceeds the GL style/texture limits; extra styles dropped\n");
  g.voxelComponents = prep.texture(desc->voxels)->components;
  for (std::size_t i = 0; i < prep.textures.size() &&
                          i < static_cast<std::size_t>(x3d::poc::VolumeGl::kMaxTextures); ++i) {
    const ex::Volume3D *v = prep.texture(static_cast<int>(i));
    GLuint tex = 0;
    std::array<int, 3> size{0, 0, 0};
    if (v) {
      glGenTextures(1, &tex);
      glBindTexture(GL_TEXTURE_3D, tex);
      glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, static_cast<GLsizei>(v->width),
                   static_cast<GLsizei>(v->height), static_cast<GLsizei>(v->depth), 0, GL_RGBA,
                   GL_UNSIGNED_BYTE, v->rgba.data());
      glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
        glTexParameteri(GL_TEXTURE_3D, w, GL_CLAMP_TO_EDGE);
      size = {static_cast<int>(v->width), static_cast<int>(v->height), static_cast<int>(v->depth)};
    }
    g.textures.push_back(tex);
    g.sizes.push_back(size);
  }
  glBindTexture(GL_TEXTURE_3D, 0);
  return &gpuVolumes.emplace(desc.get(), std::move(g)).first->second;
}

void VolumePass::prune() {
  for (auto it = gpuVolumes.begin(); it != gpuVolumes.end();) {
    if (it->second.desc.use_count() == 1) {
      for (GLuint t : it->second.textures)
        if (t) glDeleteTextures(1, &t);
      it = gpuVolumes.erase(it);
    } else {
      ++it;
    }
  }
}

void VolumePass::draw(const View &viewParams, const std::vector<ex::LocalFogDesc> &localFogs,
                      VolumeItems &volumeItems) {
  const auto &pass = viewParams.pass;
  const auto &camera = viewParams.camera;
  const auto &region = viewParams.region;
  const int w = viewParams.w, h = viewParams.h;
  const Mat4 &view = camera.viewMatrix;
  // §41 volumes, back to front: each ray stops at the depth of the
  // geometry drawn so far (copied once into volumeDepthTex) and blends
  // over the frame without writing depth.
  if (!volumeItems.empty() && volumeProg) {
    std::stable_sort(volumeItems.begin(), volumeItems.end(),
                     [](const auto &a, const auto &b) { return a.first < b.first; });
    setRegion(region);
    glActiveTexture(GL_TEXTURE0 + x3d::poc::VolumeGl::kMaxTextures);
    glBindTexture(GL_TEXTURE_2D, volumeDepthTex);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, 0, 0, w, h, 0);
    const Mat4 volumeProj = ex::projection(camera, region.aspect);
    const Mat4 invViewProj = (volumeProj * view).inverse();
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    for (int ci = 0; ci < static_cast<int>(ex::ClipPlaneList::kMaxClipPlanes); ++ci)
      glDisable(GL_CLIP_DISTANCE0 + ci);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glUseProgram(volumeProg);
    const GLuint vp = volumeProg;
    auto loc = [vp](const char *name) { return glGetUniformLocation(vp, name); };
    glUniform1i(loc("uSceneDepth"), x3d::poc::VolumeGl::kMaxTextures);
    glUniform4f(loc("uViewport"), static_cast<float>(region.x), static_cast<float>(region.y),
                static_cast<float>(region.width), static_cast<float>(region.height));
    glUniformMatrix4fv(loc("uInvViewProj"), 1, GL_FALSE, invViewProj.m.data());
    glUniform1f(loc("uStepScale"), 1.0f);
    // Lights (world frame; the shader moves them into the volume's
    // frame): for each volume, the lights in its scope (§17.2.1.2) and
    // the headlight.
    auto uploadVolumeLights = [&](const ex::RenderItem &item) {
      std::vector<ex::LightDesc> lights;
      for (const ex::LightDesc &L : pass.lights)
        if (ex::lightApplies(L, item)) lights.push_back(L);
      if (pass.layer.headlight) {
        ex::LightDesc head;
        head.worldDirection = view.inverse().transformDirection({0, 0, -1});
        lights.push_back(head);
      }
      if (lights.size() > 8) lights.resize(8);
      glUniform1i(loc("uNumLights"), static_cast<int>(lights.size()));
      for (std::size_t i = 0; i < lights.size(); ++i) {
        const ex::LightDesc &L = lights[i];
        const std::string k = "[" + std::to_string(i) + "]";
        glUniform1i(loc(("uLType" + k).c_str()),
                    L.type == ex::LightDesc::Type::Directional ? 0
                    : L.type == ex::LightDesc::Type::Point     ? 1
                                                               : 2);
        glUniform3f(loc(("uLColor" + k).c_str()), L.color.r, L.color.g, L.color.b);
        glUniform2f(loc(("uLIntensity" + k).c_str()), L.intensity, L.ambientIntensity);
        glUniform3f(loc(("uLDir" + k).c_str()), L.worldDirection.x, L.worldDirection.y,
                    L.worldDirection.z);
        glUniform3f(loc(("uLPos" + k).c_str()), L.worldLocation.x, L.worldLocation.y,
                    L.worldLocation.z);
        glUniform3f(loc(("uLAtten" + k).c_str()), L.attenuation.x, L.attenuation.y,
                    L.attenuation.z);
        glUniform3f(loc(("uLCone" + k).c_str()), L.radius, L.beamWidth, L.cutOffAngle);
      }
    };
    const x3d::core::SFVec3f eye = view.inverse().transformPoint({0, 0, 0});
    glUniform3f(loc("uEye"), eye.x, eye.y, eye.z);
    auto uploadVolumeFog = [&](const ex::RenderItem &item) {
      const ex::FogDesc fog = ex::fogOfItem(item, pass.layer.fog, localFogs);
      glUniform4f(loc("uFog"), fog.color.r, fog.color.g, fog.color.b, fog.visibilityRange);
      glUniform1i(loc("uFogExponential"), fog.fogType == ex::FogDesc::Type::Exponential ? 1 : 0);
      const auto &m = fog.worldToFogDistance.m;
      const float linear[] = {m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10]};
      glUniformMatrix3fv(loc("uWorldToFog"), 1, GL_FALSE, linear);
    };
    for (int t = 0; t < x3d::poc::VolumeGl::kMaxTextures; ++t)
      glUniform1i(loc(("uTex" + std::to_string(t)).c_str()), t);
    glBindVertexArray(volumeVao);
    for (const auto &[eyeZ, it] : volumeItems) {
      (void)eyeZ;
      GpuVolume *g = gpuVolumeFor(it->volume);
      if (!g) continue;
      const auto invWorld = it->worldTransform.tryInverse();
      if (!invWorld) continue;
      uploadVolumeLights(*it);
      uploadVolumeFog(*it);
      const ex::VolumeDesc &d = *g->desc;
      const x3d::poc::VolumeGl &f = g->flat;
      for (int t = 0; t < x3d::poc::VolumeGl::kMaxTextures; ++t) {
        glActiveTexture(GL_TEXTURE0 + t);
        glBindTexture(GL_TEXTURE_3D,
                      t < static_cast<int>(g->textures.size()) ? g->textures[t] : 0);
        const std::array<int, 3> size =
            t < static_cast<int>(g->sizes.size()) ? g->sizes[t] : std::array<int, 3>{0, 0, 0};
        glUniform3i(loc(("uTexSize[" + std::to_string(t) + "]").c_str()), size[0], size[1],
                    size[2]);
      }
      glUniformMatrix4fv(loc("uWorld"), 1, GL_FALSE, it->worldTransform.m.data());
      glUniformMatrix4fv(loc("uInvWorld"), 1, GL_FALSE, invWorld->m.data());
      glUniform1i(loc("uKind"), static_cast<int>(d.kind));
      glUniform3f(loc("uDims"), d.dimensions.x, d.dimensions.y, d.dimensions.z);
      glUniform1i(loc("uVoxels"), d.voxels);
      glUniform1i(loc("uVoxComponents"), static_cast<int>(g->voxelComponents));
      glUniform1i(loc("uGradients"), g->gradients);
      glUniform1i(loc("uSegIds"),
                  d.segmentIdentifiers < x3d::poc::VolumeGl::kMaxTextures ? d.segmentIdentifiers : -1);
      for (std::size_t e = 0; e < f.entries.size(); ++e) {
        const auto &en = f.entries[e];
        const std::string k = "[" + std::to_string(e) + "]";
        glUniform1i(loc(("uSKind" + k).c_str()), en.kind);
        glUniform4fv(loc(("uSP0" + k).c_str()), 1, en.p0.data());
        glUniform4fv(loc(("uSP1" + k).c_str()), 1, en.p1.data());
        glUniform4fv(loc(("uSP2" + k).c_str()), 1, en.p2.data());
        glUniform4fv(loc(("uSP3" + k).c_str()), 1, en.p3.data());
        glUniform4iv(loc(("uST" + k).c_str()), 1, en.tex.data());
        glUniform4iv(loc(("uSR" + k).c_str()), 1, en.range.data());
      }
      glUniform1i(loc("uNumChains"), static_cast<int>(f.chains.size()));
      for (std::size_t c = 0; c < f.chains.size(); ++c) {
        const std::string k = "[" + std::to_string(c) + "]";
        glUniform1i(loc(("uChainStart" + k).c_str()), f.chains[c][0]);
        glUniform1i(loc(("uChainCount" + k).c_str()), f.chains[c][1]);
      }
      glUniform1iv(loc("uSegEnabled"), x3d::poc::VolumeGl::kMaxChains, f.segmentEnabled.data());
      glUniform1i(loc("uNumIso"), static_cast<int>(f.iso.size()));
      if (!f.iso.empty()) {
        glUniform1fv(loc("uIso"), static_cast<GLsizei>(f.iso.size()), f.iso.data());
        glUniform1iv(loc("uIsoChain"), static_cast<GLsizei>(f.isoChain.size()), f.isoChain.data());
      }
      glUniform1f(loc("uSurfaceTolerance"), d.surfaceTolerance);
      glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    for (int t = 0; t <= x3d::poc::VolumeGl::kMaxTextures; ++t) {
      glActiveTexture(GL_TEXTURE0 + t);
      glBindTexture(GL_TEXTURE_3D, 0);
      glBindTexture(GL_TEXTURE_2D, 0);
    }
    glActiveTexture(GL_TEXTURE0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glUseProgram(0);
  }
}

void VolumePass::releaseTexturesAndVao() {
  for (auto &[key, g] : gpuVolumes)
    for (GLuint t : g.textures)
      if (t) glDeleteTextures(1, &t);
  if (volumeDepthTex) glDeleteTextures(1, &volumeDepthTex);
  if (volumeVao) glDeleteVertexArrays(1, &volumeVao);
}

} // namespace poc::detail
