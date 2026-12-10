// runtime/X3DProtoExpand.hpp
#ifndef X3D_RUNTIME_PROTO_EXPAND_HPP
#define X3D_RUNTIME_PROTO_EXPAND_HPP

#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "FieldTypeMatch.hpp"
#include "DynamicField.hpp"
#include "RecursionLimits.hpp"
#include "X3DProtoClone.hpp"
#include "X3DProtoFieldOrder.hpp"
#include "X3DScene.hpp"
#include "parse/X3DProtoResolver.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <functional>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

/// Recursion/cycle guard threaded through nested expansion.
struct ExpandGuard {
  int depth = 0;
  int maxDepth = 32;
  std::vector<Scene::ProtoExpansionFrame> activeDeclarations;
};

namespace proto_detail {
/// RAII depth bump for a nested expandInstance call — decrements even if the
/// recursive call throws, so sibling instances are not falsely depth-capped.
struct DepthScope {
  ExpandGuard &g;
  explicit DepthScope(ExpandGuard &guard) : g(guard) { ++g.depth; }
  ~DepthScope() { --g.depth; }
};

// Lives for one expansion transaction. Owning keys keep caller-authored USE
// targets alive and prevent address reuse while multiple outer instances share
// the same caller fieldValue graph.
struct ExpandContext {
  std::optional<Scene::ExternCandidate> resumeExtern;
  bool replaceOnly = false;
  std::map<std::shared_ptr<X3DNode>, std::shared_ptr<X3DNode>,
           std::owner_less<std::shared_ptr<X3DNode>>> callerResults;
  std::set<std::shared_ptr<X3DNode>,
           std::owner_less<std::shared_ptr<X3DNode>>> activeCallerTemplates;
  std::set<std::shared_ptr<X3DNode>,
           std::owner_less<std::shared_ptr<X3DNode>>> visitedCallerNodes;
};
} // namespace proto_detail

namespace proto_detail {

template <class Visit>
void forEachAuthoredStatement(const ProtoBody &body, Visit &&visit) {
  for (const auto &statement : body.statements) visit(statement);
  for (const auto &[parent, statements] : body.nodeStatements)
    if (!parent.expired())
      for (const auto &statement : statements) visit(statement);
}

void collectDefinitionDepthIssues(const ProtoDeclaration &decl, Profile profile,
                                  std::set<std::string> &issues);

std::optional<FieldInfo> findIsBodyField(const X3DNode &n,
                                 const std::string &name,
                                 AccessType interfaceAccess,
                                 const DynamicFieldStore &store);

const ProtoField *interfaceField(const ProtoDeclaration &d,
                                 const std::string &name);

/// Resolve the body endpoint of an IS connection on a nested PROTO instance.
const ProtoField *findNestedIsField(const std::vector<ProtoField> &fields,
                                    const std::string &name, AccessType outerAccess);

const ProtoFieldValue *instanceValue(const ProtoInstance &inst,
                                      const std::string &name);

void setInstanceFieldValue(ProtoInstance &inst, ProtoFieldValue &&fv);

/// Resolve the effective forwarded value for interface field `pf`. A present
/// node fieldValue is an override even when its node list is empty (NULL/[]).
/// Returns false when a scalar/event field has no supplied value.
bool resolveForwardedValue(const ProtoFieldValue *override_,
                           const ProtoField &pf, ProtoFieldValue &out);

/// Splice `primary` into `parent`'s `field` slot (SFNode set / MFNode append).
/// Empty field => the node's default containerField.
void attachToParent(const std::shared_ptr<X3DNode> &parent,
                    const std::string &field,
                    const std::shared_ptr<X3DNode> &primary);

// Caller-owned ordinary nodes keep their identity. Replace only successful
// wrapper children; an unresolved wrapper stays in the graph for round-trip.
std::shared_ptr<X3DNode> materializeCallerNode(
    const std::shared_ptr<X3DNode> &source, Scene &scene,
    const x3d::codec::ProtoDeclarationResolver &resolver,
    const std::string &baseUrl, ExpandGuard &guard,
    std::vector<ProtoWarning> &warnings, ExpandContext &context);

} // namespace proto_detail

/// Expand a single instance into its primary cloned node. Local declarations
/// only at this stage. Returns null if no declaration is available.
std::shared_ptr<X3DNode>
expandInstance(ProtoInstance &inst, Scene &scene,
               const x3d::codec::ProtoDeclarationResolver &resolver,
               const std::string &baseUrl,
               ExpandGuard &guard, std::vector<ProtoWarning> &warnings,
               proto_detail::ExpandContext *context = nullptr);

/// ADR-0033 fallback: an instance of a quarantined built-in-shadowing PROTO
/// becomes the built-in node, its fieldValues applied to same-named fields.
std::shared_ptr<X3DNode> instantiateBuiltin(const ProtoInstance &inst,
                                            std::vector<ProtoWarning> &warnings,
                                            AuthoredScalarFields *authored);

/// Expand every captured ProtoInstance in `scene`, splicing primaries into
/// place. Front-door entry point. Collects diagnostics into `warnings`.
void expandScene(Scene &scene,
                 const x3d::codec::ProtoDeclarationResolver &resolver,
                 const std::string &baseUrl,
                 std::vector<ProtoWarning> &warnings);

struct ExternProtoSplice {
  std::shared_ptr<X3DNode> placeholder;
  std::shared_ptr<X3DNode> primary;
};

/// Replace placeholders in a scene that shares the instance's placements
/// or IMPORT aliases. A mounted Inline and its source scene hold both.
void spliceExternPlacements(Scene &scene, const std::vector<ExternProtoSplice> &splices);

/// Retry pending external instances that still belong to the running scene.
std::vector<ExternProtoSplice> retryPendingExterns(
    Scene &scene, const x3d::codec::ProtoDeclarationResolver &resolver,
    const std::string &baseUrl, std::vector<ProtoWarning> &warnings,
    const std::function<bool(const X3DNode *)> &isLive);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PROTO_EXPAND_HPP
