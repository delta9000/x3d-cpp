// X3DScene.hpp
// Hand-written runtime model for the X3D <Scene> statement.
#ifndef X3D_RUNTIME_SCENE_HPP
#define X3D_RUNTIME_SCENE_HPP

#include "CoreTypes.hpp"
#include "DynamicField.hpp"
#include "FieldRead.hpp"
#include "InlineResolver.hpp"
#include "X3DImportExport.hpp"
#include "X3DAuthoredScalarFields.hpp"
#include "X3DHeader.hpp"
#include "X3DProto.hpp"
#include "X3DRoute.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

enum class Profile;

/// A base URL shared by the nodes that came from one document: copies share the
/// characters. Reads convert to `const std::string &`. A default one is unknown,
/// which is not the same as a base known to be empty (the working directory).
class SharedUrl {
public:
  SharedUrl() = default;
  explicit SharedUrl(std::string url)
      : url_(std::make_shared<const std::string>(std::move(url))) {}
  SharedUrl &operator=(std::string url) { return *this = SharedUrl(std::move(url)); }
  const std::string &str() const {
    static const std::string none;
    return url_ ? *url_ : none;
  }
  operator const std::string &() const { return str(); }
  bool empty() const { return str().empty(); }
  bool known() const { return url_ != nullptr; }
  friend bool operator==(const SharedUrl &a, const SharedUrl &b) { return a.str() == b.str(); }
  friend bool operator==(const SharedUrl &a, const std::string &b) { return a.str() == b; }

private:
  std::shared_ptr<const std::string> url_;
};

/**
 * @brief The root <Scene> of an X3D document.
 * @details Holds the scene graph (root nodes), the DEF symbol table that gives
 *          nodes their identity, the list of ROUTEs, the PROTO/ExternPROTO
 *          declarations visible at scene scope, and IMPORT/EXPORT statements.
 *
 *          DEF / USE semantics: a node introduced with a DEF is registered in
 *          `defs` keyed by its DEF name. A USE reference resolves to the same
 *          std::shared_ptr<X3DNode> via `resolve()`, so the graph shares node
 *          identity rather than cloning. Codecs emit a `DEF` attribute the
 *          first time a shared node is written and a `USE` attribute thereafter.
 */
class Scene {
public:
  // Fresh scenes are independent. Shallow copies deliberately alias both graph
  // and author-field values; use an explicit graph clone for independent worlds.
  std::shared_ptr<DynamicFieldStore> authorFields = std::make_shared<DynamicFieldStore>();

  // Root-level children of the scene (MFNode).
  std::vector<std::shared_ptr<X3DNode>> rootNodes;

  // DEF symbol table: DEF name -> the shared node it labels.
  std::unordered_map<std::string, std::shared_ptr<X3DNode>> defs;

  // Event ROUTEs at scene scope.
  std::vector<Route> routes;

  // Prototype declarations at scene scope.
  std::vector<std::shared_ptr<ProtoDeclaration>> protoDeclarations;
  std::vector<std::shared_ptr<ExternProtoDeclaration>> externProtoDeclarations;

  // ProtoInstances encountered at scene scope, retained as structural data
  // for expansion and round-tripping. Reader-authored instances also have
  // template nodes in their exact scene graph slots.
  std::vector<ProtoInstance> protoInstances;

  // An authored placement template is a node slot; the matching structural
  // record remains the source for name, DEF, and fieldValues before expansion.
  const ProtoInstance *instanceAtPlacement(const X3DNode *node) const;

  // Body-internal ROUTEs of expanded instances, pre-resolved to concrete
  // endpoints (proto-local DEF scope; not registered in `defs`).
  std::vector<ResolvedProtoRoute> resolvedProtoRoutes;
  std::vector<DeferredProtoRoute> deferredProtoRoutes;

  // Non-rendered peers of expanded PROTO bodies stay live (§4.4.4.3).
  std::vector<std::shared_ptr<X3DNode>> protoPeerNodes;
  // Peers participate in the primary node's StaticGroup scope even though
  // they are absent from the render hierarchy.
  struct ProtoPeerPlacement {
    std::weak_ptr<X3DNode> primary;
    std::weak_ptr<X3DNode> peer;
  };
  std::vector<ProtoPeerPlacement> protoPeerPlacements;
  // Peers whose primary is outside the scene (SceneFragment.hpp): an instance
  // made at run time and not placed yet, or one that was removed. They join the
  // scene when the primary does, and go with it if it never does.
  struct PendingProtoPeer {
    std::weak_ptr<X3DNode> primary;
    std::shared_ptr<X3DNode> peer;
  };
  std::vector<PendingProtoPeer> pendingProtoPeers;
  // The scene topology syncProtoPeers() last checked the placements against.
  std::uint64_t protoPeersCheckedAt = 0;
  // The keys that instances which can go have in expandedSources and
  // protoRedirects, with the node each one stands for: those made at run time
  // (created, or filled in when their EXTERNPROTO file arrived) and those of the
  // document or of an Inline that were removed from the scene.
  std::unordered_map<X3DNode *, std::weak_ptr<X3DNode>> runtimeInstances;
  std::size_t runtimeInstancesScanAt = 0; // their number that starts the next scan for unowned ones

  // Fetched-source diagnostics waiting for the parent expansion/session to
  // append them to X3DDocument::inlineWarnings. Drained after each session tick.
  std::vector<InlineWarning> pendingInlineWarnings;

  // InlineGeometry replaces its Shape.geometry slot. Writers use this map
  // to emit the authored InlineGeometry. Inline itself stays in its slot.
  std::unordered_map<X3DNode *, std::shared_ptr<X3DNode>> expandedInlines;

  // Inline and InlineGeometry nodes whose loader answered pending
  // (InlinePendingError): still loading, not failed. InlineRuntimeSystem asks
  // again each tick and LoadSensor reports them as loading.
  std::unordered_set<const X3DNode *> pendingInlines;
  // Inlines refused because their url leads back to a document they stand in,
  // with those urls. InlineRuntimeSystem does not ask for them again: a loader
  // that no longer knows how it got here would load one more round (ADR-0070).
  std::map<std::weak_ptr<X3DNode>, std::vector<std::string>,
           std::owner_less<std::weak_ptr<X3DNode>>> refusedInlines;
  // Resume the pending candidate without reloading earlier entries.
  // The cursor is tied to the authored list.
  struct InlineFallbackCursor {
    std::vector<std::string> urls;
    std::size_t candidate = 0;
    bool rejectedCapabilities = false;
    std::optional<UnreadableDocument> unreadable = {};
  };
  std::unordered_map<const X3DNode *, InlineFallbackCursor> pendingInlineFallbacks;
  /// EXTERNPROTO candidate URLs whose bytes were pending during expansion, in
  /// first-seen order. Their instances stay unexpanded; see ProtoPendingError.
  std::vector<std::string> pendingExternProtos;
  // Reader-authored instances that still have a live placeholder. The
  // placementTemplate in each copy is weak so removal can cancel the fetch.
  struct ExternCandidate {
    std::shared_ptr<ExternProtoDeclaration> declaration;
    std::string base;
    std::size_t index = 0;
    std::optional<UnreadableDocument> unreadable = {}; // met before `index`
  };
  struct ProtoExpansionFrame {
    std::shared_ptr<ProtoDeclaration> declaration;
    // Origin for a declaration returned without provenance by a custom
    // resolver when the chosen candidate is known.
    std::string candidateDocument;
  };
  struct PendingExternInstance {
    ProtoInstance instance;
    std::string pendingUrl;
    ExternCandidate candidate;
    std::vector<ProtoExpansionFrame> activeDeclarations;
    int depth = 0;
    // Made at run time and not placed in the scene yet: it waits as long as
    // its placeholder lives.
    bool unplaced = false;
  };
  std::vector<PendingExternInstance> pendingExternInstances;
  // A mounted Inline retains its own loader and ancestry for deferred PROTOs.
  ProtoDeclarationResolver pendingProtoResolver;

  bool canResumeExternProtos() const;

  // Internal ROUTEs of expanded Inlines, pre-resolved against the child scene's
  // own DEF scope (never registered in this scene's `defs`). The bridge
  // registers these directly. Reuses ResolvedProtoRoute (same endpoint shape).
  std::vector<ResolvedProtoRoute> resolvedInlineRoutes;

  // The child Scene each Inline expanded to, keyed by the original Inline node.
  // Retained so an <IMPORT inlineDEF=... importedDEF=...> can resolve the
  // imported name against the child's exported/DEF'd node (§9.2 cross-Inline
  // escape hatch) without leaking the child's whole DEF table.
  // Keep the mounting node alive even if its last authored placement is removed.
  struct NodeAddressLess {
    using is_transparent = void;
    bool operator()(const auto &a, const auto &b) const {
      return std::less<const X3DNode *>{}(std::to_address(a), std::to_address(b));
    }
  };
  using InlineScenes = std::map<SFNode, std::shared_ptr<Scene>, NodeAddressLess>;
  InlineScenes expandedInlineScenes;

  // Interface fields -> IS-mapped body endpoints, keyed by the expanded primary
  // node pointer then the interface field name. The bridge consults this to
  // redirect external routes that target an instance.
  std::unordered_map<X3DNode *,
                     std::unordered_map<std::string, std::vector<ProtoRedirect>>>
      protoRedirects;

  // Expanded primary node -> its source ProtoInstance, for <ProtoInstance>
  // round-trip on write. Scene-side so the generated X3DNode is untouched.
  std::unordered_map<X3DNode *, ProtoInstance> expandedSources;
  // Profile diagnostics retained from selected external definitions. A local
  // wrapper can replace the external instance in expandedSources when both
  // instances use the same concrete primary.
  std::set<std::string> externalProtoDefinitionDepthIssues;

  // Authored child-field order (round-trip fidelity): per parent node, the order
  // its node-child fields were first populated during read. Round-trip writers
  // replay this so a node shared across fields (e.g. HAnimHumanoid skeleton vs
  // joints) keeps its authored DEF placement instead of falling back to static
  // field-declaration order. Absent/empty => writers use declaration order.
  // Scene-side so the generated X3DNode is untouched.
  std::unordered_map<const X3DNode *, std::vector<std::string>> childFieldOrder;

  // Record `field` as authored on `parent` (first-touch order, de-duplicated).
  void recordChildField(const X3DNode *parent, const std::string &field);

  // Unknown-type child nodes the parent has no field for (a vendor extension
  // element under an IndexedFaceSet): kept here, per parent, so the XML,
  // ClassicVRML and JSON writers can re-emit them. See runtime::UnknownNode.
  std::unordered_map<const X3DNode *, std::vector<std::shared_ptr<X3DNode>>>
      opaqueChildren;

  // IMPORT / EXPORT statements.
  std::vector<Import> imports;
  std::vector<Export> exports;

  // Source declarations remain available when an Inline resolver returns only
  // its Scene. A scene built through the API may have no source declarations.
  std::optional<Profile> sourceProfile;
  std::optional<core::X3DVersion> sourceVersion;
  std::vector<Component> sourceComponents;

  // Snapshot of UNIT declarations in this Scene's source document. Empty means
  // no UNIT was authored there. Writers continue to serialize X3DDocument::head.
  std::vector<Unit> sourceUnits;

  // Scalar fields explicitly accepted by a reader, including values equal to
  // generated defaults. Node identity is weak so marks cannot follow a reused
  // raw address or retain a source scene.
  AuthoredScalarFields authoredScalarFields;

  // Runtime normalization is per field and follows shared node identity. Marks
  // survive repeated builds and separate execution contexts without owning nodes.
  AuthoredScalarFields normalizedUnitFields;

  // Writers cannot mix normalized values with retained authored UNIT metadata.
  // Shared with shallow copies, whose nodes alias this scene's mutable graph.
  std::shared_ptr<bool> hasNormalizedUnitValues = std::make_shared<bool>(false);

  // URL provenance follows weak node identity without changing authored URLs.
  // PROTO clones and retained Inline scenes preserve their source directory.
  std::map<std::weak_ptr<X3DNode>, SharedUrl,
           std::owner_less<std::weak_ptr<X3DNode>>> nodeBaseUrls;

  /// What the relative urls of `node` resolve against: its document's base, or
  /// `fallback` when it is not known, as for a document parsed without one.
  const std::string &baseUrlOf(const std::weak_ptr<X3DNode> &node, const std::string &fallback) const;

  // Asset-loaded Inline nodes retain a value-owned loader with their source
  // ancestry. Deferred runtime loads therefore use the same policy/cycle guard.
  std::map<std::weak_ptr<X3DNode>,
           std::function<std::shared_ptr<Scene>(const std::vector<std::string> &,
                                                const std::string &)>,
           std::owner_less<std::weak_ptr<X3DNode>>> deferredInlineResolvers;

  // PROTO body clones retain the declaration's units. IS scalar targets carry
  // the supplied value's source units; dimensions belong to the concrete target.
  std::map<std::weak_ptr<X3DNode>,
           std::unordered_map<std::string, std::vector<Unit>>,
           std::owner_less<std::weak_ptr<X3DNode>>> unitFieldSources;

  // Values initialized through IS keep the node declaration's 4.0 profile,
  // even if the instance lives in a document with a different profile.
  std::map<std::weak_ptr<X3DNode>, Profile,
           std::owner_less<std::weak_ptr<X3DNode>>> protoInitialValueProfiles;

  /**
   * @brief Drop the weak-keyed records above whose node is destroyed.
   * @details A record keeps its node's allocation, so scenes that gain and
   *          lose nodes while they run call this. It scans once the records
   *          have doubled since the last scan and does nothing before that.
   */
  void dropDeadNodeRecords();

  /**
   * @brief Register a node under a DEF name (overwrites any prior binding).
   * @return The same shared_ptr, for convenience.
   */
  std::shared_ptr<X3DNode> define(const std::string &name,
                                  std::shared_ptr<X3DNode> node);

  /**
   * @brief Resolve a USE reference to the shared node bound to a DEF name.
   * @return The shared node, or nullptr if the DEF name is unknown.
   */
  std::shared_ptr<X3DNode> resolve(const std::string &defName) const;

  /**
   * @brief Add a root node and, if it carries a DEF, register it.
   */
  void addRootNode(std::shared_ptr<X3DNode> node);

  /**
   * @brief Look up a prototype declaration by name (local first, then extern).
   * @return nullptr if no declaration with that name exists in this scene.
   */
  std::shared_ptr<ProtoDeclaration> findProto(const std::string &name) const;

  // Register a reader-authored declaration. A nested declaration replaces an
  // inherited name in this Scene's copied tables, including across PROTO and
  // EXTERNPROTO kinds. The enclosing Scene and instances already bound to a
  // declaration keep their shared_ptrs.
  void declareProto(std::shared_ptr<ProtoDeclaration> decl);

  void declareExternProto(std::shared_ptr<ExternProtoDeclaration> decl);

  /**
   * @brief Populate each Route's resolved from/to weak_ptrs from the DEF table.
   * @details Routes that reference unknown (or IMPORTed/external) DEF names are
   *          left with empty weak_ptrs; their DEF-name strings remain valid for
   *          serialization.
   */
  void resolveRoutes();

private:
  std::size_t nodeRecordsScanAt_ = 0; // see dropDeadNodeRecords()
};

// A loaded Inline contributes its child scene roots to the runtime graph.
// The traversal edge has no accessor and is absent from reflected fields.
const MFNode *inlineRoots(const Scene::InlineScenes &scenes, const X3DNode &node);

template<class Visit>
void forEachInlineChild(const Scene::InlineScenes &scenes, const X3DNode &node, Visit &&visit) {
  if (const auto *roots = inlineRoots(scenes, node)) {
    static const FieldInfo content{"children", X3DFieldType::MFNode, AccessType::InitializeOnly,
                                   {}, {}, {}, {}, {}};
    for (const auto &child : *roots)
      if (child) visit(content, child);
  }
}

template<class Visit>
void forEachSceneChild(const Scene::InlineScenes &scenes, const X3DNode &node, Visit &&visit) {
  forEachChildNode(node, visit);
  forEachInlineChild(scenes, node, visit);
}

/// Visit the nodes in the author fields of a shader node, such as a texture that
/// a ComposedShader samples. Nothing for a node of another type: what a Script
/// field names is not content of the Script. A caller that walks a whole scene
/// can skip the calls when store.hasNodeFields() is false.
void forEachShaderFieldNode(const DynamicFieldStore &store, const X3DNode &node,
                            const std::function<void(const std::shared_ptr<X3DNode> &)> &visit);

// An Inline's child scene establishes a local light and fog scope.
bool hasChildScope(const X3DNode &node);

// Secondary PROTO roots in body order, keyed by the primary's scene placement.
using ProtoPeersByPrimary =
    std::unordered_map<const X3DNode *, std::vector<const X3DNode *>>;

ProtoPeersByPrimary protoPeersInSceneOrder(const Scene &scene);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCENE_HPP
