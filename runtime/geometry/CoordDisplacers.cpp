#include "CoordDisplacers.hpp"

#include "Vec3.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/HAnimSite.hpp"

#include <algorithm>
#include <cstddef>

namespace x3d::runtime::extract {

using nodes::HAnimDisplacer;
using nodes::HAnimSegment;
using nodes::HAnimSite;

bool displaceCoordOwnerPoints(const X3DNode &owner, const X3DNode &coordNode,
                              std::vector<SFVec3f> &points) {
  const X3DNode *coord=nullptr;
  const MFNode *displacers=nullptr;
  if (auto *segment=dynamic_cast<const HAnimSegment *>(&owner)) {
    coord=segment->getCoord().get(); displacers=&segment->getDisplacers();
  } else if (auto *site=dynamic_cast<const HAnimSite *>(&owner)) {
    coord=site->getCoord().get(); displacers=&site->getDisplacers();
  }
  if (!displacers || coord!=&coordNode) return false;
  bool changed=false;
  // §26.3.1: the displacements are in the Segment's (or Site's) coordinates.
  for (const auto &n : *displacers) {
    auto *d=dynamic_cast<const HAnimDisplacer *>(n.get());
    if (!d || d->getWeight()==0) continue;
    const auto &ids=d->getCoordIndex();
    const auto &ds=d->getDisplacements();
    for (std::size_t k=0;k<std::min(ids.size(),ds.size());++k)
      if (ids[k]>=0 && std::size_t(ids[k])<points.size()) {
        points[ids[k]]=vec3::add(points[ids[k]],vec3::scale(ds[k],d->getWeight())); changed=true;
      }
  }
  return changed;
}

} // namespace x3d::runtime::extract
