// X3D-JSON writer: value fields use @ keys; node fields use - keys, with one
// object for an SFNode and an array for an MFNode.
// Numeric fields retain their scalar or array shape.

#ifndef X3D_JSON_WRITER_HPP
#define X3D_JSON_WRITER_HPP

#include "WriteNodeGuard.hpp"
#include "WriterOptions.hpp"

#include <any>
#include <iosfwd>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::nodes {
class X3DNode;
} // namespace x3d::nodes

namespace x3d::runtime {
struct Unit;
struct Import;
struct Route;
struct Export;
struct ExternProtoDeclaration;
struct Head;
struct IsConnection;
struct ProtoDeclaration;
struct ProtoBody;
struct ProtoField;
class ProtoInstance;
class Scene;
class AuthoredScalarFields;
class DynamicFieldStore;
class X3DDocument;
} // namespace x3d::runtime

namespace x3d::core {
struct FieldInfo;
} // namespace x3d::core

namespace x3d::codec {
/// Declarations written under another name (BodyStatementOrder.hpp).
using DeclarationAliases = std::unordered_map<const void *, std::string>;
using x3d::nodes::X3DNode;

class JsonWriter {
public:
  JsonWriter() = default;
  explicit JsonWriter(WriterOptions options) : options_(options) {}

  std::string writeDocument(const runtime::X3DDocument &doc);

private:
  WriterOptions options_;
  std::unordered_set<const X3DNode *> seen_;
  WriteNodeState writeState_; // cycle and depth guard, see WriteNodeGuard.hpp
  std::unordered_map<std::string, std::shared_ptr<X3DNode>> defaults_;
  // Scene being written, for expandedSources lookup. Null for body-internal
  // fresh writers so proto expansion redirect is off inside proto bodies.
  const runtime::Scene *scene_ = nullptr;
  // Parked unknown-type children: the document's Scene::opaqueChildren, or a
  // PROTO body's ProtoDeclaration::opaqueChildren.
  const std::unordered_map<const X3DNode *, std::vector<std::shared_ptr<X3DNode>>> *opaque_ = nullptr;
  const runtime::AuthoredScalarFields *unitDefaults_ = nullptr;
  // Document units: dimensional values are written back in them (REQ-UNIT).
  const std::vector<runtime::Unit> *units_ = nullptr;
  // Declared document version: enum tokens are written in its spelling.
  std::string version_;
  const runtime::DynamicFieldStore *authorFields_ = nullptr;
  // Borrowed ProtoBody connections; null outside body serialization.
  const std::vector<runtime::IsConnection> *bodyIsc_ = nullptr;
  const runtime::ProtoBody *bodyOrder_ = nullptr;
  // Body-local declarations written under a fresh name; shared with the
  // declaration writers (BodyStatementOrder.hpp).
  std::shared_ptr<DeclarationAliases> aliases_ = std::make_shared<DeclarationAliases>();

  X3DNode *defaultFor(const std::string &typeName);

  static void pad(std::ostringstream &os, int depth);

  static std::string jstr(const std::string &s);

  void writeHead(std::ostringstream &os, const runtime::Head &head, int depth);

  /// Emit all scene -children: PROTO declarations first, then root nodes.
  void writeSceneChildren(std::ostringstream &os, const runtime::Scene &s,
                          int depth);

  /// Append IMPORT, ROUTE and EXPORT statements to an open "-children" array,
  /// where the Web3D JSON schema places them.
  void writeStatements(std::ostringstream &os,
                       const std::vector<runtime::Import> &imports,
                       const std::vector<runtime::Route> &routes,
                       const std::vector<runtime::Export> &exports,
                       int depth, bool &first);

  /// Re-emit a captured <ProtoInstance> as a JSON object.
  void writeJsonProtoInstance(std::ostringstream &os,
                              const runtime::ProtoInstance &src, int depth);

  /// Emit one proto interface `field` as a JSON object.
  std::string jsonProtoField(const runtime::ProtoField &f,
                             const runtime::ProtoDeclaration *owner = nullptr);

  /// Emit a <ProtoDeclare> as a JSON object entry in the -children array.
  void writeJsonProtoDeclare(std::ostringstream &os,
                             const runtime::ProtoDeclaration &d, int depth);

  /// Emit an <ExternProtoDeclare> as a JSON object entry in the -children
  /// array.
  void writeJsonExternProtoDeclare(std::ostringstream &os,
                                   const runtime::ExternProtoDeclaration &d,
                                   int depth);

  void writeNode(std::ostringstream &os, const std::shared_ptr<X3DNode> &node,
                 int depth);

  /// emit the "IS" member for `node` if bodyIsc_ holds any IsConnection
  /// bound to it (by identity). Returns "" when there is none. Shape:
  ///   "IS": { "connect": [ { "@nodeField":..., "@protoField":... }, ... ] }
  std::string jsonIsBlock(const std::shared_ptr<X3DNode> &node);

  /// Format a value field as a JSON value (scalar, string, or array). Returns
  /// "" for an unsupported type; empty multi-fields produce [].
  /// `value`, when given, replaces the node's own value (a non-enum field).
  std::string jsonValue(const X3DNode &node, const FieldInfo &f,
                        const WriterOptions &options = {},
                        const std::any *value = nullptr);

  /// `"-slot": [ ... ]` members for `kids` grouped by slot, in first-seen order.
  std::vector<std::string> jsonChildGroups(
      const std::vector<std::pair<std::string, std::shared_ptr<X3DNode>>> &kids, int depth);

  /// Emit author fields as declarations with scalar or structural defaults
  /// (ISO/IEC 19775-1, 29.4.1 and Clause 31). Return "" when none are stored.
  std::string jsonAuthorFields(const X3DNode &node);

  /// Inline source text as a "#sourceCode" member, one array element per line.
  static std::string jsonSourceCode(const std::string &source);
};

} // namespace x3d::codec

#endif // X3D_JSON_WRITER_HPP
