// SplatSource.hpp — Gaussian splat captures: 3D Gaussian Splatting .ply,
// SuperSplat compressed .ply and Niantic .spz.
#ifndef X3D_RUNTIME_IMPORT_SPLATS_SPLAT_SOURCE_HPP
#define X3D_RUNTIME_IMPORT_SPLATS_SPLAT_SOURCE_HPP

#include "ImportSource.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace x3d::runtime::importer {

/// True for gzip or NGSP magic (.spz) and for a PLY header that declares splat
/// properties. `bytes` may be the start of a file (kSplatSniffBytes suffice).
inline constexpr std::size_t kSplatSniffBytes = 16384;
bool isSplatBytes(std::span<const std::uint8_t> bytes);

/// Decoded SPZ bytes a file of `encoded` bytes may expand to: 16 times its
/// size (real captures reach about 4), at least 16 MiB and at most 1 GiB.
constexpr std::size_t spzDecodeBudget(std::size_t encoded) {
  constexpr std::size_t mib = std::size_t{1} << 20;
  return std::max(16 * mib, std::min(encoded, 64 * mib) * 16);
}

/// Axis system of an SPZ payload that names none: right, up, back, as X3D.
inline constexpr unsigned kSpzRightUpBack = 4;

/// One SPZ payload (versions 1 to 4) as a point mesh with splats, in its
/// stored axes. `axes` receives the axis system (the reference library's
/// CoordinateSystem values, 1 to 16). The decoded size is taken from `budget`.
/// Throws std::runtime_error for malformed data and ParseResourceLimitError
/// past the budget.
ImportMesh decodeSpz(std::span<const std::uint8_t> bytes, std::size_t &budget,
                     std::vector<std::string> &warnings, unsigned &axes);

/// Mirrors the axes in `mask` (1 x, 2 y, 4 z): centres, rotations and
/// spherical harmonics. Two axes make a half turn about the third.
void mirrorSplats(ImportMesh &mesh, unsigned mask);

class SplatSource final : public ImportSource {
public:
  ImportScene load(const std::string &path) override;
  /// The same for a file held in memory. `name` names the node and labels errors.
  static ImportScene loadMemory(std::span<const std::uint8_t> bytes, const std::string &name);
};

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_SPLATS_SPLAT_SOURCE_HPP
