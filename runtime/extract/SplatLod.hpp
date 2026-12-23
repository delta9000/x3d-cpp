// SplatLod.hpp — screen-space level of detail for X3D 4.1 GaussianSplats
// (ADR-0121). namespace x3d::runtime::extract.
//
// A renderer keeps one SplatHierarchy per splat mesh and calls selectSplats()
// for each view. The result is a set of ordinary splat meshes to project, sort
// and blend in place of the captures. Nothing here reads a clock or keeps state
// between calls: the host decides when to build and how long to keep a hierarchy.
#ifndef X3D_RUNTIME_EXTRACT_SPLAT_LOD_HPP
#define X3D_RUNTIME_EXTRACT_SPLAT_LOD_HPP

#include "Mat4.hpp"
#include "RenderPlacement.hpp"
#include "Splats.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace x3d::runtime::extract {

// A binary tree over the splats of one mesh, independent of placement and
// camera. Node 1 is the root, node i has children 2i and 2i + 1, and the n
// authored splats are nodes n to 2n - 1 in Morton order.
class SplatHierarchy {
public:
  // Throws std::invalid_argument for a mesh without splats or with arrays of
  // different lengths, std::length_error for 2^31 splats or more.
  explicit SplatHierarchy(const MeshData &mesh);

  std::size_t leafCount() const { return leaves_.size(); }
  // The source index of node leafCount() + i.
  std::size_t leaf(std::size_t i) const { return leaves_[i]; }
  // The merged splats, at their node indices. Entry 0 is unused.
  const std::vector<SFVec3f> &centres() const { return centres_; }
  const SplatData &parents() const { return parents_; }
  // Root mean square one-sigma extent of a parent, in local units.
  double extent(std::size_t node) const { return extents_[node]; }

private:
  std::vector<std::uint32_t> leaves_;
  std::vector<SFVec3f> centres_;
  std::vector<double> extents_;
  SplatData parents_;
};

struct SplatLodPlacement {
  const MeshData *mesh = nullptr;            // borrowed for the call
  const SplatHierarchy *hierarchy = nullptr; // built from `mesh`
  Mat4 world = Mat4::identity();
};

struct SplatLodView {
  Mat4 view = Mat4::identity(), projection = Mat4::identity(); // world to eye, eye to clip
  double width = 0, height = 0;                                // viewport, in pixels
  double pixels = 1;                                           // refine splats wider than this, above 0
  std::size_t budget = 0;                                      // most splats over all placements
};

// The cut of the placements for one view, one mesh (positions and splats) per
// placement and in the same order. Placements share the budget. One without
// splats, or past the budget, gets an empty mesh. Throws std::invalid_argument
// for a threshold that is not finite and positive or a hierarchy of another mesh.
std::vector<std::shared_ptr<MeshData>> selectSplats(std::span<const SplatLodPlacement> placements,
                                                    const SplatLodView &view);

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SPLAT_LOD_HPP
