---
title: Math core
summary: SF*-native math module (Mat4, Aabb, Ray, Intersect) — no external math library in the core runtime.
tags: [subsystem, math, mat4, aabb, ray, intersect]
updated: 2026-12-22
related:
  - ../../explanation/architecture.md
  - ../../explanation/decisions/0012-no-external-math-lib.md
---

# Math core

## Purpose

The Math Core subsystem provides all geometry and linear-algebra primitives the runtime needs — world-transform composition, axis-aligned bounding volumes, ray construction, and ray-vs-primitive intersection tests. It carries zero external dependencies: no GLM, no Eigen, no third-party headers. Every type is defined over `SFVec3f` and `SFRotation` (the native X3D field types from `X3Dtypes.hpp`), so the math module speaks the same vocabulary as the node layer without an adapter.

## Behavior

The boundary this module owns: anything that takes two or more SF*/MF* values and computes a geometric result belongs here. Anything that reads scene-graph state or drives the event loop does not. Other subsystems import these headers directly; the math layer has no awareness of them.

## Key files

| File | Role |
|---|---|
| `runtime/math/Mat4.hpp` | Column-major 4×4 float matrix. Builders (`identity()`, `translation`, `scale`, `rotation`), multiplication, `transformPoint` (w=1), `transformDirection` (w=0), `inverse` (adjugate form; returns `identity()` on near-singular). Free functions: `transformMatrix` (full X3D `T*C*R*SR*S*SR⁻¹*C⁻¹` composition; a zero `scaleOrientation` angle takes a shorter path with the same result bit for bit) and `rotationFromMatrix` (Shepperd quaternion-from-matrix to `SFRotation`). |
| `runtime/math/Aabb.hpp` | Axis-aligned bounding box (float). Stateful `expand(point)`, `unionWith(Aabb)`, `transformed(Mat4)` (all-8-corners method), `center()`, `size()`, and static factory `fromCenterSize`. Empty box is the union identity. |
| `runtime/math/Vec3.hpp` | `vec3::` free functions on `SFVec3f`: `add`, `sub`, `scale`, `dot`, `cross`, `length`, `normalize` (degenerate input returned unchanged) and `normalizeOrZero` (degenerate input becomes zero; caller picks the threshold). The runtime systems use these instead of private copies. |
| `runtime/math/Ray.hpp` | Origin + direction struct (`SFVec3f` both), plus `pointAt(t)` for evaluating a position along the ray. |
| `runtime/math/Intersect.hpp` | Six free intersection functions returning an `std::optional` (entry parameter `t >= 0`): `rayAabb`, `raySphere`, `rayTriangle`, `rayTriangleBary` (with barycentric (u,v) out-params for texcoord interpolation), `rayCone` (X3D §13.3.2 geometry, `side`/`bottom` flags), `rayCylinder` (X3D §13.3.3 geometry, `side`/`top`/`bottom` flags). The cone and cylinder return `SolidHit`: the entry parameter and the surface hit (`Side`, `Top` or `Bottom`). `rayTube` returns both crossings of an infinite cylinder. The sphere, cone and cylinder quadratics solve in `double`, so a shape much smaller than its distance keeps its radius. |
| `runtime/math/tests/` | Unit test executables: `mat4_test.cpp`, `mat4_inverse_test.cpp`, `aabb_test.cpp`, `intersect_test.cpp`, `vec_math_audit_test.cpp`. |

`Mat4.hpp` has one intra-runtime dependency: `runtime/math/Interpolation.hpp` for the `Quat` type and `quatFromRotation`/`rotationFromQuat` helpers it uses in `Mat4::rotation` and `rotationFromMatrix`. `Vec3.hpp` depends only on `X3Dtypes.hpp`. All other math headers depend only on `Mat4.hpp` (and transitively `X3Dtypes.hpp` and `Interpolation.hpp`).

`rotationFromMatrix` normalizes its extracted quaternion before converting to
axis-angle so float matrix rounding does not erase small rotations.

## Interfaces and seams

### Exposed interface

All types live in `namespace x3d::runtime`. Headers are included directly — there is no umbrella math header.

```cpp
// --- Mat4.hpp ---
struct Mat4 {
  std::array<float, 16> m{};            // column-major; element (r,c) = m[c*4+r]

  static Mat4 identity();
  static Mat4 translation(const SFVec3f &t);
  static Mat4 scale(const SFVec3f &s);
  static Mat4 rotation(const SFRotation &rot);   // via quaternion path

  Mat4   operator*(const Mat4 &b) const;
  SFVec3f transformPoint(const SFVec3f &p) const;     // w=1
  SFVec3f transformDirection(const SFVec3f &d) const; // w=0
  Mat4   inverse() const;   // returns identity() if near-singular (|det|<1e-20)
};

// Full X3D Transform local matrix: T * C * R * SR * S * SR⁻¹ * C⁻¹
Mat4 transformMatrix(const SFVec3f &translation, const SFRotation &rotation,
                     const SFVec3f &scale, const SFVec3f &center,
                     const SFRotation &scaleOrientation);

// Upper-left 3×3 must be a pure rotation (no scale).
SFRotation rotationFromMatrix(const Mat4 &mat);

// --- Aabb.hpp ---
struct Aabb {
  SFVec3f min{0,0,0}, max{0,0,0};
  bool empty = true;

  void    expand(const SFVec3f &p);
  void    unionWith(const Aabb &o);
  Aabb    transformed(const Mat4 &m) const;   // expands all 8 corners
  SFVec3f center() const;
  SFVec3f size() const;
  static Aabb fromCenterSize(const SFVec3f &c, const SFVec3f &s);
};

// --- Ray.hpp ---
struct Ray {
  SFVec3f origin{0,0,0};
  SFVec3f direction{0,0,-1};
  SFVec3f pointAt(float t) const;
};

// --- Intersect.hpp — entry t >= 0 ---
std::optional<float> rayAabb(const Ray &, const Aabb &);
std::optional<float> raySphere(const Ray &, float radius);
std::optional<float> rayTriangle(const Ray &, const SFVec3f &v0, const SFVec3f &v1, const SFVec3f &v2);
std::optional<float> rayTriangleBary(const Ray &, const SFVec3f &v0, const SFVec3f &v1,
                                     const SFVec3f &v2, float &u, float &v);
std::optional<SolidHit> rayCone(const Ray &, float bottomRadius, float height,
                                bool side = true, bool bottom = true);
std::optional<SolidHit> rayCylinder(const Ray &, float radius, float height,
                                    bool side = true, bool top = true, bool bottom = true);
```

`rayTriangle` delegates to `rayTriangleBary` and discards the barycentric
coordinates. Both entry points share the same intersection thresholds and edge
acceptance.

### Seam points

- TransformSystem — `runtime/scene/TransformSystem.cpp` calls `transformMatrix` for every dirty `Transform` node and accumulates world-space `Mat4` down the scene graph.
- BoundsSystem — `runtime/scene/BoundsSystem.cpp` and `runtime/geometry/GeometryBounds.cpp` use `Aabb::expand`, `Aabb::unionWith`, and `Aabb::transformed` to propagate and merge bounding volumes up the hierarchy.
- PickSystem — `runtime/scene/PickSystem.cpp` builds a `Ray` from the pointer state and calls `rayAabb` (broad phase) then `rayTriangle`/`rayTriangleBary`/`raySphere`/etc. (narrow phase) to resolve pick hits for pointing-device sensors.
- Drag sensors — `runtime/events/drag/PlaneDrag.hpp`, `SphereDrag.hpp`, `CylinderDrag.hpp` each import the intersection primitives they need (`raySphere`, `rayTube`, `Mat4::inverse`) to compute drag deltas in sensor-local space.
- In `runtime/extract/`, `RenderPlacement.hpp` defines `RenderItem::worldTransform` and `RenderItemView.hpp` defines `CameraDesc::viewMatrix`. Both are `Mat4` values. `PackedMesh.hpp` stores mesh bounds as an `Aabb`.
- Navigation / viewpoint — `runtime/events/NavigationSystem.cpp`, `ViewpointBindSystem.hpp`, and `ViewpointOffset.hpp` use `Mat4` (including `rotationFromMatrix`) for head-pose composition and viewpoint-offset accumulation.
- Billboard — `runtime/scene/Billboard.hpp` uses `Mat4` to align geometry to the viewer axis.
- ViewDependentSystem — `runtime/events/ViewDependentSystem.cpp` uses `Mat4` for LOD distance and Billboard view-coupling, and `rotationFromMatrix` for sensor orientation.
- LightSystem — `runtime/extract/LightSystem.cpp` uses `transformDirection` / `transformPoint` to bring light direction and position into world space.

The math module has no upward dependencies. It sits at the bottom of the dependency graph.

## Related

- [ADR-0012: No External Math Lib](../../explanation/decisions/0012-no-external-math-lib.md)
- [Architecture overview](../../explanation/architecture.md)
