// A bowling replay sends only moving pins to the display and recovers after a
// dropped frame.
#include "x3d/x3d_c.h"
#include <iostream>
#include <memory>

int main() {
  if (x3d_abi_minor() < 1)
    return 1;
  constexpr char xml[] = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Transform DEF="Head"><Shape DEF="Pin"><Cylinder radius="0.06" height="0.38"/></Shape></Transform>
    <Transform translation="0.15 0 -0.26"><Shape USE="Pin"/></Transform>
    <Transform translation="-0.15 0 -0.26"><Shape USE="Pin"/></Transform>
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
  const x3d_node *head = nullptr;
  if (x3d_session_tick(s, 0) || x3d_session_find_def(s, "Head", &head))
    return 1;
  std::unique_ptr<x3d_delta, decltype(&x3d_delta_free)> frame(nullptr,
                                                              x3d_delta_free);
  x3d_render_changes changes{};
  auto read = [&](bool first) {
    x3d_delta *result = nullptr;
    auto status = first ? x3d_session_snapshot(s, X3D_VIEW_NONE, &result)
                        : x3d_session_delta(s, X3D_VIEW_NONE, &result);
    frame.reset(result);
    return !status && !x3d_delta_view(result, &changes, sizeof changes) &&
           !changes.truncated;
  };
  if (!read(true) || changes.added.count != 3)
    return 1;
  auto push = [&](int step) {
    float offset[]{0, 0, -step * 0.25f};
    x3d_value event{X3D_SFVEC3F, 1, offset};
    return !x3d_session_set_field(s, head, "translation", &event) &&
           !x3d_session_tick(s, step * 0.05);
  };
  if (!push(1) || !read(false) || changes.updated_transform.count != 1 ||
      changes.added.count || changes.removed.count)
    return 1;
  float matrix[16]{};
  if (x3d_session_item_transform(s, changes.updated_transform.data[0],
                                 matrix) ||
      matrix[14] != -0.25f)
    return 1;
  std::cout << changes.updated_transform.count << " pin moved " << -matrix[14]
            << " m\n";
  if (!push(2) || !push(3) || !read(false))
    return 1;
  std::cout << "After missed frame, replacement reason " << changes.replacement
            << ", " << changes.added.count << " pins redrawn\n";
  return !(changes.replacement == X3D_REPLACEMENT_MISSED_TICK &&
           changes.added.count == 3);
}
