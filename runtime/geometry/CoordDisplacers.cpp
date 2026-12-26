#include "CoordDisplacers.hpp"

#include "GeometryFields.hpp"
#include "Vec3.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/CoordinateDouble.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/HAnimSite.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace x3d::runtime::extract {

using nodes::HAnimDisplacer;
using nodes::HAnimSegment;
using nodes::HAnimSite;

bool displaceCoordOwnerPoints(const X3DNode &owner, const X3DNode &coordNode,
                              std::vector<SFVec3f> &points) {
  if (auto *humanoid=dynamic_cast<const nodes::HAnimHumanoid *>(&owner)) {
    // The joints move the binding pose, so generated normals belong to it too.
    if (humanoid->getSkinCoord().get()!=&coordNode) return false;
    std::vector<SFVec3f> bind;
    const X3DNode *source=humanoid->getSkinBindingCoords().get();
    if (auto *c=dynamic_cast<const nodes::Coordinate *>(source)) bind=c->getPoint();
    else if (auto *d=dynamic_cast<const nodes::CoordinateDouble *>(source))
      for (const auto &p : d->getPoint()) bind.push_back({float(p.x),float(p.y),float(p.z)});
    if (bind.size()!=points.size()) return false; // compileBinding reports it.
    points=std::move(bind);
    return true;
  }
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

Aabb displacedPointBounds(const X3DNode &geom, const X3DNode &owner,
                          const geo::GeoProjection &projection) {
  Aabb box;
  const auto coord=geombounds::getNode(geom,"coord");
  if (!coord) return box;
  auto points=geombounds::getPointsLenient(*coord,"point",projection);
  displaceCoordOwnerPoints(owner,*coord,points);
  for (const auto &p : points) box.expand(p);
  return box;
}

} // namespace x3d::runtime::extract
