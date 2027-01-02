// ClassicVRML reader (ISO/IEC 19776-2). Unknown node and field names are skipped
// and recorded in X3DDocument.readerWarnings.
// Unrecoverable syntax errors throw std::runtime_error with line and column.

#ifndef X3D_PARSE_CLASSIC_VRML_READER_HPP
#define X3D_PARSE_CLASSIC_VRML_READER_HPP

#include "AuthoredNames.hpp"
#include "Encoding.hpp"
#include "SourceLines.hpp"
#include "VrmlTokenizer.hpp"
#include "X3DReader.hpp"
#include "X3DDocument.hpp"

#include <algorithm>
#include <any>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::codec {

namespace build {
class ScriptFieldNames;
} // namespace build
namespace opaque {
struct Value;
} // namespace opaque

class ClassicVrmlReader : public X3DReader {
public:
  Encoding encoding() const override;

  /// Parse a complete ClassicVRML document. Throws std::runtime_error only on
  /// unrecoverable malformation; unknown node/field names are skipped. The
  /// returned document already has scene.resolveRoutes() applied. Every
  /// recovery is recorded in X3DDocument.readerWarnings.
  runtime::X3DDocument readDocument(const std::string &text) override;

protected:
  // Dialect hooks: the base passes names through.

  bool usesVrml97Dialect() const { return vrml97Dialect_; }

  /// Map a field-name token (on a node of `nodeType`) to its X3D field name.
  /// Base: identity.
  virtual std::string mapFieldName(const std::string & /*nodeType*/,
                                   const std::string &token) const;

  /// React to the tokenized first line. Base: accept anything (the version was
  /// already read by parseHeaderLine). A subclass may throw on an unsupported
  /// header or set document defaults.
  virtual void onHeaderLine(const std::vector<std::string> & /*parts*/,
                            runtime::X3DDocument & /*doc*/);

  /// Non-fatal diagnostic hook, called for every recovery. Base: nothing (the
  /// recovery is already in X3DDocument.readerWarnings). Vrml97Reader collects
  /// these into warnings().
  virtual void warn(const std::string & /*message*/);

  /// Record a recovery as a ReaderWarning of `kind` and pass it to warn().
  /// `preserved`: nothing was discarded.
  void note(runtime::ReaderWarning::Kind kind, const std::string &message,
            bool preserved = false);

  /// build::attachChild, noting its placement warnings.
  bool placeChild(X3DNode &parent, std::string_view field, const std::shared_ptr<X3DNode> &child,
                  runtime::Scene &scene);

  /// First physical line of `src` (BOM-stripped, sans trailing CR), or empty.
  static std::string_view firstLine(std::string_view src);

private:
  /// readDocument, for one of its at most two readings (ForwardUses.hpp).
  runtime::X3DDocument readOnce(const std::string &text);

  std::size_t depth_ = 0; // node nesting depth (DoS guard).
  bool capturingProtoFieldValue_ = false;
  bool vrml97Dialect_ = false;
  build::InterfaceIdentifierSyntax interfaceIdentifierSyntax_ = build::InterfaceIdentifierSyntax::Classic3;

  // Reader-recovery diagnostics accumulated during the current readDocument()
  // call, moved into X3DDocument.readerWarnings on return.
  std::vector<runtime::ReaderWarning> readerWarnings_;
  std::vector<runtime::ProtoWarning> protoWarnings_;
  build::AuthoredNames authoredNames_;
  StatementLines statement_{readerWarnings_, protoWarnings_};
  std::string documentVersion_;
  static std::vector<std::string> splitOnSpace(std::string_view line);
  static void parseHeaderLine(const std::vector<std::string> &parts,
                               runtime::X3DDocument &doc);
  void parseHeaderStatements(VrmlTokenizer &tok,
                                    runtime::X3DDocument &doc);
  // Scene body: a sequence of top-level statements until EOF (or, inside a
  // proto body, until the closing '}').
  // `currentProtoBody` is non-null only while parsing the body of a PROTO
  // declaration; it lets a `field IS protoField` statement deep in the body
  // record an IsConnection on the enclosing ProtoBody. Root-level
  // statements at scene scope leave it null.
  void parseSceneBody(VrmlTokenizer &tok, runtime::Scene &scene, bool inProto,
                      runtime::ProtoBody *currentProtoBody = nullptr);
  // Node production:
  //   node := "USE" Name
  //         | ["DEF" Name] TypeName "{" body "}"
  // `currentProtoBody` (non-null inside a PROTO body) threads through to the IS
  // site in parseNodeBody so `field IS protoField` records an IsConnection.
  // `parentNode` / `parentField` describe where a detected ProtoInstance sits
  // in the graph (null parent => Scene root) so its parent linkage is recorded.
  std::shared_ptr<X3DNode>
  parseNode(VrmlTokenizer &tok, runtime::Scene &scene,
            runtime::ProtoBody *currentProtoBody = nullptr,
            const std::shared_ptr<X3DNode> &parentNode = nullptr,
            const std::string &parentField = std::string());

  // An unknown node type with a `{` body, kept as runtime::UnknownNode: field
  // values become opaque attribute text (OpaqueValue.hpp), node values become
  // its children, `field IS protoField` is recorded on `currentProtoBody`.
  std::shared_ptr<X3DNode> parseUnknownNode(VrmlTokenizer &tok, runtime::Scene &scene,
                                            const std::string &def, std::size_t offset,
                                            const std::string &typeName,
                                            runtime::ProtoBody *currentProtoBody);

  // The value of field `field` on `parent` that has no reflected field: on an
  // unknown node (`opaque` set) any value; on a known node only node values,
  // where unknown-type nodes are parked through build::attachChild and other
  // nodes are dropped with a warning.
  void parseOpaqueFieldValue(VrmlTokenizer &tok, runtime::Scene &scene, X3DNode &parent,
                             const std::string &field, runtime::UnknownNode *opaque,
                             runtime::ProtoBody *currentProtoBody);

  // `[DEF n] Type {` or `USE n` ahead (one node value), or `[` opening a list
  // whose first item is one.
  static bool startsNodeValue(VrmlTokenizer &tok);
  static bool startsNodeList(VrmlTokenizer &tok);

  // The value of a field with no known type: a bracketed list, or a run of
  // numbers, booleans and strings. Empty when neither is ahead.
  static opaque::Value readUntypedValue(VrmlTokenizer &tok);

  /// Skip a number, string or list standing where `field` takes a node, with a
  /// warning. False when the next token starts something else.
  bool skipLiteralNodeValue(VrmlTokenizer &tok, const std::string &field);

  // Node body: field / nested-node / interface-decl / IS / route statements.
  // `currentProtoBody` is non-null when this body sits inside a PROTO body: a
  // `field IS protoField` statement then records an IsConnection on it bound to
  // `nodeShared` (the shared_ptr of the node whose body this is). `nodeShared`
  // also serves as the parent for any ProtoInstance nested as a child here.
  void parseNodeBody(VrmlTokenizer &tok, runtime::Scene &scene, X3DNode &node,
                     const std::string &nodeType = std::string(),
                     runtime::ProtoBody *currentProtoBody = nullptr,
                     const std::shared_ptr<X3DNode> &nodeShared = nullptr);

  // SFNode / MFNode field. `currentProtoBody` (non-null inside a PROTO body)
  // and `parentShared` (the shared_ptr of `parent`) thread on to parseNode so a
  // nested node's own IS statements are captured and a nested ProtoInstance
  // records its parent (`parentShared`) + the slot it fills (containerField).
  void applyNodeField(VrmlTokenizer &tok, runtime::Scene &scene,
                      X3DNode &parent, const FieldInfo &f,
                      runtime::ProtoBody *currentProtoBody = nullptr,
                      const std::shared_ptr<X3DNode> &parentShared = nullptr);

  // Enum field: one token via setEnumString. A bracketed MFEnum run is joined.
  static bool applyEnumField(VrmlTokenizer &tok, X3DNode &node,
                             const FieldInfo &f);
  // ROUTE statement: ROUTE Name1.field1 TO Name2.field2
  void parseRoute(VrmlTokenizer &tok, runtime::Scene &scene);
  void mapRouteFields(runtime::Scene &scene) const;
  // IMPORT / EXPORT. Two corpus shapes are accepted for each:
  //   * Single-line dot form (ISO/IEC 19776-2):
  //       IMPORT inlineDEF.importedDEF [AS localName]
  //       EXPORT localDEF [AS exportedName]
  //   * Non-standard block form (emitted by some X3D->ClassicVRML serializers,
  //     keys in any order; unknown keys ignored):
  //       IMPORT { inlineDEF Inl importedDEF Imported AS Local }
  //       EXPORT { localDEF Local AS Exported }
  // The block reader is deliberately tolerant: it populates whatever recognized
  // keys appear and never throws over an unexpected one. Both shapes record one
  // structural runtime::Import / runtime::Export so the document round-trips.
  static std::uint32_t lineOf(const VrmlToken &token) {
    return static_cast<std::uint32_t>(
        std::min<std::size_t>(token.line, std::numeric_limits<std::uint32_t>::max()));
  }

  void parseImport(VrmlTokenizer &tok, runtime::Scene &scene);

  void parseExport(VrmlTokenizer &tok, runtime::Scene &scene);

  // Read a `{ (key value)* }` block, invoking `sink(key, value)` for each pair.
  // Tolerant: a key with no following value (the closing `}` or EOF) is
  // ignored; the block is always closed balanced. Shared by the IMPORT/EXPORT
  // block forms.
  template <typename Sink>
  void parseImportExportBlock(VrmlTokenizer &tok, Sink &&sink) {
    expectPunct(tok, '{', "IMPORT/EXPORT block open");
    while (!tok.atEnd() && !tok.peek().isPunct('}')) {
      // A key must be a bare word; a stray `{`/`[`/value is skipped
      // defensively.
      if (tok.peek().kind != VrmlToken::Kind::Identifier) {
        const StatementLines::Scope scope(statement_, lineOf(tok.peek()));
        note(runtime::ReaderWarning::Kind::Syntax,
             "unexpected '" + std::string(tok.peek().text) + "' in IMPORT/EXPORT block skipped");
        tok.next();
        continue;
      }
      std::string key(tok.next().text);
      if (tok.atEnd() || tok.peek().isPunct('}'))
        break; // dangling key with no value
      std::string value(tok.next().text);
      sink(key, value);
    }
    expectPunct(tok, '}', "IMPORT/EXPORT block close");
  }
  // PROTO / EXTERNPROTO declarations (structural; no expansion).
  //   PROTO Name "[" interface "]" "{" body "}"
  //   EXTERNPROTO Name "[" interface "]" urlList
  std::shared_ptr<runtime::ProtoDeclaration>
  parseProto(VrmlTokenizer &tok, runtime::Scene &scene);

  std::shared_ptr<runtime::ExternProtoDeclaration>
  parseExternProto(VrmlTokenizer &tok, runtime::Scene &scene);

  // interface := ( accessType FieldType fieldName [defaultValue] )*
  std::vector<runtime::ProtoField> parseInterface(VrmlTokenizer &tok,
                                                  const std::string &prototype,
                                                  bool allowDefaults,
                                                  runtime::Scene *scope = nullptr,
                                                  runtime::ProtoBody *body = nullptr);

  // Proto instance: `TypeName { (fieldName fieldValue)* }` recorded as data.
  void parseProtoInstance(VrmlTokenizer &tok, runtime::Scene &scene,
                          const std::string &def, const std::string &typeName,
                          runtime::ProtoBody *body);
  // Inline interface declaration inside a node body (Script user fields, etc.):
  //   accessType FieldType fieldName [ IS protoField | defaultValue ]
  // On Script and programmable-shader nodes (ISO/IEC 19776-2 A.3), the
  // declaration is captured into the
  // DynamicFieldStore as an AuthorFieldDecl so it becomes visible to the
  // runtime (ROUTE endpoint resolution, SAI get/set). The access keyword maps
  // per accessTypeFromName (field->initializeOnly, exposedField->inputOutput,
  // eventIn->inputOnly, eventOut->outputOnly); the boxed default seeds the
  // value store (empty for input/outputOnly). Declaration IS mappings are
  // recorded on the enclosing ProtoBody (ISO/IEC 19776-2 A.3).
  void consumeInterfaceDeclaration(VrmlTokenizer &tok,
                                   runtime::Scene &scene,
                                   const std::shared_ptr<X3DNode> &nodeShared,
                                   runtime::ProtoBody *currentProtoBody,
                                   build::ScriptFieldNames *names = nullptr);

  // Register one author field declaration on `node` in the author-field store. Empty
  // initialValue for input/outputOnly (they carry no persistent value) is the
  // store's own contract; we pass through whatever the caller boxed.
  static void captureAuthorField(runtime::Scene &scene,
                                 const std::shared_ptr<X3DNode> &node,
                                 const std::string &name,
                                 X3DFieldType type, AccessType access,
                                 std::any initialValue);
  // Node-list recovery helpers.

  // Inside an MFNode list (or a bare-node field position), the corpus mixes in
  // statements and stray tokens that are not node type names: ROUTE/PROTO/...
  // declarations, an extra `}` from a malformed sibling, a leading `[`, or a
  // raw scalar where this (newer) model exposes an SFNode/MFNode field. Returns
  // true if it recognized and consumed such a non-node item (so the caller's
  // loop should `continue`); false if `peek()` begins a node and
  // `parseNode` should run. A malformed embedded ROUTE, PROTO, EXTERNPROTO,
  // IMPORT or EXPORT throws as it does at scene level.
  bool skipNonNodeListItem(
      VrmlTokenizer &tok, runtime::Scene &scene,
      runtime::ProtoBody *body = nullptr,
      const std::shared_ptr<X3DNode> &parent = nullptr);

  // Skip a NULL in an MFNode list with a warning. ISO/IEC 19776-2 has only node
  // statements there; NULL is a value of SFNode.
  bool skipNullListItem(VrmlTokenizer &tok);

  // Drain any inline EXTERNPROTO/PROTO/ROUTE declarations (and stray tokens)
  // that precede a node value in an SFNode field slot — the corpus writes
  // `field EXTERNPROTO X[...][url] X { ... }`. Returns false if the value
  // position is exhausted (`}` / `]` / EOF) so the caller should not parseNode.
  bool drainLeadingDeclarations(
      VrmlTokenizer &tok, runtime::Scene &scene,
      runtime::ProtoBody *body = nullptr,
      const std::shared_ptr<X3DNode> &parent = nullptr);
  // Skipping helpers.

  // Consume a balanced `{ ... }` block (the lexer already split punctuation).
  // Used to skip the body of an unknown node type.
  void skipBalancedBraceBlock(VrmlTokenizer &tok);

  // Skip the value of an unknown field: a child node `Type{...}` / `USE x`, a
  // bracketed `[ ... ]` list (balanced), a run of numbers, or a single bare
  // token.
  void skipFieldValue(VrmlTokenizer &tok);

  // Skip the remainder of a `{ ... }` block whose opening '{' was already
  // consumed by the caller.
  void skipRestOfBraceBlock(VrmlTokenizer &tok);
  // Proto defaults use the declaration scope; Script defaults use a temporary
  // scope. Neither shares the enclosing document's DEF table.
  void captureNodeDefault(VrmlTokenizer &tok, runtime::ProtoField &field,
                          runtime::Scene *scope = nullptr,
                          runtime::ProtoBody *body = nullptr);

  void captureInstanceNodeValue(VrmlTokenizer &tok, runtime::Scene &scene,
                                runtime::ProtoFieldValue &fv, X3DFieldType ty,
                                runtime::ProtoBody *body);
  // Small token utilities + error formatting.
  static ParseError error(const VrmlToken &t, const std::string &msg);

  // Consume a word, number, or string token; reject punctuation and EOF.
  static std::string expectWord(VrmlTokenizer &tok, std::string_view what);

  static void expectPunct(VrmlTokenizer &tok, char c, std::string_view what);

  // True if the next token plausibly begins a default value (not a closing
  // bracket and not the start of the next interface declaration's accessType).
  static bool hasDefaultValueAhead(VrmlTokenizer &tok);

  static bool isAccessTypeWord(std::string_view w);

  static std::shared_ptr<runtime::ExternProtoDeclaration>
  findExternProto(const runtime::Scene &scene, const std::string &name);

};

} // namespace x3d::codec

#endif // X3D_PARSE_CLASSIC_VRML_READER_HPP
