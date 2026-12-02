#include "input.hpp"
#include "NavigationSystem.hpp"
#include <GLFW/glfw3.h>
#include <array>
#include <cmath>

using namespace x3d::core;

int glfwToX3DNavKey(int glfwKey) {
  using NS = x3d::runtime::NavigationSystem;
  switch (glfwKey) {
    case GLFW_KEY_W: case GLFW_KEY_UP:    return NS::kKeyForward;
    case GLFW_KEY_S: case GLFW_KEY_DOWN:  return NS::kKeyBack;
    case GLFW_KEY_A: case GLFW_KEY_LEFT:  return NS::kKeyLeft;
    case GLFW_KEY_D: case GLFW_KEY_RIGHT: return NS::kKeyRight;
    default: return 0;
  }
}

x3d::runtime::Ray pocUnproject(double cx, double cy, int w, int h,
                               const x3d::runtime::Mat4 &view,
                               const x3d::runtime::Mat4 &proj) {
  using x3d::runtime::Mat4;
  // Pixel → NDC. glfw cursor origin is top-left, +y down; NDC +y is up.
  const float ndcX = 2.0f * static_cast<float>(cx) / static_cast<float>(w) - 1.0f;
  const float ndcY = 1.0f - 2.0f * static_cast<float>(cy) / static_cast<float>(h);
  const Mat4 invVP = (proj * view).inverse();

  // Homogeneous transform with perspective divide (Mat4::transformPoint assumes
  // w==1, which is wrong through an inverse projection — do the w-divide here).
  auto unprojClip = [&](float z) -> SFVec3f {
    const float x = ndcX, y = ndcY, w4 = 1.0f;
    const auto &m = invVP.m;
    float ox = m[0]*x + m[4]*y + m[8]*z  + m[12]*w4;
    float oy = m[1]*x + m[5]*y + m[9]*z  + m[13]*w4;
    float oz = m[2]*x + m[6]*y + m[10]*z + m[14]*w4;
    float ow = m[3]*x + m[7]*y + m[11]*z + m[15]*w4;
    if (std::fabs(ow) < 1e-20f) ow = 1.0f;
    return SFVec3f{ox / ow, oy / ow, oz / ow};
  };

  SFVec3f nearP = unprojClip(-1.0f); // near plane
  SFVec3f farP  = unprojClip(1.0f);  // far plane
  SFVec3f dir{farP.x - nearP.x, farP.y - nearP.y, farP.z - nearP.z};
  float len = std::sqrt(dir.x*dir.x + dir.y*dir.y + dir.z*dir.z);
  if (len > 1e-20f) { dir.x /= len; dir.y /= len; dir.z /= len; }
  return x3d::runtime::Ray{nearP, dir};
}

// InputBridge

InputBridge::InputBridge(x3d::runtime::X3DExecutionContext &ctx, GLFWwindow *win,
                         std::shared_ptr<x3d::runtime::NavigationSystem> nav)
    : ctx_(ctx), win_(win), nav_(std::move(nav)) {
  glfwSetWindowUserPointer(win, this);
  glfwSetKeyCallback(win, &InputBridge::onKey);
  glfwSetMouseButtonCallback(win, &InputBridge::onMouseButton);
}

void InputBridge::onKey(GLFWwindow *win, int key, int, int action, int) {
  auto *self = static_cast<InputBridge *>(glfwGetWindowUserPointer(win));
  if (!self) return;
  const bool down = (action != GLFW_RELEASE); // PRESS or REPEAT ⇒ held
  // UI overlay owns the keyboard: swallow presses (mode-cycle + nav keys), but
  // never a release — a key held before the overlay grabbed focus must still lift.
  if (self->captureKeyboard_ && down) return;
  // Dev mode-cycle key: TAB cycles Examine→Fly→Lookat.
  if (key == GLFW_KEY_TAB && action == GLFW_PRESS && self->nav_) {
    using M = x3d::runtime::NavigationSystem::Mode;
    static const M order[] = {M::Examine, M::Fly, M::Lookat};
    self->modeIndex_ = (self->modeIndex_ + 1) % 3;
    self->nav_->setForcedMode(order[self->modeIndex_]);
    return;
  }
  if (int navCode = glfwToX3DNavKey(key)) self->ctx_.setKey(navCode, down);
}

void InputBridge::onMouseButton(GLFWwindow *win, int button, int action, int) {
  auto *self = static_cast<InputBridge *>(glfwGetWindowUserPointer(win));
  if (!self) return;
  if (button != GLFW_MOUSE_BUTTON_LEFT) return;
  // UI overlay owns the cursor: swallow the press (don't activate the scene
  // pointing device), but always forward the release so it can't latch.
  if (self->captureMouse_ && action == GLFW_PRESS) return;
  self->ctx_.setPointerButton(action == GLFW_PRESS);
}

void InputBridge::feedPointerRays(std::span<const x3d::examples::LayerPass> passes,
                                  int framebufferWidth, int framebufferHeight) {
  namespace render = x3d::examples;
  int width = 0, height = 0;
  glfwGetWindowSize(win_, &width, &height);
  if (captureMouse_ || width <= 0 || height <= 0 ||
      !glfwGetWindowAttrib(win_, GLFW_HOVERED)) {
    ctx_.setPointerPresent(false);
    return;
  }

  double cx = 0, cy = 0;
  glfwGetCursorPos(win_, &cx, &cy);
  float screenX = static_cast<float>(cx / width);
  float screenY = static_cast<float>(1.0 - cy / height);
  const float x = screenX * framebufferWidth;
  const float y = screenY * framebufferHeight;
  std::vector<x3d::runtime::PointerState::LayerRay> rays;
  for (const auto &pass : passes) {
    const auto &region = pass.region;
    const bool underPointer = render::contains(region, x, y);
    if (!underPointer && !pass.layer.active) continue;
    const double localX = x - region.x;
    const double localY = y - region.y;
    const auto &camera = pass.layer.camera;
    const auto ray = pocUnproject(localX, region.height - localY, region.width, region.height,
                                  camera.viewMatrix, render::projection(camera, region.aspect));
    if (pass.layer.active) {
      screenX = static_cast<float>(localX / region.width);
      screenY = static_cast<float>(localY / region.height);
      ctx_.setPointer(ray);
    }
    if (underPointer) rays.push_back({pass.layer.node, ray});
  }
  // The runtime filters non-pickable layers. An empty list would fall back to
  // a single ray across all layers, so mark the pointer absent outside them.
  ctx_.setPointerPresent(!rays.empty());
  ctx_.setPointerLayerRays(std::move(rays));
  ctx_.setPointerScreen(screenX, screenY);
}
