// ImageWrite.cpp — the single stb_image_write translation unit for the CPU
// rasterizer (PNG output). Vendored locally; outside the SDK by design.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "cpuraster/ImageWrite.hpp"

#include <cstddef>
#include <vector>

namespace x3d::cpuraster {

namespace {

// Bottom-up RGBA framebuffer -> top-down RGB rows.
std::vector<std::uint8_t> topDownRgb(int width, int height, const std::uint8_t *rgbaBottomUp) {
  std::vector<std::uint8_t> rgb(static_cast<std::size_t>(width) * height * 3);
  for (int y = 0; y < height; ++y) {
    const int src = height - 1 - y;
    for (int x = 0; x < width; ++x) {
      const std::size_t s = (static_cast<std::size_t>(src) * width + x) * 4;
      const std::size_t d = (static_cast<std::size_t>(y) * width + x) * 3;
      rgb[d] = rgbaBottomUp[s];
      rgb[d + 1] = rgbaBottomUp[s + 1];
      rgb[d + 2] = rgbaBottomUp[s + 2];
    }
  }
  return rgb;
}

} // namespace

bool writePngRGB(const std::string &path, int width, int height,
                 const std::uint8_t *rgbaBottomUp) {
  if (width <= 0 || height <= 0 || rgbaBottomUp == nullptr) return false;
  const auto rgb = topDownRgb(width, height, rgbaBottomUp);
  return stbi_write_png(path.c_str(), width, height, 3, rgb.data(), width * 3) != 0;
}

std::string encodePngRGB(int width, int height, const std::uint8_t *rgbaBottomUp) {
  std::string png;
  if (width <= 0 || height <= 0 || rgbaBottomUp == nullptr) return png;
  const auto rgb = topDownRgb(width, height, rgbaBottomUp);
  const auto append = [](void *out, void *data, int size) {
    static_cast<std::string *>(out)->append(static_cast<const char *>(data),
                                            static_cast<std::size_t>(size));
  };
  if (!stbi_write_png_to_func(append, &png, width, height, 3, rgb.data(), width * 3)) png.clear();
  return png;
}

} // namespace x3d::cpuraster
