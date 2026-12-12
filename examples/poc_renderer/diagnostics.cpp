#include "detail/FrameDetail.hpp"

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "input.hpp"

namespace poc::detail {

void Diagnostics::init(GLFWwindow *win) {
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::StyleColorsDark();
  ImGui_ImplGlfw_InitForOpenGL(win, true);
  ImGui_ImplOpenGL3_Init("#version 330");
}

void Diagnostics::draw(GLFWwindow *win, InputBridge &input, const std::string &scenePath,
                       double frameDt, double now, const ex::SceneExtractor &extractor,
                       const GpuMeshes &gpuMeshes, const TextureCache &texCache) {
  // F1 toggles the diagnostics panel (edge-triggered). F1 is not a nav key,
  // so polling it here never collides with the InputBridge key mapping.
  static bool f1Prev = false;
  const bool f1Now = glfwGetKey(win, GLFW_KEY_F1) == GLFW_PRESS;
  if (f1Now && !f1Prev) showDiagnostics = !showDiagnostics;
  f1Prev = f1Now;

  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();
  ImGui::NewFrame();

  if (showDiagnostics) {
    ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(360.0f, 0.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("x3d-cpp PoC", &showDiagnostics,
                     ImGuiWindowFlags_AlwaysAutoResize)) {
      ImGui::TextUnformatted(scenePath.c_str());
      ImGui::Separator();
      ImGui::Text("frame %.2f ms (%.1f fps)", frameDt * 1000.0,
                  frameDt > 0.0 ? 1.0 / frameDt : 0.0);
      ImGui::Text("render items %zu", extractor.itemCount());
      ImGui::Text("gpu meshes %zu", gpuMeshes.size());
      ImGui::Text("textures %zu",
                  texCache.linear.byUrl.size() + texCache.linear.byInlineNode.size() +
                      texCache.srgb.byUrl.size() + texCache.srgb.byInlineNode.size());
      ImGui::Text("time %.3f", now);
      ImGui::Separator();
      ImGui::Checkbox("Wireframe", &wireframe);
      ImGui::Checkbox("ImGui demo", &showImGuiDemo);
      ImGui::Text("TAB cycles navigation mode");
      ImGui::Text("F1 toggles this panel");
    }
    ImGui::End();
  }
  if (showImGuiDemo) ImGui::ShowDemoWindow(&showImGuiDemo);

  ImGui::Render();
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

  // Hand this frame's capture intent to the input bridge so the camera/nav
  // and the overlay don't both consume the same mouse/keyboard event. The
  // callbacks fire in glfwPollEvents below (after this), so they see it.
  const ImGuiIO &io = ImGui::GetIO();
  input.setUiCapture(io.WantCaptureMouse, io.WantCaptureKeyboard);
}

void Diagnostics::shutdown() {
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
}

} // namespace poc::detail
