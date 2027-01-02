// X3D-JSON reader. Unknown node and field names are skipped; malformed JSON throws.
// Numeric wire values preserve original JSON lexemes.

#ifndef X3D_PARSE_JSON_READER_HPP
#define X3D_PARSE_JSON_READER_HPP

#include "AuthoredNames.hpp"
#include "Encoding.hpp"
#include "SourceLines.hpp"
#include "X3DReader.hpp"
#include "X3DDocument.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::json {
class Value;
}

namespace x3d::codec {

namespace build {
class ScriptFieldNames;
} // namespace build


class JsonReader : public X3DReader {
public:
  Encoding encoding() const override;

  /// Parse a full X3D-JSON document string. Throws std::runtime_error on
  /// malformed JSON (via JsonLite). Unknown node/field names are skipped.
  runtime::X3DDocument readDocument(const std::string &text) override;

private:
  /// readDocument, for one of its at most two readings (ForwardUses.hpp).
  runtime::X3DDocument readOnce(const std::string &text);

  // Reader-recovery diagnostics accumulated during the current readDocument()
  // call, moved into X3DDocument.readerWarnings on return.
  std::vector<runtime::ReaderWarning> readerWarnings_;
  std::vector<runtime::ProtoWarning> protoWarnings_;
  build::AuthoredNames authoredNames_;
  SourceLines lines_;
  StatementLines statement_{readerWarnings_, protoWarnings_};
  std::string documentVersion_;
  bool capturingProtoFieldValue_ = false;
  std::uint32_t lineOf(const json::Value &object) const;
  /// Call `visit` for each object of a member that holds an array of objects or
  /// one bare object; anything else in it is dropped with a warning. Warnings
  /// from `visit` get the line of its object.
  template <class F>
  void forEachObject(const json::Value *value, std::string_view key, F &&visit);
  void readHead(const json::Value &head, runtime::Head &out);
  void readScene(const json::Value &scene, runtime::Scene &out);

  /// Fill a Route vector from a "ROUTE" member (single object or array).
  void readRoutesInto(const json::Value *v,
                      std::vector<runtime::Route> &routes, bool grouped = false);


  void readImports(const json::Value *v, runtime::Scene &out, bool grouped = false);

  void readExports(const json::Value *v, runtime::Scene &out);
  // Node.
  /// Build a node (and subtree) from a `{ "TypeName": { ... } }` wrapper
  /// object. `currentProtoBody` is non-null when reading inside a ProtoBody,
  /// and is threaded through to intercept nested PROTO statements.
  std::shared_ptr<X3DNode>
  readNode(const json::Value &wrapper, runtime::Scene &scene,
           runtime::ProtoBody *currentProtoBody = nullptr);

  /// Attach the child node objects under one "-slot" member into `node`.
  /// `parentNode` and `currentProtoBody` allow PROTO statement interception.
  // An unknown node type kept as runtime::UnknownNode: "@" members become
  // opaque attribute text (OpaqueValue.hpp), "-" members its children.
  std::shared_ptr<X3DNode> readUnknownNode(const std::string &typeName,
                                           const json::Value &body,
                                           runtime::Scene &scene,
                                           runtime::ProtoBody *currentProtoBody);
  void attachChildren(X3DNode &node, const std::string &slot,
                      const json::Value &val, runtime::Scene &scene,
                      const std::shared_ptr<X3DNode> &parentNode,
                      runtime::ProtoBody *currentProtoBody);
  // PROTO capture (parity with XmlReader).
  // All capture is lenient — a malformed or partial PROTO element captures what
  // it can and skips the rest, never throwing.

  /// Capture statement wrappers in child arrays (ISO/IEC 19776-5 Annex A).
  /// `parent`/`slot` give a nested instance's placement; `body` (non-null
  /// inside a ProtoBody) routes a captured instance into that body's
  /// nestedInstances.
  bool tryReadStatement(const json::Value &wrapper, runtime::Scene &scene,
                        const std::shared_ptr<X3DNode> &parent,
                        const std::string &slot, runtime::ProtoBody *body);

  /// Read every "field" entry of `iface` into `out` (shared by ProtoDeclare
  /// and ExternProtoDeclare). `field` may be a single object or an array.
  /// `owner` is the prototype's name or the node's type.
  void readJsonInterfaceFields(const json::Value &iface, const std::string &owner,
                               std::vector<runtime::ProtoField> &out,
                               runtime::Scene &scene, runtime::ProtoBody *body = nullptr,
                               build::ScriptFieldNames *names = nullptr);

  std::shared_ptr<runtime::ProtoDeclaration>
  readJsonProtoDeclare(const json::Value &obj, runtime::Scene &scene);

  std::shared_ptr<runtime::ExternProtoDeclaration>
  readJsonExternProtoDeclare(const json::Value &obj,
                                  runtime::Scene &scene);

  /// Read a ProtoBody object: iterate "-children" (PROTO statements go into
  /// `out`, ordinary nodes into `out.nodes`); collect IS connections; collect
  /// any inline ROUTE statements into `out.routes`.
  void readJsonProtoBody(const json::Value &obj, runtime::Scene &scene,
                         runtime::ProtoBody &out);

  /// Record { "IS": { "connect": [ { "@nodeField", "@protoField" } ] } }
  /// found inside a body-node wrapper object.
  void collectJsonIsConnections(const json::Value &wrapper,
                                const std::shared_ptr<X3DNode> &node,
                                runtime::ProtoBody &out);
  // Script author interface.
  /// Capture author field declarations and Script inline source
  /// (ISO/IEC 19776-5 Annex A). The node's identity keys the
  /// DynamicFieldStore. Author decls live under the un-prefixed "field" member
  /// (mirroring ProtoInterface's "field"); inline source under "#sourceCode"
  /// (canonical X3D-JSON CDATA, an array of lines) or — failing that — an @url
  /// inline scheme. Lenient: a malformed entry is skipped, never thrown.
  void captureAuthorInterface(const json::Value &body,
                               const std::shared_ptr<X3DNode> &node,
                               runtime::Scene &scene,
                               runtime::ProtoBody *currentProtoBody);


  /// Capture a ProtoInstance: name, DEF/USE, fieldValues (single-or-array).
  /// `parent`/`slot` give placement; `body` routes into body->nestedInstances.
  void readJsonProtoInstance(const json::Value &obj, runtime::Scene &scene,
                             const std::shared_ptr<X3DNode> &parent,
                             const std::string &slot, runtime::ProtoBody *body,
                             runtime::ProtoBody *valueBody = nullptr);

  std::shared_ptr<X3DNode> readJsonInstanceTemplate(
      const json::Value &obj, runtime::Scene &scene, runtime::ProtoBody *body);

  // Field value application.
  /// Apply a known "@field" member, with the shared wire decoder handling
  /// values that need coercion or diagnostics.
  bool applyJsonField(X3DNode &node, const FieldInfo &field,
                      const json::Value &val);

  /// Convert a parsed JSON value to the space-/quote-delimited X3D wire string
  /// that FieldValueIO::parseValue expects for the given field type.
  static std::string jsonToWire(const json::Value &val, X3DFieldType type);

  /// One JSON scalar -> its wire token. Numbers use their original lexeme so an
  /// integer stays integral; bools become true/false; strings pass through (an
  /// enum token emitted by JsonWriter as a JSON string lands here).
  static std::string scalarToken(const json::Value &v);

  // Small member accessors.
  static std::string strMemberOr(const json::Value &obj, const std::string &key,
                                 const std::string &fallback);

  static std::string strMember(const json::Value &obj, const std::string &key);

  static int intMember(const json::Value &obj, const std::string &key,
                       int fallback);

  static double doubleMember(const json::Value &obj, const std::string &key,
                             double fallback);
};

} // namespace x3d::codec

#endif // X3D_PARSE_JSON_READER_HPP
