// Review relief clearance after a medallion die is revised in place.
// The STL cross-section and die bed are both specified in millimetres.
#include "x3d/ext.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace ext = x3d::ext;
namespace sdk = x3d::sdk;

int main() {
  ext::ExternalGeometry relief;
  relief.setUrl({"ridge.stl"});
  float ridgeHeight = .3f;
  int fetches = 0;
  sdk::AssetResolver store = [&](const std::string &path, sdk::AssetKind kind) {
    if (path != "ridge.stl" || kind != sdk::AssetKind::ExternalGeometry)
      return sdk::AssetResult::makeFailed();
    ++fetches;
    // A triangular section in the XZ plane, wound toward -Y.
    std::vector<std::uint8_t> binary(134);
    binary[80] = 1;
    const float section[] = {0, -1, 0, -3, 0, 0, 3, 0, 0, 0, 0, ridgeHeight};
    std::memcpy(binary.data() + 84, section, sizeof section);
    return sdk::AssetResult::makeReady(std::move(binary));
  };
  const auto resolve = ext::makeExternalGeometryResolver(store);
  auto margin = [&](const std::string &revision) {
    const auto result = resolve({&relief, revision, {}});
    if (!result.ready() || result.mesh.bounds.empty)
      return -1.f;
    return .5f -
           result.mesh.bounds.size().z; // Half a millimetre of available relief
  };
  const auto initial = margin("proof-A");
  ridgeHeight = .65f;
  const auto stale = margin("proof-A");
  const auto fresh = margin("proof-B");
  std::cout << "Die clearance " << initial << " mm, cached " << stale
            << " mm, revised " << fresh << " mm over " << fetches << " loads\n";
  return !(fetches == 2 && std::abs(initial - .2f) < 1e-6 && stale == initial &&
           std::abs(fresh + .15f) < 1e-6);
}
