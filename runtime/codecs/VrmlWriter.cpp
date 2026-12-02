#include "UnitSerialization.hpp"
#include "VrmlWriter.hpp"
#include "Vrml97WriteScope.hpp"
#include "JsonString.hpp"
#include "VrmlTokenizer.hpp"
#include "X3DProtoFieldOrder.hpp"

#include "DynamicField.hpp"
#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "ProtoNameMaps.hpp"
#include "VersionHeader.hpp"
#include "X3DRuntime.hpp"
#include "parse/NodeBuilder.hpp"
#include "parse/Vrml97Dialect.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <sstream>
#include <utility>

namespace x3d::codec {
using x3d::nodes::X3DNodeFactory;

namespace {

void writePrototypeMetadata(std::ostringstream &os, const std::string &appinfo,
                            const std::string &documentation,
                            vrml97::WriteScope *vrml97) {
  if (appinfo.empty() && documentation.empty()) return;
  if (vrml97) {
    vrml97->diagnostics.metadata();
    return;
  }
  os << VrmlTokenizer::prototypeMetadataPrefix << "[" << json::quote(appinfo)
     << ", " << json::quote(documentation) << "]\n";
}

std::string defaultVrmlValue(X3DFieldType type) {
  if (type == X3DFieldType::SFNode)
    return "NULL";
  if (type == X3DFieldType::MFNode || type == X3DFieldType::MFEnum)
    return "";
  if (type == X3DFieldType::SFEnum)
    return "\"\"";
  return formatValue(type, parseValue(type, ""));
}

} // namespace

void VrmlWriter::writeInterfaceValue(std::ostringstream &os,
                                     X3DFieldType type,
                                     const std::any &value) {
  const std::string val = value.has_value()
                              ? formatValue(type, value, options_)
                              : defaultVrmlValue(type);
  if (type == X3DFieldType::SFString)
    os << " \"" << vrmlEscapeString(val) << "\"";
  else if (type == X3DFieldType::SFEnum)
    os << " " << (value.has_value() ? val : "\"\"");
  else if (type == X3DFieldType::MFNode || isMF(type))
    os << " [ " << vrmlBoolCase(type, val) << " ]";
  else
    os << " " << vrmlBoolCase(type, val);
}

std::string VrmlWriter::writeDocument(const runtime::X3DDocument &doc) {
  requireUnnormalizedUnits(doc.scene);
  seen_.clear();
  defaults_.clear();
  scene_ = &doc.scene;
  unitDefaults_ = authoredUnitDefaults(doc.scene.authoredScalarFields,
                                       doc.head.units);
  authorFields_ = doc.scene.authorFields.get();
  version_ = doc.version;
  std::ostringstream os;
  if (vrml97_) {
    os << "#VRML V2.0 utf8\n";
    if (!doc.head.meta.empty())
      vrml97_->diagnostics.metadata();
    for (const auto &unit : doc.head.units)
      if (unit.conversionFactor != 1.0)
        vrml97_->diagnostics.statement("UNIT " + unit.category + " " + unit.name +
                                       " (authored values retained)");
  } else {
    os << "#X3D V" << headerVersion(doc.version) << " utf8\n";
    os << "PROFILE " << doc.profileToken() << "\n";
    for (const auto &c : doc.head.components)
      os << "COMPONENT " << c.name << ":" << c.level << "\n";
    for (const auto &u : doc.head.units)
      os << "UNIT " << u.category << " " << u.name << " "
         << fmtDouble(u.conversionFactor) << "\n";
    for (const auto &m : doc.head.meta)
      os << "META \"" << vrmlEscapeString(m.name) << "\" \""
         << vrmlEscapeString(m.content) << "\"\n";
  }
  os << "\n";

  // Emit PROTO/ExternProto declarations before root nodes.
  for (const auto &e : doc.scene.externProtoDeclarations)
    if (e)
      writeVrmlExternProtoDeclare(os, *e);
  for (const auto &d : doc.scene.protoDeclarations)
    if (d)
      writeVrmlProtoDeclare(os, *d);

  for (const auto &n : doc.scene.rootNodes) {
    if (n && writeNode(os, n, 0))
      os << "\n";
  }
  // Emit programmatic root instances without an authored graph slot.
  for (const auto &inst : doc.scene.protoInstances)
    if (!inst.expanded && !inst.hasPlacementTemplate() && inst.parent.expired())
      writeVrmlProtoInstance(os, inst, 0);
  for (const auto &r : doc.scene.routes)
    writeRoute(os, r, "");
  for (const auto &i : doc.scene.imports) {
    if (vrml97_)
      vrml97_->diagnostics.statement("IMPORT " + i.inlineDEF + "." + i.importedDEF);
    else
      os << "IMPORT " << i.inlineDEF << "." << i.importedDEF << " AS "
         << (i.as.empty() ? i.importedDEF : i.as) << "\n";
  }
  for (const auto &e : doc.scene.exports) {
    if (vrml97_)
      vrml97_->diagnostics.statement("EXPORT " + e.localDEF);
    else
      os << "EXPORT " << e.localDEF << " AS "
         << (e.as.empty() ? e.localDEF : e.as) << "\n";
  }
  return os.str();
}

void VrmlWriter::writeRoute(std::ostringstream &os, const runtime::Route &r,
                            const char *indent) {
  if (vrml97_)
    vrml97_->writeRoute(os, r, indent);
  else
    os << indent << "ROUTE " << r.fromNode << "." << r.fromField << " TO "
       << r.toNode << "." << r.toField << "\n";
}

const char *VrmlWriter::accessName(AccessType access) const {
  return vrml97_ ? vrml97::accessName(access) : accessTypeName(access);
}

std::string VrmlWriter::wireField(std::string_view type,
                                  const std::string &field) const {
  return vrml97_ ? vrml97::mapFieldName(type, field, true) : field;
}

bool VrmlWriter::skipNodeField(const X3DNode &node, const std::string &field) {
  if (!vrml97_)
    return false;
  const auto type = node.nodeTypeName();
  const auto access = vrml97::fieldAccess(vrml97::nodeType(type),
                                        wireField(type, field));
  if (access == AccessType::InitializeOnly || access == AccessType::InputOutput) {
    if (const auto *c = connection(node, field); c && supportsIS(access, c->protoField)) {
      const auto *target = vrml97_->interfaceField(c->protoField);
      return target->access == AccessType::InitializeOnly ||
             target->access == AccessType::InputOutput;
    }
    return false;
  }
  vrml97_->diagnostics.field(type, node.getDEF(), field);
  return true;
}

const runtime::IsConnection *VrmlWriter::connection(
    const X3DNode &node, std::string_view field) const {
  if (bodyIsc_)
    for (const auto &c : *bodyIsc_)
      if (c.node.get() == &node && c.nodeField == field)
        return &c;
  return nullptr;
}

bool VrmlWriter::supportsIS(std::optional<AccessType> access,
                            const std::string &protoField) const {
  const auto *target = vrml97_->interfaceField(protoField);
  return target && access &&
         (*access == AccessType::InputOutput || *access == target->access);
}

std::string VrmlWriter::vrmlBoolCase(X3DFieldType type, const std::string &in) {
  if (type != X3DFieldType::SFBool && type != X3DFieldType::MFBool)
    return in;
  std::string out;
  out.reserve(in.size());
  std::size_t i = 0;
  while (i < in.size()) {
    if (in.compare(i, 4, "true") == 0 &&
        (i + 4 == in.size() || in[i + 4] == ' ')) {
      out += "TRUE";
      i += 4;
    } else if (in.compare(i, 5, "false") == 0 &&
               (i + 5 == in.size() || in[i + 5] == ' ')) {
      out += "FALSE";
      i += 5;
    } else {
      out += in[i++];
    }
  }
  return out;
}

std::string VrmlWriter::vrmlEscapeString(const std::string &in) {
  std::string out;
  out.reserve(in.size());
  for (char c : in) {
    if (c == '\\' || c == '"')
      out += '\\';
    out += c;
  }
  return out;
}

void VrmlWriter::pad(std::ostringstream &os, int depth) {
  for (int i = 0; i < depth; ++i)
    os << "  ";
}

X3DNode *VrmlWriter::defaultFor(const std::string &typeName) {
  auto it = defaults_.find(typeName);
  if (it != defaults_.end())
    return it->second.get();
  auto fresh = X3DNodeFactory::create(typeName);
  X3DNode *raw = fresh.get();
  defaults_[typeName] = std::move(fresh);
  return raw;
}

bool VrmlWriter::writeVrmlProtoInstance(std::ostringstream &os,
                                        const runtime::ProtoInstance &src,
                                        int depth) {
  const auto *interface = vrml97_ ? vrml97_->findPrototype(src.name) : nullptr;
  if (vrml97_ && !interface) {
    vrml97_->diagnostics.node(src.name, src.DEF);
    for (const auto &fv : src.fieldValues)
      for (const auto &child : fv.nodeValue)
        if (child)
          vrml97_->diagnostics.droppedTree(*child);
    return false;
  }
  if (vrml97_ && !src.DEF.empty())
    vrml97_->defs[src.DEF] = {src.name, interface, {}};
  const auto fieldFor = [&](const std::string &name) -> const runtime::ProtoField * {
    if (!interface)
      return src.interfaceField(name);
    for (const auto &field : *interface)
      if (field.name == name && vrml97::supportsDeclaration(field.type))
        return &field;
    return nullptr;
  };
  pad(os, depth);
  if (!src.DEF.empty())
    os << "DEF " << src.DEF << " ";
  os << src.name << " {\n";
  for (const runtime::ProtoFieldValue &fv : src.fieldValues) {
    const auto *pf = fieldFor(fv.name);
    if (interface && (!pf || pf->access == AccessType::InputOnly ||
                      pf->access == AccessType::OutputOnly)) {
      vrml97_->diagnostics.field(src.name, src.DEF, fv.name);
      for (const auto &child : fv.nodeValue)
        if (child)
          vrml97_->diagnostics.droppedTree(*child);
      continue;
    }
    if (!fv.nodeValue.empty()) {
      // Node-valued field.
      pad(os, depth + 1);
      os << fv.name << " ";
      if (interface ? pf->type == X3DFieldType::SFNode : fv.nodeValue.size() == 1) {
        if (!writeNode(os, fv.nodeValue[0], depth + 1) && vrml97_)
          os << "NULL";
        os << "\n";
      } else {
        os << "[\n";
        for (const auto &child : fv.nodeValue) {
          if (!child)
            continue;
          pad(os, depth + 2);
          writeNode(os, child, depth + 2);
          os << "\n";
        }
        pad(os, depth + 1);
        os << "]\n";
      }
    } else if (fv.value.has_value()) {
      if (pf) {
        pad(os, depth + 1);
        os << fv.name;
        writeInterfaceValue(os, pf->type, fv.value);
        os << "\n";
      }
    } else if (pf && (pf->type == X3DFieldType::SFNode ||
                      pf->type == X3DFieldType::MFNode)) {
      pad(os, depth + 1);
      os << fv.name << (pf->type == X3DFieldType::SFNode ? " NULL\n" : " []\n");
    }
  }
  for (const auto &c : src.isConnections) {
    if (interface) {
      const auto *field = fieldFor(c.nodeField);
      if (!field || !supportsIS(field->access, c.protoField)) {
        vrml97_->diagnostics.field(src.name, src.DEF, c.nodeField);
        continue;
      }
    }
    pad(os, depth + 1);
    os << c.nodeField << " IS " << c.protoField << "\n";
  }
  pad(os, depth);
  os << "}";
  if (depth == 0)
    os << "\n";
  return true;
}

void VrmlWriter::writeVrmlNestedFor(std::ostringstream &os,
                                    const std::shared_ptr<X3DNode> &node,
                                    int depth) {
  if (!bodyNested_)
    return;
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
    pad(os, depth);
    os << slot << " [\n";
    for (const auto &ni : *bodyNested_) {
      if (ni.parent.lock().get() != node.get())
        continue;
      const std::string s =
          ni.parentField.empty() ? ni.containerField : ni.parentField;
      if (s != slot)
        continue;
      writeVrmlProtoInstance(os, ni, depth + 1);
      os << "\n";
    }
    pad(os, depth);
    os << "]\n";
  }
}

void VrmlWriter::writeVrmlProtoDeclare(std::ostringstream &out,
                                       const runtime::ProtoDeclaration &d) {
  // VRML97 requires the original primary node. Buffer the declaration until
  // it is known that this node can be represented.
  std::ostringstream converted;
  auto &os = vrml97_ ? converted : out;
  writePrototypeMetadata(os, d.appinfo, d.documentation, vrml97_);
  os << "PROTO " << d.name << " [\n";
  // One local DEF scope spans interface defaults and body nodes.
  VrmlWriter bodyWriter(options_);
  std::optional<vrml97::WriteScope> bodyScope;
  if (vrml97_) {
    bodyScope.emplace(vrml97_->diagnostics, vrml97_);
    bodyScope->interface = &d.interface;
    bodyWriter.vrml97_ = &*bodyScope;
  }
  bodyWriter.version_ = version_;
  bodyWriter.authorFields_ = d.authorFields.get();
  // Raw readers do not snapshot sourceUnits; inherit the document's need to
  // retain authored defaults as well as honoring declaration-local units.
  bodyWriter.unitDefaults_ = unitDefaults_ ? &d.authoredScalarFields
      : authoredUnitDefaults(d.authoredScalarFields, d.sourceUnits);
  bodyWriter.bodyIsc_ = &d.body.isConnections;
  bodyWriter.bodyOrder_ = &d.body;
  bodyWriter.bodyNested_ = &d.body.nestedInstances;
  for (const auto &f : d.interface) {
    writePrototypeMetadata(os, f.appinfo, f.documentation, vrml97_);
    if (vrml97_ && !vrml97::supportsDeclaration(f.type)) {
      vrml97_->diagnostics.field(d.name, {}, f.name);
      continue;
    }
    os << "  " << accessName(f.access) << " " << fieldTypeName(f.type)
       << " " << f.name;
    if (!f.nodeDefault.empty()) {
      if (f.type == X3DFieldType::MFNode) {
        os << " [\n";
      } else {
        os << " ";
      }
      for (const auto &n : f.nodeDefault) {
        std::ostringstream nos;
        if (bodyWriter.writeNode(nos, n, f.type == X3DFieldType::MFNode ? 2 : 1))
          os << nos.str() << "\n";
        else if (vrml97_ && f.type == X3DFieldType::SFNode)
          os << "NULL";
      }
      if (f.type == X3DFieldType::MFNode)
        os << "  ]";
    } else if (f.access == AccessType::InitializeOnly ||
               f.access == AccessType::InputOutput) {
      writeInterfaceValue(os, f.type, f.value);
    }
    os << "\n";
  }
  os << "] {\n";

  // Body uses the interface's local scope; scene_=null prevents redirect.
  // hand the body's IS list to the body writer so writeNode emits
  // `field IS protoField` lines inside the node braces at every depth.
  // thread the nested-instance list so writeNode injects each Case-A
  // instance inside its parent body node's body (in its slot), not after it.
  std::optional<bool> primaryWritten;
  for (const auto &entry : d.body.orderedStatements()) {
    switch (entry.kind) {
    case runtime::ProtoBodyStatement::Kind::Node: {
      std::ostringstream nos;
      const bool written = bodyWriter.writeNode(nos, entry.node, 1);
      if (!primaryWritten)
        primaryWritten = written && !nos.view().starts_with("USE ");
      if (written)
        os << "  " << nos.str() << "\n";
      break;
    }
    case runtime::ProtoBodyStatement::Kind::Instance: {
      const bool written = bodyWriter.writeVrmlProtoInstance(
          os, d.body.nestedInstances[entry.instanceIndex], 1);
      if (!primaryWritten)
        primaryWritten = written;
      if (written)
        os << "\n";
      break;
    }
    case runtime::ProtoBodyStatement::Kind::Proto:
      if (entry.proto) bodyWriter.writeVrmlProtoDeclare(os, *entry.proto);
      break;
    case runtime::ProtoBodyStatement::Kind::ExternProto:
      if (entry.externProto) bodyWriter.writeVrmlExternProtoDeclare(os, *entry.externProto);
      break;
    }
  }
  for (const auto &imp : d.body.imports) {
    if (vrml97_) {
      vrml97_->diagnostics.statement("IMPORT " + imp.inlineDEF + "." + imp.importedDEF);
      continue;
    }
    os << "  IMPORT " << imp.inlineDEF << "." << imp.importedDEF;
    if (!imp.as.empty())
      os << " AS " << imp.as;
    os << "\n";
  }
  for (const auto &r : d.body.routes)
    bodyWriter.writeRoute(os, r, "  ");
  os << "}\n\n";
  if (vrml97_) {
    if (primaryWritten.value_or(false)) {
      vrml97_->prototypes[d.name] = &d.interface;
      out << converted.view();
    } else {
      vrml97_->prototypes[d.name] = nullptr;
      vrml97_->diagnostics.statement("PROTO " + d.name + " (no VRML97 primary node)");
    }
  }
}

void VrmlWriter::writeVrmlExternProtoDeclare(
    std::ostringstream &os, const runtime::ExternProtoDeclaration &d) {
  if (vrml97_)
    vrml97_->prototypes[d.name] = &d.interface;
  writePrototypeMetadata(os, d.appinfo, d.documentation, vrml97_);
  os << "EXTERNPROTO " << d.name << " [\n";
  for (const auto &f : d.interface) {
    writePrototypeMetadata(os, f.appinfo, f.documentation, vrml97_);
    if (vrml97_ && !vrml97::supportsDeclaration(f.type)) {
      vrml97_->diagnostics.field(d.name, {}, f.name);
      continue;
    }
    os << "  " << accessName(f.access) << " " << fieldTypeName(f.type)
       << " " << f.name << "\n";
  }
  os << "] [";
  for (std::size_t i = 0; i < d.url.size(); ++i) {
    if (i)
      os << ", ";
    os << "\"" << (vrml97_ ? vrmlEscapeString(d.url[i]) : d.url[i]) << "\"";
  }
  os << "]\n\n";
}

bool VrmlWriter::writeNode(std::ostringstream &os,
                           const std::shared_ptr<X3DNode> &node, int depth) {
  if (!node)
    return false;
  // Inline round-trip: if this node is the synthetic Group of an expanded
  // <Inline>, re-emit the original Inline node and do not descend into the
  // Group's child content (which the reader will re-fetch on load).
  if (scene_) {
    auto il = scene_->expandedInlines.find(node.get());
    if (il != scene_->expandedInlines.end()) {
      return writeNode(os, il->second, depth);
    }
  }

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
      os << "USE " << def;
      return true;
    }
    auto inst = *source;
    inst.DEF = def;
    if (!def.empty()) seen_.insert(node.get());
    if (writeVrmlProtoInstance(os, inst, depth))
      return true;
    seen_.erase(node.get());
    return false;
  }

  const std::string def = node->getDEF();
  const auto type = node->nodeTypeName();
  if (seen_.count(node.get())) {
    os << "USE " << def;
    return true;
  }
  std::optional<vrml97::ConvertedField> converted;
  if (vrml97_ && vrml97::hasConvertedField(type))
    converted = vrml97::convertField(*node, type);
  if (vrml97_ && (!vrml97::supportsNode(type) ||
                  (converted && !converted->value.has_value()))) {
    vrml97_->diagnostics.droppedTree(*node, true);
    return false;
  }
  const auto outputType = vrml97_ ? vrml97::nodeType(type) : std::string_view(type);
  if (!def.empty()) {
    os << "DEF " << def << " ";
    seen_.insert(node.get());
    if (vrml97_)
      vrml97_->defs[def] = {type, nullptr,
                            type == "Script" && authorFields_
                                ? authorFields_->authorFields(*node)
                                : std::vector<FieldInfo>{}};
  }
  os << outputType << " {\n";

  X3DNode *defaults = defaultFor(type);

  for (const FieldInfo &f : node->fields()) {
    if (!f.isReadable() || (vrml97_ && f.access == AccessType::OutputOnly))
      continue;
    if (f.x3dName == "DEF" || f.x3dName == "USE" || f.x3dName == "IS")
      continue;
    if (f.isNode())
      continue; // node-child fields emitted in authored order below
    if (vrml97_ && type == "Script" && f.x3dName == "sourceCode")
      continue; // written as an inline url
    // Value field.
    std::string text;
    std::string defText;
    std::any value;
    auto valueType = f.type;
    if (f.isEnum()) {
      if (!f.getEnumString)
        continue;
      text = enumTokensForDocVersion(f.getEnumString(*node), version_);
      if (defaults && f.getEnumString)
        defText = enumTokensForDocVersion(f.getEnumString(*defaults), version_);
    } else {
      if (converted && f.x3dName == converted->name) {
        valueType = converted->type;
        value = std::move(converted->value);
      } else {
        value = f.get(*node);
      }
      text = formatValue(valueType, value);
      if (defaults) {
        for (const FieldInfo &df : defaults->fields()) {
          if (df.x3dName == f.x3dName && df.isReadable()) {
            defText = formatValue(df.type, df.get(*defaults));
            break;
          }
        }
      }
    }
    if (vrml97_ && type == "Script" && f.x3dName == "url") {
      auto urls = std::any_cast<MFString>(value);
      const auto *sourceField = runtime::findField(*node, "sourceCode");
      const auto sourceCode = std::any_cast<SFString>(sourceField->get(*node));
      if (!sourceCode.empty() && sourceCode != build::decodeInlineScriptSource(urls)) {
        urls.insert(urls.begin(), "javascript:" + sourceCode);
        value = std::move(urls);
        text = formatValue(f.type, value);
      }
    }
    const auto spelling = wireField(type, f.x3dName);
    if (defaults && text == defText &&
        !(unitDefaults_ && unitDefaults_->contains(node, f.x3dName)) &&
        !(vrml97_ && vrml97::forceValue(outputType, spelling)))
      continue;
    if (skipNodeField(*node, f.x3dName))
      continue;
    if (options_.significantDigits && !f.isEnum())
      text = formatValue(valueType, value, options_);
    // ClassicVRML wraps SFString in quotes; MFString already self-quotes.
    pad(os, depth + 1);
    if (f.type == X3DFieldType::SFString)
      os << spelling << " \"" << vrmlEscapeString(text) << "\"\n";
    else if (f.type == X3DFieldType::MFNode || isMF(f.type))
      os << spelling << " [ " << vrmlBoolCase(f.type, text) << " ]\n";
    else
      os << spelling << " " << vrmlBoolCase(f.type, text) << "\n";
  }

  // A PROTO body can declare a prototype between complete field assignments.
  // Classic's MFNode grammar does not admit declarations inside its brackets.
  const bool hasOrder = bodyOrder_ && (vrml97_ ||
      bodyOrder_->nodeStatements.contains(std::weak_ptr<X3DNode>(node)));
  if (hasOrder) {
    auto entries = runtime::orderedNodeStatements(*bodyOrder_, node);
    // A declaration splitting one field can precede its literal prefix. Only
    // cross ordinary node graphs: moving it across a prototype use/declaration
    // could change lexical lookup (including in descendants or defaults).
    using Kind = runtime::ProtoBodyStatement::Kind;
    const auto isDeclaration = [](const auto &entry) {
      return entry.kind == Kind::Proto || entry.kind == Kind::ExternProto;
    };
    std::unordered_set<const X3DNode *> visited;
    const auto literal = [&](const auto &self, const auto &entry) -> bool {
      if (entry.kind != Kind::Node ||
          std::dynamic_pointer_cast<runtime::ProtoInstanceTemplate>(entry.node) ||
          (entry.node && authorFields_ && authorFields_->hasAuthorFields(*entry.node)))
        return false;
      if (!visited.insert(entry.node.get()).second) return true;
      for (const auto &child : runtime::orderedNodeStatements(*bodyOrder_, entry.node))
        if (!self(self, child)) return false;
      return true;
    };
    for (std::size_t i = 1; i < entries.size(); ++i) {
      if (!isDeclaration(entries[i]) || isDeclaration(entries[i - 1])) continue;
      std::size_t end = i + 1;
      while (end < entries.size() && isDeclaration(entries[end])) ++end;
      const auto &slot = entries[i - 1].field;
      if (end == entries.size() || entries[end].field != slot) continue;
      const auto fields = node->fields();
      if (std::none_of(fields.begin(), fields.end(), [&](const FieldInfo &field) {
            return field.x3dName == slot && field.type == X3DFieldType::MFNode;
          })) continue;
      std::size_t begin = i - 1;
      while (begin > 0 && entries[begin - 1].field == slot) --begin;
      visited.clear();
      bool safe = true;
      for (std::size_t j = begin; j < i && safe; ++j)
        safe = literal(literal, entries[j]);
      if (safe)
        std::rotate(entries.begin() + begin, entries.begin() + i, entries.begin() + end);
      i = end - 1;
    }
    std::unordered_set<std::string> emittedFields;
    for (std::size_t i = 0; i < entries.size();) {
      const auto &entry = entries[i];
      if (entry.kind == runtime::ProtoBodyStatement::Kind::Proto) {
        writeVrmlProtoDeclare(os, *entry.proto);
        ++i;
        continue;
      }
      if (entry.kind == runtime::ProtoBodyStatement::Kind::ExternProto) {
        writeVrmlExternProtoDeclare(os, *entry.externProto);
        ++i;
        continue;
      }
      const std::string &slot = entry.field;
      std::size_t end = i + 1;
      while (end < entries.size() &&
             (entries[end].kind == runtime::ProtoBodyStatement::Kind::Node ||
              entries[end].kind == runtime::ProtoBodyStatement::Kind::Instance) &&
             entries[end].field == slot)
        ++end;
      if (skipNodeField(*node, slot)) {
        for (; i < end; ++i)
          if (entries[i].node)
            vrml97_->diagnostics.droppedTree(*entries[i].node);
        continue;
      }
      if (!emittedFields.insert(slot).second)
        throw std::runtime_error(
            "cannot currently preserve PROTO body child order in Classic "
            "within one node field: " + slot);
      const FieldInfo *field = nullptr;
      for (const auto &f : node->fields())
        if (f.isNode() && f.x3dName == slot) { field = &f; break; }
      if (!field)
        throw std::runtime_error("unknown PROTO body child field: " + slot);
      pad(os, depth + 1);
      os << wireField(type, slot) << " ";
      if (field->type == X3DFieldType::MFNode) os << "[\n";
      for (std::size_t j = i; j < end; ++j) {
        if (field->type == X3DFieldType::MFNode) pad(os, depth + 2);
        bool written;
        if (entries[j].kind == runtime::ProtoBodyStatement::Kind::Node) {
          written = writeNode(os, entries[j].node, depth + 2);
        } else {
          std::ostringstream instanceText;
          written = writeVrmlProtoInstance(instanceText,
              bodyOrder_->nestedInstances[entries[j].instanceIndex], depth + 2);
          if (written)
            os << instanceText.view().substr(static_cast<std::size_t>((depth + 2) * 2));
        }
        if (!written && vrml97_) {
          if (field->type == X3DFieldType::SFNode)
            os << "NULL";
          else if ((type == "Switch" || type == "LOD") && slot == "children")
            os << "Group { }";
        }
        os << "\n";
      }
      if (field->type == X3DFieldType::MFNode) {
        pad(os, depth + 1);
        os << "]\n";
      }
      i = end;
    }
  } else {
    // Combine graph nodes and programmatic placements in one field assignment.
    std::unordered_map<std::string, std::vector<const runtime::ProtoInstance *>> instances;
    if (vrml97_ && scene_) {
      for (const auto &instance : scene_->protoInstances) {
        if (instance.expanded || instance.hasPlacementTemplate() ||
            instance.parent.lock() != node)
          continue;
        const auto slot = runtime::canonicalNodeSlot(
            *node, instance.parentField.empty() ? instance.containerField
                                                : instance.parentField);
        const auto *field = runtime::findField(*node, slot);
        if (field && field->isNode() && field->isReadable())
          instances[slot].push_back(&instance);
        else
          vrml97_->diagnostics.field(type, def, slot);
      }
    }
    for (const FieldInfo *cf : build::orderedChildFields(*node, scene_)) {
      const auto found = instances.find(cf->x3dName);
      writeNodeField(os, node, *cf, depth + 1,
                     found == instances.end() ? nullptr : &found->second);
    }
  }

  // re-emit author (Script) field declarations captured by the reader
  // into the author-field store as `accessType FieldType name [default]` interface lines
  // inside the node body, so a re-parse recovers them (round-trip).
  writeAuthorFields(os, *node, depth + 1);

  // re-emit IS connections bound to this node (at any depth) as
  // `nodeField IS protoField` lines inside the node body, matching what the
  // ClassicVrmlReader parses (`name IS protoField` in parseNodeBody).
  if (bodyIsc_) {
    for (const auto &c : *bodyIsc_) {
      if (c.node.get() != node.get())
        continue;
      const auto field = wireField(type, c.nodeField);
      if (vrml97_) {
        const auto access = vrml97::fieldAccess(outputType, field);
        if (!access && type == "Script" && authorFields_) {
          const auto author = authorFields_->authorFields(*node);
          if (std::any_of(author.begin(), author.end(), [&](const auto &f) {
                return f.x3dName == c.nodeField;
              }))
            continue; // handled by writeAuthorFields
        }
        if ((converted && c.nodeField == converted->name) ||
            !supportsIS(access, c.protoField)) {
          vrml97_->diagnostics.field(type, def, c.nodeField);
          continue;
        }
      }
      pad(os, depth + 1);
      os << field << " IS " << c.protoField << "\n";
    }
  }

  // inject Case-A nested ProtoInstances whose parent is this node,
  // grouped by parentField, as `slot [ <instance> ... ]` blocks inside the
  // node body — mirroring XmlWriter pushing them onto the parent element's
  // children so the ClassicVrmlReader recovers parent == this node (the
  // reader's applyNodeField threads parentShared+slot into parseNode).
  if (!hasOrder) writeVrmlNestedFor(os, node, depth + 1);

  // Scene-level nested ProtoInstances: any un-expanded ProtoInstance in
  // scene.protoInstances whose parent is this node. These are not in the node
  // graph (expansion failed) and not scene-root (parent is live), so without
  // this injection they are lost. Emit per-slot, respecting SFNode vs MFNode:
  // SFNode slots emit a bare `slot TypeName { ... }` (no brackets); MFNode
  // slots emit `slot [ TypeName { ... } ... ]` — the ClassicVrmlReader's
  // applyNodeField skips a `[` prefix for SFNode fields.
  if (scene_ && !vrml97_) {
    // Collect unique slots for instances parented to this node.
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
      // Determine SFNode vs MFNode by looking up the slot in the parent's
      // field table. Default to MFNode (bracket form) if unknown.
      bool isSFNode = false;
      for (const FieldInfo &f : node->fields()) {
        if ((f.containerField == slot || f.x3dName == slot) && f.isNode()) {
          isSFNode = (f.type == X3DFieldType::SFNode);
          break;
        }
      }
      if (isSFNode) {
        // Emit the first (and typically only) instance bare: `slot Inst {...}`
        // writeVrmlProtoInstance emits its own leading pad, so capture to a
        // temp stream and strip the leading whitespace before appending.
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
          std::ostringstream tmp;
          writeVrmlProtoInstance(tmp, inst, depth + 1);
          // Strip the leading spaces written by pad(os, depth+1).
          std::string body = tmp.str();
          std::size_t firstNonSpace = body.find_first_not_of(' ');
          if (firstNonSpace == std::string::npos)
            firstNonSpace = 0;
          pad(os, depth + 1);
          os << slot << " " << body.substr(firstNonSpace) << "\n";
          break; // SFNode: only one child
        }
      } else {
        pad(os, depth + 1);
        os << slot << " [\n";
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
          writeVrmlProtoInstance(os, inst, depth + 2);
          os << "\n";
        }
        pad(os, depth + 1);
        os << "]\n";
      }
    }
  }

  pad(os, depth);
  os << "}";
  if (depth == 0)
    os << "\n";
  return true;
}

void VrmlWriter::writeAuthorFields(std::ostringstream &os, const X3DNode &node,
                                   int depth) {
  if (!authorFields_ || !authorFields_->hasAuthorFields(node))
    return;
  for (const FieldInfo &f : authorFields_->authorFields(node)) {
    if (vrml97_ && (node.nodeTypeName() != "Script" ||
                    f.access == AccessType::InputOutput ||
                    !vrml97::supportsDeclaration(f.type))) {
      vrml97_->diagnostics.field(node.nodeTypeName(), node.getDEF(), f.x3dName);
      continue;
    }
    pad(os, depth);
    os << accessName(f.access) << " " << fieldTypeName(f.type) << " "
       << f.x3dName;
    if (vrml97_) {
      if (const auto *c = connection(node, f.x3dName)) {
        if (supportsIS(f.access, c->protoField)) {
          os << " IS " << c->protoField << "\n";
          continue;
        }
        vrml97_->diagnostics.field(node.nodeTypeName(), node.getDEF(), f.x3dName);
      }
    }
    const bool valued = f.access == AccessType::InitializeOnly ||
                        f.access == AccessType::InputOutput;
    if (valued && f.isNode()) {
      std::any value = f.get ? f.get(node) : std::any{};
      if (f.type == X3DFieldType::SFNode) {
        os << " ";
        auto *child = std::any_cast<SFNode>(&value);
        if (!child || !writeNode(os, *child, depth))
          os << "NULL";
      } else {
        os << " [\n";
        if (auto *children = std::any_cast<MFNode>(&value))
          for (const auto &child : *children) {
            if (!child) continue;
            pad(os, depth + 1);
            writeNode(os, child, depth + 1);
            os << "\n";
          }
        pad(os, depth);
        os << "]";
      }
    } else if (valued)
      writeInterfaceValue(os, f.type, f.get ? f.get(node) : std::any{});
    os << "\n";
  }
}

void VrmlWriter::writeNodeField(std::ostringstream &os,
                                const std::shared_ptr<X3DNode> &node,
                                const FieldInfo &f, int depth,
                                const std::vector<const runtime::ProtoInstance *> *instances) {
  std::any v = f.get(*node);
  const std::string name = vrml97_ ? wireField(node->nodeTypeName(), f.x3dName)
                                    : f.containerField;
  if (f.type == X3DFieldType::SFNode) {
    auto child = std::any_cast<std::shared_ptr<X3DNode>>(v);
    if (!child && !instances)
      return;
    if (skipNodeField(*node, f.x3dName)) {
      if (child)
        vrml97_->diagnostics.droppedTree(*child);
      return;
    }
    pad(os, depth);
    os << name << " ";
    bool written;
    if (child) {
      written = writeNode(os, child, depth);
    } else {
      written = writeVrmlProtoInstance(os, *instances->front(), depth);
    }
    if (!written)
      os << "NULL";
    os << "\n";
  } else {
    auto vec = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(v);
    bool any = false;
    for (const auto &c : vec)
      if (c) {
        any = true;
        break;
      }
    if (!any && !instances)
      return;
    if (skipNodeField(*node, f.x3dName)) {
      for (const auto &child : vec)
        if (child)
          vrml97_->diagnostics.droppedTree(*child);
      return;
    }
    pad(os, depth);
    os << name << " [\n";
    for (const auto &c : vec) {
      if (!c)
        continue;
      pad(os, depth + 1);
      if (!writeNode(os, c, depth + 1) &&
          (name == "choice" || name == "level"))
        os << "Group { }";
      os << "\n";
    }
    if (instances) {
      for (const auto *instance : *instances) {
        if (!writeVrmlProtoInstance(os, *instance, depth + 1) &&
            (name == "choice" || name == "level")) {
          pad(os, depth + 1);
          os << "Group { }";
        }
        os << "\n";
      }
    }
    pad(os, depth);
    os << "]\n";
  }
}

} // namespace x3d::codec
