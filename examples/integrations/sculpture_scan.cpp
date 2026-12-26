// Frame a catalogue detail of a sculpture. Two wing tips are in front of
// the lens and a reference target from the reverse scan is behind it.
#include "x3d/import.hpp"
#include "x3d/session.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
// A miniature binary PLY in COLMAP axes (right, down, forward), in metres.
std::vector<std::uint8_t> capture() {
  std::string header =
      "ply\nformat binary_little_endian 1.0\nelement vertex 3\n";
  for (auto name :
       {"x", "y", "z", "f_dc_0", "f_dc_1", "f_dc_2", "opacity", "scale_0",
        "scale_1", "scale_2", "rot_0", "rot_1", "rot_2", "rot_3"})
    header += std::string("property float ") + name + "\n";
  header += "end_header\n";
  std::vector<std::uint8_t> bytes(header.begin(), header.end());
  auto record = [&](float x, float y, float z) {
    // Logit opacity, log scales and a scalar-first unit quaternion.
    for (float v : {x, y, z, 0.4f, 0.2f, 0.f, std::log(3.f), std::log(.02f),
                    std::log(.01f), std::log(.002f), 1.f, 0.f, 0.f, 0.f}) {
      const auto bits = std::bit_cast<std::uint32_t>(v);
      for (int shift = 0; shift < 32; shift += 8)
        bytes.push_back(static_cast<std::uint8_t>(bits >> shift));
    }
  };
  record(-.25f, -.125f, 1);
  record(.5f, -.125f, 2);
  record(0, 0, -1);
  return bytes;
}
} // namespace

int main() try {
  auto scan = sdk::importSplats(capture(), "wings.ply");
  if (!scan.report.warnings.empty())
    throw std::runtime_error(scan.report.warnings.front());
  auto session = sdk::RuntimeSession::create(std::move(scan.document));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected one capture");
  const auto &item = session->extractor().item(frame.added.front());
  if (!item.mesh || !item.mesh->splats || item.mesh->splats->count() != 3)
    throw std::runtime_error("expected three Gaussian samples");

  sdk::CameraDesc camera;
  camera.fieldOfView = 2 * std::atan(.5f); // 800 px focal length
  camera.nearPlane = .1f;
  camera.farPlane = 5;
  const auto image = sdk::projectSplats(
      {&item}, sdk::Mat4::identity(), sdk::projection(camera, 1.5f), 1200, 800);
  if (image.size() != 2)
    throw std::runtime_error(
        "expected only the wing tips in front of the lens");
  const auto &farTip = image.front(), &nearTip = image.back();
  // Pinhole projection about (600,400), returned farthest first.
  if (!(std::abs(farTip.x - 800) < .01f && std::abs(farTip.y - 450) < .01f &&
        std::abs(nearTip.x - 400) < .01f && std::abs(nearTip.y - 500) < .01f &&
        std::abs(nearTip.color.a - .75f) < 1e-5f))
    throw std::runtime_error("unexpected landmark position, order or opacity");

  // Enclose both three-sigma footprints, flipping GL y for a photo editor.
  float left = 1200, right = 0, top = 800, bottom = 0;
  for (const auto &s : image) {
    left = std::min(left, s.x - s.radius);
    right = std::max(right, s.x + s.radius);
    top = std::min(top, 800 - s.y - s.radius);
    bottom = std::max(bottom, 800 - s.y + s.radius);
  }
  // Align the crop to 8-pixel blocks on the catalogue's contact sheet.
  left = 8 * std::floor(left / 8);
  right = 8 * std::ceil(right / 8);
  top = 8 * std::floor(top / 8);
  bottom = 8 * std::ceil(bottom / 8);
  std::cout << "Wing detail: crop at (" << left << ", " << top << "), "
            << right - left << " x " << bottom - top << " px\n";
  if (left != 344 || top != 248 || right != 832 || bottom != 376)
    throw std::runtime_error("unexpected crop for 20 mm wing-tip spreads");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Sculpture capture failed: " << e.what() << '\n';
  return 1;
}
