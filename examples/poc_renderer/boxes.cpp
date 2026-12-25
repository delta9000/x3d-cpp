#include "detail/FrameDetail.hpp"

#include "CameraFit.hpp"
#include "../LayerRender.hpp"

#include <cstdio>

namespace poc::detail {

namespace render = x3d::examples;

BoxPass::BoxPass(const std::string &shaderDir) {
  const GLuint vs = compileShader(GL_VERTEX_SHADER, readTextFile(shaderDir + "/box.vert"), "box.vert");
  const GLuint fs = compileShader(GL_FRAGMENT_SHADER, readTextFile(shaderDir + "/box.frag"), "box.frag");
  prog = (vs && fs) ? linkProgram(vs, fs) : 0;
  if (vs) glDeleteShader(vs);
  if (fs) glDeleteShader(fs);
  if (!prog) {
    std::fprintf(stderr, "[poc] Box shader unavailable; bounding boxes are not drawn\n");
    return;
  }
  uModel = glGetUniformLocation(prog, "uModel");
  uView = glGetUniformLocation(prog, "uView");
  uProjection = glGetUniformLocation(prog, "uProjection");
  static_assert(sizeof(render::kBoxCorners) == 8 * 3 * sizeof(float));
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &corners);
  glGenBuffers(1, &edges);
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, corners);
  glBufferData(GL_ARRAY_BUFFER, sizeof(render::kBoxCorners), render::kBoxCorners.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, edges);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(render::kBoxEdges), render::kBoxEdges.data(), GL_STATIC_DRAW);
  glBindVertexArray(0);
}

void BoxPass::draw(const View &viewParams) const {
  const auto &boxes = viewParams.pass.boxes;
  if (!prog || boxes.empty()) return;
  for (int i = 0; i < static_cast<int>(ex::ClipPlaneList::kMaxClipPlanes); ++i)
    glDisable(GL_CLIP_DISTANCE0 + i);
  glUseProgram(prog);
  glUniformMatrix4fv(uView, 1, GL_FALSE, viewParams.camera.viewMatrix.m.data());
  glUniformMatrix4fv(uProjection, 1, GL_FALSE,
                     ex::projection(viewParams.camera, viewParams.region.aspect).m.data());
  glLineWidth(1.0f);
  glBindVertexArray(vao);
  for (const auto &box : boxes) {
    glUniformMatrix4fv(uModel, 1, GL_FALSE, box.m.data());
    glDrawElements(GL_LINES, static_cast<GLsizei>(render::kBoxEdges.size()), GL_UNSIGNED_INT, nullptr);
  }
  glBindVertexArray(0);
}

void BoxPass::release() {
  if (prog) glDeleteProgram(prog);
  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &corners);
  glDeleteBuffers(1, &edges);
}

} // namespace poc::detail
