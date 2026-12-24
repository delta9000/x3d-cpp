#include "UnitSerialization.hpp"
#include "HAnimMotionFieldPresence.hpp"
#include "BodyStatementOrder.hpp"
#include "JsonWriter.hpp"
#include "JsonString.hpp"
#include "OpaqueValue.hpp"
#include "X3DProtoFieldOrder.hpp"

#include "DynamicField.hpp"
#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "ProtoNameMaps.hpp"
#include "UrlLists.hpp"
#include "VersionHeader.hpp"
#include "X3DRuntime.hpp"
#include "parse/NodeBuilder.hpp"
#include "InlineSource.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <span>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace x3d::codec {

namespace {
// JSON has no literal for a nonfinite number (RFC 8259 §6); formatValue spells
// one "inf" or "nan", which would make the document unparseable.
void requireJsonNumber(std::string_view wire, X3DFieldType type) {
  if (wire.find("inf") != std::string::npos || wire.find("nan") != std::string::npos)
    throw std::runtime_error("nonfinite JSON " + std::string(fieldTypeName(type)) + " value");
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
  os << "    \"encoding\": \"UTF-8\",\n";
  os << "    \"@profile\": " << jstr(doc.profileToken()) << ",\n";
  os << "    \"@version\": " << jstr(headerVersion(doc.version)) << ",\n";
  os << "    \"head\": {\n";
  writeHead(os, doc.head, 3);
  os << "    },\n";
  os << "    \"Scene\": {\n";
  os << "      \"-children\": [\n";
  writeSceneChildren(os, doc.scene, 4);
  os << "      ]\n";
  os << "    }\n";
  os << "  }\n";
  os << "}\n";
  return std::move(os).str();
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
  constexpr std::string_view spaces =
      "                                                                ";
  auto count = static_cast<std::size_t>(depth) * 2;
  while (count > spaces.size()) {
    os << spaces;
    count -= spaces.size();
  }
  os << spaces.substr(0, count);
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
  writeStatements(os, s.imports, s.routes, s.exports, depth, firstWritten);
  os << "\n";
}

void JsonWriter::writeStatements(std::ostringstream &os,
                                 const std::vector<runtime::Import> &imports,
                                 const std::vector<runtime::Route> &routes,
                                 const std::vector<runtime::Export> &exports,
                                 int depth, bool &first) {
  const auto begin = [&](const char *name) {
    if (!first) os << ",\n";
    first = false;
    pad(os, depth);
    os << "{ \"" << name << "\": { ";
  };
  for (const auto &im : imports) {
    begin("IMPORT");
    os << "\"@inlineDEF\": " << jstr(im.inlineDEF)
       << ", \"@importedDEF\": " << jstr(im.importedDEF);
    if (!im.as.empty()) os << ", \"@AS\": " << jstr(im.as);
    if (!im.description.empty()) os << ", \"@description\": " << jstr(im.description);
    os << " } }";
  }
  for (const auto &r : routes) {
    begin("ROUTE");
    os << "\"@fromNode\": " << jstr(r.fromNode)
       << ", \"@fromField\": " << jstr(r.fromField)
       << ", \"@toNode\": " << jstr(r.toNode)
       << ", \"@toField\": " << jstr(r.toField) << " } }";
  }
  for (const auto &ex : exports) {
    begin("EXPORT");
    os << "\"@localDEF\": " << jstr(ex.localDEF);
    if (!ex.as.empty()) os << ", \"@AS\": " << jstr(ex.as);
    if (!ex.description.empty()) os << ", \"@description\": " << jstr(ex.description);
    os << " } }";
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
            formatValue(pf->type, mappedUrls(options_, pf->type, typedFieldValue(pf->type, fv.value),
                                             [&] { return urlUse(src, fv.name); }), options_);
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

std::string JsonWriter::jsonProtoField(const runtime::ProtoField &f,
                                       const runtime::ProtoDeclaration *owner) {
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
    os << ", \"@value\": " << jstr(formatValue(f.type, mappedUrls(options_, f.type, f.value, [&] {
      return owner ? urlUse(*owner, f.name) : urlUse("", f.name);
    }), options_));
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
      os << bodyWriter.jsonProtoField(d.interface[i], &d);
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
  writeStatements(os, d.body.imports, d.body.routes, {}, depth + 3, firstBody);
  os << "\n";
  pad(os, depth + 2);
  os << "]";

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
    const auto urls = mappedUrls(options_, d.url);
    for (std::size_t i = 0; i < urls.size(); ++i) {
      if (i)
        os << ", ";
      os << jstr(urls[i]);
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

  bool firstMember = true;
  const auto beginMember = [&] {
    if (!firstMember) os << ",\n";
    firstMember = false;
    pad(os, depth + 1);
  };
  const auto writeMember = [&](std::string_view member) {
    beginMember();
    os << member;
  };
  const std::string def = node->getDEF();

  if (seen_.count(node.get())) {
    writeMember(std::string("\"@USE\": ") + jstr(def));
  } else if (const auto *unknown = dynamic_cast<const runtime::UnknownNode *>(node.get())) {
    // An unknown node type: opaque values, children by field, character data
    // as "#sourceCode" lines (as for Script), and IS connections.
    if (!def.empty()) {
      writeMember(std::string("\"@DEF\": ") + jstr(def));
      seen_.insert(node.get());
    }
    for (const auto &[name, wire] : unknown->attributes)
      writeMember(jstr("@" + name) + ": " +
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
      writeMember(m);
    if (!unknown->text.empty())
      writeMember(jsonSourceCode(unknown->text));
    std::string fieldsMember = jsonAuthorFields(*node);
    if (!fieldsMember.empty())
      writeMember(fieldsMember);
    std::string is = jsonIsBlock(node);
    if (!is.empty())
      writeMember(is);
  } else {
    if (!def.empty()) {
      writeMember(std::string("\"@DEF\": ") + jstr(def));
      seen_.insert(node.get());
    }
    // Script and shader source is written as "#sourceCode" below, not as an
    // "@sourceCode" value member.
    const std::string *source = inlineSource(*node);
    // Value attributes (defaults elided against a fresh factory instance).
    X3DNode *defaults = defaultFor(node->nodeTypeName());
    for (const FieldInfo &f : node->fields()) {
      // outputOnly fields are runtime state (isBound, isActive): never authored.
      if (!f.isReadable() || f.isNode() || f.access == AccessType::OutputOnly)
        continue;
      if (f.x3dName == "DEF" || f.x3dName == "USE" || f.x3dName == "IS")
        continue;
      if (source && f.x3dName == "sourceCode")
        continue;
      std::string val = jsonValue(*node, f);
      if (val.empty())
        continue;
      if (const auto explicitField = runtime::hanim::explicitMotionField(*node, f.x3dName);
          explicitField ? !*explicitField : defaults && val == jsonValue(*defaults, f) &&
              !defaultVariesByVersion(*node, f.x3dName) &&
              !(unitDefaults_ && unitDefaults_->contains(node, f.x3dName)))
        continue; // equals the type default -> omit
      if (const auto authored = authoringValue(scene_, units_, *node, f))
        val = jsonValue(*node, f, options_, &*authored);
      else if (options_.significantDigits && !f.isEnum())
        val = jsonValue(*node, f, options_);
      else if (usesUrls(options_) && !f.isEnum() && isUrlListField(f.x3dName)) {
        const auto urls = mappedUrls(options_, f.type, f.get(*node),
                                     [&] { return urlUse(node->nodeTypeName(), f.x3dName); });
        val = jsonValue(*node, f, options_, &urls);
      }
      beginMember();
      os << "\"@" << f.x3dName << "\": " << val;
    }
    if (bodyOrder_) {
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
        beginMember();
        const auto *slotField = runtime::findField(*node, group.slot);
        const bool single = slotField && slotField->type == X3DFieldType::SFNode &&
                            group.entries.size() == 1;
        os << "\"-" << group.slot << (single ? "\":\n" : "\": [\n");
        bool first = true;
        for (const auto *entry : group.entries) {
          if (!first) os << ",\n";
          first = false;
          switch (entry->kind) {
          case runtime::ProtoBodyStatement::Kind::Node:
            writeNode(os, entry->node, depth + 2);
            break;
          case runtime::ProtoBodyStatement::Kind::Instance:
            writeJsonProtoInstance(os,
                bodyOrder_->nestedInstances[entry->instanceIndex], depth + 2);
            break;
          case runtime::ProtoBodyStatement::Kind::Proto:
            writeJsonProtoDeclare(os, *entry->proto, depth + 2);
            break;
          case runtime::ProtoBodyStatement::Kind::ExternProto:
            writeJsonExternProtoDeclare(os, *entry->externProto, depth + 2);
            break;
          }
        }
        if (single) continue;
        os << "\n";
        pad(os, depth + 1);
        os << "]";
      }
    } else {
      // Programmatic placements share the member of the slot they occupy: a
      // JSON object holds each key once.
      std::vector<std::pair<std::string, std::vector<const runtime::ProtoInstance *>>> placed;
      if (scene_)
        for (const auto &inst : scene_->protoInstances) {
          if (inst.expanded || inst.hasPlacementTemplate() || inst.parent.lock() != node)
            continue;
          const std::string slot = runtime::canonicalNodeSlot(
              *node, inst.parentField.empty() ? inst.containerField : inst.parentField);
          auto group = std::find_if(placed.begin(), placed.end(),
                                    [&](const auto &g) { return g.first == slot; });
          if (group == placed.end()) group = placed.insert(placed.end(), {slot, {}});
          group->second.push_back(&inst);
        }
      const auto writeSlot = [&](const std::string &slot, bool sfNode,
                                 std::span<const SFNode> children,
                                 const std::vector<const runtime::ProtoInstance *> &instances) {
        const auto live = std::count_if(children.begin(), children.end(),
                                        [](const auto &child) { return child != nullptr; });
        const auto total = static_cast<std::size_t>(live) + instances.size();
        if (total == 0) return;
        const bool single = sfNode && total == 1;
        beginMember();
        os << "\"-" << slot << (single ? "\":\n" : "\": [\n");
        bool first = true;
        const auto separate = [&] {
          if (!first) os << ",\n";
          first = false;
        };
        for (const auto &child : children) {
          if (!child) continue;
          separate();
          writeNode(os, child, depth + 2);
        }
        for (const auto *instance : instances) {
          separate();
          writeJsonProtoInstance(os, *instance, depth + 2);
        }
        if (single) return;
        os << '\n';
        pad(os, depth + 1);
        os << ']';
      };
      for (const FieldInfo *cf : build::orderedChildFields(*node, scene_)) {
        if (!cf->isReadable()) continue;
        const auto value = cf->get(*node);
        std::span<const SFNode> children;
        if (cf->type == X3DFieldType::SFNode) {
          const auto &child = std::any_cast<const SFNode &>(value);
          if (child) children = {&child, 1};
        } else {
          children = std::any_cast<const MFNode &>(value);
        }
        std::vector<const runtime::ProtoInstance *> instances;
        for (auto &group : placed)
          if (group.first == cf->x3dName) instances = std::exchange(group.second, {});
        writeSlot(cf->containerField, cf->type == X3DFieldType::SFNode, children, instances);
      }
      for (const auto &group : placed) // slots the parent type does not have
        writeSlot(group.first, false, {}, group.second);
    }
    // Unknown-type children parked beside this node, under their own fields.
    if (opaque_) {
      if (const auto found = opaque_->find(node.get()); found != opaque_->end()) {
        std::vector<std::pair<std::string, std::shared_ptr<X3DNode>>> kids;
        for (const auto &child : found->second)
          if (child) kids.emplace_back(child->defaultContainerField(), child);
        for (std::string &m : jsonChildGroups(kids, depth + 1))
          writeMember(m);
      }
    }
    // Author fields use declarations (ISO/IEC 19775-1, 29.4.1 and Clause 31).
    std::string fieldsMember = jsonAuthorFields(*node);
    if (!fieldsMember.empty())
      writeMember(fieldsMember);
    if (source && !source->empty())
      writeMember(jsonSourceCode(*source));
    // re-emit IS connections bound to this node (at any depth) as an
    // "IS":{"connect":[{"@nodeField","@protoField"}]} member, matching the
    // shape JsonReader::collectJsonIsConnections parses.
    std::string is = jsonIsBlock(node);
    if (!is.empty())
      writeMember(is);
  }

  if (!firstMember) os << '\n';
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
  case X3DFieldType::SFTime: {
    auto wire = formatValue(f.type, v, options);
    requireJsonNumber(wire, f.type);
    return wire;
  }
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
    // The formatter emits tokens separated by one space. Reuse the wire
    // buffer for JSON arrays without allocating a string for each token.
    std::string wire = formatValue(f.type, v, options);
    if (wire.empty())
      return std::string(fieldTypeName(f.type)).starts_with("MF") ? "[]" : "";
    requireJsonNumber(wire, f.type);
    std::replace(wire.begin(), wire.end(), ' ', ',');
    wire.insert(wire.begin(), '[');
    wire += ']';
    return wire;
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
        std::string wire = formatValue(f.type, mappedUrls(options_, f.type, std::move(v), [&] {
          return urlUse("", f.x3dName);
        }), options_);
        out += ", \"@value\": " + jstr(wire);
      }
    }
    out += " }";
  }
  out += " ]";
  return out;
}

std::string JsonWriter::jsonSourceCode(const std::string &source) {
  std::string out = "\"#sourceCode\": [";
  for (std::size_t start = 0;;) {
    const std::size_t end = source.find('\n', start);
    out += (start == 0 ? "" : ", ") + jstr(source.substr(start, end - start));
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return out + "]";
}

} // namespace x3d::codec
