#include "detail/FrameDetail.hpp"

#include "CameraFit.hpp"

#include <algorithm>
#include <cstdio>

namespace poc::detail {

namespace {

using x3d::runtime::Mat4;
using x3d::core::SFColor;

// Must match bg.frag kMaxBands; additional color bands are ignored.
inline constexpr int kMaxBgBands = 8;

} // namespace

Background::Background(const std::string &shaderDir) {
  // Background program (bg.vert/bg.frag)
  // Paints the bound background's gradient and panorama as a fullscreen
  // dome before scene geometry. No VBO — the
  // vertex shader synthesizes a covering triangle from gl_VertexID, so a bare
  // VAO is enough to issue the draw call.
  GLuint bvs = compileShader(GL_VERTEX_SHADER, readTextFile(shaderDir + "/bg.vert"), "bg.vert");
  GLuint bfs = compileShader(GL_FRAGMENT_SHADER, readTextFile(shaderDir + "/bg.frag"), "bg.frag");
  bgProg = (bvs && bfs) ? linkProgram(bvs, bfs) : 0;
  if (bvs) glDeleteShader(bvs);
  if (bfs) glDeleteShader(bfs);
  if (!bgProg) {
    std::fprintf(stderr, "[poc] Background shader unavailable; "
                         "flat first-skyColor clear only\n");
  }
  uBgOpacity = bgProg ? glGetUniformLocation(bgProg, "uOpacity") : -1;
  uBgInvView         = bgProg ? glGetUniformLocation(bgProg, "uInvView") : -1;
  uBgInvP0           = bgProg ? glGetUniformLocation(bgProg, "uInvP0") : -1;
  uBgInvP5           = bgProg ? glGetUniformLocation(bgProg, "uInvP5") : -1;
  uBgSkyColor        = bgProg ? glGetUniformLocation(bgProg, "uSkyColor") : -1;
  uBgSkyAngle        = bgProg ? glGetUniformLocation(bgProg, "uSkyAngle") : -1;
  uBgSkyColorCount   = bgProg ? glGetUniformLocation(bgProg, "uSkyColorCount") : -1;
  uBgSkyAngleCount   = bgProg ? glGetUniformLocation(bgProg, "uSkyAngleCount") : -1;
  uBgGroundColor      = bgProg ? glGetUniformLocation(bgProg, "uGroundColor") : -1;
  uBgGroundAngle      = bgProg ? glGetUniformLocation(bgProg, "uGroundAngle") : -1;
  uBgGroundColorCount = bgProg ? glGetUniformLocation(bgProg, "uGroundColorCount") : -1;
  uBgGroundAngleCount = bgProg ? glGetUniformLocation(bgProg, "uGroundAngleCount") : -1;
  uBgHasPanorama = bgProg ? glGetUniformLocation(bgProg, "uHasPanorama") : -1;
  if (bgProg) {
    const GLint units[kPanoramaFaces] = {0, 1, 2, 3, 4, 5};
    glUseProgram(bgProg);
    glUniform1iv(glGetUniformLocation(bgProg, "uPanorama"), kPanoramaFaces, units);
    glUseProgram(0);
  }
  glGenVertexArrays(1, &bgVao);
}

void Background::uploadTransparentTexture() {
  const unsigned char kTransparentPixel[4] = {0, 0, 0, 0};
  transparentTex = bgProg ? uploadGlTexture(kTransparentPixel, 1, 1, {}, false) : 0;
}

GLuint Background::resolvePanoramaFace(const ex::TextureRef &face, MaterialTextures &textures) {
  auto &texCache = textures.texCache;
  const auto &assetResolver = textures.assetResolver;
  using Src = ex::TextureRef::Source;
  if (face.source == Src::Inline)
    return resolveTexRef(&face, texCache, assetResolver);
  if (face.source != Src::Url || !face.resolvedPixels.ready()) return 0;
  const auto &pixels = face.resolvedPixels.pixels;
  if (!pixels->width || !pixels->height ||
      pixels->rgba.size() / 4 / pixels->width < pixels->height)
    return 0;
  auto &faces = panoramaTextures[pixels];
  const auto [it, inserted] = faces.try_emplace(
      samplerKey(face.extSampler, face.sampler.generateMipmaps), 0);
  if (inserted) {
    it->second = uploadGlTexture(pixels->rgba.data(), static_cast<int>(pixels->width),
                                 static_cast<int>(pixels->height), face.extSampler,
                                 face.sampler.generateMipmaps);
  }
  return it->second;
}

void Background::draw(const ex::BackgroundDesc &bg, const ex::CameraDesc &camera,
                      const ex::ViewportRegion &region, MaterialTextures &textures) {
  const Mat4 &view = camera.viewMatrix;
  if (bg.node) {
    const bool hasRamp = bg.skyColor.size() > 1 || !bg.groundColor.empty();
    std::array<GLuint, kPanoramaFaces> faces{};
    bool hasPanorama = false;
    if (bgProg) {
      // Order matches uPanorama in bg.frag.
      const ex::TextureRef *const refs[] = {
          &bg.front, &bg.back, &bg.right, &bg.left, &bg.top, &bg.bottom};
      glActiveTexture(GL_TEXTURE0);
      for (int i = 0; i < kPanoramaFaces; ++i) {
        faces[i] = resolvePanoramaFace(*refs[i], textures);
        hasPanorama = hasPanorama || faces[i] != 0;
      }
    }
    if (bgProg && (hasPanorama ||
                   (bg.transparency < 1.0f && (hasRamp || bg.transparency > 0.0f)))) {
      glDisable(GL_DEPTH_TEST);
      glEnable(GL_BLEND);
      // Panorama RGB is premultiplied. The second output carries the
      // fraction of the layer below that shows through the gradient and face.
      if (hasPanorama)
        glBlendFuncSeparate(GL_ONE, GL_SRC1_ALPHA, GL_ONE, GL_ZERO);
      else
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      glUseProgram(bgProg);
      glUniform1i(uBgHasPanorama, hasPanorama);
      for (int i = 0; i < kPanoramaFaces; ++i) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + i));
        glBindTexture(GL_TEXTURE_2D, faces[i] ? faces[i] : transparentTex);
      }
      const Mat4 eyeToBackground = bg.orientation.inverse() * view.inverse();
      const Mat4 proj = ex::projection(camera, region.aspect);
      glUniformMatrix4fv(uBgInvView, 1, GL_FALSE, eyeToBackground.m.data());
      glUniform1f(uBgInvP0, camera.ortho ? 0.0f : 1.0f / proj.m[0]);
      glUniform1f(uBgInvP5, camera.ortho ? 0.0f : 1.0f / proj.m[5]);
      glUniform1f(uBgOpacity, 1.0f - bg.transparency);
      auto uploadBand = [&](GLint locColor, GLint locAngle,
                            GLint locColorCount, GLint locAngleCount,
                            const std::vector<SFColor> &cols,
                            const std::vector<float> &angs) {
        float colBuf[kMaxBgBands * 3] = {0};
        float angBuf[kMaxBgBands - 1] = {0};
        const int cn = (std::min)(static_cast<int>(cols.size()), kMaxBgBands);
        const int an = (std::min)(static_cast<int>(angs.size()), kMaxBgBands - 1);
        for (int i = 0; i < cn; ++i) {
          colBuf[i * 3 + 0] = cols[i].r;
          colBuf[i * 3 + 1] = cols[i].g;
          colBuf[i * 3 + 2] = cols[i].b;
        }
        for (int i = 0; i < an; ++i) angBuf[i] = angs[i];
        glUniform3fv(locColor, kMaxBgBands, colBuf);
        glUniform1fv(locAngle, kMaxBgBands - 1, angBuf);
        glUniform1i(locColorCount, cn);
        glUniform1i(locAngleCount, an);
      };
      uploadBand(uBgSkyColor, uBgSkyAngle, uBgSkyColorCount,
                 uBgSkyAngleCount, bg.skyColor, bg.skyAngle);
      uploadBand(uBgGroundColor, uBgGroundAngle, uBgGroundColorCount,
                 uBgGroundAngleCount, bg.groundColor, bg.groundAngle);
      glBindVertexArray(bgVao);
      glDrawArrays(GL_TRIANGLES, 0, 3);
      glBindVertexArray(0);
      for (int i = 0; i < kPanoramaFaces; ++i) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + i));
        glBindTexture(GL_TEXTURE_2D, 0);
      }
      glActiveTexture(GL_TEXTURE0);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      glDisable(GL_BLEND);
      glEnable(GL_DEPTH_TEST);
    } else if (bg.transparency <= 0.0f) {
      const SFColor clear = bg.skyColor.empty() ? SFColor{0, 0, 0} : bg.skyColor.front();
      glClearColor(clear.r, clear.g, clear.b, 1.0f);
      glClear(GL_COLOR_BUFFER_BIT);
    }
  }
}

void Background::prune() {
  std::erase_if(panoramaTextures, [](const auto &entry) {
    if (!entry.first.expired()) return false;
    for (const auto &[sampler, texture] : entry.second) glDeleteTextures(1, &texture);
    return true;
  });
}

void Background::release() {
  if (bgProg) glDeleteProgram(bgProg);
  glDeleteVertexArrays(1, &bgVao);
  glDeleteTextures(1, &transparentTex);
  for (const auto &[pixels, textures] : panoramaTextures)
    for (const auto &[sampler, texture] : textures) glDeleteTextures(1, &texture);
}

} // namespace poc::detail
