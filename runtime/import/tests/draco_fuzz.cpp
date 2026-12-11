// Mutate a Draco buffer inside a valid glTF envelope, so mutations reach the
// decoder without first having to preserve JSON, chunk sizes or base64.
#include "gltf/CgltfSource.hpp"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <unistd.h>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *bytes, std::size_t size) {
  if (size < 8 || size > 1024 * 1024) return 0;
  static const auto dir = [] {
    auto pattern = (std::filesystem::temp_directory_path() / "x3d-draco-XXXXXX").string();
    if (!mkdtemp(pattern.data())) throw std::runtime_error("cannot create fuzz directory");
    return std::filesystem::path(pattern);
  }();
  const bool points = bytes[7] == 0;
  const auto count = points ? "3" : "24";
  std::ofstream(dir / "input.bin", std::ios::binary).write(reinterpret_cast<const char *>(bytes),
                                                          static_cast<std::streamsize>(size));
  const auto path = dir / "input.gltf";
  std::ofstream(path) << R"({"asset":{"version":"2.0"},"buffers":[{"uri":"input.bin","byteLength":)"
      << size << R"(}],"bufferViews":[{"buffer":0,"byteLength":)" << size
      << R"(}],"accessors":[{"componentType":5126,"type":"VEC3","count":)" << count
      << R"(}],"meshes":[{"primitives":[{"mode":)" << (points ? 0 : 4)
      << R"(,"attributes":{"POSITION":0},"extensions":{"KHR_draco_mesh_compression":{"bufferView":0,"attributes":{"POSITION":)"
      << (points ? 0 : 1) << R"(}}}}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
  try {
    (void)x3d::runtime::importer::CgltfSource{}.load(path.string());
  } catch (const std::runtime_error &) {
  }
  return 0;
}
