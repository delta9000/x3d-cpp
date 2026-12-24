#include "UnitSerialization.hpp"
#include "HAnimMotionFieldPresence.hpp"
#include "BodyStatementOrder.hpp"
#include "VrmlWriter.hpp"
#include "Vrml97WriteScope.hpp"
#include "JsonString.hpp"
#include "OpaqueValue.hpp"
#include "VrmlTokenizer.hpp"
#include "X3DProtoFieldOrder.hpp"

#include "DynamicField.hpp"
#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "InlineSource.hpp"
#include "ProtoNameMaps.hpp"
#include "UrlLists.hpp"
#include "VersionHeader.hpp"
#include "X3DRuntime.hpp"
#include "parse/NodeBuilder.hpp"
#include "parse/Vrml97Dialect.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <optional>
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

// META holds a name and a content only: the other attributes of <meta> go in a
// comment before it, which ClassicVrmlReader reads back.
void writeMetaAttributes(std::ostringstream &os, const runtime::Meta &meta) {
  const std::pair<const char *, const std::string *> attributes[] = {
      {"dir", &meta.dir}, {"http-equiv", &meta.httpEquiv}, {"lang", &meta.lang},
      {"scheme", &meta.scheme}};
  const char *before = "{";
  for (const auto &[name, value] : attributes) {
    if (value->empty()) continue;
    if (*before == '{') os << VrmlTokenizer::metaAttributesPrefix;
    os << before << json::quote(name) << ": " << json::quote(*value);
    before = ", ";
  }
  if (*before != '{') os << "}\n";
}

// The optional note of an IMPORT or EXPORT statement (X3D 4.1).
std::string descriptionClause(const std::string &description) {
  return description.empty() ? std::string{} : " DESCRIPTION " + json::quote(description);
}

void requireVrml97Literal(X3DFieldType type, std::string_view text) {
  // Nonfinite numbers have no literal in the VRML97 grammar. The numeric
  // formatter spells them "inf" or "nan", including within tuples and lists.
  if (type != X3DFieldType::SFString && type != X3DFieldType::MFString &&
      type != X3DFieldType::SFEnum && type != X3DFieldType::MFEnum &&
      (text.find("inf") != std::string_view::npos || text.find("nan") != std::string_view::npos))
    throw std::runtime_error("nonfinite VRML97 " + std::string(fieldTypeName(type)) + " value");
}

// ISO/IEC 19776-2 IdFirstChar / IdRestChars, minus the reserved keywords.
bool classicIdentifier(std::string_view name) {
  static constexpr std::string_view kKeywords[] = {
      "AS",          "COMPONENT", "DEF",        "EXPORT",         "EXTERNPROTO", "FALSE",
      "IMPORT",      "IS",        "META",       "NULL",           "PROFILE",     "PROTO",
      "ROUTE",       "TO",        "TRUE",       "UNIT",           "USE",         "inputOnly",
      "outputOnly",  "inputOutput", "initializeOnly", "eventIn",  "eventOut",    "exposedField",
      "field"};
  if (name.empty() || name.find_first_of("0123456789+-") == 0 ||
      name.find_first_of("\"'#,.:[]\\{}") != std::string_view::npos ||
      std::any_of(name.begin(), name.end(),
                  [](unsigned char c) { return c <= 0x20 || c == 0x7f; }))
    return false;
  return std::find(std::begin(kKeywords), std::end(kKeywords), name) == std::end(kKeywords);
}

// Script source as an inline url entry (ISO/IEC 19777-1 §4.2). Source that
// already names its scheme, as CDATA usually does, keeps it.
std::string inlineScriptUrl(const std::string &source, const char *scheme) {
  const auto begin = source.find_first_not_of(" \t\r\n");
  if (begin != std::string::npos)
    if (std::string text = source.substr(begin); !build::inlineScriptBody({text}).empty())
      return text;
  return scheme + source;
}

// Shader source as a data URL. URL parsers drop line breaks and tabs, end the
// URL at '#' and trim trailing spaces, so those are percent-encoded.
std::string inlineShaderUrl(const std::string &source) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string url = "data:text/plain,";
  for (const char c : source) {
    const auto byte = static_cast<unsigned char>(c);
    if (byte <= 0x20 || byte == 0x7f || c == '%' || c == '#') {
      url += '%';
      url += kHex[byte >> 4];
      url += kHex[byte & 15];
    } else {
      url += c;
    }
  }
  return url;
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
  if (vrml97_) {
    if (type == X3DFieldType::SFEnum) type = X3DFieldType::SFString;
    if (type == X3DFieldType::MFEnum) type = X3DFieldType::MFString;
  }
  std::string val = value.has_value() ? formatValue(type, value, options_)
                                      : defaultVrmlValue(type);
  if (vrml97_)
    requireVrml97Literal(type, val);
  if (type == X3DFieldType::SFString)
    os << " \"" << vrmlEscapeString(val) << "\"";
  else if (type == X3DFieldType::SFEnum)
    os << " " << (value.has_value() ? val : "\"\"");
  else if (type == X3DFieldType::MFNode || isMF(type))
    os << " [ " << vrmlBoolCase(type, std::move(val)) << " ]";
  else
    os << " " << vrmlBoolCase(type, std::move(val));
}

const std::string &VrmlWriter::id(const std::string &name) const {
  if (vrml97_)
    vrml97::requireIdentifier(name);
  else if (!classicIdentifier(name))
    throw std::runtime_error("invalid ClassicVRML identifier: \"" + name + "\"");
  return name;
}

std::string VrmlWriter::writeNode(const std::shared_ptr<X3DNode> &node,
                                  const runtime::DynamicFieldStore *authorFields,
                                  LiveInstances instances) {
  VrmlWriter writer(options_);
  writer.instances_ = std::move(instances);
  writer.authorFields_ = authorFields;
  std::ostringstream os;
  writer.writeNode(os, node, 0);
  return os.str();
}

std::string VrmlWriter::writeDocument(const runtime::X3DDocument &doc) {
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
    os << "PROFILE " << id(doc.profileToken()) << "\n";
    for (const auto &c : doc.head.components)
      os << "COMPONENT " << id(c.name) << ":" << c.level << "\n";
    for (const auto &u : doc.head.units)
      os << "UNIT " << id(u.category) << " " << id(u.name) << " "
         << fmtDouble(u.conversionFactor) << "\n";
    for (const auto &m : doc.head.meta) {
      writeMetaAttributes(os, m);
      os << "META \"" << vrmlEscapeString(m.name) << "\" \""
         << vrmlEscapeString(m.content) << "\"\n";
    }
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
      os << "IMPORT " << id(i.inlineDEF) << "." << id(i.importedDEF) << " AS "
         << id(i.as.empty() ? i.importedDEF : i.as) << descriptionClause(i.description) << "\n";
  }
  for (const auto &e : doc.scene.exports) {
    if (vrml97_)
      vrml97_->diagnostics.statement("EXPORT " + e.localDEF);
    else
      os << "EXPORT " << id(e.localDEF) << " AS "
         << id(e.as.empty() ? e.localDEF : e.as) << descriptionClause(e.description) << "\n";
  }
  return std::move(os).str();
}

void VrmlWriter::writeRoute(std::ostringstream &os, const runtime::Route &r,
                            const char *indent) {
  if (vrml97_)
    vrml97_->writeRoute(os, r, indent);
  else
    os << indent << "ROUTE " << id(r.fromNode) << "." << id(r.fromField) << " TO "
       << id(r.toNode) << "." << id(r.toField) << "\n";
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
    if (const auto *c = connection(node, field)) {
      const auto *target = vrml97_->isTarget(vrml97::builtinMember(node, field), c->protoField);
      return target && (target->access == AccessType::InitializeOnly ||
                        target->access == AccessType::InputOutput);
    }
    return false;
  }
  if (field == "metadata")
    vrml97_->diagnostics.metadata();
  else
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

std::string VrmlWriter::vrmlBoolCase(X3DFieldType type, std::string in) {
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
  constexpr std::string_view spaces =
      "                                                                ";
  auto count = static_cast<std::size_t>(depth) * 2;
  while (count > spaces.size()) {
    os << spaces;
    count -= spaces.size();
  }
  os << spaces.substr(0, count);
}

X3DNode *VrmlWriter::defaultFor(const std::string &typeName) {
  auto it = defaults_.find(typeName);
  if (it != defaults_.end())
    return it->second.get();
  auto fresh = X3DNodeFactory::create(typeName);
  if (vrml97_ && fresh)
    vrml97::applyDefaults(*fresh);
  X3DNode *raw = fresh.get();
  defaults_[typeName] = std::move(fresh);
  return raw;
}

bool VrmlWriter::writeVrmlProtoInstance(std::ostringstream &os,
                                        const runtime::ProtoInstance &src,
                                        int depth) {
  const std::string name = instanceName(aliases_.get(), src);
  const auto *interface = vrml97_ ? vrml97_->findPrototype(name) : nullptr;
  if (vrml97_ && !interface) {
    vrml97_->diagnostics.node(name, src.DEF);
    for (const auto &fv : src.fieldValues)
      for (const auto &child : fv.nodeValue)
        if (child)
          vrml97_->diagnostics.droppedTree(*child);
    return false;
  }
  if (vrml97_ && !src.DEF.empty()) {
    vrml97_->defs[src.DEF] = {nullptr, interface, {}};
  }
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
    os << "DEF " << id(src.DEF) << " ";
  os << id(name) << " {\n";
  for (const runtime::ProtoFieldValue &fv : src.fieldValues) {
    const auto *pf = fieldFor(fv.name);
    if (interface && (!pf || pf->access == AccessType::InputOnly ||
                      pf->access == AccessType::OutputOnly)) {
      vrml97_->diagnostics.field(name, src.DEF, fv.name);
      for (const auto &child : fv.nodeValue)
        if (child)
          vrml97_->diagnostics.droppedTree(*child);
      continue;
    }
    if (interface && std::any_of(src.isConnections.begin(), src.isConnections.end(),
                                 [&](const auto &binding) {
      if (binding.nodeField != fv.name) return false;
      const auto *target = vrml97_->isTarget(vrml97::protoMember(*interface, fv.name),
                                             binding.protoField);
      return target && (target->access == AccessType::InitializeOnly ||
                        target->access == AccessType::InputOutput);
    }))
      continue;
    if (!fv.nodeValue.empty()) {
      if (interface && pf->type != X3DFieldType::MFNode &&
          (pf->type != X3DFieldType::SFNode || fv.nodeValue.size() != 1))
        throw std::runtime_error("invalid node value for prototype field: " + fv.name);
      pad(os, depth + 1);
      os << id(fv.name) << " ";
      if (interface ? pf->type == X3DFieldType::SFNode : fv.nodeValue.size() == 1) {
        if (!writeNode(os, fv.nodeValue[0], depth + 1) && vrml97_)
          os << "NULL";
        os << "\n";
      } else {
        os << "[\n";
        for (const auto &child : fv.nodeValue) {
          pad(os, depth + 2);
          if (!writeNode(os, child, depth + 2) && vrml97_)
            os << "Group { }";
          os << "\n";
        }
        pad(os, depth + 1);
        os << "]\n";
      }
    } else if (pf && (pf->type == X3DFieldType::SFNode || pf->type == X3DFieldType::MFNode)) {
      pad(os, depth + 1);
      os << id(fv.name) << (pf->type == X3DFieldType::SFNode ? " NULL\n" : " []\n");
    } else if (pf && fv.value.has_value()) {
      pad(os, depth + 1);
      os << id(fv.name);
      writeInterfaceValue(os, pf->type, mappedUrls(
          options_, pf->type, typedFieldValue(pf->type, fv.value),
          [&] { return urlUse(src, fv.name); }));
      os << "\n";
    } else if (const auto *text = std::any_cast<std::string>(&fv.value)) {
      // Undeclared: the authored text, in the shape an unknown node's has.
      pad(os, depth + 1);
      os << id(fv.name) << " " << opaque::toClassic(opaque::fromWire(*text)) << "\n";
    }
  }
  for (const auto &c : src.isConnections) {
    if (interface) {
      if (!vrml97_->isTarget(vrml97::protoMember(*interface, c.nodeField), c.protoField)) {
        vrml97_->diagnostics.field(src.name, src.DEF, c.nodeField);
        continue;
      }
    }
    pad(os, depth + 1);
    os << id(c.nodeField) << " IS " << id(c.protoField) << "\n";
  }
  pad(os, depth);
  os << "}";
  if (depth == 0)
    os << "\n";
  return true;
}

void VrmlWriter::writeVrmlProtoDeclare(std::ostringstream &out,
                                       const runtime::ProtoDeclaration &d) {
  // VRML97 requires the original primary node. Buffer the declaration until
  // it is known that this node can be represented.
  std::ostringstream converted;
  auto &os = vrml97_ ? converted : out;
  writePrototypeMetadata(os, d.appinfo, d.documentation, vrml97_);
  const std::string name = declarationName(aliases_.get(), &d, d.name);
  os << "PROTO " << id(name) << " [\n";
  // One local DEF scope spans interface defaults and body nodes.
  VrmlWriter bodyWriter(options_);
  bodyWriter.aliases_ = aliases_;
  std::optional<vrml97::WriteScope> bodyScope;
  if (vrml97_) {
    bodyScope.emplace(vrml97_->diagnostics, vrml97_);
    bodyScope->interface = &d.interface;
    bodyWriter.vrml97_ = &*bodyScope;
  }
  bodyWriter.version_ = version_;
  bodyWriter.authorFields_ = d.authorFields.get();
  bodyWriter.opaque_ = &d.opaqueChildren;
  // Raw readers do not snapshot sourceUnits; inherit the document's need to
  // retain authored defaults as well as honoring declaration-local units.
  bodyWriter.unitDefaults_ = unitDefaults_ ? &d.authoredScalarFields
      : authoredUnitDefaults(d.authoredScalarFields, d.sourceUnits);
  bodyWriter.bodyIsc_ = &d.body.isConnections;
  bodyWriter.bodyOrder_ = &d.body;
  for (const auto &f : d.interface) {
    writePrototypeMetadata(os, f.appinfo, f.documentation, vrml97_);
    if (vrml97_ && !vrml97::supportsDeclaration(f.type)) {
      vrml97_->diagnostics.field(d.name, {}, f.name);
      continue;
    }
    os << "  " << accessName(f.access) << " " << fieldTypeName(f.type)
       << " " << id(f.name);
    if (vrml97_ && (f.access == AccessType::InputOnly || f.access == AccessType::OutputOnly)) {
      os << "\n";
      continue;
    }
    if (!f.nodeDefault.empty()) {
      if (vrml97_ && (f.type != X3DFieldType::MFNode &&
                      (f.type != X3DFieldType::SFNode || f.nodeDefault.size() != 1)))
        throw std::runtime_error("invalid node default for PROTO field: " + f.name);
      if (f.type == X3DFieldType::MFNode) {
        os << " [\n";
      } else {
        os << " ";
      }
      for (const auto &n : f.nodeDefault) {
        std::ostringstream nos;
        if (bodyWriter.writeNode(nos, n, f.type == X3DFieldType::MFNode ? 2 : 1))
          os << nos.str() << "\n";
        else if (vrml97_)
          os << (f.type == X3DFieldType::SFNode ? "NULL" : "    Group { }\n");
      }
      if (f.type == X3DFieldType::MFNode)
        os << "  ]";
    } else if (f.access == AccessType::InitializeOnly ||
               f.access == AccessType::InputOutput) {
      writeInterfaceValue(os, f.type, mappedUrls(options_, f.type, f.value, [&] {
        return urlUse(d, f.name);
      }));
    }
    os << "\n";
  }
  os << "] {\n";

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
    os << "  IMPORT " << id(imp.inlineDEF) << "." << id(imp.importedDEF);
    if (!imp.as.empty())
      os << " AS " << id(imp.as);
    os << descriptionClause(imp.description) << "\n";
  }
  for (const auto &r : d.body.routes)
    bodyWriter.writeRoute(os, r, "  ");
  os << "}\n\n";
  if (vrml97_) {
    if (primaryWritten.value_or(false)) {
      vrml97_->prototypes[name] = &d.interface;
      out << converted.view();
    } else {
      vrml97_->prototypes[name] = nullptr;
      vrml97_->diagnostics.statement("PROTO " + name + " (no VRML97 primary node)");
    }
  }
}

void VrmlWriter::writeVrmlExternProtoDeclare(
    std::ostringstream &os, const runtime::ExternProtoDeclaration &d) {
  const std::string name = declarationName(aliases_.get(), &d, d.name);
  if (vrml97_)
    vrml97_->prototypes[id(name)] = &d.interface;
  writePrototypeMetadata(os, d.appinfo, d.documentation, vrml97_);
  os << "EXTERNPROTO " << id(name) << " [\n";
  for (const auto &f : d.interface) {
    writePrototypeMetadata(os, f.appinfo, f.documentation, vrml97_);
    if (vrml97_ && !vrml97::supportsDeclaration(f.type)) {
      vrml97_->diagnostics.field(d.name, {}, f.name);
      continue;
    }
    os << "  " << accessName(f.access) << " " << fieldTypeName(f.type)
       << " " << id(f.name) << "\n";
  }
  os << "] [";
  const auto urls = mappedUrls(options_, d.url);
  for (std::size_t i = 0; i < urls.size(); ++i) {
    if (i)
      os << ", ";
    os << "\"" << vrmlEscapeString(urls[i]) << "\"";
  }
  os << "]\n\n";
}

bool VrmlWriter::writeNode(std::ostringstream &os,
                           const std::shared_ptr<X3DNode> &node, int depth) {
  if (!node)
    return false;
  // A USE may share a completed node, but it cannot refer to an ancestor.
  struct Visit {
    vrml97::WriteScope *scope;
    const X3DNode *node;
    ~Visit() { if (scope) scope->openNodes.erase(node); }
  };
  if (vrml97_ && !vrml97_->openNodes.insert(node.get()).second)
    throw std::runtime_error("cyclic VRML97 node graph at " + node->nodeTypeName());
  const Visit visit{vrml97_, node.get()};
  const WriteNodeGuard guard(writeState_, *node, seen_);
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
  const auto live = !source && instances_ ? instances_(*node) : nullptr;
  if (live) source = live.get();
  auto wrapper = std::dynamic_pointer_cast<runtime::ProtoInstanceTemplate>(node);
  const auto *placed = scene_ && !source && wrapper
                           ? scene_->instanceAtPlacement(node.get()) : nullptr;
  if (!source) source = placed;
  if (!source && wrapper) source = &wrapper->instance;
  if (source) {
    const std::string def = placed ? placed->DEF : node->getDEF();
    if (seen_.count(node.get())) {
      os << "USE " << id(def);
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
    os << "USE " << id(def);
    return true;
  }
  if (const auto *unknown = dynamic_cast<const runtime::UnknownNode *>(node.get());
      unknown && !vrml97_) {
    writeUnknownNode(os, node, *unknown, depth);
    return true;
  }
  if (vrml97_ && opaque_) {
    if (const auto it = opaque_->find(node.get()); it != opaque_->end())
      for (const auto &child : it->second)
        if (child) vrml97_->diagnostics.droppedTree(*child);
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
    os << "DEF " << id(def) << " ";
    seen_.insert(node.get());
    if (vrml97_)
      vrml97_->defs[def] = {node, nullptr,
                            type == "Script" && authorFields_
                                ? authorFields_->authorFields(*node)
                                : std::vector<FieldInfo>{}};
  }
  os << outputType << " {\n";

  X3DNode *defaults = defaultFor(type);
  const auto &fields = node->fields();
  const auto *defaultFields = defaults ? &defaults->fields() : nullptr;

  for (const FieldInfo &f : fields) {
    // outputOnly fields are runtime state (isBound, isActive): never authored.
    if (!f.isReadable() || f.access == AccessType::OutputOnly)
      continue;
    if (f.x3dName == "DEF" || f.x3dName == "USE" || f.x3dName == "IS")
      continue;
    if (f.isNode())
      continue; // node-child fields emitted in authored order below
    const std::string *source = inlineSource(*node);
    if (source && f.x3dName == "sourceCode")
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
      if (defaults)
        defText = enumTokensForDocVersion(f.getEnumString(*defaults), version_);
    } else {
      if (converted && f.x3dName == converted->name) {
        valueType = converted->type;
        value = std::move(converted->value);
      } else {
        value = f.get(*node);
      }
      text = formatValue(valueType, value);
      if (defaultFields == &fields) {
        defText = formatValue(f.type, f.get(*defaults));
      } else if (defaultFields) {
        for (const FieldInfo &df : *defaultFields) {
          if (df.x3dName == f.x3dName && df.isReadable()) {
            defText = formatValue(df.type, df.get(*defaults));
            break;
          }
        }
      }
    }
    if (source && !source->empty() && f.x3dName == "url") {
      auto urls = std::any_cast<MFString>(value);
      if (type != "Script" || *source != build::inlineScriptBody(urls)) {
        urls.insert(urls.begin(), type == "Script"
                                      ? inlineScriptUrl(*source, vrml97_ ? "javascript:" : "ecmascript:")
                                      : inlineShaderUrl(*source));
        value = std::move(urls);
        text = formatValue(f.type, value);
      }
    }
    const auto spelling = wireField(type, f.x3dName);
    if (const auto explicitField = runtime::hanim::explicitMotionField(*node, f.x3dName);
        explicitField ? !*explicitField : defaults && text == defText &&
            (vrml97_ || !defaultVariesByVersion(*node, f.x3dName)) &&
            !(unitDefaults_ && unitDefaults_->contains(node, f.x3dName)))
      continue;
    if (skipNodeField(*node, f.x3dName))
      continue;
    if (auto authored = authoringValue(scene_, units_, *node, f)) {
      value = std::move(*authored);
      text = formatValue(valueType, value);
    }
    if (usesUrls(options_) && !f.isEnum() && isUrlListField(f.x3dName)) {
      value = mappedUrls(options_, valueType, std::move(value), [&] { return urlUse(type, f.x3dName); });
      text = formatValue(valueType, value);
    }
    if (options_.significantDigits && !f.isEnum())
      text = formatValue(valueType, value, options_);
    if (vrml97_) requireVrml97Literal(valueType, text);
    // ClassicVRML wraps SFString in quotes; MFString already self-quotes.
    pad(os, depth + 1);
    if (vrml97_ && f.type == X3DFieldType::MFEnum)
      os << spelling << " [ " << fmtMFString(tokenize(text)) << " ]\n";
    else if (f.type == X3DFieldType::SFString || (vrml97_ && f.type == X3DFieldType::SFEnum))
      os << spelling << " \"" << vrmlEscapeString(text) << "\"\n";
    else if (f.type == X3DFieldType::MFNode || isMF(f.type))
      os << spelling << " [ " << vrmlBoolCase(f.type, std::move(text)) << " ]\n";
    else
      os << spelling << " " << vrmlBoolCase(f.type, std::move(text)) << "\n";
  }

  // A PROTO body can declare a prototype between complete field assignments.
  // Classic's MFNode grammar does not admit declarations inside its brackets.
  if (bodyOrder_) {
    const bool positional = vrml97_ && (type == "Switch" || type == "LOD");
    // Classic assigns a field once and admits no declaration inside a list.
    const auto entries = groupStatementsByField(
        *bodyOrder_, runtime::orderedNodeStatements(*bodyOrder_, node, positional),
        DeclarationPlacement::BeforeField, *aliases_);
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
      const FieldInfo *field = nullptr;
      for (const auto &f : node->fields())
        if (f.isNode() && f.x3dName == slot) { field = &f; break; }
      if (!field)
        throw std::runtime_error("unknown PROTO body child field: " + slot);
      if (field->type == X3DFieldType::SFNode && end != i + 1)
        throw std::runtime_error("multiple nodes in SFNode field: " + slot);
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
          else if (positional && slot == "children")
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
    if (scene_) {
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
        else if (vrml97_)
          vrml97_->diagnostics.field(type, def, slot);
        else
          throw std::runtime_error("unknown prototype placement field: " + slot);
      }
    }
    for (const FieldInfo *cf : build::orderedChildFields(*node, scene_)) {
      const auto found = instances.find(cf->x3dName);
      writeNodeField(os, node, *cf, depth + 1,
                     found == instances.end() ? nullptr : &found->second);
    }
  }

  if (!vrml97_)
    writeOpaqueChildren(os, *node, depth + 1);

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
        const auto member = vrml97::builtinMember(*node, c.nodeField);
        if (!member && type == "Script" && authorFields_) {
          const auto author = authorFields_->authorFields(*node);
          if (std::any_of(author.begin(), author.end(), [&](const auto &f) {
                return f.x3dName == c.nodeField;
              }))
            continue; // handled by writeAuthorFields
        }
        if (!vrml97_->isTarget(member, c.protoField)) {
          if (c.nodeField == "metadata")
            vrml97_->diagnostics.metadata();
          else
            vrml97_->diagnostics.field(type, def, c.nodeField);
          continue;
        }
      }
      pad(os, depth + 1);
      os << id(field) << " IS " << id(c.protoField) << "\n";
    }
  }

  pad(os, depth);
  os << "}";
  if (depth == 0)
    os << "\n";
  return true;
}

void VrmlWriter::writeUnknownNode(std::ostringstream &os,
                                  const std::shared_ptr<X3DNode> &node,
                                  const runtime::UnknownNode &unknown, int depth) {
  const std::string def = node->getDEF();
  if (!def.empty()) {
    os << "DEF " << id(def) << " ";
    seen_.insert(node.get());
  }
  os << id(unknown.typeName) << " {\n";
  for (const auto &[name, wire] : unknown.attributes) {
    pad(os, depth + 1);
    os << id(name) << " " << opaque::toClassic(opaque::fromWire(wire)) << "\n";
  }
  if (!unknown.text.empty()) {
    pad(os, depth + 1);
    os << "sourceCode \"" << vrmlEscapeString(unknown.text) << "\"\n";
  }
  std::vector<std::pair<std::string, std::vector<std::shared_ptr<X3DNode>>>> groups;
  for (const auto &child : unknown.children) {
    if (!child.node) continue;
    const std::string slot = child.containerField.empty()
                                 ? child.node->defaultContainerField()
                                 : child.containerField;
    auto group = std::find_if(groups.begin(), groups.end(),
                              [&](const auto &g) { return g.first == slot; });
    if (group == groups.end()) group = groups.insert(groups.end(), {slot, {}});
    group->second.push_back(child.node);
  }
  for (const auto &[slot, nodes] : groups) {
    pad(os, depth + 1);
    os << id(slot) << " ";
    if (nodes.size() == 1) {
      writeNode(os, nodes.front(), depth + 1);
    } else {
      os << "[\n";
      for (const auto &child : nodes) {
        pad(os, depth + 2);
        writeNode(os, child, depth + 2);
        os << "\n";
      }
      pad(os, depth + 1);
      os << "]";
    }
    os << "\n";
  }
  writeAuthorFields(os, *node, depth + 1);
  if (bodyIsc_)
    for (const auto &c : *bodyIsc_)
      if (c.node.get() == node.get()) {
        pad(os, depth + 1);
        os << id(c.nodeField) << " IS " << id(c.protoField) << "\n";
      }
  pad(os, depth);
  os << "}";
  if (depth == 0)
    os << "\n";
}

void VrmlWriter::writeOpaqueChildren(std::ostringstream &os, const X3DNode &node, int depth) {
  if (!opaque_) return;
  const auto found = opaque_->find(&node);
  if (found == opaque_->end()) return;
  for (const auto &child : found->second) {
    if (!child) continue;
    pad(os, depth);
    os << id(child->defaultContainerField()) << " ";
    writeNode(os, child, depth);
    os << "\n";
  }
}

bool VrmlWriter::writeAuthorNode(std::ostringstream &os,
                                 const std::shared_ptr<X3DNode> &node, int depth) {
  // An author field may refer to the Script itself or to a node around it.
  if (vrml97_ && node && vrml97_->openNodes.contains(node.get()) &&
      seen_.contains(node.get())) {
    os << "USE " << id(node->getDEF());
    return true;
  }
  return writeNode(os, node, depth);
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
       << id(f.x3dName);
    if (vrml97_) {
      if (const auto *c = connection(node, f.x3dName)) {
        if (vrml97_->isTarget(vrml97::Member{f.x3dName, f.type, f.access}, c->protoField)) {
          os << " IS " << id(c->protoField) << "\n";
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
        if (!child || !writeAuthorNode(os, *child, depth))
          os << "NULL";
      } else {
        os << " [\n";
        if (auto *children = std::any_cast<MFNode>(&value))
          for (const auto &child : *children) {
            if (!child) continue;
            pad(os, depth + 1);
            writeAuthorNode(os, child, depth + 1);
            os << "\n";
          }
        pad(os, depth);
        os << "]";
      }
    } else if (valued)
      writeInterfaceValue(os, f.type, mappedUrls(options_, f.type, f.get ? f.get(node) : std::any{}, [&] {
        return urlUse("", f.x3dName);
      }));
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
    if (instances && (child || instances->size() > 1))
      throw std::runtime_error("multiple nodes in SFNode field: " + f.x3dName);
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
    if (vec.empty() && !instances)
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
      pad(os, depth + 1);
      if (!writeNode(os, c, depth + 1) &&
          vrml97_ && (name == "choice" || name == "level"))
        os << "Group { }";
      os << "\n";
    }
    if (instances) {
      for (const auto *instance : *instances) {
        if (!writeVrmlProtoInstance(os, *instance, depth + 1) &&
            vrml97_ && (name == "choice" || name == "level")) {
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
