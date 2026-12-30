// X3DVersionFit.hpp — which X3D version a scene's authored content needs.
//
// The node bindings are generated from the newest UOM and hold every node and
// field of every earlier version (ADR-0077). Each node type reports the version
// that introduced it (X3DNode::introducedIn()) and each reflected field carries
// its own (FieldInfo::since). This pass compares the authored content with the
// version a document declares, so a 4.0 file that uses EnvironmentLight or
// IndexedFaceSet.tangent is reported instead of passing silently.
#ifndef X3D_RUNTIME_VERSION_FIT_HPP
#define X3D_RUNTIME_VERSION_FIT_HPP

#include "FieldRead.hpp"
#include "NodeTypeChecks.hpp"
#include "X3DDocument.hpp"
#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_set>
#include <vector>

namespace x3d::nodes {
class HAnimHumanoid;
class HAnimMotion;
class X3DEnvironmentalSensorNode;
} // namespace x3d::nodes

namespace x3d::runtime {

using core::X3DVersion;

/// Parse an X3D version token ("4.0", "3.3"). nullopt if it isn't MAJOR.MINOR.
std::optional<X3DVersion> parseX3DVersion(const std::string &token);

/// One authored node type or field that needs a version newer than some floor.
struct VersionUse {
  std::string node;  // node type name
  std::string field; // empty for the node type itself
  X3DVersion since;
  std::uint32_t line = 0; // of the first node that uses it, 0 if unknown

  std::string label() const { return field.empty() ? node : node + "." + field; }
  friend bool operator<(const VersionUse &a, const VersionUse &b) {
    return std::tie(a.node, a.field) < std::tie(b.node, b.field);
  }
};

namespace version_fit_detail {

/// The reflected field a ROUTE or IS endpoint names, with the set_ / _changed
/// aliases of an inputOutput field resolved.
std::optional<core::FieldInfo> endpointField(const nodes::X3DNode &node,
                                              const DynamicFieldStore &store,
                                              const std::string &name);

struct Collector {
  X3DVersion floor;
  std::set<VersionUse> uses;
  std::unordered_set<const nodes::X3DNode *> seen;
  validation_detail::NodeTypeChecks<nodes::HAnimHumanoid, nodes::HAnimMotion,
                                    nodes::X3DEnvironmentalSensorNode>
      checks;

  /// A field use, listed only when it is newer than both the floor and the
  /// node type (the node's own entry covers fields as old as the type).
  void field(const nodes::X3DNode &node, const core::FieldInfo &f);

  void endpoint(const nodes::X3DNode &node, const std::string &name,
                const DynamicFieldStore &store);
  void endpoint(const std::shared_ptr<nodes::X3DNode> &node,
                const std::string &name, const DynamicFieldStore &store) {
    if (node) endpoint(*node, name, store);
  }

  /// The type, fields and values of `n` alone. `wrote(field)` tells whether its
  /// document gives a field that holds no nodes.
  template <class Wrote>
  void own(const nodes::X3DNode &n, Wrote &&wrote) {
    type(n);
    for (const auto &f : n.fields()) {
      if (!(floor < f.since)) continue;
      if (!f.isNode() ? wrote(f) : holdsNode(n, f)) field(n, f);
    }
  }

  /// `n` and the nodes below it.
  void node(const std::shared_ptr<nodes::X3DNode> &n,
            const AuthoredScalarFields &authored);

  /// The nodes that a PROTO instance passes to its fields.
  void passed(const ProtoInstance &instance, const AuthoredScalarFields &authored);

  /// The descriptions of IMPORT and EXPORT, and the PROTO declarations.
  void statements(const Scene &scene);

private:
  void type(const nodes::X3DNode &n);
  static bool holdsNode(const nodes::X3DNode &n, const core::FieldInfo &f);
};

/// The node a DEF name labels among `roots` and their descendants (PROTO
/// bodies have their own DEF scope, with no table of their own).
std::shared_ptr<nodes::X3DNode>
findDef(const std::vector<std::shared_ptr<nodes::X3DNode>> &roots,
        const std::string &def);

} // namespace version_fit_detail

/// Authored node types, fields and values newer than `floor`, one entry per
/// distinct use, sorted by name, with the line of its first node. A field is listed only when it is newer than
/// its node type too (IndexedFaceSet.tangent, not EnvironmentLight.intensity).
/// Walks the scene graph and every PROTO declaration body. A field counts when
/// a reader recorded it (Scene::authoredScalarFields, or the declaration's own
/// set for a PROTO body), when a node-valued field holds a node, or when a
/// ROUTE or IS connection names it; generated defaults never count.
std::vector<VersionUse> versionUsesAbove(const Scene &scene,
                                         X3DVersion floor);

/// Give fields whose default changed between versions the default of the
/// version a document declares, when the document leaves them out. Run by
/// the parse front door before PROTO expansion. Two fields qualify:
///
/// | Field | Before | Since |
/// |---|---|---|
/// | TextureProjector.upVector | 0 0 1 | 0 1 0 in X3D 4.1 |
/// | SpotLight.beamWidth | pi/4 | 3 pi/16 in X3D 4.0 |
///
/// The writers always write these two (codec::defaultVariesByVersion).
/// An undeclared version reads as the 3.0 floor, like the rest of the read.
/// A VRML97 file keeps the VRML97 defaults its reader applied.
void applyVersionDefaults(X3DDocument &doc);

/// The lowest X3D version whose node and field set covers the authored content
/// (never below 3.0, the earliest X3D version).
X3DVersion requiredVersion(const Scene &scene);

/// Add a ReaderWarning{Version} for each authored node type or field newer than
/// the version `doc` declares. Silent for an undeclared version (the readers
/// then read as 3.0, which says nothing about the author's intent) or one that
/// is not MAJOR.MINOR.
void collectVersionWarnings(X3DDocument &doc);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_VERSION_FIT_HPP
