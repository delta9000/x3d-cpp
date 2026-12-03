// GLFW navigation key mappings.
#include "../input.hpp"
#include "NavigationSystem.hpp"
#include <GLFW/glfw3.h>
#include <iostream>

static int failures = 0;
static void check(bool c, const char *what) {
  if (!c) { std::cerr << "FAIL: " << what << "\n"; ++failures; }
  else    { std::cout << "ok: " << what << "\n"; }
}

int main() {
  // Keycode map.
  check(glfwToX3DNavKey(GLFW_KEY_W) == x3d::runtime::NavigationSystem::kKeyForward, "W → forward");
  check(glfwToX3DNavKey(GLFW_KEY_S) == x3d::runtime::NavigationSystem::kKeyBack, "S → back");
  check(glfwToX3DNavKey(GLFW_KEY_A) == x3d::runtime::NavigationSystem::kKeyLeft, "A → left");
  check(glfwToX3DNavKey(GLFW_KEY_D) == x3d::runtime::NavigationSystem::kKeyRight, "D → right");
  check(glfwToX3DNavKey(GLFW_KEY_UP) == x3d::runtime::NavigationSystem::kKeyForward, "UP → forward");
  check(glfwToX3DNavKey(GLFW_KEY_SPACE) == 0, "non-nav key → 0");

  return failures ? 1 : 0;
}
