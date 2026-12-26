// An ornithologist flies around a paused replay to inspect a wing pose.
#include "x3d/x3d_c.h"
#include <cmath>
#include <iostream>
#include <memory>

int main() {
  if (x3d_abi_minor() < 23)
    return 1;
  constexpr char xml[] = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <NavigationInfo type='"FLY"' speed="4"/><Viewpoint position="0 0 8"/>
    <TimeSensor DEF="Wingbeat" cycleInterval="0.5" loop="true"/>
    </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *s = nullptr;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_NAVIGATION;
  if (x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(xml),
                          sizeof xml - 1, nullptr, &doc) ||
      x3d_session_create(&doc, &options, &s)) {
    x3d_doc_free(doc);
    return 1;
  }
  std::unique_ptr<x3d_session, decltype(&x3d_session_destroy)> owner(
      s, x3d_session_destroy);
  constexpr double paused = 1.125;
  if (x3d_session_tick(s, 0) || x3d_session_tick(s, paused) ||
      x3d_session_set_nav_speed(s, 1.5f) || x3d_session_nav_move(s, 0, 1, 0))
    return 1;
  if (x3d_session_advance_viewer(s, -0.125) != X3D_ERR_ARGUMENT)
    return 1;
  // Advance in two unequal steps, then hold the stick without advancing.
  x3d_camera_data camera{};
  double elapsed = 0;
  for (double step : {0.125, 0.375, 0.0}) {
    elapsed += step;
    if (x3d_session_advance_viewer(s, step) || x3d_session_tick(s, paused) ||
        x3d_session_camera(s, &camera, sizeof camera))
      return 1;
    if (!(std::abs(-camera.view[12] - 6 * elapsed) < 1e-5))
      return 1;
  }
  const x3d_node *clock = nullptr;
  x3d_field_value *phase = nullptr;
  if (x3d_session_find_def(s, "Wingbeat", &clock) ||
      x3d_session_get_field(s, clock, "fraction_changed", &phase))
    return 1;
  std::unique_ptr<x3d_field_value, decltype(&x3d_field_value_free)> saved(
      phase, x3d_field_value_free);
  x3d_value view{};
  if (x3d_field_value_view(phase, &view) || view.type != X3D_SFFLOAT ||
      view.count != 1)
    return 1;
  const float fraction = *static_cast<const float *>(view.data);
  std::cout << "Camera travelled " << -camera.view[12] << " m at "
            << 100 * fraction << "% of a wingbeat\n";
  return fraction != 0.25f;
}
