// tools/x3d-cli/stl_write.hpp
// Binary STL writer — the exact inverse of runtime/ext/codecs/StlReader.hpp.
//
// Format (all little-endian, per ISO STL binary spec):
//   [0,80)      80-byte freeform header ("X3D extract\0" + zero padding)
//   [80,84)     uint32_t triangle count N
//   then N × 50-byte facet records:
//     float32[3]   facet normal (geometric; computed from vertices if not supplied)
//     float32[3]   v0
//     float32[3]   v1
//     float32[3]   v2
//     uint16_t     attribute byte count = 0
//
// Usage:
//   std::string bytes = x3d::cli::writeStlBinary(positions, normals);
//   // positions: flat array of SFVec3f, 3 per triangle (world-space, expanded).
//   // normals:   flat array matching positions (one per vertex, same index);
//   //            may be empty — geometric normals are computed automatically.
//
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
// normals    — optional per-vertex normals (same length as positions).
//              If empty or shorter than positions, geometric normals are used;
//              a facet whose three normals sum to zero also uses its geometric
//              normal.
//
// Returns the raw binary STL bytes as a std::string (may contain null bytes).
// Throws std::invalid_argument if positions.size() % 3 != 0.
inline std::string writeStlBinary(const std::vector<SFVec3f> &positions,
                                  const std::vector<SFVec3f> &normals = {}) {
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

    const bool hasNormals = (normals.size() >= positions.size());

    uint8_t *rec = out + 84;
    for (uint32_t t = 0; t < N; ++t, rec += 50) {
        const SFVec3f &v0 = positions[t * 3 + 0];
        const SFVec3f &v1 = positions[t * 3 + 1];
        const SFVec3f &v2 = positions[t * 3 + 2];

        // Facet normal: the average of the supplied per-vertex normals, or the
        // geometric normal when none were supplied or they cancel out (a zero
        // normal marks a corner that has none).
        float nx = 0.0f, ny = 0.0f, nz = 0.0f;
        bool haveNormal = false;
        if (hasNormals) {
            nx = normals[t * 3 + 0].x + normals[t * 3 + 1].x + normals[t * 3 + 2].x;
            ny = normals[t * 3 + 0].y + normals[t * 3 + 1].y + normals[t * 3 + 2].y;
            nz = normals[t * 3 + 0].z + normals[t * 3 + 1].z + normals[t * 3 + 2].z;
            const float len2 = nx * nx + ny * ny + nz * nz;
            if (len2 > 1e-12f && std::isfinite(len2)) {
                const float inv = 1.0f / std::sqrt(len2);
                nx *= inv; ny *= inv; nz *= inv;
                haveNormal = true;
            }
        }
        if (!haveNormal) {
            // Geometric normal: (v1-v0) × (v2-v0), normalized.
            const float ax = v1.x - v0.x, ay = v1.y - v0.y, az = v1.z - v0.z;
            const float bx = v2.x - v0.x, by = v2.y - v0.y, bz = v2.z - v0.z;
            nx = ay * bz - az * by;
            ny = az * bx - ax * bz;
            nz = ax * by - ay * bx;
            const float len2 = nx * nx + ny * ny + nz * nz;
            if (len2 > 1e-12f) {
                const float inv = 1.0f / std::sqrt(len2);
                nx *= inv; ny *= inv; nz *= inv;
            } else {
                // Degenerate (zero-area) triangle: (0,0,0) is valid STL.
                nx = ny = nz = 0.0f;
            }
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
