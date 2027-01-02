#include "ClassicVrmlReader.hpp"
#include "Vrml97Dialect.hpp"

#include "DynamicField.hpp"
#include "FieldAliases.hpp"
#include "FieldValueIO.hpp"
#include "HeaderDiagnostics.hpp"
#include "JsonLite.hpp"
#include "ProtoNameMaps.hpp"
#include "NodeBuilder.hpp"
#include "NumberRun.hpp"
#include "OpaqueValue.hpp"
#include "OpenNodeScope.hpp"
#include "RecursionLimits.hpp"

#include <charconv>
#include <optional>

namespace x3d::codec {
namespace {
enum class HeaderStatement { Profile, Component, Unit, Meta };

// The numeric value ahead, decoded from the source text and consumed; empty,
// with nothing consumed, when collectFieldValue must read it. A bare MF element
// is left to collectFieldValue.
std::any readNumericValue(VrmlTokenizer &tok, X3DFieldType type) {
  const VrmlToken &first = tok.peek();
  std::size_t pos = first.sourceOffset;
  if (isMF(type)) {
    if (!first.isPunct('[')) return {};
    ++pos;
  } else if (first.kind != VrmlToken::Kind::Number) {
    return {};
  }
  std::any value = readNumbers(type, tok.source(), pos);
  if (value.has_value()) tok.skipTo(pos);
  return value;
}

bool applyNumericField(VrmlTokenizer &tok, X3DNode &node, const FieldInfo &field) {
  // PixelTexture3D.image has a separate packed-texel decoder.
  if (!field.isWritable() || field.x3dName == "image") return false;
  const std::any value = readNumericValue(tok, field.type);
  if (!value.has_value()) return false;
  field.set(node, value);
  return true;
}

// The value in a PROTO, Script or shader field declaration of a non-node,
// non-enum type. One that does not parse is noted as `owner`.`name`.
std::any readFieldValue(VrmlTokenizer &tok, X3DFieldType type, const std::string &owner,
                        const std::string &name) {
  std::any value = readNumericValue(tok, type);
  if (!value.has_value())
    value = parseCheckedValue(owner, name, type, build::collectFieldValue(tok, type), kNoDeclaredValue);
  return value;
}

std::optional<HeaderStatement> headerStatement(const VrmlToken &token) {
  if (token.isWord("PROFILE")) return HeaderStatement::Profile;
  if (token.isWord("COMPONENT")) return HeaderStatement::Component;
  if (token.isWord("UNIT")) return HeaderStatement::Unit;
  if (token.isWord("META")) return HeaderStatement::Meta;
  return std::nullopt;
}

// Application-specific comments, not ClassicVRML grammar. Invalid payloads are
// ignored as comments; metadata is attached only to the immediately next token.
template <typename Declaration>
void applyPrototypeMetadata(const VrmlToken &token, Declaration &declaration) {
  const auto payload = token.annotationAfter(VrmlTokenizer::prototypeMetadataPrefix);
  if (payload.empty()) return;
  try {
    auto values = json::parseComplete(std::string(payload));
    if (!values->isArray() || values->array().size() != 2 ||
        !values->array()[0].isString() || !values->array()[1].isString()) return;
    declaration.appinfo = values->array()[0].str();
    declaration.documentation = values->array()[1].str();
  } catch (const std::runtime_error &) {
    // Comments must not make an otherwise valid scene fail to parse.
  }
}

// The attributes of <meta> that META has no place for, in the same kind of comment.
void applyMetaAttributes(const VrmlToken &token, runtime::Meta &meta) {
  const auto payload = token.annotationAfter(VrmlTokenizer::metaAttributesPrefix);
  if (payload.empty()) return;
  try {
    auto values = json::parseComplete(std::string(payload));
    if (!values->isObject()) return;
    for (const auto &[name, value] : values->object()) {
      if (!value.isString()) continue;
      if (name == "dir") meta.dir = value.str();
      else if (name == "http-equiv") meta.httpEquiv = value.str();
      else if (name == "lang") meta.lang = value.str();
      else if (name == "scheme") meta.scheme = value.str();
    }
  } catch (const std::runtime_error &) {
    // As above.
  }
}
} // namespace

Encoding ClassicVrmlReader::encoding() const { return Encoding::ClassicVRML; }

runtime::X3DDocument ClassicVrmlReader::readDocument(const std::string &text) {
  return authoredNames_.forward().readDocument([&] { return readOnce(text); });
}

runtime::X3DDocument ClassicVrmlReader::readOnce(const std::string &text) {
  runtime::X3DDocument doc;
  readerWarnings_.clear();
  protoWarnings_.clear();
  authoredNames_.clear();
  statement_.reset();
  // Readers own the 3.0 floor explicitly (the X3DDocument
  // member default is the 4.1 authoring default). The header parse below
  // overwrites this on every well-formed path; this covers malformed ones.
  doc.version = "3.0";
  doc.versionDeclared = false;
  std::string_view src(text);
  // VrmlTokenizer skips comment lines, including the header, so we read the
  // version off the raw first line here and let the tokenizer skip it.
  const auto header = firstLine(src);
  const auto parts = splitOnSpace(header);
  if (!header.empty() && header.front() == '#')
    parseHeaderLine(parts, doc);

  // Dialect hook: validate / react to the header line (VRML97 rejects V1.0,
  // sets a default profile, etc.). Base accepts everything best-effort.
  vrml97Dialect_ = encoding() == Encoding::VRML97 && (parts.empty() || parts[0] != "#X3D");
  {
    const StatementLines::Scope headerLine(statement_, 1);
    onHeaderLine(parts, doc);
  }
  doc.rootMissing = parts.empty() || (parts.front() != "#X3D" && parts.front() != "#VRML");
  if (!vrml97Dialect_) {
    if (parts.empty() || parts.front() != "#X3D") {
      doc.fileHeaderError = "A ClassicVRML file must start with an X3D header";
    } else if (parts.size() < 2 || !doc.versionDeclared || parts[1] != "V" + doc.version) {
      doc.fileHeaderError = "A ClassicVRML header requires an X3D version starting with V";
    } else if (parts.size() < 3 || parts[2] != "utf8") {
      doc.fileHeaderError = "A ClassicVRML header must declare utf8 for this reader";
    } else if (!header.starts_with("#X3D " + parts[1] + " " + parts[2])) {
      doc.fileHeaderError = "A ClassicVRML header requires single spaces between its tokens";
    }
  }
  using Syntax = build::InterfaceIdentifierSyntax;
  interfaceIdentifierSyntax_ = vrml97Dialect_ ? Syntax::Vrml97
      : doc.version.starts_with("4.") ? Syntax::Classic4 : Syntax::Classic3;

  // Only a `#` line is a header; headerless content starts on its first line.
  documentVersion_ = doc.version;
  authoredNames_.forward().setDocument(doc);
  const bool fragment = parts.size() == 4 && parts[3] == VrmlTokenizer::fragmentHeader;
  VrmlTokenizer tok(src, /*firstLineIsHeader=*/!header.empty() && header.front() == '#', fragment ? 0 : 1);
  parseHeaderStatements(tok, doc);
  parseSceneBody(tok, doc.scene, /*inProto=*/false);

  authoredNames_.checkScope(doc.scene.imports, doc.scene.exports, readerWarnings_);
  mapRouteFields(doc.scene);
  doc.scene.resolveRoutes();
  statement_.finish();
  doc.readerWarnings.insert(doc.readerWarnings.end(), readerWarnings_.begin(),
                            readerWarnings_.end());
  doc.protoWarnings = std::move(protoWarnings_);
  return doc;
}

std::string ClassicVrmlReader::mapFieldName(const std::string & /*nodeType*/,
                                            const std::string &token) const {
  return token;
}

void ClassicVrmlReader::onHeaderLine(const std::vector<std::string> & /*parts*/,
                                     runtime::X3DDocument & /*doc*/) {}

void ClassicVrmlReader::warn(const std::string & /*message*/) {}

void ClassicVrmlReader::note(runtime::ReaderWarning::Kind kind, const std::string &message,
                             bool preserved) {
  readerWarnings_.push_back({kind, message, preserved});
  const auto line = statement_.line();
  warn(line == 0 ? message : message + " (line " + std::to_string(line) + ")");
}

bool ClassicVrmlReader::placeChild(X3DNode &parent, std::string_view field,
                                   const std::shared_ptr<X3DNode> &child, runtime::Scene &scene) {
  std::vector<runtime::ReaderWarning> placement;
  const bool attached = build::attachChild(parent, field, child, &scene, &placement);
  for (const auto &w : placement) note(w.kind, w.detail, w.preserved);
  return attached;
}

std::string_view ClassicVrmlReader::firstLine(std::string_view src) {
  if (src.size() >= 3 && static_cast<unsigned char>(src[0]) == 0xEF &&
      static_cast<unsigned char>(src[1]) == 0xBB &&
      static_cast<unsigned char>(src[2]) == 0xBF)
    src.remove_prefix(3);
  std::size_t nl = src.find('\n');
  std::string_view line = src.substr(0, nl);
  if (!line.empty() && line.back() == '\r')
    line.remove_suffix(1);
  return line;
}

std::vector<std::string> ClassicVrmlReader::splitOnSpace(std::string_view line) {
  std::vector<std::string> parts;
  std::string cur;
  for (char c : line) {
    if (c == ' ' || c == '\t') {
      if (!cur.empty()) {
        parts.push_back(cur);
        cur.clear();
      }
    } else {
      cur += c;
    }
  }
  if (!cur.empty())
    parts.push_back(cur);
  return parts;
}

void ClassicVrmlReader::parseHeaderLine(const std::vector<std::string> &parts,
                                        runtime::X3DDocument &doc) {
  // A `#VRML`/`#VRML97` payload is VRML97 — floor to the X3D 3.0 baseline.
  // X3D has no V2.0/V1.0, so never let such a token reach a writer.
  if (!parts.empty() && (parts[0] == "#VRML" || parts[0] == "#VRML97")) {
    doc.version = "3.0";
    return;
  }
  if (parts.size() >= 2) {
    // parts[1] is like "V4.0" or "V2.0"; strip a leading 'V'/'v'.
    std::string ver = parts[1];
    if (!ver.empty() && (ver.front() == 'V' || ver.front() == 'v'))
      ver.erase(ver.begin());
    if (!ver.empty()) {
      // Clamp a sub-3.0 (legacy/VRML) major up to the 3.0 floor; leave >= 3.0
      // (incl. future versions we have no manifest for) untouched.
      // A token with no leading integer major (`#X3D Vbeta`) declares nothing.
      int major = 0;
      if (std::from_chars(ver.data(), ver.data() + ver.size(), major).ec != std::errc{})
        return;
      doc.version = (major < 3) ? std::string("3.0") : ver;
      doc.versionDeclared = major >= 3;
    }
  }
}

void ClassicVrmlReader::parseHeaderStatements(VrmlTokenizer &tok,
                                              runtime::X3DDocument &doc) {
  std::optional<HeaderStatement> last;
  while (const auto statement = headerStatement(tok.peek())) {
    const VrmlToken &t = tok.peek();
    const StatementLines::Scope scope(statement_, lineOf(t));
    if (doc.version.starts_with("4.")) {
      if (last && (*statement < *last || *statement == HeaderStatement::Profile)) {
        const std::string detail = *statement == HeaderStatement::Profile
            ? "PROFILE must appear once, immediately after the ClassicVRML header"
            : std::string(t.text) + " is out of order in the ClassicVRML header";
        const bool preserved = *statement != HeaderStatement::Profile || doc.profileRaw.empty();
        readerWarnings_.push_back(headerDiagnostic(detail, preserved));
      }
      if (!last || *last < *statement) last = statement;
    }
    if (*statement == HeaderStatement::Profile) {
      tok.next();
      std::string name = expectWord(tok, "PROFILE name");
      doc.setProfileToken(name);
    } else if (*statement == HeaderStatement::Component) {
      tok.next();
      // `COMPONENT name:level` — the lexer keeps "name:level" as one token.
      std::string spec = expectWord(tok, "COMPONENT spec");
      runtime::Component comp;
      std::size_t colon = spec.find(':');
      if (colon == std::string::npos) {
        comp.name = spec;
        comp.level = 1;
      } else {
        comp.name = spec.substr(0, colon);
        comp.level = parseInt(spec.substr(colon + 1));
      }
      doc.head.components.push_back(std::move(comp));
    } else if (*statement == HeaderStatement::Unit) {
      tok.next();
      runtime::Unit u;
      u.category = expectWord(tok, "UNIT category");
      u.name = expectWord(tok, "UNIT name");
      u.conversionFactor = parseUnitConversionFactor(expectWord(tok, "UNIT factor"));
      doc.head.units.push_back(std::move(u));
    } else {
      runtime::Meta m;
      applyMetaAttributes(tok.next(), m);
      m.name = expectWord(tok, "META name");
      m.content = expectWord(tok, "META content");
      doc.head.meta.push_back(std::move(m));
    }
  }
}

void ClassicVrmlReader::parseSceneBody(VrmlTokenizer &tok,
                                       runtime::Scene &scene, bool inProto,
                                       runtime::ProtoBody *currentProtoBody) {
  for (;;) {
    const VrmlToken &t = tok.peek();
    if (t.atEnd())
      return;
    if (inProto && t.isPunct('}'))
      return; // proto body terminator (consumed by caller)
    const StatementLines::Scope scope(statement_, lineOf(t));

    if (t.isWord("ROUTE")) {
      parseRoute(tok, scene);
    } else if (t.isWord("PROTO")) {
      auto decl = parseProto(tok, scene);
      if (currentProtoBody) currentProtoBody->recordProto(decl);
    } else if (t.isWord("EXTERNPROTO")) {
      auto decl = parseExternProto(tok, scene);
      if (currentProtoBody) currentProtoBody->recordExternProto(decl);
    } else if (t.isWord("IMPORT")) {
      parseImport(tok, scene);
    } else if (t.isWord("EXPORT")) {
      parseExport(tok, scene);
    } else {
      if (interfaceIdentifierSyntax_ == build::InterfaceIdentifierSyntax::Classic4 && headerStatement(t)) {
        readerWarnings_.push_back(headerDiagnostic(
            std::string(t.text) + " must precede the ClassicVRML scene statements", false));
      }
      // A node statement (DEF/USE/<TypeName>). A proto-instance is detected
      // inside parseNode by checking the scene proto table first. At scene
      // root the parent is null (Scene root) and the parent field is empty.
      const auto instanceCount = currentProtoBody
          ? currentProtoBody->nestedInstances.size() : 0;
      auto node = parseNode(tok, scene, currentProtoBody,
                            /*parentNode=*/nullptr, /*parentField=*/"");
      if (node) {
        scene.addRootNode(node);
        if (currentProtoBody) currentProtoBody->recordNode(node);
      } else if (currentProtoBody &&
                 currentProtoBody->nestedInstances.size() > instanceCount) {
        currentProtoBody->recordInstance(instanceCount);
      }
    }
  }
}

std::shared_ptr<X3DNode>
ClassicVrmlReader::parseNode(VrmlTokenizer &tok, runtime::Scene &scene,
                             runtime::ProtoBody *currentProtoBody,
                             const std::shared_ptr<X3DNode> &parentNode,
                             const std::string &parentField) {
  NestingGuard guard(depth_,
                     "ClassicVRML"); // bound recursive node nesting.
  const auto offset = tok.peek().sourceOffset;
  const std::uint32_t line = lineOf(tok.peek());
  const StatementLines::Scope scope(statement_, line);
  std::string def;
  if (tok.peek().isWord("USE")) {
    tok.next();
    std::string name = expectWord(tok, "USE name");
    return authoredNames_.forward().resolve(scene, name, offset, "", readerWarnings_); // identity sharing
  }
  if (tok.peek().isWord("DEF")) {
    tok.next();
    def = expectWord(tok, "DEF name");
  }

  std::string rawTypeName = expectWord(tok, "node type name");
  // VRML97 permits repeated DEFs and resolves USE to the closest prior declaration.
  if (!vrml97Dialect_ && tok.peek().isPunct('{'))
    authoredNames_.recordDef(def, offset, readerWarnings_);

  // Proto-vs-node: a declared (or extern) proto instantiates a ProtoInstance,
  // not a factory node. Check the proto table before the factory (under the
  // raw name; proto names are user-defined and never go through the dialect).
  if (scene.findProto(rawTypeName) || findExternProto(scene, rawTypeName)) {
    // Retain the structural instance for expansion and round-tripping, and
    // return a template node for its exact authored graph slot outside a
    // PROTO body. Record its parent and containerField for expansion.
    {
      const build::ForwardUses::Body inside(authoredNames_.forward(), def, offset);
      parseProtoInstance(tok, scene, def, rawTypeName, currentProtoBody);
    }
    if (!scene.protoInstances.empty()) {
      // In a PROTO body a DEF'd instance is also a template node, so that a USE
      // in the body can share it.
      if (capturingProtoFieldValue_ || (currentProtoBody && !def.empty())) {
        auto inst = std::move(scene.protoInstances.back());
        scene.protoInstances.pop_back();
        auto node = authoredNames_.forward().makeInstance(std::move(inst), offset);
        build::defineDef(scene, node->getDEF(), node);
        return node;
      }
      scene.protoInstances.back().parent = parentNode;
      scene.protoInstances.back().parentField = parentField;
      if (!currentProtoBody) {
        auto node = authoredNames_.forward().makeInstance(scene.protoInstances.back(), offset);
        scene.protoInstances.back().placementTemplate = node;
        build::defineDef(scene, def, node);
        return node;
      }
      if (currentProtoBody) {
        // Inside a PROTO body: this instance belongs to the body template, not
        // the flat scene list — move it so it expands per outer instantiation.
        currentProtoBody->nestedInstances.push_back(
            std::move(scene.protoInstances.back()));
        scene.protoInstances.pop_back();
        if (parentNode)
          currentProtoBody->recordChildInstance(
              parentNode, parentField,
              currentProtoBody->nestedInstances.size() - 1);
      }
    }
    return nullptr;
  }

  // Stray prose recovery: a known type name immediately followed by another
  // word (never '{') is a word that merely happens to collide with a node type
  // (e.g. leaked from a misused comment block such as
  // ` * ... creates a Box with ...` — `Box` is a real type, `with` follows).
  // A real node value is always `[DEF name] Type {`. Gate tightly:
  //   * `def.empty()` — a preceding DEF is an unambiguous authoring signal of
  //     a real node, so `DEF n Type` with a missing '{' still throws below;
  //   * the next token is a bare Identifier word (prose continuation), not '{'
  //     (a real body) and not structural punctuation `[`/`]`/`}` (which would
  //     indicate a genuine — possibly binary/garbage — value/closer, left for
  //     the existing unknown-value / missing-'{' paths rather than diverted
  //     here). This keeps the genuine-node path and all currently-passing
  //     files on their exact existing code path.
  if (def.empty() && tok.peek().kind == VrmlToken::Kind::Identifier &&
      !tok.peek().isPunct('{')) {
    note(runtime::ReaderWarning::Kind::Syntax,
         "ignored stray token '" + rawTypeName + "' (type name not followed by '{')");
    return nullptr;
  }

  auto node = authoredNames_.forward().take(offset);
  if (!node) node = build::beginNode(rawTypeName);
  if (!node && tok.peek().isPunct('{'))
    return parseUnknownNode(tok, scene, def, offset, rawTypeName, currentProtoBody);
  if (!node) {
    // Unknown node type with no `{` body (e.g. an EXTERNPROTO whose
    // declaration is mid-file, or a malformed body): warn and return without
    // consuming a block so the caller keeps going. If a value-shaped token
    // follows, skip the value instead.
    note(runtime::ReaderWarning::Kind::UnknownNode,
         "unknown node '" + rawTypeName + "' discarded");
    if (tok.peek().isPunct('[') ||
        tok.peek().kind == VrmlToken::Kind::Number ||
        tok.peek().kind == VrmlToken::Kind::String)
      skipFieldValue(tok);
    return nullptr;
  }

  node->setSourceLine(line);
  if (vrml97Dialect_)
    vrml97::applyDefaults(*node);
  if (!def.empty()) {
    node->setDEF(def);
    // Register DEF before recursing the body so a nested USE resolves to it.
    build::defineDef(scene, def, node);
  }
  // Keep a DEF'd node open while its body is read so a USE of it inside the
  // body is not attached (the node would contain itself).
  authoredNames_.forward().define(def, offset, *node);
  OpenNodeScope open(def.empty() ? nullptr : node.get());
  const build::ForwardUses::Body inside(authoredNames_.forward(), def, offset);

  expectPunct(tok, '{', "node body open");
  build::ChildBatch children(*node);
  parseNodeBody(tok, scene, *node, rawTypeName, currentProtoBody, node);
  children.flush();
  // Normally the body is closed by its own '}'. If parseNodeBody returned on a
  // stray container-closer (a ']' belonging to an enclosing array, or an
  // over-count '}'), the body had a missing/swallowed '}': consume the '}' if
  // present, otherwise warn and leave the closer for the enclosing container
  // (the MFNode list's expectPunct(']'), or the parent body). Gate the
  // leniency on a stray-closer being ahead so a truncated document
  // (any other token / EOF) still throws via expectPunct.
  if (tok.peek().isPunct('}')) {
    tok.next();
  } else if (tok.peek().isPunct(']')) {
    note(runtime::ReaderWarning::Kind::Syntax,
         "missing '}' closing the " + rawTypeName + " node; closed at the enclosing ']'", true);
  } else {
    expectPunct(tok, '}', "node body close");
  }
  return node;
}

bool ClassicVrmlReader::startsNodeValue(VrmlTokenizer &tok) {
  const VrmlToken &t = tok.peek();
  if (t.isWord("DEF") || t.isWord("USE")) return true;
  return t.kind == VrmlToken::Kind::Identifier && !t.isString && tok.peek2().isPunct('{');
}

bool ClassicVrmlReader::startsNodeList(VrmlTokenizer &tok) {
  if (!tok.peek().isPunct('[')) return false;
  const VrmlToken &t = tok.peek2();
  return t.kind == VrmlToken::Kind::Identifier && !t.isString && !t.isWord("TRUE") &&
         !t.isWord("FALSE");
}

std::shared_ptr<X3DNode> ClassicVrmlReader::parseUnknownNode(
    VrmlTokenizer &tok, runtime::Scene &scene, const std::string &def, std::size_t offset,
    const std::string &typeName, runtime::ProtoBody *currentProtoBody) {
  note(runtime::ReaderWarning::Kind::UnknownNode,
       "unknown node '" + typeName +
           "' kept as opaque content (not interpreted; the XML, ClassicVRML and JSON "
           "writers re-emit its fields and children)",
       true);
  auto node = std::static_pointer_cast<runtime::UnknownNode>(
      authoredNames_.forward().take(offset, /*unknown=*/true));
  if (!node) node = std::make_shared<runtime::UnknownNode>(typeName);
  node->setSourceLine(statement_.line());
  if (!def.empty()) {
    node->setDEF(def);
    build::defineDef(scene, def, node);
  }
  authoredNames_.forward().define(def, offset, *node);
  OpenNodeScope open(def.empty() ? nullptr : node.get());
  const build::ForwardUses::Body inside(authoredNames_.forward(), def, offset);
  expectPunct(tok, '{', "node body open");
  for (;;) {
    const VrmlToken &t = tok.peek();
    if (t.atEnd())
      throw error(t, "end of file inside the " + typeName + " node opened at line " +
                         std::to_string(node->sourceLine()) + " (missing '}'),");
    if (t.isPunct('}')) {
      tok.next();
      break;
    }
    const StatementLines::Scope scope(statement_, lineOf(t));
    if (t.isPunct(']')) {
      note(runtime::ReaderWarning::Kind::Syntax,
           "missing '}' closing the " + typeName + " node; closed at the enclosing ']'", true);
      break;
    }
    // ROUTE, IMPORT and EXPORT may stand wherever a field may (§4.4.8.2,
    // §9.2.5, §9.2.6); they belong to the enclosing scene or PROTO body.
    if (t.isWord("ROUTE")) {
      parseRoute(tok, scene);
      continue;
    }
    if (t.isWord("IMPORT")) {
      parseImport(tok, scene);
      continue;
    }
    if (t.isWord("EXPORT")) {
      parseExport(tok, scene);
      continue;
    }
    // Author field declarations live in the author-field store, as on Script.
    if (isAccessTypeWord(t.text) && !t.isString) {
      consumeInterfaceDeclaration(tok, scene, node, currentProtoBody);
      continue;
    }
    // A declaration outside a PROTO body is kept at scene scope; inside one it
    // has no slot on an opaque node.
    if (t.isWord("PROTO") || t.isWord("EXTERNPROTO")) {
      if (currentProtoBody)
        readerWarnings_.push_back({runtime::ReaderWarning::Kind::UnknownNode,
                                   "'" + std::string(t.text) + "' statement inside unknown node '" +
                                       typeName + "' discarded"});
      if (t.isWord("PROTO"))
        parseProto(tok, scene);
      else
        parseExternProto(tok, scene);
      continue;
    }
    const std::string name = expectWord(tok, "field name");
    if (tok.peek().isWord("IS")) {
      tok.next();
      std::string protoField = expectWord(tok, "IS proto-field name");
      if (currentProtoBody)
        currentProtoBody->isConnections.push_back(
            runtime::IsConnection{node, name, protoField});
      continue;
    }
    parseOpaqueFieldValue(tok, scene, *node, name, node.get(), currentProtoBody);
  }
  return node;
}

void ClassicVrmlReader::parseOpaqueFieldValue(VrmlTokenizer &tok, runtime::Scene &scene,
                                              X3DNode &parent, const std::string &field,
                                              runtime::UnknownNode *opaque,
                                              runtime::ProtoBody *currentProtoBody) {
  // Inside a PROTO body an instance under an opaque node has no placement the
  // body records; it is dropped with a warning rather than left unplaced.
  const std::size_t instanceCount =
      currentProtoBody ? currentProtoBody->nestedInstances.size() : 0;
  const auto attach = [&](const std::shared_ptr<X3DNode> &child) {
    if (currentProtoBody && currentProtoBody->nestedInstances.size() > instanceCount) {
      readerWarnings_.push_back(
          {runtime::ReaderWarning::Kind::UnknownNode,
           "prototype instance in field '" + field + "' of " + parent.nodeTypeName() +
               " inside a PROTO body discarded"});
      currentProtoBody->nestedInstances.resize(instanceCount);
    }
    if (!child) return;
    if (!opaque && !dynamic_cast<const runtime::UnknownNode *>(child.get())) {
      note(runtime::ReaderWarning::Kind::UnknownField, "node '" + child->nodeTypeName() + "' in unknown field '" +
                                         field + "' on " + parent.nodeTypeName() + " dropped");
      return;
    }
    if (!placeChild(parent, field, child, scene))
      noteEnclosingUse(readerWarnings_, *child);
  };
  if (tok.peek().isWord("NULL")) {
    tok.next();
    return;
  }
  if (startsNodeValue(tok)) {
    attach(parseNode(tok, scene, currentProtoBody, nullptr, field));
    return;
  }
  if (startsNodeList(tok)) {
    tok.next(); // '['
    while (!tok.atEnd() && !tok.peek().isPunct(']')) {
      if (skipNullListItem(tok)) continue;
      if (skipNonNodeListItem(tok, scene, currentProtoBody, nullptr))
        continue;
      const StatementLines::Scope scope(statement_, lineOf(tok.peek()));
      attach(parseNode(tok, scene, currentProtoBody, nullptr, field));
    }
    expectPunct(tok, ']', "MFNode list close");
    return;
  }
  if (!opaque) {
    skipFieldValue(tok);
    return;
  }
  const opaque::Value value = readUntypedValue(tok);
  if (value.atoms.empty() && !value.list) {
    note(runtime::ReaderWarning::Kind::Syntax, "unreadable value for field '" + field + "' on unknown node '" +
         opaque->typeName + "' skipped");
    skipFieldValue(tok);
    return;
  }
  // Character data (an XML CDATA body) travels as a sourceCode string, as it
  // does for Script.
  if (field == "sourceCode" && opaque->text.empty() && !value.list &&
      value.atoms.size() == 1 && value.atoms[0].quoted) {
    opaque->text = value.atoms[0].text;
    return;
  }
  opaque->attributes.emplace_back(field, opaque::toWire(value));
}

opaque::Value ClassicVrmlReader::readUntypedValue(VrmlTokenizer &tok) {
  opaque::Value value;
  const auto take = [&] {
    const VrmlToken t = tok.next();
    value.atoms.push_back({std::string(t.text), t.kind == VrmlToken::Kind::String});
  };
  if (tok.peek().isPunct('[')) {
    tok.next();
    value.list = true;
    while (!tok.atEnd() && !tok.peek().isPunct(']')) take();
    expectPunct(tok, ']', "value list close");
    return value;
  }
  const auto isAtom = [](const VrmlToken &t) {
    return t.kind == VrmlToken::Kind::Number || t.kind == VrmlToken::Kind::String ||
           t.isWord("TRUE") || t.isWord("FALSE");
  };
  while (isAtom(tok.peek())) take();
  return value;
}

void ClassicVrmlReader::parseNodeBody(
    VrmlTokenizer &tok, runtime::Scene &scene, X3DNode &node,
    const std::string &nodeType, runtime::ProtoBody *currentProtoBody,
    const std::shared_ptr<X3DNode> &nodeShared) {
  const FieldTable &table = node.fields();
  build::ScriptFieldNames names(node, documentVersion_);
  for (;;) {
    const VrmlToken &t = tok.peek();
    if (t.atEnd())
      throw error(t, "end of file inside the " + nodeType + " node opened at line " +
                         std::to_string(node.sourceLine()) + " (missing '}'),");
    if (t.isPunct('}'))
      return;
    const StatementLines::Scope scope(statement_, lineOf(t));

    // Stray container-closer where a field name is expected. This only ever
    // arises when an enclosing MF array / node body was left un-terminated
    // upstream (e.g. its intended `]`/`}` was swallowed by an inline `#`
    // comment, or a child node omitted its '}'). A bare ']' (or an over-count
    // '}', already handled above) is never a valid node-body statement head,
    // so treat the node as closed and let the enclosing container consume the
    // closer (parseNode's lenient body-close, or the MFNode list's ']'). Leave
    // the token unconsumed so that resync.
    if (t.isPunct(']')) {
      note(runtime::ReaderWarning::Kind::Syntax,
           "unexpected ']' inside the " + (nodeType.empty() ? node.nodeTypeName() : nodeType) +
               " node; read as its missing '}'",
           true);
      return;
    }

    // ROUTE, IMPORT, EXPORT and PROTO inside a node body (§4.4.8.2, §9.2.5,
    // §9.2.6): they belong to the enclosing scene or PROTO body.
    if (t.isWord("ROUTE")) {
      parseRoute(tok, scene);
      continue;
    }
    if (t.isWord("IMPORT")) {
      parseImport(tok, scene);
      continue;
    }
    if (t.isWord("EXPORT")) {
      parseExport(tok, scene);
      continue;
    }
    if (t.isWord("PROTO")) {
      auto decl = parseProto(tok, scene);
      if (currentProtoBody && nodeShared)
        currentProtoBody->recordChildProto(nodeShared, decl);
      continue;
    }
    if (t.isWord("EXTERNPROTO")) {
      auto decl = parseExternProto(tok, scene);
      if (currentProtoBody && nodeShared)
        currentProtoBody->recordChildExternProto(nodeShared, decl);
      continue;
    }

    // Inline interface declaration (Script/ProtoBody fields):
    //   accessType FieldType fieldName [value]
    // On a Script node these are author field declarations that must become
    // visible to the runtime (ROUTE wiring, SAI get/set): capture them into
    // the DynamicFieldStore as AuthorFieldDecls. On any other node the
    // model has no slot for them, so they are consumed/skipped as before.
    // `field [` is no declaration: it is the bindings' `field` node list, which
    // VrmlWriter writes for a node placed directly inside a Script or shader.
    if (isAccessTypeWord(t.text) && !t.isString &&
        !(t.isWord("field") && tok.peek2().isPunct('['))) {
      consumeInterfaceDeclaration(tok, scene, nodeShared, currentProtoBody, &names);
      continue;
    }

    // Otherwise the leading token is a field name. Apply the dialect rename
    // (identity for ClassicVRML; e.g. VRML97 LOD.level -> children) before
    // looking it up in the reflection table.
    std::string rawName = expectWord(tok, "field name");
    std::string name = mapFieldName(nodeType, rawName);
    std::string_view canonicalName = canonicalInputFieldName(
        nodeType.empty() ? node.nodeTypeName() : nodeType, name);

    // `name IS protoField` — proto interface mapping. Inside a PROTO body
    // (currentProtoBody non-null) record an IsConnection binding this body
    // node's field to the named interface field; outside a proto body there
    // is nowhere to record it, so it is consumed (skipped) as before.
    if (tok.peek().isWord("IS")) {
      tok.next();
      std::string protoField = expectWord(tok, "IS proto-field name");
      if (currentProtoBody && nodeShared)
        currentProtoBody->isConnections.push_back(
            runtime::IsConnection{nodeShared, name, protoField});
      continue;
    }

    // DEF and USE are fields to the reflection table but statements here.
    const FieldInfo *f = rawName == "DEF" || rawName == "USE"
                             ? nullptr : build::findField(table, canonicalName);
    if (!f && (startsNodeValue(tok) || startsNodeList(tok))) {
      // Unknown field holding nodes: an unknown-type node is kept beside the
      // parent (Scene::opaqueChildren); anything else is dropped.
      parseOpaqueFieldValue(tok, scene, node, rawName, nullptr, currentProtoBody);
      continue;
    }
    if (!f) {
      // Unknown field: skip its value (a node, a bracketed list, or a run).
      note(runtime::ReaderWarning::Kind::UnknownField, "unknown field '" + rawName + "' on " +
           (nodeType.empty() ? node.nodeTypeName() : nodeType) + " skipped");
      skipFieldValue(tok);
      continue;
    }

    if (f->isNode()) {
      applyNodeField(tok, scene, node, *f, currentProtoBody, nodeShared);
      continue;
    }
    if (f->isEnum()) {
      // Enum: exactly one token, routed through setEnumString (never
      // parseValue). MFEnum bracketed lists are rare; collect a single token
      // unless a '[' run is present.
      if (applyEnumField(tok, node, *f) && nodeShared)
        scene.authoredScalarFields.record(nodeShared, f->x3dName);
      continue;
    }
    const bool applied = applyNumericField(tok, node, *f) ||
        build::applyField(node, canonicalName, build::collectFieldValue(tok, f->type));
    if (applied && nodeShared)
      scene.authoredScalarFields.record(nodeShared, f->x3dName);
  }
}

void ClassicVrmlReader::applyNodeField(
    VrmlTokenizer &tok, runtime::Scene &scene, X3DNode &parent,
    const FieldInfo &f, runtime::ProtoBody *currentProtoBody,
    const std::shared_ptr<X3DNode> &parentShared) {
  const std::string slot =
      f.containerField.empty() ? f.x3dName : f.containerField;
  if (f.type == X3DFieldType::SFNode) {
    // A bare child node, or `NULL`.
    if (tok.peek().isWord("NULL")) {
      tok.next();
      return;
    }
    // Tolerance: an older-encoding fixture may write an inline literal value
    // for what this (newer) model exposes as an SFNode field (e.g. X3D 3.x
    // NurbsPatchSurface.controlPoint as a raw `[ ... ]` coordinate list).
    // That is not a node; skip the value rather than mis-parsing it.
    if (skipLiteralNodeValue(tok, f.x3dName))
      return;
    // An inline EXTERNPROTO/PROTO declaration (or ROUTE) may precede the node
    // value in this field slot (corpus: `geometry EXTERNPROTO X[...][url] X
    // {...}`). Parse those declarations in place, then capture the node.
    if (!drainLeadingDeclarations(tok, scene, currentProtoBody, parentShared))
      return;
    auto child = parseNode(tok, scene, currentProtoBody, parentShared, slot);
    if (child) {
      if (!placeChild(parent, slot, child, scene))
        noteEnclosingUse(readerWarnings_, *child);
      else if (currentProtoBody && parentShared)
        currentProtoBody->recordChildNode(parentShared, slot, child);
    }
    return;
  }
  // MFNode: `[ node* ]` (or, for resilience, a single bare node).
  if (tok.peek().isPunct('[')) {
    tok.next(); // consume '['
    while (!tok.atEnd() && !tok.peek().isPunct(']')) {
      if (skipNullListItem(tok)) continue;
      // Tolerate embedded statements (ROUTE/PROTO/...), a stray `}`, or a raw
      // scalar where a node type name is expected — skip-and-recover instead
      // of throwing at expectWord("node type name").
      if (skipNonNodeListItem(tok, scene, currentProtoBody, parentShared))
        continue;
      const StatementLines::Scope scope(statement_, lineOf(tok.peek()));
      auto child = parseNode(tok, scene, currentProtoBody, parentShared, slot);
      if (child) {
        if (!placeChild(parent, slot, child, scene))
          noteEnclosingUse(readerWarnings_, *child);
        else if (currentProtoBody && parentShared)
          currentProtoBody->recordChildNode(parentShared, slot, child);
      }
    }
    expectPunct(tok, ']', "MFNode list close");
  } else if (!tok.peek().isPunct('}') && !tok.peek().isPunct(']')) {
    // A single bare node value. Guard against a raw scalar / stray token and
    // drain any inline declarations preceding the node.
    if (!drainLeadingDeclarations(tok, scene, currentProtoBody, parentShared))
      return;
    auto child = parseNode(tok, scene, currentProtoBody, parentShared, slot);
    if (child) {
      if (!placeChild(parent, slot, child, scene))
        noteEnclosingUse(readerWarnings_, *child);
      else if (currentProtoBody && parentShared)
        currentProtoBody->recordChildNode(parentShared, slot, child);
    }
  }
}

bool ClassicVrmlReader::skipLiteralNodeValue(VrmlTokenizer &tok, const std::string &field) {
  const VrmlToken &t = tok.peek();
  if (!t.isPunct('[') && t.kind != VrmlToken::Kind::Number && t.kind != VrmlToken::Kind::String)
    return false;
  note(runtime::ReaderWarning::Kind::Syntax,
       "the value of node field '" + field + "' is not a node and was skipped");
  skipFieldValue(tok);
  return true;
}

bool ClassicVrmlReader::applyEnumField(VrmlTokenizer &tok, X3DNode &node,
                                       const FieldInfo &f) {
  std::string wire;
  const bool layout = node.nodeTypeName() == "Layout";
  auto append = [&](const VrmlToken &token) {
    if (!wire.empty()) wire += ' ';
    if (layout && token.isString)
      wire += build::requote(std::string(token.text));
    else
      wire += token.isString && token.text.empty() ? std::string_view("\"\"") : token.text;
  };
  if (tok.peek().isPunct('[')) {
    tok.next();
    while (!tok.atEnd() && !tok.peek().isPunct(']')) {
      append(tok.next());
    }
    if (tok.peek().isPunct(']'))
      tok.next();
  } else {
    // A missing value must not eat the node's closing brace.
    if (tok.atEnd() || tok.peek().isPunct('}') || tok.peek().isPunct(']'))
      return false;
    append(tok.next());
  }
  return build::applyField(node, f.x3dName, wire);
}

void ClassicVrmlReader::parseRoute(VrmlTokenizer &tok, runtime::Scene &scene) {
  const std::uint32_t line = lineOf(tok.peek());
  const auto offset = tok.next().sourceOffset; // ROUTE
  // The encoding permits whitespace on either side of the period. The
  // tokenizer also accepts an entire endpoint as one bare token.
  const auto endpoint = [&](const char *what) {
    std::string text = expectWord(tok, what);
    auto dot = text.find('.');
    if (dot == std::string::npos && !tok.peek().isString && tok.peek().text.starts_with('.')) {
      dot = text.size();
      text += tok.next().text;
    }
    if (dot == std::string::npos)
      return std::pair{std::move(text), std::string{}};
    if (dot + 1 == text.size() && tok.peek().kind == VrmlToken::Kind::Identifier &&
        !tok.peek().isWord("TO"))
      text += tok.next().text;
    return std::pair{text.substr(0, dot), text.substr(dot + 1)};
  };
  auto [fromNode, fromField] = endpoint("ROUTE source endpoint");
  if (!tok.peek().isWord("TO"))
    throw error(tok.peek(), "ROUTE: expected 'TO'");
  tok.next(); // TO
  auto [toNode, toField] = endpoint("ROUTE target endpoint");
  scene.routes.emplace_back(std::move(fromNode), std::move(fromField),
                            std::move(toNode), std::move(toField));
  scene.routes.back().sourceLine = line;
  if (!vrml97Dialect_) authoredNames_.recordRoute(scene.routes.back(), offset);
}

void ClassicVrmlReader::mapRouteFields(runtime::Scene &scene) const {
  for (auto &route : scene.routes) {
    if (const auto node = scene.resolve(route.fromNode))
      route.fromField = mapFieldName(node->nodeTypeName(), route.fromField);
    if (const auto node = scene.resolve(route.toNode))
      route.toField = mapFieldName(node->nodeTypeName(), route.toField);
  }
}

void ClassicVrmlReader::parseImport(VrmlTokenizer &tok, runtime::Scene &scene) {
  const StatementLines::Scope scope(statement_, lineOf(tok.peek()));
  const auto offset = tok.next().sourceOffset; // IMPORT
  runtime::Import imp;
  imp.sourceLine = statement_.line();
  if (tok.peek().isPunct('{')) {
    // Block form: `IMPORT { key value ... }`, keys in any order.
    parseImportExportBlock(
        tok, [&](const std::string &key, const std::string &value) {
          if (key == "inlineDEF")
            imp.inlineDEF = value;
          else if (key == "importedDEF")
            imp.importedDEF = value;
          else if (key == "AS" || key == "as")
            imp.as = value;
          else if (key == "DESCRIPTION" || key == "description")
            imp.description = value;
          // unknown key: ignore the value (already consumed)
        });
    authoredNames_.captureImport(std::move(imp), offset, scene.imports, readerWarnings_);
    return;
  }
  std::string spec = expectWord(tok, "IMPORT inlineDEF.importedDEF");
  std::size_t dot = spec.find('.');
  if (dot == std::string::npos) {
    imp.inlineDEF = spec;
  } else {
    imp.inlineDEF = spec.substr(0, dot);
    imp.importedDEF = spec.substr(dot + 1);
  }
  if (tok.peek().isWord("AS")) {
    tok.next();
    imp.as = expectWord(tok, "IMPORT AS name");
  }
  if (tok.peek().isWord("DESCRIPTION")) {
    tok.next();
    imp.description = expectWord(tok, "IMPORT DESCRIPTION string");
  }
  // Defensive recovery: a malformed file may bleed an inline node body (`{`)
  // into the IMPORT slot. Skip it balanced rather than aborting the document;
  // the structural IMPORT is still recorded.
  if (tok.peek().isPunct('{')) {
    note(runtime::ReaderWarning::Kind::Syntax, "unexpected '{' block after IMPORT skipped");
    skipBalancedBraceBlock(tok);
  }
  authoredNames_.captureImport(std::move(imp), offset, scene.imports, readerWarnings_);
}

void ClassicVrmlReader::parseExport(VrmlTokenizer &tok, runtime::Scene &scene) {
  const StatementLines::Scope scope(statement_, lineOf(tok.peek()));
  tok.next(); // EXPORT
  runtime::Export exp;
  exp.sourceLine = statement_.line();
  if (tok.peek().isPunct('{')) {
    // Block form: `EXPORT { key value ... }`, keys in any order.
    parseImportExportBlock(
        tok, [&](const std::string &key, const std::string &value) {
          if (key == "localDEF")
            exp.localDEF = value;
          else if (key == "AS" || key == "as")
            exp.as = value;
          else if (key == "DESCRIPTION" || key == "description")
            exp.description = value;
          // unknown key: ignore the value (already consumed)
        });
    scene.exports.push_back(std::move(exp));
    return;
  }
  exp.localDEF = expectWord(tok, "EXPORT localDEF");
  if (tok.peek().isWord("AS")) {
    tok.next();
    exp.as = expectWord(tok, "EXPORT AS name");
  }
  if (tok.peek().isWord("DESCRIPTION")) {
    tok.next();
    exp.description = expectWord(tok, "EXPORT DESCRIPTION string");
  }
  if (tok.peek().isPunct('{')) {
    note(runtime::ReaderWarning::Kind::Syntax, "unexpected '{' block after EXPORT skipped");
    skipBalancedBraceBlock(tok);
  }
  scene.exports.push_back(std::move(exp));
}

std::shared_ptr<runtime::ProtoDeclaration>
ClassicVrmlReader::parseProto(VrmlTokenizer &tok, runtime::Scene &scene) {
  // PROTO bodies nest through parseSceneBody, not parseNode, so they count
  // against the same depth as nodes.
  NestingGuard guard(depth_, "ClassicVRML PROTO");
  struct CaptureScope {
    bool &flag;
    bool previous;
    explicit CaptureScope(bool &f) : flag(f), previous(f) { flag = false; }
    ~CaptureScope() { flag = previous; }
  } capture(capturingProtoFieldValue_);
  const auto keyword = tok.next(); // PROTO
  const StatementLines::Scope scope(statement_, lineOf(keyword));
  auto decl = std::make_shared<runtime::ProtoDeclaration>();
  decl->sourceLine = statement_.line();
  applyPrototypeMetadata(keyword, *decl);
  decl->name = expectWord(tok, "PROTO name");
  authoredNames_.recordPrototype(decl->name, "ProtoDeclare", protoWarnings_);
  const build::AuthoredNames::LocalScope localNames(authoredNames_);
  runtime::Scene local;
  local.protoDeclarations = scene.protoDeclarations;
  local.externProtoDeclarations = scene.externProtoDeclarations;
  expectPunct(tok, '[', "PROTO interface open");
  decl->interface = parseInterface(tok, decl->name, /*allowDefaults=*/true,
                                    &local, &decl->body);
  expectPunct(tok, ']', "PROTO interface close");
  expectPunct(tok, '{', "PROTO body open");
  // Continue in the interface's DEF scope. Pass
  // `&decl->body` as the currentProtoBody so `field IS protoField` statements
  // deep in the body record IsConnections directly on it.
  parseSceneBody(tok, local, /*inProto=*/true, &decl->body);
  expectPunct(tok, '}', "PROTO body close");
  mapRouteFields(local);
  decl->body.nodes = std::move(local.rootNodes);
  decl->body.routes = std::move(local.routes);
  authoredNames_.checkScope(local.imports, {}, readerWarnings_);
  build::rejectProtoExports(local.exports, readerWarnings_);
  decl->body.imports = std::move(local.imports);
  decl->authorFields = std::move(local.authorFields);
  decl->authoredScalarFields = std::move(local.authoredScalarFields);
  decl->opaqueChildren = std::move(local.opaqueChildren);
  scene.declareProto(decl);
  return decl;
}

std::shared_ptr<runtime::ExternProtoDeclaration>
ClassicVrmlReader::parseExternProto(VrmlTokenizer &tok,
                                         runtime::Scene &scene) {
  const auto keyword = tok.next(); // EXTERNPROTO
  const StatementLines::Scope scope(statement_, lineOf(keyword));
  auto decl = std::make_shared<runtime::ExternProtoDeclaration>();
  decl->sourceLine = statement_.line();
  applyPrototypeMetadata(keyword, *decl);
  decl->name = expectWord(tok, "EXTERNPROTO name");
  authoredNames_.recordPrototype(decl->name, "ExternProtoDeclare", protoWarnings_);
  expectPunct(tok, '[', "EXTERNPROTO interface open");
  decl->interface = parseInterface(tok, decl->name, /*allowDefaults=*/false);
  expectPunct(tok, ']', "EXTERNPROTO interface close");
  // urlList: one quoted string or `[ "..." ... ]`.
  if (tok.peek().isPunct('[')) {
    tok.next();
    while (!tok.atEnd() && !tok.peek().isPunct(']'))
      decl->url.emplace_back(tok.next().text);
    expectPunct(tok, ']', "EXTERNPROTO url list close");
  } else {
    decl->url.push_back(expectWord(tok, "EXTERNPROTO url"));
  }
  scene.declareExternProto(decl);
  return decl;
}

std::vector<runtime::ProtoField>
ClassicVrmlReader::parseInterface(
    VrmlTokenizer &tok, const std::string &prototype, bool allowDefaults,
    runtime::Scene *scope, runtime::ProtoBody *body) {
  std::vector<runtime::ProtoField> out;
  while (!tok.atEnd() && !tok.peek().isPunct(']')) {
    runtime::ProtoField field;
    const StatementLines::Scope fieldLine(statement_, lineOf(tok.peek()));
    applyPrototypeMetadata(tok.peek(), field);
    std::string accessTok = expectWord(tok, "interface accessType");
    field.access = accessTypeFromName(accessTok);
    std::string typeTok = expectWord(tok, "interface field type");
    field.type = fieldTypeFromName(typeTok);
    const bool quotedName = tok.peek().isString;
    field.name = expectWord(tok, "interface field name");
    build::checkPrototypeFieldName(field.name, prototype,
        allowDefaults ? "ProtoDeclare" : "ExternProtoDeclare",
        interfaceIdentifierSyntax_, readerWarnings_, quotedName);
    build::checkInterfaceKeywords(prototype, field.name, typeTok, accessTok, readerWarnings_);
    // A default value is present only for non-event fields
    // (field/exposedField i.e. initializeOnly/inputOutput). For node-typed
    // defaults, capture child nodes; for scalar defaults, parse a value.
    bool isEvent = field.access == AccessType::InputOnly ||
                   field.access == AccessType::OutputOnly;
    if (allowDefaults && !isEvent && hasDefaultValueAhead(tok)) {
      if (field.type == X3DFieldType::SFNode ||
          field.type == X3DFieldType::MFNode) {
        captureNodeDefault(tok, field, scope, body);
      } else if (field.type == X3DFieldType::SFEnum ||
                 field.type == X3DFieldType::MFEnum) {
        // Enum default is a bare token (no concrete enum type at this level).
        field.value = std::any(std::string(tok.next().text));
      } else {
        field.value = readFieldValue(tok, field.type, prototype, field.name);
      }
    }
    out.push_back(std::move(field));
  }
  return out;
}

void ClassicVrmlReader::parseProtoInstance(VrmlTokenizer &tok,
                                           runtime::Scene &scene,
                                           const std::string &def,
                                           const std::string &typeName,
                                           runtime::ProtoBody *body) {
  runtime::ProtoInstance inst;
  inst.sourceLine = statement_.line();
  inst.name = typeName;
  inst.DEF = def;
  if (auto d = scene.findProto(typeName))
    inst.declaration = d;
  else if (auto e = findExternProto(scene, typeName))
    inst.externDeclaration = e;

  expectPunct(tok, '{', "proto instance open");
  while (!tok.atEnd() && !tok.peek().isPunct('}')) {
    // Embedded statements (ROUTE/PROTO/...) and stray tokens (an extra `}`
    // from a malformed sibling, a leading value) may appear where a field
    // name is expected; skip-and-recover rather than throwing.
    if (skipNonNodeListItem(tok, scene))
      continue;
    const StatementLines::Scope scope(statement_, lineOf(tok.peek()));
    // A field name must be a bare word; if it is punctuation (e.g. a stray
    // `[`), skipNonNodeListItem already consumed it, so anything left that is
    // not a word is skipped defensively.
    if (tok.peek().kind != VrmlToken::Kind::Identifier &&
        tok.peek().kind != VrmlToken::Kind::Number) {
      note(runtime::ReaderWarning::Kind::Syntax,
           "unexpected '" + std::string(tok.peek().text) + "' in the " + typeName + " instance skipped");
      tok.next();
      continue;
    }
    std::string fname(tok.next().text);
    // `name IS protoField` inside a proto instance/body: capture-and-skip.
    if (tok.peek().isWord("IS")) {
      tok.next();
      runtime::ProtoInstanceIsConnection ic;
      ic.nodeField = fname;
      ic.protoField = expectWord(tok, "IS proto-field name");
      inst.isConnections.push_back(std::move(ic));
      continue;
    }
    runtime::ProtoFieldValue fv;
    fv.name = fname;
    build::checkInstanceField(inst, fname, protoWarnings_);
    // Determine the value shape from the declaration's interface if known;
    // otherwise gather conservatively (a node, a bracketed run, or one
    // token).
    const runtime::ProtoField *decl = inst.interfaceField(fname);
    if (decl && (decl->type == X3DFieldType::SFNode ||
                 decl->type == X3DFieldType::MFNode)) {
      captureInstanceNodeValue(tok, scene, fv, decl->type, body);
    } else if (decl && decl->type != X3DFieldType::SFEnum &&
               decl->type != X3DFieldType::MFEnum) {
      fv.value = readNumericValue(tok, decl->type);
      if (!fv.value.has_value()) {
        fv.value = parseCheckedValue(inst.name, fname, decl->type,
                                      build::collectFieldValue(tok, decl->type));
        if (!fv.value.has_value()) continue; // the interface default stands
      }
    } else if (tok.peek().isWord("NULL") || startsNodeValue(tok) || startsNodeList(tok)) {
      // A field the interface does not declare, holding nodes.
      captureInstanceNodeValue(tok, scene, fv,
                               tok.peek().isPunct('[') ? X3DFieldType::MFNode
                                                       : X3DFieldType::SFNode,
                               body);
    } else if (auto value = readUntypedValue(tok); value.list || !value.atoms.empty()) {
      // Kept as XML attribute text, which is how the XML and JSON readers keep it.
      fv.value = std::any(opaque::toWire(value));
    } else if (tok.peek().isPunct('}')) {
      note(runtime::ReaderWarning::Kind::Syntax, "no value for field '" + fname +
           "' of prototype instance '" + typeName + "' at line " +
           std::to_string(tok.peek().line));
      continue;
    } else {
      fv.value = std::any(std::string(tok.next().text));
    }
    inst.fieldValues.push_back(std::move(fv));
  }
  expectPunct(tok, '}', "proto instance close");
  scene.protoInstances.push_back(std::move(inst));
}

void ClassicVrmlReader::consumeInterfaceDeclaration(
    VrmlTokenizer &tok, runtime::Scene &scene,
    const std::shared_ptr<X3DNode> &nodeShared,
    runtime::ProtoBody *currentProtoBody, build::ScriptFieldNames *names) {
  std::string accessTok = expectWord(tok, "interface accessType");
  AccessType access = accessTypeFromName(accessTok);
  std::string typeTok = expectWord(tok, "interface field type");
  X3DFieldType type = fieldTypeFromName(typeTok);
  const bool quoted = tok.peek().isString;
  std::string fieldName = expectWord(tok, "interface field name");
  const bool accepted = !names ||
      names->accept(fieldName, access, interfaceIdentifierSyntax_, readerWarnings_, quoted);

  const auto nodeType = nodeShared->nodeTypeName();
  if (accepted)
    build::checkInterfaceKeywords(nodeType, fieldName, typeTok, accessTok, readerWarnings_);
  const bool captureAuthor = accepted &&
      (nodeType == "Script" || nodeType == "ComposedShader" || nodeType == "PackagedShader" ||
       nodeType == "ShaderProgram" || dynamic_cast<const runtime::UnknownNode *>(nodeShared.get()));

  // ISO/IEC 19776-2 A.3: an extensible field declaration can bind through IS
  // in place of a literal default.
  if (tok.peek().isWord("IS")) {
    tok.next();
    const auto protoField = expectWord(tok, "IS proto-field name");
    if (accepted && currentProtoBody)
      currentProtoBody->isConnections.push_back({nodeShared, fieldName, protoField});
    if (captureAuthor)
      captureAuthorField(scene, nodeShared, fieldName, type, access, std::any{});
    return;
  }

  bool isEvent =
      access == AccessType::InputOnly || access == AccessType::OutputOnly;
  std::any initialValue;
  if (!isEvent && hasDefaultValueAhead(tok)) {
    if (type == X3DFieldType::SFNode || type == X3DFieldType::MFNode) {
      struct CaptureScope {
        bool &flag;
        bool previous;
        explicit CaptureScope(bool &f) : flag(f), previous(f) { flag = true; }
        ~CaptureScope() { flag = previous; }
      } capture(capturingProtoFieldValue_);
      const build::ForwardUses::Body outside(authoredNames_.forward());
      runtime::ProtoField sink;
      sink.type = type;
      captureNodeDefault(tok, sink, &scene, currentProtoBody);
      if (captureAuthor) {
        if (type == X3DFieldType::MFNode)
          initialValue = std::move(sink.nodeDefault);
        else
          initialValue = SFNode(sink.nodeDefault.empty() ? nullptr : sink.nodeDefault.front());
      }
    } else if (type == X3DFieldType::SFEnum || type == X3DFieldType::MFEnum) {
      tok.next();
    } else {
      // Gather the value tokens and box them so the author field carries a
      // real default (readFieldValue produces the boxed C++ field type).
      if (captureAuthor)
        initialValue = readFieldValue(tok, type, nodeType, fieldName);
      else
        build::collectFieldValue(tok, type);
    }
  }
  if (captureAuthor)
    captureAuthorField(scene, nodeShared, fieldName, type, access, std::move(initialValue));
}

void ClassicVrmlReader::captureAuthorField(
    runtime::Scene &scene, const std::shared_ptr<X3DNode> &node, const std::string &name,
    X3DFieldType type, AccessType access, std::any initialValue) {
  runtime::AuthorFieldDecl decl;
  decl.x3dName = name;
  decl.type = type;
  decl.access = access;
  decl.initialValue = std::move(initialValue);
  scene.authorFields->addAuthorField(node, decl);
}

bool ClassicVrmlReader::skipNullListItem(VrmlTokenizer &tok) {
  const VrmlToken &t = tok.peek();
  if (!t.isWord("NULL")) return false;
  const StatementLines::Scope scope(statement_, lineOf(t));
  note(runtime::ReaderWarning::Kind::Syntax,
       "NULL in a list of nodes skipped; a node list holds nodes only", true);
  tok.next();
  return true;
}

bool ClassicVrmlReader::skipNonNodeListItem(
    VrmlTokenizer &tok, runtime::Scene &scene, runtime::ProtoBody *body,
    const std::shared_ptr<X3DNode> &parent) {
  const VrmlToken &t = tok.peek();
  const StatementLines::Scope scope(statement_, lineOf(t));
  // Handle node-body statements here; also accept them during lenient list recovery.
  if (t.isWord("ROUTE")) {
    parseRoute(tok, scene);
    return true;
  }
  if (t.isWord("PROTO")) {
    auto decl = parseProto(tok, scene);
    if (body && parent) body->recordChildProto(parent, decl);
    return true;
  }
  if (t.isWord("EXTERNPROTO")) {
    auto decl = parseExternProto(tok, scene);
    if (body && parent) body->recordChildExternProto(parent, decl);
    return true;
  }
  if (t.isWord("IMPORT")) {
    parseImport(tok, scene);
    return true;
  }
  if (t.isWord("EXPORT")) {
    parseExport(tok, scene);
    return true;
  }
  // A stray closing `}` (malformed sibling) where a node is expected: consume
  // it and recover rather than aborting the document.
  if (t.isPunct('}')) {
    note(runtime::ReaderWarning::Kind::Syntax, "stray '}' in a node list skipped", true);
    tok.next();
    return true;
  }
  // A raw scalar / nested `[` where a node type name is expected (an
  // X3D-3.x-style raw value field exposed as a node field by this model):
  // skip the value rather than mis-parsing it as a node.
  if (t.kind == VrmlToken::Kind::Number || t.kind == VrmlToken::Kind::String ||
      t.isPunct('[')) {
    note(runtime::ReaderWarning::Kind::Syntax,
         "'" + std::string(t.text.substr(0, 40)) + "' in a node list is not a node; the value is skipped");
    skipFieldValue(tok);
    return true;
  }
  return false; // peek() begins a real node
}

bool ClassicVrmlReader::drainLeadingDeclarations(
    VrmlTokenizer &tok, runtime::Scene &scene, runtime::ProtoBody *body,
    const std::shared_ptr<X3DNode> &parent) {
  while (skipNonNodeListItem(tok, scene, body, parent)) {
    if (tok.atEnd() || tok.peek().isPunct('}') || tok.peek().isPunct(']'))
      return false;
  }
  return true;
}

void ClassicVrmlReader::skipBalancedBraceBlock(VrmlTokenizer &tok) {
  expectPunct(tok, '{', "unknown-node body open");
  int depth = 1;
  while (!tok.atEnd() && depth > 0) {
    const VrmlToken t = tok.next();
    if (t.isPunct('{'))
      ++depth;
    else if (t.isPunct('}'))
      --depth;
  }
  if (depth != 0)
    throw error(tok.peek(), "unbalanced '{' in skipped node body");
}

void ClassicVrmlReader::skipFieldValue(VrmlTokenizer &tok) {
  const VrmlToken &t = tok.peek();
  // No value present: the field name was the last token before a container
  // closer ('}' / ']') or EOF. This happens when a preceding field over- or
  // under-collected its value run and a leftover token got (mis)read as a
  // field name, leaving the real node/array closer in the value position
  // (corpus: OrthoViewpoint `fieldOfView 1 3 2 4`, where a bare MFFloat reads
  // only the first element and the trailing scalars are seen as fields). Never
  // consume the closer — it belongs to the enclosing container. Returning here
  // lets parseNodeBody / the MFNode loop see the closer and resync cleanly.
  if (t.atEnd() || t.isPunct('}') || t.isPunct(']'))
    return;
  // An implicit-containerField child node: the type name was already eaten as
  // the (unknown) field name, so the value position opens directly on the
  // child's '{' body. Skip it as one balanced unit. Without this, the bare-
  // token branch below would consume only the lone '{' and desync by one
  // brace (the XML default-containerField idiom written into ClassicVRML).
  if (t.isPunct('{')) {
    skipBalancedBraceBlock(tok);
    return;
  }
  if (t.isWord("USE")) {
    tok.next();
    if (!tok.atEnd())
      tok.next(); // USE name
    return;
  }
  if (t.isPunct('[')) {
    tok.next();
    int depth = 1;
    while (!tok.atEnd() && depth > 0) {
      const VrmlToken x = tok.next();
      if (x.isPunct('['))
        ++depth;
      else if (x.isPunct(']'))
        --depth;
      else if (x.isPunct('{'))
        skipRestOfBraceBlock(tok); // a node inside the list
    }
    return;
  }
  // A node value: `[DEF n] Type {`  -> look ahead for an upcoming '{'.
  // We consume one token and, if the *next* is '{' (a node body), skip it.
  // Otherwise it was a scalar token and we are done.
  if (!t.atEnd()) {
    const bool number = t.kind == VrmlToken::Kind::Number;
    tok.next(); // first value token (Type name, DEF, or a scalar)
    if (number) {
      // A bare SF tuple (`1 2 3`) or MF run is one value.
      while (tok.peek().kind == VrmlToken::Kind::Number) tok.next();
    } else if (tok.peek().isPunct('{'))
      skipBalancedBraceBlock(tok);
    else if (tok.peek().isWord("DEF") || tok.peek().isWord("USE")) {
      // `DEF name Type { ... }` form after a leading DEF token was eaten.
      // Conservative: consume up to and including a following brace block.
      while (!tok.atEnd() && !tok.peek().isPunct('{') &&
             !tok.peek().isPunct('}'))
        tok.next();
      if (tok.peek().isPunct('{'))
        skipBalancedBraceBlock(tok);
    }
  }
}

void ClassicVrmlReader::skipRestOfBraceBlock(VrmlTokenizer &tok) {
  int depth = 1;
  while (!tok.atEnd() && depth > 0) {
    const VrmlToken t = tok.next();
    if (t.isPunct('{'))
      ++depth;
    else if (t.isPunct('}'))
      --depth;
  }
}

void ClassicVrmlReader::captureNodeDefault(VrmlTokenizer &tok,
                                           runtime::ProtoField &field,
                                           runtime::Scene *scope, runtime::ProtoBody *body) {
  runtime::Scene throwaway;
  runtime::Scene &local = scope ? *scope : throwaway;
  auto parseDefaultNode = [&]() {
    const auto count = body ? body->nestedInstances.size() : 0;
    const auto sceneCount = local.protoInstances.size();
    auto node = parseNode(tok, local, body);
    if (!node && body && body->nestedInstances.size() == count + 1 &&
        body->nestedInstances.back().parent.expired()) {
      auto inst = std::move(body->nestedInstances.back());
      body->nestedInstances.pop_back();
      auto wrapper = std::make_shared<runtime::ProtoInstanceTemplate>(
          std::move(inst));
      build::defineDef(local, wrapper->getDEF(), wrapper);
      return std::shared_ptr<X3DNode>(std::move(wrapper));
    }
    if (!node && local.protoInstances.size() == sceneCount + 1) {
      auto inst = std::move(local.protoInstances.back());
      local.protoInstances.pop_back();
      auto wrapper = std::make_shared<runtime::ProtoInstanceTemplate>(
          std::move(inst));
      build::defineDef(local, wrapper->getDEF(), wrapper);
      return std::shared_ptr<X3DNode>(std::move(wrapper));
    }
    return node;
  };
  if (field.type == X3DFieldType::SFNode) {
    if (tok.peek().isWord("NULL")) {
      tok.next();
      return;
    }
    // A raw `[ ... ]`/scalar default for an SFNode field (older encoding):
    // skip the value rather than mis-parsing it as a node.
    if (skipLiteralNodeValue(tok, field.name))
      return;
    if (!drainLeadingDeclarations(tok, local, body))
      return;
    auto n = parseDefaultNode();
    if (n)
      field.nodeDefault.push_back(n);
    return;
  }
  // MFNode default.
  if (tok.peek().isPunct('[')) {
    tok.next();
    while (!tok.atEnd() && !tok.peek().isPunct(']')) {
      if (skipNullListItem(tok)) continue;
      if (skipNonNodeListItem(tok, local, body))
        continue;
      auto n = parseDefaultNode();
      if (n)
        field.nodeDefault.push_back(n);
    }
    expectPunct(tok, ']', "MFNode default close");
  } else if (!tok.peek().isPunct('}') && !tok.peek().isPunct(']')) {
    if (!drainLeadingDeclarations(tok, local, body))
      return;
    auto n = parseDefaultNode();
    if (n)
      field.nodeDefault.push_back(n);
  }
}

void ClassicVrmlReader::captureInstanceNodeValue(VrmlTokenizer &tok,
                                                 runtime::Scene &scene,
                                                 runtime::ProtoFieldValue &fv,
                                                 X3DFieldType ty,
                                                 runtime::ProtoBody *body) {
  struct CaptureScope {
    bool &flag;
    bool previous;
    explicit CaptureScope(bool &f) : flag(f), previous(f) { flag = true; }
    ~CaptureScope() { flag = previous; }
  } capture(capturingProtoFieldValue_);
  if (ty == X3DFieldType::SFNode) {
    if (tok.peek().isWord("NULL")) {
      tok.next();
      return;
    }
    // A raw `[ ... ]`/scalar value assigned to an SFNode proto field (an
    // X3D-3.x controlPoint coordinate list, etc.): skip the value rather than
    // calling parseNode on `[`/a number (which would throw).
    if (skipLiteralNodeValue(tok, fv.name))
      return;
    if (!drainLeadingDeclarations(tok, scene))
      return;
    pushNodeValue(fv.nodeValue, parseNode(tok, scene, body), readerWarnings_);
    return;
  }
  if (tok.peek().isPunct('[')) {
    tok.next();
    while (!tok.atEnd() && !tok.peek().isPunct(']')) {
      if (skipNullListItem(tok)) continue;
      if (skipNonNodeListItem(tok, scene))
        continue;
      pushNodeValue(fv.nodeValue, parseNode(tok, scene, body), readerWarnings_);
    }
    expectPunct(tok, ']', "MFNode instance value close");
  } else if (!tok.peek().isPunct('}') && !tok.peek().isPunct(']')) {
    // A single bare node value, possibly preceded by inline declarations.
    if (!drainLeadingDeclarations(tok, scene))
      return;
    pushNodeValue(fv.nodeValue, parseNode(tok, scene, body), readerWarnings_);
  }
}

ParseError ClassicVrmlReader::error(const VrmlToken &t, const std::string &msg) {
  return ParseError("ClassicVRML: " + msg + " at line " + std::to_string(t.line) +
                            ", column " + std::to_string(t.col), static_cast<std::size_t>(t.line));
}

std::string ClassicVrmlReader::expectWord(VrmlTokenizer &tok, std::string_view what) {
  const VrmlToken &t = tok.peek();
  if (t.atEnd())
    throw error(t, "expected " + std::string(what) + ", got end of file");
  if (t.kind == VrmlToken::Kind::Punct)
    throw error(t, "expected " + std::string(what) + ", got '" + std::string(t.text) + "'");
  return std::string(tok.next().text);
}

void ClassicVrmlReader::expectPunct(VrmlTokenizer &tok, char c, std::string_view what) {
  const VrmlToken &t = tok.peek();
  if (!t.isPunct(c))
    throw error(t, std::string("expected '") + c + "' (" + std::string(what) + "), got " +
                       (t.atEnd() ? "end of file" : "'" + std::string(t.text.substr(0, 40)) + "'"));
  tok.next();
}

bool ClassicVrmlReader::hasDefaultValueAhead(VrmlTokenizer &tok) {
  const VrmlToken &t = tok.peek();
  if (t.atEnd() || t.isPunct(']') || t.isPunct('}'))
    return false;
  // Next interface field begins with an accessType keyword.
  if (!t.isString && isAccessTypeWord(t.text))
    return false;
  return true;
}

bool ClassicVrmlReader::isAccessTypeWord(std::string_view w) {
  return w == "inputOnly" || w == "outputOnly" || w == "initializeOnly" ||
         w == "inputOutput" || w == "eventIn" || w == "eventOut" ||
         w == "field" || w == "exposedField";
}

std::shared_ptr<runtime::ExternProtoDeclaration>
ClassicVrmlReader::findExternProto(const runtime::Scene &scene,
                                   const std::string &name) {
  for (const auto &e : scene.externProtoDeclarations)
    if (e && e->name == name)
      return e;
  return nullptr;
}

} // namespace x3d::codec
