#include "HAnimMass.hpp"

#include "X3DExecutionContext.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimSegment.hpp"

#include <cmath>

namespace x3d::runtime::hanim {

using x3d::core::SFVec3f;

MassProperties massProperties(const std::vector<SegmentPlacement> &segments) {
  MassProperties out;
  struct Part {
    double m;
    double c[3];
    double inertia[9]; // world axes, about the segment's own centre
  };
  std::vector<Part> parts;
  parts.reserve(segments.size());
  double total = 0, sum[3] = {0, 0, 0};
  for (const auto &placement : segments) {
    const auto *seg = dynamic_cast<const x3d::nodes::HAnimSegment *>(placement.segment);
    if (!seg) continue;
    const double m = seg->getMass();
    if (!std::isfinite(m) || m <= 0) continue;
    const SFVec3f c = placement.world.transformPoint(seg->getCenterOfMass());
    if (!std::isfinite(c.x) || !std::isfinite(c.y) || !std::isfinite(c.z)) continue;
    Part p{m, {c.x, c.y, c.z}, {}};
    const auto &moments = seg->getMomentsOfInertia();
    bool usable = moments.size() == 9;
    for (float v : moments) usable = usable && std::isfinite(v);
    if (usable) {
      // Rotation part of the world frame, columns normalised to drop scale.
      double r[3][3];
      for (int col = 0; col < 3; ++col) {
        const double x = placement.world.m[col * 4], y = placement.world.m[col * 4 + 1],
                     z = placement.world.m[col * 4 + 2];
        const double len = std::sqrt(x * x + y * y + z * z);
        const double k = len > 0 ? 1.0 / len : 0.0;
        r[0][col] = x * k;
        r[1][col] = y * k;
        r[2][col] = z * k;
      }
      // R * I * R^T, I row-major.
      for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
          double v = 0;
          for (int a = 0; a < 3; ++a)
            for (int b = 0; b < 3; ++b) v += r[i][a] * moments[a * 3 + b] * r[j][b];
          p.inertia[i * 3 + j] = v;
        }
    }
    total += m;
    for (int k = 0; k < 3; ++k) sum[k] += m * p.c[k];
    parts.push_back(p);
  }
  if (parts.empty()) return out;
  const double com[3] = {sum[0] / total, sum[1] / total, sum[2] / total};
  double inertia[9] = {};
  for (const Part &p : parts) {
    const double d[3] = {p.c[0] - com[0], p.c[1] - com[1], p.c[2] - com[2]};
    const double d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j)
        inertia[i * 3 + j] += p.inertia[i * 3 + j] + p.m * ((i == j ? d2 : 0.0) - d[i] * d[j]);
  }
  out.mass = static_cast<float>(total);
  out.centerOfMass = {static_cast<float>(com[0]), static_cast<float>(com[1]),
                      static_cast<float>(com[2])};
  for (int i = 0; i < 9; ++i) out.inertia[i] = static_cast<float>(inertia[i]);
  out.segments = static_cast<int>(parts.size());
  return out;
}

MassProperties humanoidMassProperties(const X3DExecutionContext &ctx,
                                      const x3d::nodes::X3DNode &humanoid) {
  std::vector<SegmentPlacement> placements;
  if (const auto *h = dynamic_cast<const x3d::nodes::HAnimHumanoid *>(&humanoid))
    for (const auto &segment : h->getSegments())
      if (segment) placements.push_back({segment.get(), ctx.worldTransformAny(segment.get())});
  return massProperties(placements);
}

} // namespace x3d::runtime::hanim
