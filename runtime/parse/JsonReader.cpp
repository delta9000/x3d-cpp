#include "JsonReader.hpp"

#include "DynamicField.hpp"
#include "FieldAliases.hpp"
#include "FieldValueIO.hpp"
#include "InlineSource.hpp"
#include "ProtoNameMaps.hpp"
#include "JsonLite.hpp"
#include "NodeBuilder.hpp"
#include "OpaqueValue.hpp"
#include "OpenNodeScope.hpp"
#include "ResourceBudget.hpp"

#include <charconv>
#include <cmath>
#include <limits>
#include <optional>
#include <type_traits>

namespace x3d::codec {
namespace {

template <class Number>
bool readJsonNumber(const json::Value &value, Number &out) {
  if (!value.isNumber()) return false;
  const auto lexeme = value.numberLexeme();
  const char *end = lexeme.data() + lexeme.size();
  const auto result = std::from_chars(lexeme.data(), end, out);
  if (result.ec != std::errc{} || result.ptr != end) return false;
  if constexpr (std::is_same_v<Number, float>) {
    // The shared decoder checks float range in double precision. A value at
    // either rounded float limit can still need a diagnostic.
    constexpr float max = std::numeric_limits<float>::max();
    return out > -max && out < max;
  }
  return true;
}

template <class Triple>
bool readJsonTriple(const json::Value *items, Triple &value) {
  float x, y, z;
  if (!readJsonNumber(items[0], x) || !readJsonNumber(items[1], y) ||
      !readJsonNumber(items[2], z))
    return false;
  value = Triple{x, y, z};
  return true;
}

template <class Triple>
bool applyJsonTriples(X3DNode &node, const FieldInfo &field,
                      json::View<json::Value> items, bool multiple) {
  if (!multiple) {
    Triple value;
    if (items.size() != 3 || !readJsonTriple(items.begin(), value)) return false;
    field.set(node, std::any(value));
    return true;
  }
  if (items.size() % 3 != 0) return false;
  std::vector<Triple> values;
  values.reserve(items.size() / 3);
  for (std::size_t i = 0; i < items.size(); i += 3) {
    Triple value;
    if (!readJsonTriple(items.begin() + i, value)) return false;
    values.push_back(value);
  }
  field.set(node, std::any(std::move(values)));
  return true;
}

bool applyJsonNumericArray(X3DNode &node, const FieldInfo &field,
                           const json::Value &value) {
  if (!value.isArray()) return false;
  const auto items = value.array();
  // Fall back before allocating if the array exceeds the field budget.
  // Non-number entries may contribute a different number of wire tokens.
  const auto *meter = parse_meter::active();
  if (meter && items.size() > meter->limits.maxFieldElements) return false;
  using T = X3DFieldType;
  switch (field.type) {
  case T::SFVec3f: return applyJsonTriples<SFVec3f>(node, field, items, false);
  case T::MFVec3f: return applyJsonTriples<SFVec3f>(node, field, items, true);
  case T::SFColor: return applyJsonTriples<SFColor>(node, field, items, false);
  case T::MFColor: return applyJsonTriples<SFColor>(node, field, items, true);
  case T::MFInt32: {
    // PixelTexture3D.image uses a packed-texel decoder.
    if (field.x3dName == "image") return false;
    MFInt32 values;
    values.reserve(items.size());
    for (const auto &item : items) {
      int component;
      if (!readJsonNumber(item, component)) return false;
      values.push_back(component);
    }
    field.set(node, std::any(std::move(values)));
    return true;
  }
  default: return false;
  }
}

// Source lines joined with newlines; a lone string is tolerated.
std::string joinLines(const json::Value &value) {
  if (value.isString()) return std::string(value.str());
  std::string text;
  bool first = true;
  if (value.isArray())
    for (const auto &line : value.array()) {
      if (!line.isString()) continue;
      if (!first) text += '\n';
      first = false;
      text += line.str();
    }
  return text;
}

// The body's "#sourceCode" member (the Web3D JSON schema's name for CDATA
// text), or "#sourceText", its name before 2022.
std::optional<std::string> inlineSourceMember(const json::Value &body) {
  for (const char *key : {"#sourceCode", "#sourceText"})
    if (const json::Value *source = body.member(key)) return joinLines(*source);
  return std::nullopt;
}

// A value whose type is unknown, as X3D attribute text.
std::string opaqueText(const json::Value &value) {
  const auto atom = [](const json::Value &v) -> std::optional<opaque::Atom> {
    if (v.isString()) return opaque::Atom{std::string(v.str()), true};
    if (v.isNumber()) return opaque::Atom{std::string(v.numberLexeme()), false};
    if (v.isBool()) return opaque::Atom{v.boolean ? "true" : "false", false};
    return std::nullopt;
  };
  opaque::Value out;
  if (value.isArray()) {
    out.list = true;
    for (const auto &item : value.array())
      if (auto a = atom(item)) out.atoms.push_back(std::move(*a));
  } else if (auto a = atom(value)) {
    out.atoms.push_back(std::move(*a));
  }
  return opaque::toWire(out);
}

} // namespace

Encoding JsonReader::encoding() const { return Encoding::JSON; }

runtime::X3DDocument JsonReader::readDocument(const std::string &text) {
  readerWarnings_.clear();
  protoWarnings_.clear();
  authoredNames_.clear();
  statement_.reset();
  auto root = json::parseCompleteBorrowed(text);
  lines_ = SourceLines(text);
  runtime::X3DDocument doc;
  // An unversioned document reads as 3.0. Set here, not
  // via the X3DDocument member default (that is the 4.1 authoring default).
  doc.version = "3.0";
  doc.versionDeclared = false;
  if (!root || !root->isObject()) {
    doc.fileHeaderError = "An X3D JSON file requires an X3D root object";
    return doc;
  }

  // Accept either an "X3D" wrapper or a bare "Scene" object as the root.
  const json::Value *x3d = root->member("X3D");
  const json::Value *sceneObj = nullptr;
  if (x3d && x3d->isObject()) {
    if (const json::Value *p = x3d->member("@profile"); p && p->isString())
      doc.setProfileToken(std::string(p->str()));
    if (const json::Value *v = x3d->member("@version"); v && v->isString()) {
      doc.version = v->str();
      doc.versionDeclared = true;
    } else {
      doc.fileHeaderError = "The X3D JSON root requires a string @version member";
    }
    if (const json::Value *h = x3d->member("head"); h && h->isObject())
      readHead(*h, doc.head);
    sceneObj = x3d->member("Scene");
  } else {
    doc.fileHeaderError = "An X3D JSON file requires an X3D root object";
    sceneObj = root->member("Scene");
  }

  documentVersion_ = doc.version;
  if (sceneObj && sceneObj->isObject())
    readScene(*sceneObj, doc.scene);

  authoredNames_.checkScope(doc.scene.imports, doc.scene.exports, readerWarnings_);
  doc.scene.resolveRoutes();
  statement_.finish();
  doc.readerWarnings.insert(doc.readerWarnings.end(), readerWarnings_.begin(),
                            readerWarnings_.end());
  doc.protoWarnings = std::move(protoWarnings_);
  return doc;
}

std::uint32_t JsonReader::lineOf(const json::Value &object) const {
  return lines_.lineAt(object.objectOffset);
}

void JsonReader::readHead(const json::Value &head, runtime::Head &out) {
  if (const json::Value *comps = head.member("component");
      comps && comps->isArray()) {
    for (const auto &c : comps->array()) {
      if (!c.isObject())
        continue;
      runtime::Component comp;
      comp.name = strMember(c, "@name");
      comp.level = intMember(c, "@level", 1);
      out.components.push_back(std::move(comp));
    }
  }
  if (const json::Value *units = head.member("unit");
      units && units->isArray()) {
    for (const auto &u : units->array()) {
      if (!u.isObject())
        continue;
      runtime::Unit unit;
      unit.category = strMember(u, "@category");
      unit.name = strMember(u, "@name");
      unit.conversionFactor = doubleMember(u, "@conversionFactor",
                                           std::numeric_limits<double>::quiet_NaN());
      out.units.push_back(std::move(unit));
    }
  }
  if (const json::Value *metas = head.member("meta");
      metas && metas->isArray()) {
    for (const auto &m : metas->array()) {
      if (!m.isObject())
        continue;
      runtime::Meta meta;
      meta.name = strMember(m, "@name");
      meta.content = strMember(m, "@content");
      meta.dir = strMember(m, "@dir");
      meta.httpEquiv = strMember(m, "@http-equiv");
      meta.lang = strMember(m, "@lang");
      meta.scheme = strMember(m, "@scheme");
      out.meta.push_back(std::move(meta));
    }
  }
}

void JsonReader::readScene(const json::Value &scene, runtime::Scene &out) {
  // The Scene object carries a "-children" array of root nodes, plus possibly
  // "ROUTE" / "IMPORT" / "EXPORT" members at scene scope.
  if (const json::Value *children = scene.member("-children");
      children && children->isArray()) {
    for (const auto &c : children->array()) {
      if (!c.isObject())
        continue;
      // PROTO statements at scene scope: capture, don't pass to factory.
      if (tryReadStatement(c, out, nullptr, "", nullptr))
        continue;
      auto node = readNode(c, out);
      if (node)
        out.addRootNode(node);
    }
  }
  // Legacy object members are unordered. Treat grouped IMPORTs and ROUTEs
  // as trailing statements, with IMPORTs available to the grouped ROUTEs.
  readImports(scene.member("IMPORT"), out, true);
  readRoutesInto(scene.member("ROUTE"), out.routes, true);
  readExports(scene.member("EXPORT"), out);
}

void JsonReader::readRoutesInto(const json::Value *v,
                                std::vector<runtime::Route> &routes, bool grouped) {
  if (!v)
    return;
  auto one = [&](const json::Value &r) {
    if (!r.isObject())
      return;
    routes.emplace_back(strMember(r, "@fromNode"), strMember(r, "@fromField"),
                        strMember(r, "@toNode"), strMember(r, "@toField"));
    routes.back().sourceLine = lineOf(r);
    const auto offset = grouped ? std::numeric_limits<std::size_t>::max() : r.objectOffset;
    authoredNames_.recordRoute(routes.back(), offset);
  };
  if (v->isArray()) {
    for (const auto &r : v->array())
      one(r);
  } else {
    one(*v);
  }
}

void JsonReader::readImports(const json::Value *v, runtime::Scene &out, bool grouped) {
  if (!v)
    return;
  auto one = [&](const json::Value &im) {
    if (!im.isObject())
      return;
    runtime::Import imp;
    imp.inlineDEF = strMember(im, "@inlineDEF");
    imp.importedDEF = strMember(im, "@importedDEF");
    imp.as = strMember(im, "@AS");
    imp.sourceLine = lineOf(im);
    const StatementLines::Scope scope(statement_, lineOf(im));
    const auto offset = grouped ? std::numeric_limits<std::size_t>::max() - 1 : im.objectOffset;
    authoredNames_.captureImport(std::move(imp), offset, out.imports, readerWarnings_);
  };
  if (v->isArray()) {
    for (const auto &r : v->array())
      one(r);
  } else {
    one(*v);
  }
}

void JsonReader::readExports(const json::Value *v, runtime::Scene &out) {
  if (!v)
    return;
  auto one = [&](const json::Value &ex) {
    if (!ex.isObject())
      return;
    runtime::Export exp;
    exp.localDEF = strMember(ex, "@localDEF");
    exp.as = strMember(ex, "@AS");
    exp.sourceLine = lineOf(ex);
    out.exports.push_back(std::move(exp));
  };
  if (v->isArray()) {
    for (const auto &r : v->array())
      one(r);
  } else {
    one(*v);
  }
}

std::shared_ptr<X3DNode>
JsonReader::readNode(const json::Value &wrapper, runtime::Scene &scene,
                     runtime::ProtoBody *currentProtoBody) {
  // The wrapper has exactly one member: TypeName -> body object.
  if (wrapper.object().empty())
    return nullptr;
  const std::string typeName(wrapper.object().front().first);
  const json::Value *body = &wrapper.object().front().second;
  if (!body || !body->isObject())
    return nullptr;
  const StatementLines::Scope scope(statement_, lineOf(wrapper));

  // USE: resolve to the existing shared node; ignore this object's fields.
  if (const json::Value *use = body->member("@USE"); use && use->isString()) {
    return build::resolveUse(scene, use->str(), typeName, readerWarnings_);
  }

  if (capturingProtoFieldValue_ && typeName == "ProtoInstance")
    return readJsonInstanceTemplate(*body, scene, currentProtoBody);

  auto node = build::beginNode(typeName);
  if (!node) {
    auto opaqueNode = readUnknownNode(typeName, *body, scene, currentProtoBody);
    // IS on an unknown node forwards the interface value as opaque content.
    if (currentProtoBody)
      collectJsonIsConnections(wrapper, opaqueNode, *currentProtoBody);
    return opaqueNode;
  }
  node->setSourceLine(lineOf(wrapper));

  // Pass 1: value "@field" members (and @DEF).
  const auto &fields = node->fields();
  for (const auto &kv : body->object()) {
    const auto key = kv.first;
    if (!key.starts_with('@') || key == "@USE" || key == "@containerField")
      continue;
    const auto x3dName = key.substr(1);
    const auto canonicalName = canonicalInputFieldName(typeName, x3dName);
    const FieldInfo *field = build::findField(fields, canonicalName);
    if (!field) {
      readerWarnings_.push_back({runtime::ReaderWarning::Kind::UnknownField,
                                 "unknown field '" + std::string(x3dName) +
                                     "' on " + typeName + " discarded"});
      continue;
    }
    if (applyJsonField(*node, *field, kv.second))
      scene.authoredScalarFields.record(node, field->x3dName);
  }

  // Register DEF before recursing so a nested USE resolves to this node, and
  // keep the node open until its body is read so that USE cannot attach it
  // inside itself.
  const std::string def = node->getDEF();
  authoredNames_.recordDef(def, body->objectOffset, readerWarnings_);
  if (!def.empty())
    build::defineDef(scene, def, node);
  OpenNodeScope open(def.empty() ? nullptr : node.get());

  // Collect IS connections at every body depth, bound to this node.
  if (currentProtoBody)
    collectJsonIsConnections(wrapper, node, *currentProtoBody);

  if (typeName == "Script" || typeName == "ComposedShader" ||
      typeName == "PackagedShader" || typeName == "ShaderProgram")
    captureAuthorInterface(*body, node, scene, currentProtoBody);
  if (const auto source = inlineSourceMember(*body); source && !source->empty())
    setInlineSource(*node, *source);

  // Pass 2: "-childField" members (arrays of child node objects). The batch
  // writes each MFNode field once, so a parent with n children costs O(n).
  build::ChildBatch children(*node);
  for (const auto &kv : body->object()) {
    if (kv.first.starts_with('-')) {
      const std::string slot(kv.first.substr(1));
      attachChildren(*node, slot, kv.second, scene, node, currentProtoBody);
    }
  }
  children.flush();

  return node;
}

std::shared_ptr<X3DNode>
JsonReader::readUnknownNode(const std::string &typeName, const json::Value &body,
                            runtime::Scene &scene, runtime::ProtoBody *currentProtoBody) {
  readerWarnings_.push_back(
      {runtime::ReaderWarning::Kind::UnknownNode,
       "unknown node '" + typeName +
           "' kept as opaque content (not interpreted; the XML, ClassicVRML and JSON "
           "writers re-emit its fields and children)",
       true});
  auto node = std::make_shared<runtime::UnknownNode>(typeName);
  node->setSourceLine(statement_.line());
  for (const auto &kv : body.object()) {
    const std::string key(kv.first);
    const json::Value *val = &kv.second;
    if (key.size() < 2 || key[0] != '@' || !val) continue;
    if (key == "@DEF") {
      if (val->isString()) node->setDEF(std::string(val->str()));
      continue;
    }
    if (key == "@containerField") {
      if (val->isString()) node->containerField = val->str();
      continue;
    }
    if (val->isArray() || val->isString() || val->isNumber() || val->isBool())
      node->attributes.emplace_back(key.substr(1), opaqueText(*val));
  }
  node->text = inlineSourceMember(body).value_or("");
  authoredNames_.recordDef(node->getDEF(), body.objectOffset, readerWarnings_);
  if (!node->getDEF().empty()) build::defineDef(scene, node->getDEF(), node);
  OpenNodeScope open(node->getDEF().empty() ? nullptr : node.get());
  // Author field declarations live in the author-field store, as on Script.
  if (body.member("field"))
    captureAuthorInterface(body, node, scene, currentProtoBody);
  for (const auto &kv : body.object()) {
    const std::string key(kv.first);
    if (key.size() < 2) continue;
    if (key[0] == '-') {
      const std::size_t instanceCount =
          currentProtoBody ? currentProtoBody->nestedInstances.size() : 0;
      attachChildren(*node, key.substr(1), kv.second, scene, node, currentProtoBody);
      // Inside a PROTO body an instance under an opaque node has no placement
      // the body records; drop it with a warning rather than leave it unplaced.
      if (currentProtoBody && currentProtoBody->nestedInstances.size() > instanceCount) {
        currentProtoBody->nestedInstances.resize(instanceCount);
        currentProtoBody->nodeStatements.erase(std::weak_ptr<X3DNode>(node));
        readerWarnings_.push_back({runtime::ReaderWarning::Kind::UnknownNode,
                                   "prototype instance under unknown node '" + typeName +
                                       "' inside a PROTO body discarded"});
      }
      continue;
    }
    if (key == "IS" && !currentProtoBody)
      readerWarnings_.push_back({runtime::ReaderWarning::Kind::UnknownNode,
                                 "\"" + key + "\" inside unknown node '" + typeName +
                                     "' discarded"});
  }
  return node;
}

void JsonReader::attachChildren(X3DNode &node, const std::string &slot,
                                const json::Value &val, runtime::Scene &scene,
                                const std::shared_ptr<X3DNode> &parentNode,
                                runtime::ProtoBody *currentProtoBody) {
  auto attachOne = [&](const json::Value &childWrapper) {
    if (!childWrapper.isObject())
      return;
    const StatementLines::Scope scope(statement_, lineOf(childWrapper));
    // PROTO statements nested in a node's child slot: capture, don't pass to
    // the factory. A ProtoInstance records its placement (parent + slot) so
    // the expansion engine can splice the expanded primary node back in.
    if (tryReadStatement(childWrapper, scene, parentNode, slot,
                         currentProtoBody))
      return;
    auto child = readNode(childWrapper, scene, currentProtoBody);
    if (!child)
      return;
    if (!build::attachChild(node, slot, child, &scene, &readerWarnings_)) {
      noteEnclosingUse(readerWarnings_, *child);
      return;
    }
    if (currentProtoBody)
      currentProtoBody->recordChildNode(parentNode, slot, child);
  };
  if (val.isArray()) {
    for (const auto &c : val.array())
      attachOne(c);
  } else if (val.isObject()) {
    // Tolerate a bare object (single SFNode child) even though JsonWriter
    // always wraps children in an array.
    attachOne(val);
  }
}

bool JsonReader::tryReadStatement(const json::Value &wrapper,
                                  runtime::Scene &scene,
                                  const std::shared_ptr<X3DNode> &parent,
                                  const std::string &slot,
                                  runtime::ProtoBody *body) {
  if (wrapper.object().empty())
    return false;
  const StatementLines::Scope scope(statement_, lineOf(wrapper));
  const std::string key(wrapper.object().front().first);
  const json::Value *obj = &wrapper.object().front().second;
  if (!obj)
    return false;
  if (key == "ROUTE") {
    readRoutesInto(obj, body ? body->routes : scene.routes);
    return true;
  }
  if (key == "IMPORT") {
    readImports(obj, scene);
    return true;
  }
  if (key == "EXPORT") {
    readExports(obj, scene);
    return true;
  }
  if (!obj->isObject())
    return false;
  if (key == "ProtoDeclare") {
    auto decl = readJsonProtoDeclare(*obj, scene);
    if (body && !parent) body->recordProto(decl);
    if (body && parent) body->recordChildProto(parent, decl);
    return true;
  }
  if (key == "ExternProtoDeclare") {
    auto decl = readJsonExternProtoDeclare(*obj, scene);
    if (body && !parent) body->recordExternProto(decl);
    if (body && parent) body->recordChildExternProto(parent, decl);
    return true;
  }
  if (key == "ProtoInstance") {
    if (const json::Value *use = obj->member("@USE");
        use && use->isString()) {
      if (build::resolveUse(scene, use->str()))
        return false;
      noteUnresolvedInstanceUse(readerWarnings_, use->str());
      return true;
    }
    if (capturingProtoFieldValue_)
      return false;
    if (body && obj->member("@DEF")) {
      // A template node, so that a USE in this PROTO body can share it.
      auto shared = readJsonInstanceTemplate(*obj, scene, body);
      if (!parent) {
        body->nodes.push_back(shared);
        body->recordNode(shared);
      } else if (build::attachChild(*parent, slot, shared, &scene, &readerWarnings_)) {
        body->recordChildNode(parent, slot, shared);
      }
      return true;
    }
    readJsonProtoInstance(*obj, scene, parent, slot, body);
    if (!body && !parent) {
      auto &inst = scene.protoInstances.back();
      auto node = std::make_shared<runtime::ProtoInstanceTemplate>(inst);
      inst.placementTemplate = node;
      scene.addRootNode(node);
    } else if (!body && parent) {
      auto &inst = scene.protoInstances.back();
      auto node = std::make_shared<runtime::ProtoInstanceTemplate>(inst);
      inst.placementTemplate = node;
      build::defineDef(scene, inst.DEF, node);
      build::attachChild(*parent, slot, node, &scene, &readerWarnings_);
    }
    if (body && !parent) body->recordInstance(body->nestedInstances.size() - 1);
    if (body && parent)
      body->recordChildInstance(parent, slot, body->nestedInstances.size() - 1);
    return true;
  }
  return false;
}

void JsonReader::readJsonInterfaceFields(const json::Value &iface, const std::string &owner,
                                         std::vector<runtime::ProtoField> &out,
                                         runtime::Scene &scene, runtime::ProtoBody *body,
                                         build::ScriptFieldNames *names) {
  const json::Value *fields = iface.member("field");
  if (!fields)
    return;
  auto one = [&](const json::Value &f) {
    if (!f.isObject())
      return;
    const StatementLines::Scope scope(statement_, lineOf(f));
    runtime::ProtoField pf;
    pf.name = strMember(f, "@name");
    pf.appinfo = strMember(f, "@appinfo");
    pf.documentation = strMember(f, "@documentation");
    pf.type = fieldTypeFromName(strMember(f, "@type"));
    pf.access =
        accessTypeFromName(strMemberOr(f, "@accessType", "inputOutput"));
    if (names && !names->accept(pf.name, pf.access, build::InterfaceIdentifierSyntax::XmlNameToken, readerWarnings_))
      return;
    build::checkInterfaceKeywords(owner, pf.name, strMember(f, "@type"),
                                  strMemberOr(f, "@accessType", "inputOutput"), readerWarnings_);
    if (pf.type == X3DFieldType::SFNode || pf.type == X3DFieldType::MFNode) {
      if (const json::Value *kids = f.member("-children");
          kids && kids->isArray()) {
        for (const auto &c : kids->array()) {
          if (!c.isObject()) continue;
          if (const json::Value *pi = c.member("ProtoInstance");
              pi && pi->isObject()) {
            if (const json::Value *use = pi->member("@USE");
                use && use->isString()) {
              if (auto n = build::resolveUse(scene, use->str(), "ProtoInstance", readerWarnings_))
                pf.nodeDefault.push_back(n);
            } else
              pf.nodeDefault.push_back(readJsonInstanceTemplate(*pi, scene, body));
          } else if (auto n = readNode(c, scene, body)) {
            pf.nodeDefault.push_back(n);
          }
        }
      }
    } else {
      if (const json::Value *v = f.member("@value")) {
        const std::string wire = v->isString() ? std::string(v->str()) : jsonToWire(*v, pf.type);
        noteValueSyntax(owner, pf.name, pf.type, wire);
        pf.value = parseValue(pf.type, wire);
      }
    }
    out.push_back(std::move(pf));
  };
  if (fields->isArray()) {
    for (const auto &f : fields->array())
      one(f);
  } else {
    one(*fields);
  }
}

std::shared_ptr<runtime::ProtoDeclaration>
JsonReader::readJsonProtoDeclare(const json::Value &obj,
                                      runtime::Scene &scene) {
  struct CaptureScope {
    bool &flag;
    bool previous;
    explicit CaptureScope(bool &f) : flag(f), previous(f) { flag = false; }
    ~CaptureScope() { flag = previous; }
  } capture(capturingProtoFieldValue_);
  auto decl = std::make_shared<runtime::ProtoDeclaration>();
  decl->sourceLine = statement_.line();
  decl->name = strMember(obj, "@name");
  authoredNames_.recordPrototype(decl->name, "ProtoDeclare", protoWarnings_);
  const build::AuthoredNames::LocalScope localNames(authoredNames_);
  decl->appinfo = strMember(obj, "@appinfo");
  decl->documentation = strMember(obj, "@documentation");
  runtime::Scene local;
  local.protoDeclarations = scene.protoDeclarations;
  local.externProtoDeclarations = scene.externProtoDeclarations;
  if (const json::Value *iface = obj.member("ProtoInterface");
      iface && iface->isObject())
    readJsonInterfaceFields(*iface, decl->name, decl->interface, local, &decl->body);
  build::checkPrototypeFieldNames(decl->interface, decl->name, "ProtoDeclare",
                                  build::InterfaceIdentifierSyntax::XmlNameToken, readerWarnings_);
  if (const json::Value *bodyObj = obj.member("ProtoBody");
      bodyObj && bodyObj->isObject())
    readJsonProtoBody(*bodyObj, local, decl->body);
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
JsonReader::readJsonExternProtoDeclare(const json::Value &obj,
                                            runtime::Scene &scene) {
  auto decl = std::make_shared<runtime::ExternProtoDeclaration>();
  decl->sourceLine = statement_.line();
  decl->name = strMember(obj, "@name");
  authoredNames_.recordPrototype(decl->name, "ExternProtoDeclare", protoWarnings_);
  decl->appinfo = strMember(obj, "@appinfo");
  decl->documentation = strMember(obj, "@documentation");
  // @url may be a lone JSON string or (as the JsonWriter emits it) a JSON
  // array of strings. Mirror readRoutesInto's array/single leniency: collect
  // the elements verbatim into the url list. The XML path stores the same
  // list via parseMFString of the quoted MFString attribute.
  if (const json::Value *u = obj.member("@url")) {
    if (u->isArray()) {
      for (const auto &e : u->array())
        if (e.isString())
          decl->url.push_back(std::string(e.str()));
    } else if (u->isString()) {
      decl->url = parseMFString(std::string(u->str()));
    }
  }
  readJsonInterfaceFields(obj, decl->name, decl->interface, scene);
  build::checkPrototypeFieldNames(decl->interface, decl->name, "ExternProtoDeclare",
                                  build::InterfaceIdentifierSyntax::XmlNameToken, readerWarnings_);
  scene.declareExternProto(decl);
  return decl;
}

void JsonReader::readJsonProtoBody(const json::Value &obj,
                                   runtime::Scene &scene,
                                   runtime::ProtoBody &out) {
  if (const json::Value *kids = obj.member("-children");
      kids && kids->isArray()) {
    for (const auto &c : kids->array()) {
      if (!c.isObject())
        continue;
      // A body child may itself be a PROTO statement (nested instance).
      if (tryReadStatement(c, scene, nullptr, "", &out))
        continue;
      auto node = readNode(c, scene, &out);
      if (!node)
        continue;
      out.nodes.push_back(node);
      out.recordNode(node);
    }
  }
  readImports(obj.member("IMPORT"), scene, true);
  readExports(obj.member("EXPORT"), scene);
  readRoutesInto(obj.member("ROUTE"), out.routes, true);
}

void JsonReader::collectJsonIsConnections(const json::Value &wrapper,
                                          const std::shared_ptr<X3DNode> &node,
                                          runtime::ProtoBody &out) {
  if (wrapper.object().empty())
    return;
  const json::Value *bodyObj = &wrapper.object().front().second;
  if (!bodyObj || !bodyObj->isObject())
    return;
  const json::Value *is = bodyObj->member("IS");
  if (!is || !is->isObject())
    return;
  const json::Value *conns = is->member("connect");
  if (!conns)
    return;
  auto one = [&](const json::Value &c) {
    if (!c.isObject())
      return;
    out.isConnections.push_back(
        {node, strMember(c, "@nodeField"), strMember(c, "@protoField")});
  };
  if (conns->isArray()) {
    for (const auto &c : conns->array())
      one(c);
  } else {
    one(*conns);
  }
}

void JsonReader::captureAuthorInterface(const json::Value &body,
                                         const std::shared_ptr<X3DNode> &node,
                                         runtime::Scene &scene,
                                         runtime::ProtoBody *currentProtoBody) {
  struct CaptureScope {
    bool &flag;
    bool previous;
    explicit CaptureScope(bool &f) : flag(f), previous(f) { flag = true; }
    ~CaptureScope() { flag = previous; }
  } capture(capturingProtoFieldValue_);
  std::vector<runtime::AuthorFieldDecl> decls;
  std::vector<runtime::ProtoField> fields;
  build::ScriptFieldNames names(*node, documentVersion_);
  readJsonInterfaceFields(body, node->nodeTypeName(), fields, scene, currentProtoBody, &names);
  for (auto &f : fields) {
    if (f.name.empty())
      continue;
    runtime::AuthorFieldDecl decl;
    decl.x3dName = std::move(f.name);
    decl.type = f.type;
    decl.access = f.access;
    if (decl.access == AccessType::InitializeOnly ||
        decl.access == AccessType::InputOutput) {
      if (decl.type == X3DFieldType::MFNode)
        decl.initialValue = std::move(f.nodeDefault);
      else if (decl.type == X3DFieldType::SFNode)
        decl.initialValue = SFNode(f.nodeDefault.empty() ? nullptr : f.nodeDefault.front());
      else
        decl.initialValue = std::move(f.value);
    }
    decls.push_back(std::move(decl));
  }
  if (!decls.empty())
    scene.authorFields->addAuthorFields(node, decls);

}

void JsonReader::readJsonProtoInstance(const json::Value &obj,
                                       runtime::Scene &scene,
                                       const std::shared_ptr<X3DNode> &parent,
                                       const std::string &slot,
                                       runtime::ProtoBody *body,
                                       runtime::ProtoBody *valueBody) {
  x3d::runtime::ProtoInstance inst;
  inst.sourceLine = statement_.line();
  inst.name = strMember(obj, "@name");
  inst.DEF = strMember(obj, "@DEF");
  inst.USE = strMember(obj, "@USE");
  if (inst.USE.empty()) authoredNames_.recordDef(inst.DEF, obj.objectOffset, readerWarnings_);
  inst.containerField = strMemberOr(obj, "@containerField", "children");
  if (parent)
    inst.parent = parent;
  inst.parentField = slot.empty() ? inst.containerField : slot;
  build::bindAuthoredProto(inst, scene, protoWarnings_);

  struct CaptureScope {
    bool &flag;
    bool previous;
    explicit CaptureScope(bool &f) : flag(f), previous(f) { flag = true; }
    ~CaptureScope() { flag = previous; }
  } capture(capturingProtoFieldValue_);
  if (const json::Value *fvs = obj.member("fieldValue")) {
    auto one = [&](const json::Value &fv) {
      if (!fv.isObject())
        return;
      const StatementLines::Scope scope(statement_, lineOf(fv));
      runtime::ProtoFieldValue pv;
      pv.name = strMember(fv, "@name");
      build::checkInstanceField(inst, pv.name, protoWarnings_);
      // Find the interface field for type information.
      const runtime::ProtoField *decl = nullptr;
      if (inst.declaration)
        for (const auto &f : inst.declaration->interface)
          if (f.name == pv.name) {
            decl = &f;
            break;
          }
      if (!decl && inst.externDeclaration)
        for (const auto &f : inst.externDeclaration->interface)
          if (f.name == pv.name) {
            decl = &f;
            break;
          }
      bool nodeTyped = decl && (decl->type == X3DFieldType::SFNode ||
                                decl->type == X3DFieldType::MFNode);
      // Node-typed override: child node element(s) in "-children".
      if (const json::Value *kids = fv.member("-children");
          (nodeTyped || !fv.member("@value")) && kids && kids->isArray()) {
        for (const auto &c : kids->array())
          if (c.isObject())
            pushNodeValue(pv.nodeValue, readNode(c, scene, body ? body : valueBody), readerWarnings_);
      }
      if (pv.nodeValue.empty()) {
        if (const json::Value *v = fv.member("@value")) {
          if (decl) {
            const std::string wire = v->isString() ? std::string(v->str()) : jsonToWire(*v, decl->type);
            noteValueSyntax(inst.name, pv.name, decl->type, wire);
            pv.value = parseValue(decl->type, wire);
          }
          else
            pv.value = opaqueText(*v); // undeclared: kept as attribute text
        }
      }
      inst.fieldValues.push_back(std::move(pv));
    };
    if (fvs->isArray()) {
      for (const auto &fv : fvs->array())
        one(fv);
    } else {
      one(*fvs);
    }
  }

  if (const json::Value *is = obj.member("IS"); is && is->isObject()) {
    if (const json::Value *conns = is->member("connect")) {
      auto one = [&](const json::Value &c) {
        if (!c.isObject())
          return;
        runtime::ProtoInstanceIsConnection ic;
        ic.nodeField = strMember(c, "@nodeField");
        ic.protoField = strMember(c, "@protoField");
        inst.isConnections.push_back(std::move(ic));
      };
      if (conns->isArray()) {
        for (const auto &c : conns->array())
          one(c);
      } else {
        one(*conns);
      }
    }
  }

  if (body)
    body->nestedInstances.push_back(std::move(inst));
  else
    scene.protoInstances.push_back(std::move(inst));
}

std::shared_ptr<X3DNode> JsonReader::readJsonInstanceTemplate(
    const json::Value &obj, runtime::Scene &scene, runtime::ProtoBody *body) {
  readJsonProtoInstance(obj, scene, nullptr, "", nullptr, body);
  auto inst = std::move(scene.protoInstances.back());
  scene.protoInstances.pop_back();
  auto node = std::make_shared<runtime::ProtoInstanceTemplate>(std::move(inst));
  build::defineDef(scene, node->getDEF(), node);
  return node;
}

bool JsonReader::applyJsonField(X3DNode &node, const FieldInfo &field,
                                const json::Value &val) {
  if (!field.isWritable()) return false;
  if (applyJsonNumericArray(node, field, val)) return true;
  if (field.x3dName == "sourceCode" && val.isArray())
    return build::applyField(node, field.x3dName, joinLines(val));
  const auto wireType = field.type == X3DFieldType::MFEnum &&
                                node.nodeTypeName() == "Layout"
                            ? X3DFieldType::MFString : field.type;
  return build::applyField(node, field.x3dName, jsonToWire(val, wireType));
}

std::string JsonReader::jsonToWire(const json::Value &val, X3DFieldType type) {
  // SFString: take the string verbatim (parseValue(SFString) is identity).
  if (type == X3DFieldType::SFString) {
    if (val.isString())
      return std::string(val.str());
    return scalarToken(val);
  }
  // MFString: a JSON array of strings (or a lone string) -> re-quoted list so
  // parseMFString preserves each element and any embedded quotes/backslashes.
  if (type == X3DFieldType::MFString) {
    std::string out;
    auto emit = [&](const json::Value &e) {
      if (!out.empty())
        out += ' ';
      out += build::requote(e.isString() ? std::string(e.str()) : scalarToken(e));
    };
    if (val.isArray()) {
      for (const auto &e : val.array())
        emit(e);
    } else {
      emit(val);
    }
    return out;
  }

  // Everything else (scalars, vectors, colors, rotations, numeric MF, enum
  // tokens): space-join the JSON scalar(s). Arrays flatten one level (the
  // JsonWriter never nests numeric arrays).
  if (val.isArray()) {
    std::string out;
    for (const auto &e : val.array()) {
      if (!out.empty())
        out += ' ';
      if (type == X3DFieldType::MFEnum && e.isString() && e.str().empty())
        out += "\"\"";
      else
        out += scalarToken(e);
    }
    return out;
  }
  if (type == X3DFieldType::MFEnum && val.isString() && val.str().empty())
    return "\"\"";
  return scalarToken(val);
}

std::string JsonReader::scalarToken(const json::Value &v) {
  switch (v.type) {
  case json::Type::Number:
    return std::string(v.numberLexeme());
  case json::Type::Bool:
    return v.boolean ? "true" : "false";
  case json::Type::String:
    return std::string(v.str());
  case json::Type::Null:
    return "";
  default:
    return "";
  }
}

std::string JsonReader::strMemberOr(const json::Value &obj,
                                    const std::string &key,
                                    const std::string &fallback) {
  const json::Value *v = obj.member(key);
  if (!v)
    return fallback;
  if (v->isString())
    return std::string(v->str());
  const std::string s = scalarToken(*v);
  return s.empty() ? fallback : s;
}

std::string JsonReader::strMember(const json::Value &obj,
                                  const std::string &key) {
  const json::Value *v = obj.member(key);
  if (!v)
    return "";
  if (v->isString())
    return std::string(v->str());
  return scalarToken(*v);
}

int JsonReader::intMember(const json::Value &obj, const std::string &key,
                          int fallback) {
  const json::Value *v = obj.member(key);
  if (!v)
    return fallback;
  if (v->isNumber()) {
    const double number = v->numberAsDouble();
    if (!std::isfinite(number) || std::trunc(number) != number ||
        number < std::numeric_limits<int>::min() ||
        number > std::numeric_limits<int>::max())
      throw std::runtime_error(
          "JSON integer member out of range or fractional: " + key);
    return static_cast<int>(number);
  }
  if (v->isString())
    return parseInt(std::string(v->str()));
  return fallback;
}

double JsonReader::doubleMember(const json::Value &obj, const std::string &key,
                                double fallback) {
  const json::Value *v = obj.member(key);
  if (!v)
    return fallback;
  if (v->isNumber())
    return v->numberAsDouble();
  if (v->isString())
    return parseDouble(std::string(v->str()));
  return fallback;
}

} // namespace x3d::codec
