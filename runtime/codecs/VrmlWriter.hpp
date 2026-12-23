// ClassicVRML writer. Multi-valued fields retain brackets, including empty lists.

#ifndef X3D_VRML_WRITER_HPP
#define X3D_VRML_WRITER_HPP

#include "LiveInstances.hpp"
#include "WriteNodeGuard.hpp"
#include "WriterOptions.hpp"

#include <any>
#include <iosfwd>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::nodes {
class X3DNode;
} // namespace x3d::nodes

namespace x3d::runtime {
struct Unit;
struct ExternProtoDeclaration;
struct IsConnection;
struct ProtoDeclaration;
struct ProtoBody;
struct Route;
class ProtoInstance;
class Scene;
class AuthoredScalarFields;
class DynamicFieldStore;
class UnknownNode;
class X3DDocument;
} // namespace x3d::runtime

namespace x3d::core {
enum class X3DFieldType;
enum class AccessType;
struct FieldInfo;
} // namespace x3d::core

namespace x3d::codec {
/// Declarations written under another name (BodyStatementOrder.hpp).
using DeclarationAliases = std::unordered_map<const void *, std::string>;
using x3d::nodes::X3DNode;
namespace vrml97 {
struct WriteScope;
}

class VrmlWriter {
public:
  VrmlWriter() = default;
  explicit VrmlWriter(WriterOptions options) : options_(options) {}

  std::string writeDocument(const runtime::X3DDocument &doc);

  /// Serialize a single subtree. Pass its owner to include author fields, and
  /// `instances` to write a PROTO instance as one, not as its expansion.
  std::string writeNode(const std::shared_ptr<X3DNode> &node,
                        const runtime::DynamicFieldStore *authorFields = nullptr,
                        LiveInstances instances = {});

private:
  friend class Vrml97Writer;
  // ClassicVRML (ISO 19776-2) writes booleans as TRUE/FALSE, not the XML/JSON
  // lowercase tokens. formatValue() yields lowercase; uppercase each token here
  // for SFBool and the space-separated MFBool list, leaving everything else as
  // emitted by the shared formatter.
  static std::string vrmlBoolCase(X3DFieldType type, std::string in);

  // ClassicVRML / VRML97
  // grammar (ISO/IEC 19776-2, VRML97 Annex A) requires an MF value to be
  // bracketed
  //   mfValue ::= '[' ']' | '[' sfValue+ ']' | sfValue
  // A bare run of >1 sfValue is not a valid mfValue (it truncates to the first
  // element on reparse), and an empty MF must be written '[ ]'. We always
  // bracket MF values (single/empty included) — always grammatical, never
  // lossy.
  void writeInterfaceValue(std::ostringstream &os, X3DFieldType type,
                           const std::any &value);

  // ClassicVRML SFString literals are double-quoted; embedded backslash and
  // double-quote must be escaped (\\ and \"). MFString self-escapes via
  // fmtMFString; this is only for the bare SFString branches.
  static std::string vrmlEscapeString(const std::string &in);

  // A name written bare (DEF, USE, PROTO, field, ROUTE, IMPORT/EXPORT, header
  // token). Throws std::runtime_error unless it is one identifier token of the
  // target grammar, so a crafted name cannot add statements to the output.
  const std::string &id(const std::string &name) const;

  WriterOptions options_;
  std::unordered_set<const X3DNode *> seen_;
  WriteNodeState writeState_; // cycle and depth guard, see WriteNodeGuard.hpp
  std::unordered_map<std::string, std::shared_ptr<X3DNode>> defaults_;
  // Scene being written, for expandedSources lookup. Null for body writers.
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
  LiveInstances instances_;
  // Borrowed ProtoBody connections; null outside body serialization.
  const std::vector<runtime::IsConnection> *bodyIsc_ = nullptr;
  vrml97::WriteScope *vrml97_ = nullptr;
  const runtime::ProtoBody *bodyOrder_ = nullptr;
  // Body-local declarations written under a fresh name; shared with the
  // declaration writers (BodyStatementOrder.hpp).
  std::shared_ptr<DeclarationAliases> aliases_ = std::make_shared<DeclarationAliases>();

  static void pad(std::ostringstream &os, int depth);

  X3DNode *defaultFor(const std::string &typeName);

  /// Emit a proto instance: `[DEF d ]Name {\n  field value\n}\n`
  bool writeVrmlProtoInstance(std::ostringstream &os,
                              const runtime::ProtoInstance &src, int depth);

  /// Emit a PROTO declaration: `PROTO Name [ interface ] {\n body \n}\n`
  void writeVrmlProtoDeclare(std::ostringstream &os,
                             const runtime::ProtoDeclaration &d);

  /// Emit an ExternProto declaration.
  void writeVrmlExternProtoDeclare(std::ostringstream &os,
                                   const runtime::ExternProtoDeclaration &d);

  bool writeNode(std::ostringstream &os, const std::shared_ptr<X3DNode> &node,
                 int depth);

  /// An unknown node type: its opaque values as Classic values, character
  /// data as `sourceCode`, children grouped by field, then IS connections.
  void writeUnknownNode(std::ostringstream &os, const std::shared_ptr<X3DNode> &node,
                        const runtime::UnknownNode &unknown, int depth);
  /// Unknown-type children parked beside `node` (Scene::opaqueChildren), each
  /// under its own containerField.
  void writeOpaqueChildren(std::ostringstream &os, const X3DNode &node, int depth);

  void writeRoute(std::ostringstream &os, const runtime::Route &route,
                  const char *indent);
  const char *accessName(AccessType access) const;
  std::string wireField(std::string_view type, const std::string &field) const;
  bool skipNodeField(const X3DNode &node, const std::string &field);
  const runtime::IsConnection *connection(const X3DNode &node,
                                          std::string_view field) const;

  // emit author field interface declarations from the author-field store as
  //   accessType FieldType name [default]
  // (the inverse of ClassicVrmlReader::consumeInterfaceDeclaration). A readable
  // (initializeOnly/inputOutput) field whose boxed value is present emits its
  // default; event fields (inputOnly/outputOnly) and value-less fields emit no
  // default. SFString defaults are quoted, booleans cased TRUE/FALSE — matching
  // the rest of the writer.
  bool writeAuthorNode(std::ostringstream &os, const std::shared_ptr<X3DNode> &node,
                       int depth);
  void writeAuthorFields(std::ostringstream &os, const X3DNode &node,
                         int depth);

  void writeNodeField(std::ostringstream &os,
                      const std::shared_ptr<X3DNode> &node, const FieldInfo &f,
                      int depth, const std::vector<const runtime::ProtoInstance *> *instances);
};

} // namespace x3d::codec

#endif // X3D_VRML_WRITER_HPP
