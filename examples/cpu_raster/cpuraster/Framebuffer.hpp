// Framebuffer.hpp — an RGBA8 color buffer + a float depth buffer, optionally
// 4x multisampled, for the headless CPU rasterizer, with PNG (default) and dependency-free PPM (P6)
// writers.
//
// PNG output uses a vendored stb_image_write (ImageWrite.cpp) — a consumer-side
// encoder, kept outside the SDK. PPM stays available (zero third-party code) so
// the target still builds/writes on a bare runner, and mirrors the PoC
// renderer's --screenshot P6 output so the two can be diffed.
//
// Out-of-SDK consumer code (examples/cpu_raster/). namespace x3d::cpuraster.
#ifndef X3D_CPURASTER_FRAMEBUFFER_HPP
#define X3D_CPURASTER_FRAMEBUFFER_HPP

#include "ImageWrite.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace x3d::cpuraster {

// Multisampling (X3D leaves antialiasing to the browser; this follows the GPU
// convention): each pixel holds
// `samples` colour and depth samples. A triangle covers samples one by one and is
// shaded once per pixel at the pixel centre; every other fragment (lines, points,
// splats, volumes, backgrounds) covers the whole pixel. resolved() averages the
// samples, as a GPU resolves a multisampled target.
class Framebuffer {
public:
  // Standard 4x sample positions (D3D / Vulkan / WebGPU), as offsets in the pixel
  // from its bottom-left corner: the top-left-origin pattern (0.375, 0.125),
  // (0.875, 0.375), (0.125, 0.625), (0.625, 0.875) flipped to this buffer's
  // bottom-up rows.
  static constexpr float kOffsets4[4][2] = {{0.375f, 0.875f}, {0.875f, 0.625f},
                                            {0.125f, 0.375f}, {0.625f, 0.125f}};

  // ShadowDepth passes never read or write a colour attachment.
  enum class Attachments { ColorDepth, DepthOnly };
  Framebuffer(int width, int height, int samples = 1,
              Attachments attachments = Attachments::ColorDepth)
      : w_(width < 1 ? 1 : width), h_(height < 1 ? 1 : height), s_(samples == 4 ? 4 : 1),
        color_(attachments == Attachments::DepthOnly ? 0 :
               static_cast<std::size_t>(w_) * h_ * s_ * 4, 0),
        depth_(static_cast<std::size_t>(w_) * h_ * s_,
               attachments == Attachments::DepthOnly ? 1.0f : 0.0f) {}

  int width() const { return w_; }
  int height() const { return h_; }
  int samples() const { return s_; }
  unsigned allSamples() const { return (1u << s_) - 1u; }
  // Sample k's position within its pixel (the centre for one sample).
  float sampleX(int k) const { return s_ == 1 ? 0.5f : kOffsets4[k][0]; }
  float sampleY(int k) const { return s_ == 1 ? 0.5f : kOffsets4[k][1]; }

  // Clear color is given linear; stored as 8-bit. Only ADR-0113 shadow maps use forward depth.
  void clear(glsl::vec3 rgb) {
    fillColor(0, 0, w_, h_, rgb);
    clearDepth(0, 0, w_, h_);
  }

  void fillColor(int x, int y, int width, int height, glsl::vec3 rgb) {
    const std::uint8_t rgba[] = {quant(rgb.x), quant(rgb.y), quant(rgb.z), 255};
    forRows(x, y, width, height, [&](int left, int right, int row) {
      auto *dst = color_.data() + idx(left, row) * s_ * 4;
      const auto count = static_cast<std::size_t>(right - left) * s_;
      for (std::size_t sample = 0; sample < count; ++sample, dst += 4)
        std::copy_n(rgba, 4, dst);
    });
  }

  void clearDepth(int x, int y, int width, int height) {
    forRows(x, y, width, height, [&](int left, int right, int row) {
      std::fill_n(depth_.begin() + idx(left, row) * s_, (right - left) * s_,
                  color_.empty() ? 1.0f : 0.0f);
    });
  }

  // Pixel depth: sample 0 (all samples of a whole-pixel fragment agree).
  float depth(int x, int y) const { return depth_[idx(x, y) * s_]; }
  float sampleDepth(int x, int y, int k) const { return depth_[idx(x, y) * s_ + k]; }
  // Retain just the depth attachment after a shadow pass.
  std::vector<float> takeDepth() && { return std::move(depth_); }

  // Read back a pixel as linear RGBA in [0,1] (8-bit → float): sample 0.
  glsl::vec4 colorAt(int x, int y) const { return sampleColor(x, y, 0); }
  glsl::vec4 sampleColor(int x, int y, int k) const {
    const std::size_t i = (idx(x, y) * s_ + k) * 4;
    return {color_[i + 0] / 255.0f, color_[i + 1] / 255.0f,
            color_[i + 2] / 255.0f, color_[i + 3] / 255.0f};
  }

  // Write a whole pixel. `rgba` is the FINAL framebuffer color (already gamma-encoded
  // by the shader, as in GL). Values are clamped to [0,1] and quantised to 8-bit.
  void setColor(int x, int y, glsl::vec4 rgba) {
    for (int k = 0; k < s_; ++k) setSampleColor(x, y, k, rgba);
  }
  void setDepth(int x, int y, float z) {
    for (int k = 0; k < s_; ++k) depth_[idx(x, y) * s_ + k] = z;
  }
  void setSampleColor(int x, int y, int k, glsl::vec4 rgba) {
    const std::size_t i = (idx(x, y) * s_ + k) * 4;
    color_[i + 0] = quant(rgba.x);
    color_[i + 1] = quant(rgba.y);
    color_[i + 2] = quant(rgba.z);
    color_[i + 3] = quant(rgba.w);
  }
  void setSampleDepth(int x, int y, int k, float z) { depth_[idx(x, y) * s_ + k] = z; }

  // Source-over blend a fragment onto every sample of the pixel (transparency pass).
  void blendColor(int x, int y, glsl::vec4 src) {
    for (int k = 0; k < s_; ++k) blendSample(x, y, k, src);
  }
  void blendSample(int x, int y, int k, glsl::vec4 src) {
    glsl::vec4 dst = sampleColor(x, y, k);
    const float a = glsl::clampf(src.w, 0.0f, 1.0f);
    glsl::vec4 out{glsl::mixf(dst.x, src.x, a), glsl::mixf(dst.y, src.y, a),
                   glsl::mixf(dst.z, src.z, a), dst.w + a * (1.0f - dst.w)};
    setSampleColor(x, y, k, out);
  }

  // A whole-pixel fragment at constant depth, tested per sample: an opaque one
  // writes colour and depth where it is nearer, a blended one blends there.
  void fragment(int x, int y, float z, glsl::vec4 rgba, bool blend) {
    for (int k = 0; k < s_; ++k) {
      if (!(z > sampleDepth(x, y, k) && z <= 1.0f)) continue;
      if (blend) { blendSample(x, y, k, rgba); continue; }
      setSampleDepth(x, y, k, z);
      setSampleColor(x, y, k, rgba);
    }
  }

  // RGBA8 rows bottom-up: the samples' average, rounded (the resolve).
  std::vector<std::uint8_t> resolved() const {
    if (s_ == 1) return color_;
    std::vector<std::uint8_t> out(color_.size() / 4);
    const auto *src = color_.data();
    for (std::size_t dst = 0; dst < out.size(); dst += 4, src += 16)
      for (int c = 0; c < 4; ++c)
        out[dst + c] = resolve4(src + c);
    return out;
  }
  std::vector<std::uint8_t> pixels() const { return resolved(); }

  // Write an RGB PNG (rows flipped to top-down, matching writePPM). Encoding
  // lives in ImageWrite.cpp (vendored stb_image_write).
  bool writePNG(const std::string &path) const {
    const auto px = resolved();
    return writePngRGB(path, w_, h_, px.data());
  }

  // Write a binary PPM (P6). GL/raster origin is bottom-left; PPM is top-down,
  // so rows are flipped — matching the PoC's writeFramebufferPPM().
  bool writePPM(const std::string &path) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out << "P6\n" << w_ << " " << h_ << "\n255\n";
    const auto width = static_cast<std::size_t>(w_);
    const std::size_t rowStride = width * s_ * 4;
    std::vector<std::uint8_t> rgbRow(width * 3);
    for (int row = h_ - 1; row >= 0; --row) {
      const auto *src = color_.data() + static_cast<std::size_t>(row) * rowStride;
      if (s_ == 1) {
        for (std::size_t dst = 0; dst < rgbRow.size(); dst += 3, src += 4)
          std::copy_n(src, 3, rgbRow.data() + dst);
      } else {
        for (std::size_t dst = 0; dst < rgbRow.size(); dst += 3, src += 16)
          for (int c = 0; c < 3; ++c)
            rgbRow[dst + c] = resolve4(src + c);
      }
      out.write(reinterpret_cast<const char *>(rgbRow.data()),
                static_cast<std::streamsize>(rgbRow.size()));
    }
    return static_cast<bool>(out);
  }

private:
  friend class Rasterizer;
  float *depthSamples(int x, int y) { return depth_.data() + idx(x, y) * s_; }

  // A triangle shades once per pixel. Quantise its opaque colour once too,
  // retaining the individual depth of each passing sample.
  template <std::size_t N>
  void writeOpaque(int x, int y, unsigned mask, const std::array<float, N> &z,
                   glsl::vec4 rgba) {
    const auto first = idx(x, y) * s_;
    const std::uint8_t bytes[] = {quant(rgba.x), quant(rgba.y), quant(rgba.z), quant(rgba.w)};
    for (std::size_t k = 0; k < N; ++k) {
      if (!(mask & (1u << k))) continue;
      depth_[first + k] = z[k];
      std::copy_n(bytes, 4, color_.data() + (first + k) * 4);
    }
  }

  // Average a channel across the four RGBA samples, rounding ties up.
  static std::uint8_t resolve4(const std::uint8_t *channel) {
    const unsigned sum = channel[0] + channel[4] + channel[8] + channel[12];
    return static_cast<std::uint8_t>((sum + 2) / 4);
  }

  template <typename F>
  void forRows(int x, int y, int width, int height, F visit) const {
    const int left = std::max(0, x);
    const auto right = std::min<std::int64_t>(w_, std::int64_t{x} + width);
    const auto top = std::min<std::int64_t>(h_, std::int64_t{y} + height);
    if (left >= right) return;
    for (int row = std::max(0, y); row < top; ++row)
      visit(left, static_cast<int>(right), row);
  }

  std::size_t idx(int x, int y) const {
    if (x < 0) x = 0; else if (x >= w_) x = w_ - 1;
    if (y < 0) y = 0; else if (y >= h_) y = h_ - 1;
    return static_cast<std::size_t>(y) * w_ + x;
  }
  static std::uint8_t quant(float c) {
    if (!(c > 0.0f)) return 0; // NaN too: casting it is undefined
    return static_cast<std::uint8_t>(glsl::clampf(c, 0.0f, 1.0f) * 255.0f + 0.5f);
  }

  int w_, h_, s_;
  std::vector<std::uint8_t> color_; // RGBA8 per sample, pixel-major, bottom-up (GL origin).
  std::vector<float> depth_;        // [0,1] per sample. Camera depth increases towards the eye.
};

} // namespace x3d::cpuraster

#endif // X3D_CPURASTER_FRAMEBUFFER_HPP
