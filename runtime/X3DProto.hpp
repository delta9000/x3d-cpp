// X3DProto.hpp
// Hand-written runtime model for X3D prototypes:
//   <ProtoDeclare> / <ExternProtoDeclare> (declarations)
//   <ProtoInterface> + <field> (interface)
//   <ProtoBody> (implementation body)
//   <ProtoInstance> + <fieldValue> (instantiation)
//
// This models the *structure* of prototypes so a document can carry and
//       round-trip their declarations and instances. Full PROTO expansion
//       (instantiating the body with field substitution / IS routing) is a
//       documented stub: see ProtoInstance::expand().
#ifndef X3D_RUNTIME_PROTO_HPP
#define X3D_RUNTIME_PROTO_HPP

#include "x3d/core/X3DReflection.hpp" // AccessType, X3DFieldType
#include "X3DAuthoredScalarFields.hpp"
#include "DynamicFieldStore.hpp"
#include "X3DHeader.hpp"
#include "X3DRoute.hpp"
#include "X3DImportExport.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "extract/AssetResolver.hpp" // ResourceDiagnostic

#include <any>
#include <functional>
#include <memory>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {

enum class Profile;
class ProtoInstance; // defined below; ProtoBody holds a vector of these
struct ProtoDeclaration;
struct ExternProtoDeclaration;
using ProtoDeclarationResolver =
    std::function<std::shared_ptr<ProtoDeclaration>(
        const std::vector<std::string> &urls, const std::string &baseUrl)>;

// Direct children of a ProtoBody in authored order. Existing body vectors
// remain the authority for nodes and instances; declarations are owned here.
struct ProtoBodyStatement {
  enum class Kind { Node, Instance, Proto, ExternProto };
  Kind kind;
  std::shared_ptr<X3DNode> node;
  std::size_t instanceIndex = 0;
  std::shared_ptr<ProtoDeclaration> proto;
  std::shared_ptr<ExternProtoDeclaration> externProto;
  // Field containing a child node/instance when this statement belongs to a
  // body node. Empty for declarations and direct ProtoBody statements.
  std::string field{};
};

/// One `field IS protoField` / <connect> mapping captured from a PROTO body.
struct IsConnection {
  std::shared_ptr<X3DNode> node;   // the body node carrying the field
  std::string nodeField;           // its field name
  std::string protoField;          // the interface field it maps to
};

/// A body-internal ROUTE pre-resolved to concrete cloned endpoints. Holds
/// shared_ptr (not raw FieldAddress) so auxiliary body nodes stay alive.
struct ResolvedProtoRoute {
  std::shared_ptr<X3DNode> from;
  std::string fromField;
  std::shared_ptr<X3DNode> to;
  std::string toField;
};

/// One redirect target for an exposed interface event field.
struct ProtoRedirect {
  std::shared_ptr<X3DNode> targetNode;  // cloned body node (keep-alive)
  std::string targetField;
};

// Deferred body ROUTEs retain identity, not DEF strings in the enclosing scene.
// Weak references let unloading an enclosing Inline release its entire scope.
struct DeferredProtoEndpoint {
  std::vector<std::pair<std::weak_ptr<X3DNode>, std::string>> targets;
  std::weak_ptr<X3DNode> inlineNode;
  std::string exportedName;
  std::string field;
  std::optional<X3DFieldType> nominalType;
};
struct DeferredProtoRoute {
  std::weak_ptr<X3DNode> owner;
  DeferredProtoEndpoint source, sink;
};

/// Non-fatal PROTO diagnostic, collected into X3DDocument.protoWarnings.
struct ProtoWarning {
  enum class Kind {
    UnresolvedExtern, MissingDeclaration, InterfaceMismatch,
    RecursionLimit, UnknownField, BuiltinShadow, SourceWarning, CapabilityMismatch,
    DuplicateDeclaration
  };
  Kind kind;
  std::string instanceName;
  std::string detail;
  /// Typed form of a resource failure (UnresolvedExtern, SourceWarning);
  /// reason None for the other kinds. See ADR-0079.
  extract::ResourceDiagnostic resource{};
};

/// Non-fatal Inline diagnostic, collected into X3DDocument.inlineWarnings.
struct InlineWarning {
  enum class Kind { UnresolvedUrl, LoadError, Cycle, SourceWarning, CapabilityMismatch };
  Kind kind;
  std::string inlineDEF; // DEF of the Inline node, or "" if anonymous
  std::string detail;    // e.g. the url that failed to resolve
  /// Typed form of the same report (every kind is a resource failure). A
  /// SourceWarning forwarded from a nested Inline keeps that Inline's own
  /// typed reason; other child-document warnings carry reason Source.
  extract::ResourceDiagnostic resource{};
};

/// Non-fatal reader diagnostic, collected into X3DDocument.readerWarnings.
/// Emitted when a reader recovers from authored input that is not legal X3D
/// (an unknown node element is kept opaque or discarded, a profile token is
/// coerced), so the
/// recovery stays visible to `x3d validate` instead of being silent.
struct ReaderWarning {
  // Value: a malformed authored value the lenient reader coerced (bad number
  // token, wrong tuple arity, trailing partial MF tuple); see checkValueSyntax.
  // CyclicUse: a USE inside the body of the node it names, dropped because
  // attaching it would make the node contain itself.
  // Version: a node type or field newer than the version the document declares
  // (kept and typed; see X3DVersionFit.hpp).
  // UnknownField: a field name the node type does not have; its value is
  // discarded. Also a child node whose containerField (XML) or field key
  // (JSON) names no field of its parent: it is placed in `children`, else the
  // first storage node field (`preserved`), or dropped when its field cannot
  // hold a node (an input-only MFNode such as addChildren).
  // Syntax: a ClassicVRML/VRML97 reader recovery (a stray token, a missing
  // '}', a header the reader had to assume); `preserved` says whether content
  // was kept.
  enum class Kind {
    UnknownNode, ProfileCoerced, Value, CyclicUse, Version, UnknownField, Syntax, NameConflict
  };
  Kind kind;
  std::string detail;
  // Unknown-node content kept as runtime::UnknownNode, which the XML,
  // ClassicVRML and JSON writers re-emit (VRML97 has no form for it), or a
  // Syntax note that discarded nothing. Other recovery may discard data;
  // consumers such as convert must not mistake it for lossless IO.
  bool preserved = false;
  extract::ResourceDiagnostic resource{};
};

/**
 * @brief One <field> declaration in a ProtoInterface / ExternProtoDeclare.
 * @details Mirrors the X3D <field name type accessType value/> statement.
 *          For initializeOnly / inputOutput fields a default `value` may be
 *          present (boxed in std::any, concrete type per `type`); for SFNode /
 *          MFNode default-valued fields, child nodes are carried in
 *          `nodeDefault`. inputOnly / outputOnly fields carry no value.
 */
struct ProtoField {
  std::string name;
  std::string appinfo;
  std::string documentation;
  X3DFieldType type = X3DFieldType::SFString;
  AccessType access = AccessType::InputOutput;

  // Default value for SF*/MF* scalar fields (empty if none / event field).
  std::any value;
  // Default child node(s) for SFNode/MFNode fields.
  std::vector<std::shared_ptr<X3DNode>> nodeDefault;

  bool hasValue() const { return value.has_value() || !nodeDefault.empty(); }
};

// Match an authored PROTO interface ROUTE endpoint. Exact names win;
// inputOutput aliases are valid only on their corresponding event side.
inline const ProtoField *findProtoRouteField(
    const std::vector<ProtoField> &fields, const std::string &name,
    bool asSource) {
  for (const auto &field : fields)
    if (field.name == name) return &field;
  std::string base;
  if (!asSource && name.rfind("set_", 0) == 0)
    base = name.substr(4);
  else if (asSource && name.size() > 8 &&
           name.compare(name.size() - 8, 8, "_changed") == 0)
    base = name.substr(0, name.size() - 8);
  if (base.empty()) return nullptr;
  for (const auto &field : fields)
    if (field.name == base && field.access == AccessType::InputOutput)
      return &field;
  return nullptr;
}

/**
 * @brief The body of a PROTO: the nodes (and nested ROUTEs) it instantiates.
 * @details The first child node of a ProtoBody is the prototype's primary
 *          type; remaining children are auxiliary. IS/connect mappings inside
 *          the body are represented on the generated nodes' `IS` field, so they
 *          are not duplicated here.
 */
struct ProtoBody {
  std::vector<std::shared_ptr<X3DNode>> nodes;
  std::vector<Route> routes;
  // IMPORT aliases belong to this declaration, never the enclosing Scene.
  std::vector<Import> imports;
  std::vector<IsConnection> isConnections;
  // ProtoInstances that appear inside this body (template). Each carries its
  // placement (parent = an original body node, or empty for a direct body-root
  // child) so the expansion engine can splice the expanded primary into the
  // per-instantiation clone of that parent. Kept here, not in scene.protoInstances,
  // so a body-nested instance is expanded once per outer instantiation rather
  // than once globally / mis-attached to the un-cloned template.
  std::vector<ProtoInstance> nestedInstances;
  // Entries referring to nestedInstances use indices. Editing that vector's
  // order requires updating these entries too. Unrecorded programmatic nodes
  // and direct instances are appended by orderedStatements().
  std::vector<ProtoBodyStatement> statements;
  // Authored children of each body node, including declarations that have no
  // reflected field value. Weak keys avoid retaining removed template nodes.
  std::map<std::weak_ptr<X3DNode>, std::vector<ProtoBodyStatement>,
           std::owner_less<std::weak_ptr<X3DNode>>> nodeStatements;

  void recordChildNode(const std::shared_ptr<X3DNode> &parent,
                       const std::string &field,
                       const std::shared_ptr<X3DNode> &child) {
    nodeStatements[parent].push_back(
        {ProtoBodyStatement::Kind::Node, child, 0, {}, {}, field});
  }
  void recordChildInstance(const std::shared_ptr<X3DNode> &parent,
                           const std::string &field, std::size_t index) {
    nodeStatements[parent].push_back(
        {ProtoBodyStatement::Kind::Instance, {}, index, {}, {}, field});
  }
  void recordChildProto(const std::shared_ptr<X3DNode> &parent,
                        const std::shared_ptr<ProtoDeclaration> &decl) {
    nodeStatements[parent].push_back(
        {ProtoBodyStatement::Kind::Proto, {}, 0, decl, {}});
  }
  void recordChildExternProto(
      const std::shared_ptr<X3DNode> &parent,
      const std::shared_ptr<ExternProtoDeclaration> &decl) {
    nodeStatements[parent].push_back(
        {ProtoBodyStatement::Kind::ExternProto, {}, 0, {}, decl});
  }

  void recordNode(const std::shared_ptr<X3DNode> &node) {
    statements.push_back({ProtoBodyStatement::Kind::Node, node, 0, {}, {}});
  }
  void recordInstance(std::size_t index) {
    statements.push_back({ProtoBodyStatement::Kind::Instance, {}, index, {}, {}});
  }
  void recordProto(const std::shared_ptr<ProtoDeclaration> &decl) {
    statements.push_back({ProtoBodyStatement::Kind::Proto, {}, 0, decl, {}});
  }
  void recordExternProto(const std::shared_ptr<ExternProtoDeclaration> &decl) {
    statements.push_back({ProtoBodyStatement::Kind::ExternProto, {}, 0, {}, decl});
  }
  std::vector<ProtoBodyStatement> orderedStatements() const;
};

/**
 * @brief A <ProtoDeclare> statement: a named, locally-defined prototype.
 */
using FallbackNodeCreator =
    std::function<std::shared_ptr<X3DNode>(const std::string &)>;

struct ProtoDeclaration {
  // Template/default fields outlive the reader's temporary Scene.
  std::shared_ptr<DynamicFieldStore> authorFields = std::make_shared<DynamicFieldStore>();
  // Explicit per-declaration factory for extension nodes; empty by default.
  FallbackNodeCreator createNode;
  std::string name;
  std::vector<ProtoField> interface; // <ProtoInterface> fields
  ProtoBody body;                    // <ProtoBody>
  std::string appinfo;               // optional documentation metadata
  std::string documentation;         // optional documentation URL
  // Snapshot of UNIT declarations in the document that authored this PROTO.
  // Empty means that source declared no UNIT; Head remains the serializable
  // authority for its document.
  std::vector<Unit> sourceUnits;
  // Validation uses the declaration's source edition and profile after an
  // EXTERNPROTO instance brings it into a different document.
  std::optional<Profile> sourceProfile;
  std::optional<core::X3DVersion> sourceVersion;
  // Body nodes may outlive their reader's temporary Scene (including an
  // EXTERN resolver's document). Carry their field-presence marks here.
  AuthoredScalarFields authoredScalarFields;
  // Unknown-type body children parked beside a body node that has no field for
  // them (Scene::opaqueChildren of the reader's temporary Scene).
  std::unordered_map<const X3DNode *, std::vector<std::shared_ptr<X3DNode>>> opaqueChildren;
  // Source directory for deferred body/default URL resolution. nullopt is a
  // programmatic declaration; an engaged empty base is an in-memory source.
  std::optional<std::string> sourceBaseUrl;
  // Diagnostics of the fetched source document, hoisted on EXTERN expansion.
  std::vector<ProtoWarning> sourceWarnings;
  std::vector<Component> sourceComponents{};
  // Identity of a top-level declaration across parses of the same library.
  // Nested declarations use their scoped object identity.
  std::string sourceDocumentUrl;
};

/**
 * @brief An <ExternProtoDeclare> statement: a prototype declared elsewhere.
 * @details Carries the interface (so instances can be validated/round-tripped)
 *          plus the `url` list pointing at the external definition. It has no
 *          body in this document.
 */
struct ExternProtoDeclaration {
  std::string name;
  std::vector<ProtoField> interface;
  std::vector<std::string> url;
  std::string appinfo;
  std::string documentation;
  std::optional<std::string> sourceBaseUrl;
  // A declaration in a library body can be expanded in another world.
  std::optional<Profile> sourceProfile{};
  std::optional<core::X3DVersion> sourceVersion{};
  std::vector<Component> sourceComponents{};
};

/**
 * @brief One <fieldValue> in a ProtoInstance: a value for a named proto field.
 */
struct ProtoFieldValue {
  std::string name;
  std::any value;                                     // scalar override
  std::vector<std::shared_ptr<X3DNode>> nodeValue;    // SFNode/MFNode override
  // Source of an authored/forwarded scalar, independent of its eventual IS
  // target. nullopt supports programmatically assembled values in caller units.
  std::optional<std::vector<Unit>> sourceUnits = std::nullopt;
  std::optional<std::string> sourceBaseUrl;
};

/// One `nodeField IS protoField` mapping attached to a ProtoInstance.
struct ProtoInstanceIsConnection {
  std::string nodeField;   // nested instance interface field
  std::string protoField;  // enclosing proto interface field
};

/**
 * @brief A <ProtoInstance>: an instantiation of a (Extern)ProtoDeclaration.
 * @details An instance is itself usable wherever a node is (it carries a
 *          containerField). Full expansion is a documented stub.
 */
class ProtoInstance {
public:
  std::string name;                       // the prototype being instantiated
  std::vector<ProtoFieldValue> fieldValues;
  std::vector<ProtoInstanceIsConnection> isConnections;
  std::string DEF;                        // optional DEF
  std::string USE;                        // optional USE
  std::string containerField = "children";

  // Exact authored node slot for a scene instance, either a Scene root or a
  // child of an ordinary node. A weak pointer keeps deletion from that slot
  // authoritative; DEF names separately keep the template reachable.
  std::weak_ptr<X3DNode> placementTemplate;

  // A weak pointer retains its owner identity after its target expires. This
  // distinguishes a deleted authored node slot from a programmatic instance
  // that never had a node slot, without another persistent state flag.
  bool hasPlacementTemplate() const {
    const std::weak_ptr<X3DNode> empty;
    return placementTemplate.owner_before(empty) ||
           empty.owner_before(placementTemplate);
  }

  // Placement: where this instance sits in the graph so expansion can splice
  // the primary node back in. Empty `parent` => the instance is a Scene root.
  std::weak_ptr<X3DNode> parent;
  std::string parentField;          // containerField slot on `parent`

  // Readers bind in authored order, within the current lexical scope.
  std::shared_ptr<ProtoDeclaration> declaration;
  std::shared_ptr<ExternProtoDeclaration> externDeclaration;

  /// Find an interface field, preferring a local declaration over an extern.
  const ProtoField *interfaceField(const std::string &fieldName) const {
    const auto *fields = declaration ? &declaration->interface
        : externDeclaration ? &externDeclaration->interface : nullptr;
    if (fields)
      for (const auto &field : *fields)
        if (field.name == fieldName) return &field;
    return nullptr;
  }

  // Set by expandScene when this instance was successfully expanded into the
  // graph (its primary node is then re-emitted via Scene::expandedSources).
  // A failed reader-authored instance keeps its template in the graph; an
  // unlinked programmatic instance is emitted from scene.protoInstances.
  bool expanded = false;

  // ADR-0033: this instance named a PROTO/EXTERNPROTO that was quarantined for
  // shadowing a built-in node type. Expansion creates the built-in instead and
  // applies the fieldValues to its fields by name.
  bool builtinFallback = false;
  // The reader already diagnosed this reference. Expansion must not bind it
  // against the completed scene's declarations.
  bool declarationUnavailableAtRead = false;

  /**
   * @brief Expand this instance into a concrete node tree. STUB.
   * @details Full PROTO expansion (cloning the ProtoBody, substituting field
   *          values, and wiring IS/connect routes) is intentionally not
   *          implemented in this stage. The model retains all information
   *          needed to perform it later. Returns nullptr to signal "not
   *          expanded".
   */
  std::shared_ptr<X3DNode> expand() const { return nullptr; }
};

// An authored ProtoInstance occupies a node slot among concrete nodes in a
// PROTO interface default, instance fieldValue, or scene graph. This preserves
// order and DEF/USE pointer identity until expansion materializes its graph.
class ProtoInstanceTemplate final : public X3DNode {
public:
  ProtoInstance instance;

  explicit ProtoInstanceTemplate(ProtoInstance source)
      : instance(std::move(source)) {
    setDEF(instance.DEF);
  }

  std::string nodeTypeName() const override { return "ProtoInstance"; }
  std::string defaultContainerField() const override {
    return instance.containerField;
  }
};

// A node element whose type is not in the generated node model (a vendor
// extension, a node from a spec newer than the bindings, a misspelling). The XML
// reader keeps it as an opaque record instead of discarding it, so the XML
// writers can re-emit it unchanged. It has no reflected fields: the runtime,
// the extractor and the PROTO cloner do not see its attributes or children.
class UnknownNode final : public X3DNode {
public:
  struct Child {
    std::string containerField; // authored containerField, empty if absent
    std::shared_ptr<X3DNode> node;
  };

  std::string typeName;
  std::string containerField; // authored containerField, empty if absent
  // Authored attributes in source order, as wire text. DEF, USE and
  // containerField are held separately.
  std::vector<std::pair<std::string, std::string>> attributes;
  std::string text; // character data (CDATA body), if any
  std::vector<Child> children;

  explicit UnknownNode(std::string type) : typeName(std::move(type)) {}

  std::string nodeTypeName() const override { return typeName; }
  std::string defaultContainerField() const override {
    return containerField.empty() ? std::string("children") : containerField;
  }
  // No reflected fields: generic walkers see only the type name and DEF. The
  // writers convert `attributes` per encoding (codecs/OpaqueValue.hpp).
  const FieldTable &fields() const override {
    static const FieldTable empty;
    return empty;
  }
};

inline std::vector<ProtoBodyStatement> ProtoBody::orderedStatements() const {
  std::vector<ProtoBodyStatement> result;
  std::unordered_map<const X3DNode *, std::size_t> availableNodes;
  std::unordered_map<const X3DNode *, std::size_t> consumedNodes;
  std::unordered_set<std::size_t> seenInstances;
  for (const auto &node : nodes)
    if (node) ++availableNodes[node.get()];
  for (const auto &entry : statements) {
    if (entry.kind == ProtoBodyStatement::Kind::Node) {
      if (!entry.node) continue;
      if (consumedNodes[entry.node.get()] >= availableNodes[entry.node.get()])
        continue;
      ++consumedNodes[entry.node.get()];
    }
    if (entry.kind == ProtoBodyStatement::Kind::Instance) {
      if (entry.instanceIndex >= nestedInstances.size() ||
          nestedInstances[entry.instanceIndex].parent.lock())
        continue;
      seenInstances.insert(entry.instanceIndex);
    }
    if (entry.kind == ProtoBodyStatement::Kind::Proto && !entry.proto)
      continue;
    if (entry.kind == ProtoBodyStatement::Kind::ExternProto && !entry.externProto)
      continue;
    result.push_back(entry);
  }
  for (const auto &node : nodes) {
    if (!node) continue;
    if (consumedNodes[node.get()] > 0) {
      --consumedNodes[node.get()];
      continue;
    }
    result.push_back({ProtoBodyStatement::Kind::Node, node, 0, {}, {}});
  }
  for (std::size_t i = 0; i < nestedInstances.size(); ++i)
    if (!nestedInstances[i].parent.lock() && !seenInstances.contains(i))
      result.push_back({ProtoBodyStatement::Kind::Instance, {}, i, {}, {}});
  return result;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PROTO_HPP
