// Typed reflection reads shared by scene traversal, events and extraction.
#ifndef X3D_RUNTIME_GEOMETRY_FIELDS_HPP
#define X3D_RUNTIME_GEOMETRY_FIELDS_HPP

#include "CoreTypes.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <any>
#include <cassert>
#include <memory>
#include <typeinfo>
#include <vector>

namespace x3d::runtime {
namespace geo { class GeoProjection; }

namespace geombounds {

// Outcome of a reflection field read. Distinguishes an absent field
// (returning a default is correct) from a field that is present but stored as a
// different type than requested (a caller-side contract violation — e.g. reading
// an SFVec3d `position` as SFVec3f — which must be surfaced, not silently hidden).
enum class FieldRead { Ok, Absent, TypeMismatch };

// Classify + read field `name` into `out`. `out` is assigned only on Ok.
template <class T>
FieldRead readField(const X3DNode &n, const char *name, T &out) {
  for (const auto &f : n.fields())
    if (f.x3dName == name) {
      if (!f.get) return FieldRead::Absent; // no getter -> treat as absent
      // Borrow the stored value when the field has one of type T: no boxing.
      if (f.view) {
        const FieldView fv = f.view(n);
        if (fv.data && fv.type && *fv.type == typeid(T)) {
          out = *static_cast<const T *>(fv.data);
          return FieldRead::Ok;
        }
      }
      std::any v = f.get(n);
      if (const T *p = std::any_cast<T>(&v)) { out = *p; return FieldRead::Ok; }
      return FieldRead::TypeMismatch;
    }
  return FieldRead::Absent;
}

// Safe reflection read: returns dflt when the field is absent. A field that is
// present but of the wrong type is a programming error (the caller asked for the
// wrong T): assert in debug builds so tests fail loud; in release, degrade to the
// default so production stays graceful. See FieldRead above.
template <class T>
T getField(const X3DNode &n, const char *name, T dflt) {
  switch (readField(n, name, dflt)) {
    case FieldRead::Ok:           return dflt; // readField wrote the value into dflt
    case FieldRead::Absent:       return dflt;
    case FieldRead::TypeMismatch:
      assert(false && "getField: field present but stored type != requested type");
      return dflt;
  }
  return dflt;
}

// Read single- or double-precision values, narrowing doubles to floats.
SFVec3f getVec3fLenient(const X3DNode &n, const char *name, SFVec3f dflt);
float getFloatLenient(const X3DNode &n, const char *name, float dflt);
std::vector<float> getFloatsLenient(const X3DNode &n, const char *name);

// GeoCoordinate points use the supplied projection. Other doubles are narrowed.
std::vector<SFVec3f> getPointsLenient(const X3DNode &n, const char *name,
                                      const geo::GeoProjection &projection);

std::shared_ptr<X3DNode> getNode(const X3DNode &n, const char *name);
bool hasField(const X3DNode &n, const char *name);

// The SFNode `geometry` of a Shape-like node. Null when the node has no such
// field or its `geometry` is an MFNode (RigidBody, NurbsSet).
std::shared_ptr<X3DNode> sfGeometry(const X3DNode &n);

} // namespace geombounds
} // namespace x3d::runtime

#endif // X3D_RUNTIME_GEOMETRY_FIELDS_HPP
