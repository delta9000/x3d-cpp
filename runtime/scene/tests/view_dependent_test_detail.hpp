#pragma once

#include "scene_test_helpers.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::test::view_dependent_detail {

template <class T>
T getF(const std::shared_ptr<nodes::X3DNode> &n, const char *nm, T def = T{}) {
  for (auto &f : n->fields()) if (f.x3dName == nm && f.get) return std::any_cast<T>(f.get(*n));
  return def;
}

inline std::shared_ptr<nodes::X3DNode> localGeoOrigin() {
  auto origin = nodes::createX3DNode("GeoOrigin");
  setF(origin, "geoSystem", std::any(std::vector<std::string>{"GC"}));
  setF(origin, "geoCoords", std::any(core::SFVec3d{6378137, 0, 0}));
  setF(origin, "rotateYUp", std::any(core::SFBool{true}));
  return origin;
}

} // namespace x3d::test::view_dependent_detail
