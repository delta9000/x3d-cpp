#include "UnitSerialization.hpp"
#include "HAnimMotionFieldPresence.hpp"
#include "BodyStatementOrder.hpp"
#include "JsonWriter.hpp"
#include "JsonString.hpp"
#include "OpaqueValue.hpp"
#include "X3DProtoFieldOrder.hpp"

#include "DynamicField.hpp"
#include "FieldValueIO.hpp"
#include "ProtoNameMaps.hpp"
#include "VersionHeader.hpp"
#include "X3DRuntime.hpp"
#include "parse/NodeBuilder.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace x3d::codec {

namespace {
// JSON has no literal for a nonfinite number (RFC 8259 §6); formatValue spells
// one "inf" or "nan", which would make the document unparseable.
std::string requireJsonNumber(std::string token, X3DFieldType type) {
  if (token.find("inf") != std::string::npos || token.find("nan") != std::string::npos)
    throw std::runtime_error("nonfinite JSON " + std::string(fieldTypeName(type)) + " value");
  return token;
}
} // namespace
using x3d::nodes::X3DNodeFactory;

std::string JsonWriter::writeDocument(const runtime::X3DDocument &doc) {
  seen_.clear();
  aliases_->clear();
  defaults_.clear();
  scene_ = &doc.scene;
  opaque_ = &doc.scene.opaqueChildren;
  unitDefaults_ = authoredUnitDefaults(doc.scene.authoredScalarFields,
                                       doc.head.units);
  units_ = &doc.head.units;
  authorFields_ = doc.scene.authorFields.get();
  version_ = doc.version;
  std::ostringstream os;
  os << "{\n";
  os << "  \"X3D\": {\n";
  os << "    \"@profile\": " << jstr(doc.profileToken()) << ",\n";
  os << "    \"@version\": " << jstr(headerVersion(doc.version)) << ",\n";
  os << "    \"head\": {\n";
  writeHead(os, doc.head, 3);
  os << "    },\n";
  os << "    \"Scene\": {\n";
  os << "      \"-children\": [\n";
  writeSceneChildren(os, doc.scene, 4);
  os << "      ]";
  // ROUTE / IMPORT / EXPORT statements at scene scope, as sibling members of
  // "-children" so the JsonReader can recover them (read/write symmetry).
  writeSceneStatements(os, doc.scene, 3);
  os << "\n";
  os << "    }\n";
  os << "  }\n";
  os << "}\n";
  return os.str();
}

X3DNode *JsonWriter::defaultFor(const std::string &typeName) {
  auto it = defaults_.find(typeName);
  if (it != defaults_.end())
    return it->second.get();
  auto fresh = X3DNodeFactory::create(typeName);
  X3DNode *raw = fresh.get();
  defaults_[typeName] = std::move(fresh);
  return raw;
}

void JsonWriter::pad(std::ostringstream &os, int depth) {
  for (int i = 0; i < depth; ++i)
    os << "  ";
}

std::string JsonWriter::jstr(const std::string &s) { return json::quote(s); }

void JsonWriter::writeHead(std::ostringstream &os, const runtime::Head &head,
                           int depth) {
  bool first = true;
  if (!head.components.empty()) {
    pad(os, depth);
    os << "\"component\": [\n";
    for (std::size_t i = 0; i < head.components.size(); ++i) {
      pad(os, depth + 1);
      os << "{ \"@name\": " << jstr(head.components[i].name)
         << ", \"@level\": " << head.components[i].level << " }"
         << (i + 1 < head.components.size() ? "," : "") << "\n";
    }
    pad(os, depth);
    os << "]";
    first = false;
  }
  if (!head.units.empty()) {
    // Preserve unit declarations using the JSON head unit-array shape.
    if (!first)
      os << ",";
    os << "\n";
    pad(os, depth);
    os << "\"unit\": [\n";
    for (std::size_t i = 0; i < head.units.size(); ++i) {
      pad(os, depth + 1);
      os << "{ \"@category\": " << jstr(head.units[i].category)
         << ", \"@name\": " << jstr(head.units[i].name)
         << ", \"@conversionFactor\": "
         << fmtDouble(head.units[i].conversionFactor) << " }"
         << (i + 1 < head.units.size() ? "," : "") << "\n";
    }
    pad(os, depth);
    os << "]";
    first = false;
  }
  if (!head.meta.empty()) {
    if (!first)
      os << ",";
    os << "\n";
    pad(os, depth);
    os << "\"meta\": [\n";
    for (std::size_t i = 0; i < head.meta.size(); ++i) {
      pad(os, depth + 1);
      os << "{ \"@name\": " << jstr(head.meta[i].name)
         << ", \"@content\": " << jstr(head.meta[i].content);
      if (!head.meta[i].dir.empty())
        os << ", \"@dir\": " << jstr(head.meta[i].dir);
      if (!head.meta[i].lang.empty())
        os << ", \"@lang\": " << jstr(head.meta[i].lang);
      if (!head.meta[i].scheme.empty())
        os << ", \"@scheme\": " << jstr(head.meta[i].scheme);
      if (!head.meta[i].httpEquiv.empty())
        os << ", \"@http-equiv\": " << jstr(head.meta[i].httpEquiv);
      os << " }" << (i + 1 < head.meta.size() ? "," : "") << "\n";
    }
    pad(os, depth);
    os << "]";
    first = false;
  }
  os << "\n";
}

void JsonWriter::writeSceneChildren(std::ostringstream &os,
                                    const runtime::Scene &s, int depth) {
  bool firstWritten = true;

  // ExternProto declarations.
  for (const auto &e : s.externProtoDeclarations) {
    if (!e)
      continue;
    if (!firstWritten)
      os << ",\n";
    firstWritten = false;
    writeJsonExternProtoDeclare(os, *e, depth);
  }
  // PROTO declarations may use EXTERNPROTO defaults, so emit externs first.
  for (const auto &d : s.protoDeclarations) {
    if (!d)
      continue;
    if (!firstWritten)
      os << ",\n";
    firstWritten = false;
    writeJsonProtoDeclare(os, *d, depth);
  }
  // Root nodes.
  for (const auto &n : s.rootNodes) {
    if (!n)
      continue;
    if (!firstWritten)
      os << ",\n";
    firstWritten = false;
    writeNode(os, n, depth);
  }
  // Emit programmatic root instances without an authored graph slot.
  for (const auto &inst : s.protoInstances) {
    if (inst.expanded || inst.hasPlacementTemplate() || !inst.parent.expired())
      continue;
    if (!firstWritten)
      os << ",\n";
    firstWritten = false;
    writeJsonProtoInstance(os, inst, depth);
  }
  os << "\n";
}

void JsonWriter::writeSceneStatements(std::ostringstream &os,
                                      const runtime::Scene &scene, int depth) {
  if (!scene.routes.empty()) {
    os << ",\n";
    pad(os, depth);
    os << "\"ROUTE\": [\n";
    for (std::size_t i = 0; i < scene.routes.size(); ++i) {
      const runtime::Route &r = scene.routes[i];
      pad(os, depth + 1);
      os << "{ \"@fromNode\": " << jstr(r.fromNode)
         << ", \"@fromField\": " << jstr(r.fromField)
         << ", \"@toNode\": " << jstr(r.toNode)
         << ", \"@toField\": " << jstr(r.toField) << " }"
         << (i + 1 < scene.routes.size() ? "," : "") << "\n";
    }
    pad(os, depth);
    os << "]";
  }
  if (!scene.imports.empty()) {
    os << ",\n";
    pad(os, depth);
    os << "\"IMPORT\": [\n";
    for (std::size_t i = 0; i < scene.imports.size(); ++i) {
      const runtime::Import &im = scene.imports[i];
      pad(os, depth + 1);
      os << "{ \"@inlineDEF\": " << jstr(im.inlineDEF)
         << ", \"@importedDEF\": " << jstr(im.importedDEF)
         << ", \"@AS\": " << jstr(im.as) << " }"
         << (i + 1 < scene.imports.size() ? "," : "") << "\n";
    }
    pad(os, depth);
    os << "]";
  }
  if (!scene.exports.empty()) {
    os << ",\n";
    pad(os, depth);
    os << "\"EXPORT\": [\n";
    for (std::size_t i = 0; i < scene.exports.size(); ++i) {
      const runtime::Export &ex = scene.exports[i];
      pad(os, depth + 1);
      os << "{ \"@localDEF\": " << jstr(ex.localDEF)
         << ", \"@AS\": " << jstr(ex.as) << " }"
         << (i + 1 < scene.exports.size() ? "," : "") << "\n";
    }
    pad(os, depth);
    os << "]";
  }
}

void JsonWriter::writeJsonProtoInstance(std::ostringstream &os,
                                        const runtime::ProtoInstance &src,
                                        int depth) {
  pad(os, depth);
  os << "{ \"ProtoInstance\": {\n";

  std::vector<std::string> members;
  members.push_back("\"@name\": " + jstr(instanceName(aliases_.get(), src)));
  if (!src.DEF.empty())
    members.push_back("\"@DEF\": " + jstr(src.DEF));
  if (!src.containerField.empty() && src.containerField != "children")
    members.push_back("\"@containerField\": " + jstr(src.containerField));

  // Collect all fieldValues (scalar and node-valued) in original order into
  // a single "fieldValue" array to avoid duplicate JSON object keys.
  std::vector<std::string> fvElements;
  for (const runtime::ProtoFieldValue &fv : src.fieldValues) {
    if (!fv.nodeValue.empty()) {
      // Node-valued: emit as { "@name": <name>, "-children": [ ... ] }
      std::string elem = "{ \"@name\": " + jstr(fv.name) + ", \"-children\": [";
      bool fc = true;
      for (const auto &child : fv.nodeValue) {
        if (!child)
          continue;
        if (!fc)
          elem += ",";
        fc = false;
        std::ostringstream nos;
        writeNode(nos, child, 0);
        elem += nos.str();
      }
      elem += "] }";
      fvElements.push_back(std::move(elem));
    } else if (fv.value.has_value()) {
      // Scalar-valued: emit as { "@name": <name>, "@value": <formatted> }
      // or just { "@name": <name> } if the type is unknown.
      const runtime::ProtoField *pf = src.interfaceField(fv.name);
      if (pf) {
        std::string valStr =
            formatValue(pf->type, typedFieldValue(pf->type, fv.value), options_);
        fvElements.push_back("{ \"@name\": " + jstr(fv.name) +
                             ", \"@value\": " + jstr(valStr) + " }");
      } else if (const auto *text = std::any_cast<std::string>(&fv.value)) {
        // Undeclared: the authored text as read.
        fvElements.push_back("{ \"@name\": " + jstr(fv.name) +
                             ", \"@value\": " + jstr(*text) + " }");
      } else {
        fvElements.push_back("{ \"@name\": " + jstr(fv.name) + " }");
      }
    } else {
      fvElements.push_back("{ \"@name\": " + jstr(fv.name) +
                           ", \"-children\": [] }");
    }
  }

  if (!fvElements.empty()) {
    std::string fvArr = "\"fieldValue\": [\n";
    for (std::size_t i = 0; i < fvElements.size(); ++i) {
      fvArr += fvElements[i];
      if (i + 1 < fvElements.size())
        fvArr += ",";
      fvArr += "\n";
    }
    fvArr += "]";
    members.push_back(std::move(fvArr));
  }

  if (!src.isConnections.empty()) {
    std::string is = "\"IS\": { \"connect\": [";
    for (std::size_t i = 0; i < src.isConnections.size(); ++i) {
      const auto &c = src.isConnections[i];
      if (i) is += ",";
      is += " { \"@nodeField\": " + jstr(c.nodeField) +
            ", \"@protoField\": " + jstr(c.protoField) + " }";
    }
    is += " ] }";
    members.push_back(std::move(is));
  }

  for (std::size_t i = 0; i < members.size(); ++i) {
    pad(os, depth + 1);
    os << members[i] << (i + 1 < members.size() ? "," : "") << "\n";
  }
  pad(os, depth);
  os << "} }";
}

std::string JsonWriter::jsonProtoField(const runtime::ProtoField &f) {
  std::ostringstream os;
  os << "{ \"@name\": " << jstr(f.name)
     << ", \"@type\": " << jstr(fieldTypeName(f.type))
     << ", \"@accessType\": " << jstr(accessTypeName(f.access));
  if (!f.appinfo.empty())
    os << ", \"@appinfo\": " << jstr(f.appinfo);
  if (!f.documentation.empty())
    os << ", \"@documentation\": " << jstr(f.documentation);
  if (!f.nodeDefault.empty()) {
    // SFNode/MFNode default: emit as "-children".
    os << ", \"-children\": [";
    bool first = true;
    for (const auto &n : f.nodeDefault) {
      if (!n)
        continue;
      if (!first)
        os << ",";
      first = false;
      std::ostringstream nos;
      writeNode(nos, n, 0);
      os << nos.str();
    }
    os << "]";
  } else if (f.value.has_value() && (f.access == AccessType::InitializeOnly ||
                                     f.access == AccessType::InputOutput)) {
    os << ", \"@value\": " << jstr(formatValue(f.type, f.value, options_));
  }
  os << " }";
  return os.str();
}

void JsonWriter::writeJsonProtoDeclare(std::ostringstream &os,
                                       const runtime::ProtoDeclaration &d,
                                       int depth) {
  // Interface defaults and body nodes use one declaration-local DEF scope.
  JsonWriter bodyWriter(options_);
  bodyWriter.aliases_ = aliases_;
  bodyWriter.version_ = version_;
  bodyWriter.bodyNested_ = &d.body.nestedInstances;
  bodyWriter.authorFields_ = d.authorFields.get();
  bodyWriter.opaque_ = &d.opaqueChildren;
  // Raw readers do not snapshot sourceUnits; inherit the document's need to
  // retain authored defaults as well as honoring declaration-local units.
  bodyWriter.unitDefaults_ = unitDefaults_ ? &d.authoredScalarFields
      : authoredUnitDefaults(d.authoredScalarFields, d.sourceUnits);
  bodyWriter.bodyIsc_ = &d.body.isConnections;
  bodyWriter.bodyOrder_ = &d.body;
  pad(os, depth);
  os << "{ \"ProtoDeclare\": {\n";

  pad(os, depth + 1);
  os << "\"@name\": " << jstr(declarationName(aliases_.get(), &d, d.name));

  if (!d.appinfo.empty()) {
    os << ",\n";
    pad(os, depth + 1);
    os << "\"@appinfo\": " << jstr(d.appinfo);
  }
  if (!d.documentation.empty()) {
    os << ",\n";
    pad(os, depth + 1);
    os << "\"@documentation\": " << jstr(d.documentation);
  }

  // ProtoInterface (if any fields).
  if (!d.interface.empty()) {
    os << ",\n";
    pad(os, depth + 1);
    os << "\"ProtoInterface\": {\n";
    pad(os, depth + 2);
    os << "\"field\": [\n";
    for (std::size_t i = 0; i < d.interface.size(); ++i) {
      pad(os, depth + 3);
      os << bodyWriter.jsonProtoField(d.interface[i]);
      if (i + 1 < d.interface.size())
        os << ",";
      os << "\n";
    }
    pad(os, depth + 2);
    os << "]\n";
    pad(os, depth + 1);
    os << "}";
  }

  // ProtoBody — use a fresh writer so body DEF/USE is isolated.
  os << ",\n";
  pad(os, depth + 1);
  os << "\"ProtoBody\": {\n";
  pad(os, depth + 2);
  os << "\"-children\": [\n";

  bool firstBody = true;
  // hand the body's IS list to the body writer so writeNode attaches an
  // "IS" member at every depth during the recursive descent.
  // thread the nested-instance list so writeNode injects each Case-A
  // instance inside its parent body node's child slot (not as a sibling).
  for (const auto &entry : d.body.orderedStatements()) {
    if (!firstBody)
      os << ",\n";
    firstBody = false;
    switch (entry.kind) {
    case runtime::ProtoBodyStatement::Kind::Node:
      bodyWriter.writeNode(os, entry.node, depth + 3);
      break;
    case runtime::ProtoBodyStatement::Kind::Instance:
      bodyWriter.writeJsonProtoInstance(
          os, d.body.nestedInstances[entry.instanceIndex], depth + 3);
      break;
    case runtime::ProtoBodyStatement::Kind::Proto:
      bodyWriter.writeJsonProtoDeclare(os, *entry.proto, depth + 3);
      break;
    case runtime::ProtoBodyStatement::Kind::ExternProto:
      bodyWriter.writeJsonExternProtoDeclare(os, *entry.externProto, depth + 3);
      break;
    }
  }
  os << "\n";
  pad(os, depth + 2);
  os << "]";

  if (!d.body.imports.empty()) {
    os << ",\n";
    pad(os, depth + 2);
    os << "\"IMPORT\": [\n";
    for (std::size_t i = 0; i < d.body.imports.size(); ++i) {
      const auto &imp = d.body.imports[i];
      pad(os, depth + 3);
      os << "{ \"@inlineDEF\": " << jstr(imp.inlineDEF)
         << ", \"@importedDEF\": " << jstr(imp.importedDEF);
      if (!imp.as.empty())
        os << ", \"@AS\": " << jstr(imp.as);
      os << " }";
      if (i + 1 < d.body.imports.size())
        os << ",";
      os << "\n";
    }
    pad(os, depth + 2);
    os << "]";
  }

  // Body ROUTEs.
  if (!d.body.routes.empty()) {
    os << ",\n";
    pad(os, depth + 2);
    os << "\"ROUTE\": [\n";
    for (std::size_t i = 0; i < d.body.routes.size(); ++i) {
      const auto &r = d.body.routes[i];
      pad(os, depth + 3);
      os << "{ \"@fromNode\": " << jstr(r.fromNode)
         << ", \"@fromField\": " << jstr(r.fromField)
         << ", \"@toNode\": " << jstr(r.toNode)
         << ", \"@toField\": " << jstr(r.toField) << " }";
      if (i + 1 < d.body.routes.size())
        os << ",";
      os << "\n";
    }
    pad(os, depth + 2);
    os << "]";
  }

  os << "\n";
  pad(os, depth + 1);
  os << "}\n";
  pad(os, depth);
  os << "} }";
}

void JsonWriter::writeJsonExternProtoDeclare(
    std::ostringstream &os, const runtime::ExternProtoDeclaration &d,
    int depth) {
  pad(os, depth);
  os << "{ \"ExternProtoDeclare\": {\n";
  pad(os, depth + 1);
  os << "\"@name\": " << jstr(declarationName(aliases_.get(), &d, d.name));

  if (!d.appinfo.empty()) {
    os << ",\n";
    pad(os, depth + 1);
    os << "\"@appinfo\": " << jstr(d.appinfo);
  }
  if (!d.documentation.empty()) {
    os << ",\n";
    pad(os, depth + 1);
    os << "\"@documentation\": " << jstr(d.documentation);
  }

  if (!d.url.empty()) {
    os << ",\n";
    pad(os, depth + 1);
    // Emit url as a JSON array of strings.
    os << "\"@url\": [";
    for (std::size_t i = 0; i < d.url.size(); ++i) {
      if (i)
        os << ", ";
      os << jstr(d.url[i]);
    }
    os << "]";
  }

  if (!d.interface.empty()) {
    os << ",\n";
    pad(os, depth + 1);
    os << "\"field\": [\n";
    for (std::size_t i = 0; i < d.interface.size(); ++i) {
      pad(os, depth + 2);
      os << jsonProtoField(d.interface[i]);
      if (i + 1 < d.interface.size())
        os << ",";
      os << "\n";
    }
    pad(os, depth + 1);
    os << "]";
  }

  os << "\n";
  pad(os, depth);
  os << "} }";
}

void JsonWriter::writeNode(std::ostringstream &os,
                           const std::shared_ptr<X3DNode> &node, int depth) {
  // Inline round-trip: if this node is the synthetic Group of an expanded
  // <Inline>, re-emit the original Inline node and do not descend into the
  // Group's child content (which the reader will re-fetch on load).
  if (scene_) {
    auto il = scene_->expandedInlines.find(node.get());
    if (il != scene_->expandedInlines.end()) {
      writeNode(os, il->second, depth);
      return;
    }
  }
  if (!node) return;
  const WriteNodeGuard guard(writeState_, *node, seen_);

  // Re-emit a captured instance with DEF/USE identity after materialization.
  const runtime::ProtoInstance *source = nullptr;
  if (scene_) {
    auto it = scene_->expandedSources.find(node.get());
    if (it != scene_->expandedSources.end()) source = &it->second;
  }
  auto wrapper = std::dynamic_pointer_cast<runtime::ProtoInstanceTemplate>(node);
  const auto *placed = scene_ && !source && wrapper
                           ? scene_->instanceAtPlacement(node.get()) : nullptr;
  if (!source) source = placed;
  if (!source && wrapper) source = &wrapper->instance;
  if (source) {
    const std::string def = placed ? placed->DEF : node->getDEF();
    if (seen_.count(node.get())) {
      pad(os, depth);
      os << "{ \"ProtoInstance\": { \"@USE\": " << jstr(def) << " } }";
      return;
    }
    if (!def.empty()) seen_.insert(node.get());
    auto inst = *source;
    inst.DEF = def;
    writeJsonProtoInstance(os, inst, depth);
    return;
  }

  pad(os, depth);
  os << "{ " << jstr(node->nodeTypeName()) << ": {\n";

  std::vector<std::string> members;
  const std::string def = node->getDEF();

  if (seen_.count(node.get())) {
    members.push_back(std::string("\"@USE\": ") + jstr(def));
  } else if (const auto *unknown = dynamic_cast<const runtime::UnknownNode *>(node.get())) {
    // An unknown node type: opaque values, children by field, character data
    // as "#sourceText" lines (as for Script), and IS connections.
    if (!def.empty()) {
      members.push_back(std::string("\"@DEF\": ") + jstr(def));
      seen_.insert(node.get());
    }
    for (const auto &[name, wire] : unknown->attributes)
      members.push_back(jstr("@" + name) + ": " +
                        opaque::toJson(opaque::fromWire(wire), [](const std::string &t) {
                          return jstr(t);
                        }));
    std::vector<std::pair<std::string, std::shared_ptr<X3DNode>>> kids;
    for (const auto &child : unknown->children)
      if (child.node)
        kids.emplace_back(child.containerField.empty() ? child.node->defaultContainerField()
                                                       : child.containerField,
                          child.node);
    for (std::string &m : jsonChildGroups(kids, depth + 1))
      members.push_back(std::move(m));
    if (!unknown->text.empty()) {
      std::string lines = "\"#sourceText\": [";
      std::size_t start = 0;
      for (bool first = true;; first = false) {
        const auto end = unknown->text.find('\n', start);
        lines += (first ? "" : ", ") + jstr(unknown->text.substr(start, end - start));
        if (end == std::string::npos) break;
        start = end + 1;
      }
      members.push_back(lines + "]");
    }
    std::string fieldsMember = jsonAuthorFields(*node);
    if (!fieldsMember.empty())
      members.push_back(std::move(fieldsMember));
    std::string is = jsonIsBlock(node);
    if (!is.empty())
      members.push_back(std::move(is));
  } else {
    if (!def.empty()) {
      members.push_back(std::string("\"@DEF\": ") + jstr(def));
      seen_.insert(node.get());
    }
    // a Script re-emits its inline source as "#sourceText"
    // (handled below), so suppress the plain "@sourceCode" value member to
    // avoid double-encoding the same body.
    const bool isScript = dynamic_cast<const x3d::nodes::Script *>(node.get()) != nullptr;
    // Value attributes (defaults elided against a fresh factory instance).
    X3DNode *defaults = defaultFor(node->nodeTypeName());
    for (const FieldInfo &f : node->fields()) {
      // outputOnly fields are runtime state (isBound, isActive): never authored.
      if (!f.isReadable() || f.isNode() || f.access == AccessType::OutputOnly)
        continue;
      if (f.x3dName == "DEF" || f.x3dName == "USE" || f.x3dName == "IS")
        continue;
      if (isScript && f.x3dName == "sourceCode")
        continue;
      std::string val = jsonValue(*node, f);
      if (val.empty())
        continue;
      if (const auto explicitField = runtime::hanim::explicitMotionField(*node, f.x3dName);
          explicitField ? !*explicitField : defaults && val == jsonValue(*defaults, f) &&
              !(unitDefaults_ && unitDefaults_->contains(node, f.x3dName)))
        continue; // equals the type default -> omit
      if (const auto authored = authoringValue(scene_, units_, *node, f))
        val = jsonValue(*node, f, options_, &*authored);
      else if (options_.significantDigits && !f.isEnum())
        val = jsonValue(*node, f, options_);
      members.push_back("\"@" + f.x3dName + "\": " + val);
    }
    const bool hasOrder = bodyOrder_ &&
        bodyOrder_->nodeStatements.contains(std::weak_ptr<X3DNode>(node));
    if (hasOrder) {
      // JSON holds each "-field" key once per object.
      const auto entries = groupStatementsByField(
          *bodyOrder_, runtime::orderedNodeStatements(*bodyOrder_, node),
          DeclarationPlacement::InsideField, *aliases_);
      struct Group {
        std::string slot;
        std::vector<const runtime::ProtoBodyStatement *> entries;
      };
      std::vector<Group> groups;
      for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto &entry = entries[i];
        std::string slot = entry.field;
        if (slot.empty()) {
          if (!groups.empty()) slot = groups.back().slot;
          else {
            for (std::size_t j = i + 1; j < entries.size(); ++j)
              if (!entries[j].field.empty()) {
                slot = entries[j].field;
                break;
              }
            if (slot.empty()) slot = "children";
          }
        }
        if (groups.empty() || groups.back().slot != slot)
          groups.push_back({slot, {}});
        groups.back().entries.push_back(&entry);
      }
      for (const auto &group : groups) {
        std::ostringstream child;
        child << "\"-" << group.slot << "\": [\n";
        bool first = true;
        for (const auto *entry : group.entries) {
          if (!first) child << ",\n";
          first = false;
          switch (entry->kind) {
          case runtime::ProtoBodyStatement::Kind::Node:
            writeNode(child, entry->node, depth + 2);
            break;
          case runtime::ProtoBodyStatement::Kind::Instance:
            writeJsonProtoInstance(child,
                bodyOrder_->nestedInstances[entry->instanceIndex], depth + 2);
            break;
          case runtime::ProtoBodyStatement::Kind::Proto:
            writeJsonProtoDeclare(child, *entry->proto, depth + 2);
            break;
          case runtime::ProtoBodyStatement::Kind::ExternProto:
            writeJsonExternProtoDeclare(child, *entry->externProto, depth + 2);
            break;
          }
        }
        child << "\n";
        pad(child, depth + 1);
        child << "]";
        members.push_back(child.str());
      }
    } else {
      for (const FieldInfo *cf : build::orderedChildFields(*node, scene_)) {
        if (!cf->isReadable()) continue;
        std::string child = jsonNodeField(node, *cf, depth + 1);
        if (!child.empty()) members.push_back(child);
      }
    }
    // Unknown-type children parked beside this node, under their own fields.
    if (opaque_) {
      if (const auto found = opaque_->find(node.get()); found != opaque_->end()) {
        std::vector<std::pair<std::string, std::shared_ptr<X3DNode>>> kids;
        for (const auto &child : found->second)
          if (child) kids.emplace_back(child->defaultContainerField(), child);
        for (std::string &m : jsonChildGroups(kids, depth + 1))
          members.push_back(std::move(m));
      }
    }
    // Author fields use declarations (ISO/IEC 19775-1, 29.4.1 and Clause 31).
    std::string fieldsMember = jsonAuthorFields(*node);
    if (!fieldsMember.empty())
      members.push_back(std::move(fieldsMember));
    if (isScript) {
      std::string sourceMember = jsonScriptSource(*node);
      if (!sourceMember.empty())
        members.push_back(std::move(sourceMember));
    }
    // re-emit IS connections bound to this node (at any depth) as an
    // "IS":{"connect":[{"@nodeField","@protoField"}]} member, matching the
    // shape JsonReader::collectJsonIsConnections parses.
    std::string is = jsonIsBlock(node);
    if (!is.empty())
      members.push_back(std::move(is));
    // inject Case-A nested ProtoInstances whose parent is this node,
    // grouped by parentField, as "-<slot>": [ <instance> ] members — mirroring
    // XmlWriter pushing them onto the parent element's children so the reader
    // recovers parent == this node (not Case B). depth+1 keeps the instance
    // text indented one level inside the slot array.
    if (!hasOrder)
      for (std::string &m : jsonNestedFor(node, depth + 1))
        members.push_back(std::move(m));

    // Scene-level nested ProtoInstances: any un-expanded ProtoInstance in
    // scene.protoInstances whose parent is this node. These are not in the
    // node graph (expansion failed) and not scene-root (parent is live), so
    // without this injection they are lost. Emit grouped by parentField slot
    // (mirroring jsonNestedFor) so the reader recovers parent == this node.
    if (scene_) {
      for (std::string &m : jsonSceneNestedFor(node, depth + 1))
        members.push_back(std::move(m));
    }
  }

  for (std::size_t i = 0; i < members.size(); ++i) {
    pad(os, depth + 1);
    os << members[i] << (i + 1 < members.size() ? "," : "") << "\n";
  }

  pad(os, depth);
  os << "} }";
}

std::string JsonWriter::jsonIsBlock(const std::shared_ptr<X3DNode> &node) {
  if (!bodyIsc_)
    return "";
  std::vector<const runtime::IsConnection *> mine;
  for (const auto &c : *bodyIsc_)
    if (c.node.get() == node.get())
      mine.push_back(&c);
  if (mine.empty())
    return "";
  std::string out = "\"IS\": { \"connect\": [";
  for (std::size_t i = 0; i < mine.size(); ++i) {
    if (i)
      out += ",";
    out += " { \"@nodeField\": " + jstr(mine[i]->nodeField) +
           ", \"@protoField\": " + jstr(mine[i]->protoField) + " }";
  }
  out += " ] }";
  return out;
}

std::vector<std::string>
JsonWriter::jsonNestedFor(const std::shared_ptr<X3DNode> &node, int depth) {
  std::vector<std::string> out;
  if (!bodyNested_)
    return out;
  // Preserve declaration order; group consecutive-by-slot is not required by
  // the reader (it merges repeated "-slot" keys), so emit one member per slot.
  std::vector<std::string> slots;
  for (const auto &ni : *bodyNested_) {
    if (ni.parent.lock().get() != node.get())
      continue;
    const std::string slot =
        ni.parentField.empty() ? ni.containerField : ni.parentField;
    if (std::find(slots.begin(), slots.end(), slot) == slots.end())
      slots.push_back(slot);
  }
  for (const std::string &slot : slots) {
    std::ostringstream os;
    os << "\"-" << slot << "\": [\n";
    bool first = true;
    for (const auto &ni : *bodyNested_) {
      if (ni.parent.lock().get() != node.get())
        continue;
      const std::string s =
          ni.parentField.empty() ? ni.containerField : ni.parentField;
      if (s != slot)
        continue;
      if (!first)
        os << ",\n";
      first = false;
      writeJsonProtoInstance(os, ni, depth + 1);
    }
    os << "\n";
    pad(os, depth);
    os << "]";
    out.push_back(os.str());
  }
  return out;
}

std::vector<std::string>
JsonWriter::jsonSceneNestedFor(const std::shared_ptr<X3DNode> &node,
                               int depth) {
  std::vector<std::string> out;
  if (!scene_)
    return out;
  std::vector<std::string> slots;
  for (const auto &inst : scene_->protoInstances) {
    if (inst.expanded || inst.hasPlacementTemplate())
      continue;
    auto p = inst.parent.lock();
    if (!p || p.get() != node.get())
      continue;
    const std::string slot =
        inst.parentField.empty() ? inst.containerField : inst.parentField;
    if (std::find(slots.begin(), slots.end(), slot) == slots.end())
      slots.push_back(slot);
  }
  for (const std::string &slot : slots) {
    std::ostringstream os;
    os << "\"-" << slot << "\": [\n";
    bool first = true;
    for (const auto &inst : scene_->protoInstances) {
      if (inst.expanded || inst.hasPlacementTemplate())
        continue;
      auto p = inst.parent.lock();
      if (!p || p.get() != node.get())
        continue;
      const std::string s =
          inst.parentField.empty() ? inst.containerField : inst.parentField;
      if (s != slot)
        continue;
      if (!first)
        os << ",\n";
      first = false;
      writeJsonProtoInstance(os, inst, depth + 1);
    }
    os << "\n";
    pad(os, depth);
    os << "]";
    out.push_back(os.str());
  }
  return out;
}

std::string JsonWriter::jsonValue(const X3DNode &node, const FieldInfo &f,
                                 const WriterOptions &options,
                                 const std::any *value) {
  if (f.isEnum()) {
    if (!f.getEnumString)
      return "";
    std::string s = enumTokensForDocVersion(f.getEnumString(node), version_);
    if (f.type == X3DFieldType::MFEnum) {
      auto toks = tokenize(s);
      std::string out = "[";
      for (std::size_t i = 0; i < toks.size(); ++i)
        out += (i ? "," : "") + jstr(toks[i]);
      out += "]";
      return out;
    }
    return jstr(s);
  }
  std::any v = value ? *value : f.get(node);
  switch (f.type) {
  case X3DFieldType::SFBool:
    return fmtBool(std::any_cast<SFBool>(v));
  case X3DFieldType::SFInt32:
    return std::to_string(std::any_cast<int>(v));
  case X3DFieldType::SFFloat:
  case X3DFieldType::SFDouble:
  case X3DFieldType::SFTime:
    return requireJsonNumber(formatValue(f.type, v, options), f.type);
  case X3DFieldType::SFString:
    return jstr(std::any_cast<std::string>(v));
  case X3DFieldType::MFString: {
    const auto &vec = std::any_cast<std::vector<std::string>>(v);
    std::string out = "[";
    for (std::size_t i = 0; i < vec.size(); ++i)
      out += (i ? "," : "") + jstr(vec[i]);
    out += "]";
    return out;
  }
  default: {
    // Structured SF (vectors/colors/rotations) and numeric MF: format to the
    // space-separated wire string, then re-emit as a JSON number array.
    std::string wire = formatValue(f.type, v, options);
    if (wire.empty())
      return std::string(fieldTypeName(f.type)).starts_with("MF") ? "[]" : "";
    auto toks = tokenize(wire);
    std::string out = "[";
    for (std::size_t i = 0; i < toks.size(); ++i)
      out += (i ? "," : "") + requireJsonNumber(toks[i], f.type);
    out += "]";
    return out;
  }
  }
}

std::vector<std::string> JsonWriter::jsonChildGroups(
    const std::vector<std::pair<std::string, std::shared_ptr<X3DNode>>> &kids, int depth) {
  std::vector<std::pair<std::string, std::vector<std::shared_ptr<X3DNode>>>> groups;
  for (const auto &kid : kids) {
    // A named reference, not a structured binding: clang 14 cannot capture bindings.
    const std::string &slot = kid.first;
    auto group = std::find_if(groups.begin(), groups.end(),
                              [&](const auto &g) { return g.first == slot; });
    if (group == groups.end()) group = groups.insert(groups.end(), {slot, {}});
    group->second.push_back(kid.second);
  }
  std::vector<std::string> members;
  for (const auto &[slot, nodes] : groups) {
    std::ostringstream os;
    os << jstr("-" + slot) << ": [\n";
    for (std::size_t i = 0; i < nodes.size(); ++i) {
      if (i) os << ",\n";
      writeNode(os, nodes[i], depth + 1);
    }
    os << "\n";
    pad(os, depth);
    os << "]";
    members.push_back(os.str());
  }
  return members;
}

std::string JsonWriter::jsonNodeField(const std::shared_ptr<X3DNode> &node,
                                      const FieldInfo &f, int depth) {
  std::any v = f.get(*node);
  std::vector<std::shared_ptr<X3DNode>> kids;
  if (f.type == X3DFieldType::SFNode) {
    auto c = std::any_cast<std::shared_ptr<X3DNode>>(v);
    if (c)
      kids.push_back(c);
  } else {
    kids = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(v);
  }
  if (kids.empty())
    return "";
  std::ostringstream os;
  os << "\"-" << f.containerField << "\": [\n";
  bool first = true;
  for (const auto &k : kids) {
    if (!k)
      continue;
    if (!first)
      os << ",\n";
    first = false;
    writeNode(os, k, depth + 1);
  }
  os << "\n";
  pad(os, depth);
  os << "]";
  return os.str();
}

std::string JsonWriter::jsonAuthorFields(const X3DNode &node) {
  std::vector<FieldInfo> author =
      authorFields_ ? authorFields_->authorFields(node) : std::vector<FieldInfo>{};
  if (author.empty())
    return "";
  std::string out = "\"field\": [";
  for (std::size_t i = 0; i < author.size(); ++i) {
    const FieldInfo &f = author[i];
    if (i)
      out += ",";
    out += " { \"@name\": " + jstr(f.x3dName) +
           ", \"@type\": " + jstr(fieldTypeName(f.type)) +
           ", \"@accessType\": " + jstr(accessTypeName(f.access));
    if ((f.access == AccessType::InitializeOnly ||
         f.access == AccessType::InputOutput) &&
        f.get) {
      std::any v = f.get(node);
      if (f.isNode()) {
        MFNode nodes;
        if (auto *n = std::any_cast<SFNode>(&v); n && *n) nodes.push_back(*n);
        if (auto *m = std::any_cast<MFNode>(&v)) nodes = *m;
        out += ", \"-children\": [";
        bool first = true;
        for (const auto &n : nodes) {
          if (!n) continue;
          if (!first) out += ",";
          first = false;
          std::ostringstream child;
          writeNode(child, n, 0);
          out += child.str();
        }
        out += "]";
      } else if (v.has_value()) {
        std::string wire = formatValue(f.type, v, options_);
        out += ", \"@value\": " + jstr(wire);
      }
    }
    out += " }";
  }
  out += " ]";
  return out;
}

std::string JsonWriter::jsonScriptSource(const X3DNode &node) {
  const auto *script = dynamic_cast<const x3d::nodes::Script *>(&node);
  if (!script)
    return "";
  const std::string src = script->getSourceCode();
  if (src.empty())
    return "";
  std::string out = "\"#sourceText\": [";
  std::size_t start = 0;
  bool first = true;
  while (start <= src.size()) {
    std::size_t nl = src.find('\n', start);
    std::string line = src.substr(
        start, nl == std::string::npos ? std::string::npos : nl - start);
    if (!first)
      out += ",";
    first = false;
    out += " " + jstr(line);
    if (nl == std::string::npos)
      break;
    start = nl + 1;
  }
  out += " ]";
  return out;
}

} // namespace x3d::codec
