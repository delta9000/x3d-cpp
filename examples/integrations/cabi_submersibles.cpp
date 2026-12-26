// Two independent training consoles replay dives from the same hull model.
#include "x3d/x3d_c.h"
#include <iostream>
#include <memory>

struct Dive {
  std::unique_ptr<x3d_session, decltype(&x3d_session_destroy)> run{
      nullptr, x3d_session_destroy};
  const x3d_node *hull = nullptr;
  bool launch(const x3d_cancel *stop) {
    constexpr char xml[] = R"(<X3D profile="Interchange" version="4.0"><Scene>
      <Transform DEF="Hull"><Shape><Box size="3 2 5"/></Shape></Transform>
      </Scene></X3D>)";
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.cancel = stop;
    x3d_doc *doc = nullptr;
    x3d_session *s = nullptr;
    if (x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(xml),
                            sizeof xml - 1, nullptr, &doc) ||
        x3d_session_create(&doc, &options, &s)) {
      x3d_doc_free(doc);
      return false;
    }
    run.reset(s);
    return !x3d_session_find_def(s, "Hull", &hull) && !x3d_session_tick(s, 0);
  }
  float keelDepth() const {
    x3d_bounds bounds{};
    if (x3d_session_visible_bounds(run.get(), &bounds) || bounds.empty)
      return -1;
    return -bounds.min[1];
  }
};

int main() {
  x3d_cancel *hold = nullptr;
  if (x3d_cancel_create(&hold))
    return 1;
  std::unique_ptr<x3d_cancel, decltype(&x3d_cancel_free)> token(
      hold, x3d_cancel_free);
  Dive east, west;
  if (!east.launch(hold) || !west.launch(nullptr))
    return 1;
  const float target[]{0, -12, 0};
  const x3d_value dive{X3D_SFVEC3F, 1, target};
  if (x3d_session_set_field(west.run.get(), east.hull, "translation", &dive) !=
          X3D_ERR_ARGUMENT ||
      x3d_session_set_field(east.run.get(), east.hull, "translation", &dive))
    return 1;
  x3d_cancel_request(hold);
  if (x3d_session_tick(east.run.get(), 1) != X3D_ERR_CANCELLED ||
      x3d_session_tick(west.run.get(), 1) || east.keelDepth() != 1)
    return 1;
  // Resume the held console without submitting the dive command a second time.
  x3d_cancel_reset(hold);
  if (x3d_session_tick(east.run.get(), 1))
    return 1;
  const float a = east.keelDepth(), b = west.keelDepth();
  std::cout << "Keels below water, east " << a << " m, west " << b << " m\n";
  return !(a == 13 && b == 1);
}
