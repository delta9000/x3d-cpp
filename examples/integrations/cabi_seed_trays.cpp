// Measure the gaps between stacked propagation trays for seedling clearance.
#include "x3d/x3d_c.h"
#include <cmath>
#include <iostream>
#include <memory>

int main() {
  constexpr char xml[] = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Transform translation="0 0.5 0"><Shape DEF="Tray"><Box size="1 0.05 0.6"/></Shape></Transform>
    <Transform translation="0 1.25 0"><Shape USE="Tray"/></Transform>
    <Transform translation="0 1.95 0"><Shape USE="Tray"/></Transform>
    </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *s = nullptr;
  if (x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(xml),
                          sizeof xml - 1, nullptr, &doc) ||
      x3d_session_create(&doc, nullptr, &s)) {
    x3d_doc_free(doc);
    return 1;
  }
  std::unique_ptr<x3d_session, decltype(&x3d_session_destroy)> owner(
      s, x3d_session_destroy);
  if (x3d_session_tick(s, 0))
    return 1;
  x3d_pick_query probe{};
  probe.struct_size = sizeof probe;
  probe.source = X3D_PICK_RAY;
  probe.ray = {{0.1f, 3, 0}, {0, -3, 0}};
  x3d_pick_hit hits[3]{};
  size_t count{};
  // A single slot gets the nearest surface but reports every placement.
  if (x3d_session_pick(s, X3D_VIEW_NONE, &probe, hits, sizeof *hits, 1,
                       &count) ||
      count != 3 || !(std::abs(hits[0].distance - 1.025f) < 1e-5f))
    return 1;
  if (x3d_session_pick(s, X3D_VIEW_NONE, &probe, hits, sizeof *hits, 3,
                       &count) ||
      count != 3)
    return 1;
  int fits = 0;
  for (size_t i = 1; i < count; ++i) {
    if (hits[i].shape != hits[0].shape || !hits[i].path_count ||
        hits[i].path[0].index != 2 - i)
      return 1;
    const float gap = hits[i].distance - hits[i - 1].distance - 0.05f;
    std::cout << "Tray " << hits[i].path[0].index << " has " << gap * 1000
              << " mm free\n";
    if (!(std::abs(gap - (i == 1 ? 0.65f : 0.70f)) < 1e-5f))
      return 1;
    fits += gap >= 0.675f;
  }
  probe.ray.origin[0] = 1;
  return x3d_session_pick(s, X3D_VIEW_NONE, &probe, nullptr, sizeof *hits, 0,
                          &count) ||
         count != 0 || fits != 1;
}
