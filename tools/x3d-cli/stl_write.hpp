// tools/x3d-cli/stl_write.hpp
// Binary STL writer — the exact inverse of runtime/ext/codecs/StlReader.hpp.
//
// Format (all little-endian, per ISO STL binary spec):
//   [0,80)      80-byte freeform header ("X3D extract\0" + zero padding)
//   [80,84)     uint32_t triangle count N
//   then N × 50-byte facet records:
//     float32[3]   facet normal (computed from the final vertex order)
//     float32[3]   v0
//     float32[3]   v1
//     float32[3]   v2
//     uint16_t     attribute byte count = 0
//
// Usage:
//   std::string bytes = x3d::cli::writeStlBinary(positions);
//   // positions: flat array of SFVec3f, 3 per triangle (world-space, expanded).
#ifndef X3D_CLI_STL_WRITE_HPP
#define X3D_CLI_STL_WRITE_HPP

#include "x3d/core/X3Dtypes.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace x3d::cli {

using core::SFVec3f;  // SFVec3f

// writeStlBinary
//
// positions  — flat array of world-space SFVec3f; must have size() % 3 == 0.
//              Every 3 consecutive entries are v0, v1, v2 of one triangle.
//
// Returns the raw binary STL bytes as a std::string (may contain null bytes).
// Throws std::invalid_argument if positions.size() % 3 != 0.
inline std::string writeStlBinary(const std::vector<SFVec3f> &positions) {
    if (positions.size() % 3 != 0)
        throw std::invalid_argument(
            "writeStlBinary: positions.size() must be a multiple of 3");

    const uint32_t N = static_cast<uint32_t>(positions.size() / 3);

    // Total size: 80 (header) + 4 (count) + N * 50 (records).
    const std::size_t total = 84u + static_cast<std::size_t>(N) * 50u;
    std::string buf(total, '\0');
    uint8_t *out = reinterpret_cast<uint8_t *>(buf.data());

    static const char kHeader[] = "X3D extract";
    std::memcpy(out, kHeader, sizeof(kHeader) - 1); // no null terminator needed
    // Rest of header is already zero-filled.

    std::memcpy(out + 80, &N, 4);

    uint8_t *rec = out + 84;
    for (uint32_t t = 0; t < N; ++t, rec += 50) {
        const SFVec3f &v0 = positions[t * 3 + 0];
        const SFVec3f &v1 = positions[t * 3 + 1];
        const SFVec3f &v2 = positions[t * 3 + 2];

        // A facet normal is perpendicular to the final triangle, even when
        // the source uses smooth shading. Widen before taking differences.
        const double ax = double(v1.x) - v0.x, ay = double(v1.y) - v0.y, az = double(v1.z) - v0.z;
        const double bx = double(v2.x) - v0.x, by = double(v2.y) - v0.y, bz = double(v2.z) - v0.z;
        const double x = ay * bz - az * by;
        const double y = az * bx - ax * bz;
        const double z = ax * by - ay * bx;
        const double length = std::sqrt(x * x + y * y + z * z);
        float nx = 0, ny = 0, nz = 0; // zero-area facet
        if (length > 0 && std::isfinite(length)) {
            nx = static_cast<float>(x / length);
            ny = static_cast<float>(y / length);
            nz = static_cast<float>(z / length);
        }

        // Write facet normal at rec[0..11].
        std::memcpy(rec +  0, &nx, 4);
        std::memcpy(rec +  4, &ny, 4);
        std::memcpy(rec +  8, &nz, 4);

        // Write v0 at rec[12..23].
        std::memcpy(rec + 12, &v0.x, 4);
        std::memcpy(rec + 16, &v0.y, 4);
        std::memcpy(rec + 20, &v0.z, 4);

        // Write v1 at rec[24..35].
        std::memcpy(rec + 24, &v1.x, 4);
        std::memcpy(rec + 28, &v1.y, 4);
        std::memcpy(rec + 32, &v1.z, 4);

        // Write v2 at rec[36..47].
        std::memcpy(rec + 36, &v2.x, 4);
        std::memcpy(rec + 40, &v2.y, 4);
        std::memcpy(rec + 44, &v2.z, 4);

        // Attribute byte count at rec[48..49] = 0 (already zero-filled).
    }

    return buf;
}

} // namespace x3d::cli

#endif // X3D_CLI_STL_WRITE_HPP
