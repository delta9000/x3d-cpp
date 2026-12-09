// Shared reflection-based node construction and field application for encoding readers.
// Unknown types and fields are skipped without throwing.

#ifndef X3D_PARSE_NODE_BUILDER_HPP
#define X3D_PARSE_NODE_BUILDER_HPP

#include "x3d/core/X3DReflection.hpp"

#include <memory>
#include <string>
#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::nodes {
class X3DNode;
}

namespace x3d::runtime {
class Scene;
class ProtoInstance;
struct ProtoWarning;
struct ProtoField;
struct ReaderWarning;
struct Import;
struct Route;
struct Export;
}

namespace x3d::codec {
class VrmlTokenizer;
}

namespace x3d::codec::build {
/// Names authored in the current lexical scope, separate from the table of
/// visible names inherited by a prototype body.
class AuthoredNames {
  using Declarations = std::unordered_map<std::string, std::size_t>;
  struct RouteEndpoint {
    std::string name;
    const char *field;
    std::size_t offset;
  };
  struct Names {
    std::unordered_set<std::string> prototypes;
    Declarations defs;
    Declarations imports;
    std::vector<RouteEndpoint> pendingRouteEndpoints;
  };

public:
  class LocalScope {
  public:
    explicit LocalScope(AuthoredNames &owner);
    ~LocalScope();
    LocalScope(const LocalScope &) = delete;
    LocalScope &operator=(const LocalScope &) = delete;

  private:
    AuthoredNames &owner_;
    Names parent_;
  };

  void clear() { names_ = {}; }
  void recordPrototype(const std::string &name, const char *nodeType,
                       std::vector<runtime::ProtoWarning> &warnings);
  void recordDef(const std::string &name, std::size_t offset,
                 std::vector<runtime::ReaderWarning> &warnings);
  void recordRoute(const runtime::Route &route, std::size_t offset);
  void captureImport(runtime::Import statement, std::size_t offset,
                     std::vector<runtime::Import> &imports,
                     std::vector<runtime::ReaderWarning> &warnings);
  void checkScope(std::span<runtime::Import> imports, std::span<runtime::Export> exports,
                  std::vector<runtime::ReaderWarning> &warnings) const;

private:
  std::size_t firstDeclaration(const std::string &name) const;
  Names names_;
};

/// Reserve a field name and the event aliases declared by inputOutput.
bool claimInterfaceFieldName(std::unordered_set<std::string> &names,
                             const std::string &name, AccessType access);

enum class InterfaceIdentifierSyntax { XmlNameToken, Classic3, Classic4, Vrml97 };

/// Diagnose a prototype field name while its encoding and token are available.
void checkPrototypeFieldName(const std::string &name, const std::string &prototype,
                             const char *nodeType, InterfaceIdentifierSyntax syntax,
                             std::vector<runtime::ReaderWarning> &warnings, bool quoted = false);
void checkPrototypeFieldNames(std::span<const runtime::ProtoField> fields,
                              const std::string &prototype, const char *nodeType,
                              InterfaceIdentifierSyntax syntax, std::vector<runtime::ReaderWarning> &warnings);

/// Tracks the names available on one authored Script interface.
class ScriptFieldNames {
public:
  explicit ScriptFieldNames(const x3d::nodes::X3DNode &node);
  bool accept(const std::string &name, AccessType access, InterfaceIdentifierSyntax syntax,
              std::vector<runtime::ReaderWarning> &warnings, bool quoted = false);

private:
  const x3d::nodes::X3DNode &node_;
  std::unordered_set<std::string> names_;
};

/// Diagnose EXPORT statements collected in a PROTO's temporary scope.
void rejectProtoExports(const std::vector<runtime::Export> &exports,
                        std::vector<runtime::ReaderWarning> &warnings);

/// Bind an explicit ProtoInstance to the declarations visible at its location.
void bindAuthoredProto(runtime::ProtoInstance &instance, const runtime::Scene &scope,
                       std::vector<runtime::ProtoWarning> &warnings);

/// Find a field by its X3D name, or null if the node has no such field.
const FieldInfo *findField(const FieldTable &table, std::string_view name);

// Node construction.

/// Instantiate a node by type name. Returns null for an unknown type so the
/// caller can skip it (consistent with XmlReader).
std::shared_ptr<x3d::nodes::X3DNode> beginNode(std::string_view typeName);
/// Set one value field on a node from its wire string, via the FieldInfo
/// thunks. Enum fields route through setEnumString; everything else through
/// parseValue + set. Fields without a setter and unknown names are silently
/// skipped; initializeOnly storage fields may have a setter. Returns true
/// only when a value was applied, so readers can record authored presence.
/// DEF is handled here too (it is a normal SFString field on every node).
bool applyField(x3d::nodes::X3DNode &node, std::string_view x3dName,
                const std::string &wire);
/// The node field of `table` that a child authored with `slot` goes to:
///   1) the node field whose reflected containerField == `slot`;
///   2) failing that, the node field whose x3dName == `slot`;
///   3) failing that, the "children" node field if present;
///   4) failing that, the first storage node field: writable, readable when it
///      is an MFNode, and neither `IS` nor `metadata`.
/// `slot` is the explicit containerField/field-name the syntax supplied (may be
/// empty). `guessed`, when given, is set when steps 3 or 4 chose the field.
/// Null when the parent has no field a child can go to.
const FieldInfo *childField(const FieldTable &table, std::string_view slot,
                            bool *guessed = nullptr);
/// Attach a child node into the field of `parent` that childField() picks.
/// SFNode sets; MFNode appends. When `scene` is supplied, the resolved field is
/// recorded in authored order so round-trip writers preserve it. When
/// `warnings` is supplied, a guessed field is noted as an UnknownField warning
/// (the child is kept), and so is a child dropped because the field cannot
/// hold it: an input-only MFNode such as addChildren, an output-only field, or
/// a parent with no node field.
/// Returns false, attaching nothing, when `child` is a node whose body is still
/// open (a USE of an enclosing node; see OpenNodeScope.hpp). The caller records
/// the CyclicUse warning.
bool attachChild(x3d::nodes::X3DNode &parent, std::string_view slot,
                 const std::shared_ptr<x3d::nodes::X3DNode> &child,
                 runtime::Scene *scene = nullptr,
                 std::vector<runtime::ReaderWarning> *warnings = nullptr);

/// Collects the MFNode children attached to one parent while the parent's
/// body is read, and writes each field once at flush(). Appending through the
/// reflection thunks copies the whole vector, so a parent with n children cost
/// O(n^2) without it. While a batch is the innermost one on this thread,
/// attachChild (here and in XmlReader) appends to it for its own parent and
/// writes other parents directly. Unflushed children are dropped when the
/// batch is destroyed, which only happens when reading the parent threw.
class ChildBatch {
public:
  explicit ChildBatch(x3d::nodes::X3DNode &parent);
  ~ChildBatch();
  ChildBatch(const ChildBatch &) = delete;
  ChildBatch &operator=(const ChildBatch &) = delete;

  /// Write every collected field: one get, one append and one set each.
  void flush();

  /// Queue `child` for `field` of `parent` when the innermost batch belongs to
  /// `parent`; false (nothing queued) otherwise.
  static bool append(x3d::nodes::X3DNode &parent, const FieldInfo &field,
                     const std::shared_ptr<x3d::nodes::X3DNode> &child);

private:
  struct Pending {
    const FieldInfo *field;
    std::vector<std::shared_ptr<x3d::nodes::X3DNode>> children;
  };
  x3d::nodes::X3DNode &parent_;
  ChildBatch *outer_;
  std::vector<Pending> pending_;
};

/// Node-child fields of `node`, ordered by the authored child-field order
/// recorded in `scene` (when present), then any remaining node-child fields in
/// static declaration order. Round-trip writers iterate this instead of the raw
/// field table so a node shared across fields keeps its authored DEF placement
/// (e.g. HAnimHumanoid.skeleton holds the hierarchy, joints holds the USE).
/// With no scene / no recorded order this is exactly declaration order.
std::vector<const FieldInfo *>
orderedChildFields(const x3d::nodes::X3DNode &node,
                   const runtime::Scene *scene);
// DEF/USE.

/// Register a node under a DEF name so a later USE shares its identity. Must be
/// called before recursing into the node's children, so a USE nested inside the
/// subtree resolves to this same shared_ptr.
void defineDef(runtime::Scene &scene, std::string_view def,
               const std::shared_ptr<x3d::nodes::X3DNode> &node);

/// Resolve a USE name to the shared node registered under that DEF,
/// or null if unknown (tolerated; the caller skips).
std::shared_ptr<x3d::nodes::X3DNode> resolveUse(runtime::Scene &scene,
                                                std::string_view name);
// collectFieldValue: gather the right run of VRML tokens for a field.

/// How many whitespace-separated scalar components one SF value of `type` has.
/// (SFString/enum are handled specially by the caller; MF* is bracketed.)
int sfComponentCount(X3DFieldType type);

/// How many whitespace-separated scalar components one element of an MF value
/// of `type` has (e.g. MFVec3f -> 3, MFRotation -> 4, MFInt32 -> 1). Used to
/// size a bracket-less single-element MF run.
int mfElementComponents(X3DFieldType type);

/// Body of the first inline ecmascript/javascript/vrmlscript URL, or empty.
inline std::string_view inlineScriptBody(const std::vector<std::string> &url) {
  constexpr std::string_view schemes[] = {"ecmascript:", "javascript:", "vrmlscript:"};
  for (const auto &entry : url)
    for (const auto scheme : schemes)
      if (entry.starts_with(scheme))
        return std::string_view(entry).substr(scheme.size());
  return {};
}

/// Re-quote a string token for handing back into FieldValueIO::parseMFString,
/// escaping embedded quote/backslash (the inverse of the tokenizer's unescape).
std::string requote(const std::string &s);

/// Consume the run of tokens that make up one field's value from a tokenizer
/// and return the joined wire string that FieldValueIO::parseValue (or, for
/// MFString, parseMFString within parseValue) expects.
///
///   * SF scalar / struct: `sfComponentCount(type)` plain tokens, space-joined.
///   * SFString: one quoted string token (re-quoted for parseValue).
///   * MFString: a `[ "a" "b" ]` run (or a single bare string), each element
///     re-quoted and space-joined so quotes are preserved.
///   * other MF*: a bracketed `[ … ]` run, or a single bare SF-element run
///     (VRML permits `field 0 0 0` as a one-element MF) — every inner token
///     space-joined.
///
/// Enum fields are not routed here; the caller reads one token and calls
/// setEnumString directly (per the spec).
std::string collectFieldValue(VrmlTokenizer &tok, X3DFieldType type);

} // namespace x3d::codec::build

#endif // X3D_PARSE_NODE_BUILDER_HPP
