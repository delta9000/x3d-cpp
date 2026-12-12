#include "detail/FrameDetail.hpp"

#include "CameraFit.hpp"
#include "RenderPlacement.hpp"
#include "SplatProjection.hpp"

namespace poc::detail {

using x3d::runtime::Mat4;

SplatPass::SplatPass(const std::string &shaderDir) {
  // X3D 4.1 GaussianSplats: instanced screen quads (splat.vert / splat.frag)
  // fed with the SDK's sorted screen-space splats each frame.
  GLuint svs = compileShader(GL_VERTEX_SHADER, readTextFile(shaderDir + "/splat.vert"),
                             "splat.vert");
  GLuint sfs = compileShader(GL_FRAGMENT_SHADER, readTextFile(shaderDir + "/splat.frag"),
                             "splat.frag");
  splatProg = (svs && sfs) ? linkProgram(svs, sfs) : 0;
  if (svs) glDeleteShader(svs);
  if (sfs) glDeleteShader(sfs);
  const float corners[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
  glGenVertexArrays(1, &splatVao);
  glBindVertexArray(splatVao);
  glGenBuffers(1, &splatQuad);
  glBindBuffer(GL_ARRAY_BUFFER, splatQuad);
  glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glGenBuffers(1, &splatInstances);
  glBindBuffer(GL_ARRAY_BUFFER, splatInstances);
  for (GLuint a = 1; a <= 3; ++a) {
    glEnableVertexAttribArray(a);
    glVertexAttribPointer(a, 4, GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                          reinterpret_cast<const void *>((a - 1) * 4 * sizeof(float)));
    glVertexAttribDivisor(a, 1);
  }
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void SplatPass::draw(const View &viewParams,
                     const std::vector<const ex::RenderItem *> &splatItems) const {
  const auto &camera = viewParams.camera;
  const auto &region = viewParams.region;
  const Mat4 &view = camera.viewMatrix;
  // GaussianSplats last, back to front across all items: depth-tested,
  // no depth writes, alpha-blended (SplatProjection.hpp).
  if (!splatItems.empty() && splatProg) {
    // Splats project onto the pass's region (the layer viewport).
    setRegion(region);
    const Mat4 splatProj = ex::projection(camera, region.aspect);
    const auto splats =
        ex::projectSplats(splatItems, view, splatProj, region.width, region.height);
    std::vector<float> data;
    data.reserve(splats.size() * 12);
    for (const ex::ProjectedSplat &sp : splats)
      data.insert(data.end(), {sp.x, sp.y, sp.depth, sp.radius, sp.conicA, sp.conicB,
                               sp.conicC, sp.linearColor ? 1.0f : 0.0f, sp.color.r,
                               sp.color.g, sp.color.b, sp.color.a});
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisable(GL_CULL_FACE);
    for (int ci = 0; ci < static_cast<int>(ex::ClipPlaneList::kMaxClipPlanes); ++ci)
      glDisable(GL_CLIP_DISTANCE0 + ci);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glUseProgram(splatProg);
    glUniform2f(glGetUniformLocation(splatProg, "uViewport"),
                static_cast<float>(region.width), static_cast<float>(region.height));
    glBindBuffer(GL_ARRAY_BUFFER, splatInstances);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(float)),
                 data.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(splatVao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(splats.size()));
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUseProgram(0);
  }
}

void SplatPass::releaseBuffers() const {
  glDeleteVertexArrays(1, &splatVao);
  glDeleteBuffers(1, &splatQuad);
  glDeleteBuffers(1, &splatInstances);
}

} // namespace poc::detail
