// PickSensorSystem.hpp — the §38 Picking component's pick sensors.
// LinePickSensor, PointPickSensor, PrimitivePickSensor and VolumePickSensor
// test their own `pickingGeometry` against the shapes under `pickTarget` each
// tick (they are not pointer-driven, unlike §20's TouchSensor). The scene is
// walked once per tick to place every target instance (a DEF/USE target is
// tested at every place it appears) and to collect the PickableGroups above
// it; then each sensor:
//   - filters candidate shapes by the `pickable` and `objectType` of the
//     PickableGroups and the Layer or LayoutLayer above them (§35.3.1) against
//     its own `objectType` under `matchCriterion` (§38.3.1, §38.3.2);
//     a nested pick sensor's targets are not candidates of an outer one, and
//     a hit inside an Inline reports the Inline (§38.2.3);
//   - tests each candidate by `intersectionType`: BOUNDS against the target
//     geometry's bounding box, GEOMETRY (and any other value) against the
//     geometry itself;
//   - orders the picked geometry by `sortOrder` (ANY, CLOSEST, ALL,
//     ALL_SORTED; another value acts as CLOSEST) with each sensor's §38.4
//     distance, and posts isActive, pickedGeometry and the sensor's picked
//     point outputs (in the sensor's local frame) when they change.
// Exact tests: line segments against analytic primitives and triangles (every
// crossing along the segment), points inside primitives or closed meshes
// (ray parity), primitive and convex-hull volumes against primitives,
// triangles, segments and boxes by GJK (ConvexOverlap.hpp).
// namespace x3d::runtime.
#ifndef X3D_RUNTIME_PICK_SENSOR_SYSTEM_HPP
#define X3D_RUNTIME_PICK_SENSOR_SYSTEM_HPP

#include "CoreTypes.hpp"
#include "Mat4.hpp"
#include "RenderItemRefs.hpp"
#include "X3DSystem.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

class Scene;
struct Aabb;
namespace convex { struct Volume; }

/**
 * @brief Drives the X3D pick sensors (§38): Line, Point, Primitive and Volume
 *        pick sensors, with PickableGroup and layer filtering.
 */
class PickSensorSystem : public System {
public:
  explicit PickSensorSystem(const Scene *scene = nullptr);
  void attach(X3DNode *node, X3DExecutionContext & /*ctx*/) override;
  void detach(X3DNode *node, X3DExecutionContext &) override;

  // §38.2.2: "At the start of the next frame any intersections are reported":
  // evaluate the scene the previous frame left, before this tick's inputs.
  void beginTick(double /*now*/, X3DExecutionContext &ctx) override;

private:
  enum class Kind { Line, Point, Primitive, Volume, Other };
  enum class Sort { Any, Closest, All, AllSorted };

  // A geometry and the node whose displacers offset its points here, if any.
  struct Surface {
    const X3DNode *geometry = nullptr;
    const X3DNode *owner = nullptr;
    bool operator==(const Surface &) const = default;
  };
  struct SurfaceHash {
    std::size_t operator()(const Surface &s) const {
      return std::hash<const X3DNode *>{}(s.geometry) * 31 + std::hash<const X3DNode *>{}(s.owner);
    }
  };

  // A shape under a pickTarget, placed in the world.
  struct Candidate {
    X3DNode *geometry = nullptr;
    std::shared_ptr<X3DNode> report; // pickedGeometry entry: the geometry, or its Inline
    Mat4 world;                // geometry local -> world
    std::vector<const X3DNode *> groups; // enclosing PickableGroups and layer, outermost first
    const X3DNode *owner = nullptr; // see Surface
    Surface surface() const { return {geometry, owner}; }
  };

  // Where a pickTarget sits: the frame of its parent and the PickableGroups
  // and layer above it. `excluded` when one of them is not pickable.
  struct Placement {
    Mat4 parentWorld;
    std::vector<const X3DNode *> groups;
    bool excluded = false;
    extract::PathKey parentPath;
  };

  // One picked geometry and what the sensor reports for it.
  struct Picked {
    std::shared_ptr<X3DNode> node;
    float distance = 0.0f;
    std::vector<std::pair<float, SFVec3f>> points; // (distance, sensor-local point)
    std::vector<SFVec3f> normals;                  // parallel to points (Line)
    std::vector<SFVec3f> texCoords;                // parallel to points (Line)
    std::vector<std::size_t> pointIndices;         // picking points inside (Point)
  };

  struct Outputs {
    bool active = false;
    MFNode geometry;
    MFVec3f point, normal, texCoord;
  };

  // A crossing of a line segment with a surface, in the surface's local frame.
  struct SegmentHit {
    float t = 0.0f; // segment parameter in [0, 1]
    SFVec3f normal{0, 0, 0};
    SFVec3f texCoord{0, 0, 0};
  };

  static constexpr std::size_t kMaxVisits = 1u << 20;
  static constexpr std::size_t kMaxDepth = 256;

  // ── Small math helpers ───────────────────────────────────────────────────

  static SFVec3f transposeLinear(const Mat4 &m, const SFVec3f &v);
  static SFVec3f center(const Aabb &b);
  static Aabb transformed(const Aabb &b, const Mat4 &m);
  static bool isPrimitive(const std::string &t);
  static Kind kindOf(const X3DNode &s);
  static convex::Volume primitiveVolume(const X3DNode &g, const Mat4 &world);
  const extract::MeshData &meshOf(const Surface &surface, X3DExecutionContext &ctx);
  Aabb boundsOf(const Surface &surface, X3DExecutionContext &ctx);

  // ── Scene walk ───────────────────────────────────────────────────────────

  template <class F>
  void forEachPickChild(const X3DNode *n, const extract::PathKey &path,
                        const X3DExecutionContext &ctx, F &&f);
  static bool isPickSensor(const X3DNode *n);
  static bool isPickFilter(const X3DNode *n);
  void placeTargets(X3DExecutionContext &ctx);
  void placeWalk(const X3DNode *n, const Mat4 &world, bool excluded,
                 const std::unordered_set<const X3DNode *> &targets,
                 std::vector<const X3DNode *> &path, std::vector<const X3DNode *> &groups,
                 std::size_t &visits, X3DExecutionContext &ctx);
  void gatherCandidates(const std::shared_ptr<X3DNode> &target, X3DExecutionContext &ctx,
                        std::vector<Candidate> &out);
  void gatherWalk(const std::shared_ptr<X3DNode> &node, const Mat4 &world,
                  std::shared_ptr<X3DNode> inlineWrapper,
                  std::vector<const X3DNode *> &groups, std::vector<const X3DNode *> &path,
                  std::size_t &visits, X3DExecutionContext &ctx, std::vector<Candidate> &out);

  // ── objectType matching (§38.3.1, §38.3.2) ───────────────────────────────

  static bool has(const MFString &v, const char *s);
  static bool labelsMatch(const MFString &want, const MFString &have, const std::string &criterion);
  static bool candidateMatches(const Candidate &c, const MFString &want,
                               const std::string &criterion);

  // ── Line tests ───────────────────────────────────────────────────────────

  static std::optional<std::pair<float, float>> coplanarInterval(
      const SFVec3f &a, const SFVec3f &b, const SFVec3f &p0, const SFVec3f &p1,
      const SFVec3f &p2);
  static bool barycentric(const SFVec3f &p, const SFVec3f &p0, const SFVec3f &p1,
                          const SFVec3f &p2, float &u, float &v);
  std::vector<SegmentHit> segmentHits(const Surface &surface, const SFVec3f &a, const SFVec3f &b,
                                      X3DExecutionContext &ctx);

  // ── Point tests ──────────────────────────────────────────────────────────

  bool pointInside(const Surface &surface, const SFVec3f &p, X3DExecutionContext &ctx);
  static bool insideBox(const Aabb &b, const SFVec3f &p);

  // ── Volume tests ─────────────────────────────────────────────────────────

  bool volumeOverlapsGeometry(const convex::Volume &v, const Candidate &c,
                              X3DExecutionContext &ctx);
  convex::Volume hullOf(const X3DNode &geom, const Mat4 &world, X3DExecutionContext &ctx);
  std::vector<SFVec3f> verticesOf(const Candidate &c, X3DExecutionContext &ctx);

  // ── Evaluation ───────────────────────────────────────────────────────────

  static Sort sortOf(const X3DNode &s, Kind kind);
  static Picked &entryFor(std::vector<Picked> &picked, const std::shared_ptr<X3DNode> &node,
                          float distance);
  void evaluate(X3DNode *s, X3DExecutionContext &ctx);
  void post(X3DNode *s, Kind kind, Outputs &last, const Outputs &now, X3DExecutionContext &ctx);
  void pickLine(const X3DNode &geom, const Mat4 &sensorWorld, const Mat4 &sensorInv, bool bounds,
                const std::vector<Candidate> &candidates, std::vector<Picked> &picked,
                X3DExecutionContext &ctx);
  static SFVec3f boxFaceNormal(const Aabb &b, const SFVec3f &p, const SFVec3f &d);
  void pickPoint(const X3DNode &geom, const Mat4 &sensorWorld, bool bounds,
                 const std::vector<Candidate> &candidates, std::vector<Picked> &picked,
                 X3DExecutionContext &ctx);
  void pickPrimitive(const X3DNode &geom, const Mat4 &sensorWorld, bool bounds,
                     const std::vector<Candidate> &candidates, std::vector<Picked> &picked,
                     X3DExecutionContext &ctx);
  void pickVolume(const X3DNode &geom, const Mat4 &sensorWorld, bool bounds,
                  const std::vector<Candidate> &candidates, std::vector<Picked> &picked,
                  X3DExecutionContext &ctx);

  std::vector<X3DNode *> sensors_;
  std::unordered_map<X3DNode *, Outputs> last_;
  const Scene *scene_;
  std::unordered_map<const X3DNode *, std::vector<Placement>> placements_;
  std::unordered_map<Surface, std::shared_ptr<const extract::MeshData>, SurfaceHash> meshes_;
  std::vector<SFVec3f> pointsOf_; // the PointPickSensor being evaluated: its local points
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PICK_SENSOR_SYSTEM_HPP
