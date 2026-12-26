// Audit a digital postmark after the terminal hands its receipts to the sorter.
#include "x3d/x3d_c.h"
#include <array>
#include <iostream>
#include <memory>

int main() {
  constexpr char xml[] = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Shape><Appearance><PixelTexture DEF="Stamp"
      image="3 2 1 255 255 255 255 255 255"/></Appearance><Box/></Shape>
    </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *s = nullptr;
  if (x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(xml),
                          sizeof xml - 1, nullptr, &doc) ||
      x3d_session_create(&doc, nullptr, &s)) {
    x3d_doc_free(doc);
    return 1;
  }
  std::unique_ptr<x3d_session, decltype(&x3d_session_destroy)> terminal(
      s, x3d_session_destroy);
  const x3d_node *stamp = nullptr;
  if (x3d_session_find_def(s, "Stamp", &stamp))
    return 1;
  auto receipt = [&]() {
    x3d_field_value *field = nullptr;
    if (x3d_session_get_field(s, stamp, "image", &field))
      field = nullptr;
    return std::unique_ptr<x3d_field_value, decltype(&x3d_field_value_free)>(
        field, x3d_field_value_free);
  };
  auto blank = receipt();
  // The printer reuses its bottom-up scan buffer before the terminal ticks.
  std::array<uint8_t, 6> raster{0, 255, 255, 0, 0, 0};
  const x3d_image scan{3, 2, 1, raster.data()};
  const x3d_value write{X3D_SFIMAGE, 1, &scan};
  if (x3d_session_set_field(s, stamp, "image", &write))
    return 1;
  raster.fill(255);
  if (x3d_session_tick(s, 0))
    return 1;
  auto marked = receipt();
  terminal.reset();
  auto ink = [](const auto &copy, bool topFirst) {
    x3d_value value{};
    if (!copy || x3d_field_value_view(copy.get(), &value) ||
        value.type != X3D_SFIMAGE || value.count != 1)
      return -1;
    const auto &image = *static_cast<const x3d_image *>(value.data);
    if (image.width != 3 || image.height != 2 || image.components != 1)
      return -1;
    // Each black pixel contributes a one bit. The sorter expects the top row
    // first.
    int code = 0;
    for (int i = 0; i < 2; ++i) {
      const int row = topFirst ? 1 - i : i;
      for (int col = 0; col < 3; ++col)
        code = 2 * code + (image.pixels[row * 3 + col] < 128);
    }
    return code;
  };
  const auto original = ink(blank, true), cancelled = ink(marked, true);
  const auto reversed = ink(marked, false);
  std::cout << "Six-bit postmark before " << original << ", after " << cancelled
            << ", bottom row first " << reversed << '\n';
  return !(original == 0 && cancelled == 0b111100 && reversed == 0b100111);
}
