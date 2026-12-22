#include "input.hpp"
#include <GLFW/glfw3.h>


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
  if (int navCode = glfwToX3DNavKey(key)) self->ctx_.keys().setKey(navCode, down);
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
  int width = 0, height = 0;
  glfwGetWindowSize(win_, &width, &height);
  if (captureMouse_ || !glfwGetWindowAttrib(win_, GLFW_HOVERED)) {
    ctx_.setPointerPresent(false);
    return;
  }

  double cx = 0, cy = 0;
  glfwGetCursorPos(win_, &cx, &cy);
  x3d::examples::feedLayerPointer(ctx_, passes, cx, cy, width, height,
                                  framebufferWidth, framebufferHeight);
}
