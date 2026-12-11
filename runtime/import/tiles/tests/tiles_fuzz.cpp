#include "../TileData.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  using namespace x3d::tiles;
  Limits limits;
  limits.jsonBytes = 128*1024;
  limits.contentBytes = 1024*1024;
  limits.points = limits.instances = 4096;
  limits.tiles = limits.children = 512;
  if (size > limits.contentBytes) return 0;
  detail::Bytes bytes(data,size);
  try {
    const std::string_view prefix(reinterpret_cast<const char *>(data),std::min(size,std::size_t{4}));
    if (prefix=="cmpt" || prefix=="b3dm" || prefix=="i3dm" || prefix=="pnts") {
      detail::readContainer(bytes,limits);
    } else {
      auto doc = detail::readJson(bytes,limits);
      auto remaining = limits.tiles;
      detail::readTree(*doc,limits,0,remaining,identity,{});
    }
  } catch (const std::runtime_error &) {
    // Malformed or unsupported input.
  }
  return 0;
}
