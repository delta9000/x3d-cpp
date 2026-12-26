// Transfer a stage piano to a case designer through an in-memory GLB.
#include "x3d/x3d_c.h"
#include <cmath>
#include <iostream>
#include <memory>

int main() {
  constexpr char xml[] = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Shape><Box size="1.40 0.16 0.38"/></Shape>
    <Transform translation="0.71 0 0"><Shape><Box size="0.02 0.04 0.08"/></Shape></Transform>
    </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  if (x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(xml),
                          sizeof xml - 1, nullptr, &doc))
    return 1;
  auto open = [](x3d_doc *&input) {
    x3d_session *s = nullptr;
    if (x3d_session_create(&input, nullptr, &s))
      x3d_doc_free(input);
    return std::unique_ptr<x3d_session, decltype(&x3d_session_destroy)>(
        s, x3d_session_destroy);
  };
  auto stage = open(doc);
  x3d_delta *frame = nullptr;
  if (!stage || x3d_session_tick(stage.get(), 0) ||
      x3d_session_snapshot(stage.get(), X3D_VIEW_NONE, &frame))
    return 1;
  x3d_delta_free(frame);
  x3d_buffer file{};
  x3d_glb_options send{};
  send.struct_size = sizeof send;
  send.max_bytes = 128;
  if (x3d_session_write_glb(stage.get(), &send, &file) != X3D_ERR_LIMIT ||
      file.data) {
    x3d_buffer_free(&file);
    return 1;
  }
  send.max_bytes = 16384;
  if (x3d_session_write_glb(stage.get(), &send, &file))
    return 1;
  stage.reset();
  x3d_doc *model = nullptr;
  const auto bytes = file.size;
  const auto status =
      x3d_doc_import_gltf(file.data, file.size, "piano", nullptr, nullptr,
                          nullptr, nullptr, &model, nullptr);
  x3d_buffer_free(&file);
  if (status)
    return 1;
  auto designer = open(model);
  x3d_bounds box{};
  if (!designer || x3d_session_tick(designer.get(), 0) ||
      x3d_session_visible_bounds(designer.get(), &box) || box.empty)
    return 1;
  // Allow 15 mm of foam on each side, including the protruding socket.
  const float width = 1000 * (box.max[0] - box.min[0]) + 30;
  std::cout << bytes << " GLB bytes, case needs " << width
            << " mm inside width\n";
  return !(std::abs(width - 1450) < 0.01f && bytes > 128 &&
           bytes <= send.max_bytes);
}
