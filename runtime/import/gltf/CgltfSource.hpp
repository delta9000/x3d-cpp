// CgltfSource.hpp — glTF 2.0 (.gltf, .glb) backend over the vendored cgltf.
#ifndef X3D_RUNTIME_IMPORT_GLTF_CGLTF_SOURCE_HPP
#define X3D_RUNTIME_IMPORT_GLTF_CGLTF_SOURCE_HPP

#include "ImportSource.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>


namespace x3d::runtime::importer {

/// Bytes of a uri an in-memory model names (external buffer or schema), as
/// written in the model; nullopt when it is missing. May throw to abort the
/// import, e.g. InlinePendingError while the bytes are on their way.
using GltfReader =
    std::function<std::optional<std::vector<std::uint8_t>>(const std::string &uri)>;

class CgltfSource : public ImportSource {
public:
  ImportScene load(const std::string &path) override;
  /// A .gltf or .glb held in memory. `name` labels errors; external uris go
  /// to `read`, never to the file system.
  ImportScene loadMemory(std::span<const std::uint8_t> bytes, const std::string &name,
                         const GltfReader &read);
};

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_GLTF_CGLTF_SOURCE_HPP
