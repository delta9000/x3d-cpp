#include "NodeBuilder.hpp"
#include "../ResourceBudget.hpp"

#include "FieldValueIO.hpp"
#include "Utf8.hpp"
#include "OpenNodeScope.hpp"
#include "ProtoNameMaps.hpp"
#include "VrmlTokenizer.hpp"
#include "X3DRuntime.hpp"
#include "X3DVersionFit.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <cstdlib>
#include <limits>
#include <typeinfo>
#include <utility>

namespace x3d::codec::build {

AuthoredNames::LocalScope::LocalScope(AuthoredNames &owner)
    : owner_(owner), parent_(std::exchange(owner.names_, {})), uses_(owner.forward_) {}

AuthoredNames::LocalScope::~LocalScope() {
  owner_.names_ = std::move(parent_);
}

void AuthoredNames::recordPrototype(const std::string &name, const char *nodeType,
                                    std::vector<runtime::ProtoWarning> &warnings) {
  if (name.empty() || names_.prototypes.insert(name).second) return;
  warnings.push_back({runtime::ProtoWarning::Kind::DuplicateDeclaration, name,
      "duplicate prototype declaration in the same scope",
      {runtime::extract::ResourceDiagnostic::Reason::Malformed, {}, {}, nodeType, name, "name"}});
}

void AuthoredNames::recordDef(const std::string &name, std::size_t offset,
                              std::vector<runtime::ReaderWarning> &warnings) {
  if (name.empty()) return;
  const auto [entry, inserted] = names_.defs.try_emplace(name, offset);
  if (inserted) return;
  entry->second = std::min(entry->second, offset);
  warnings.push_back({runtime::ReaderWarning::Kind::NameConflict,
      "duplicate DEF '" + name + "' in the same scope", true,
      {runtime::extract::ResourceDiagnostic::Reason::Malformed, {}, {}, {}, name, "DEF"}});
}

std::size_t AuthoredNames::firstDeclaration(const std::string &name) const {
  constexpr auto missing = std::numeric_limits<std::size_t>::max();
  const auto def = names_.defs.find(name);
  const auto alias = names_.imports.find(name);
  return std::min(def == names_.defs.end() ? missing : def->second,
                  alias == names_.imports.end() ? missing : alias->second);
}

void AuthoredNames::recordRoute(const runtime::Route &route, std::size_t offset) {
  const auto check = [&](const std::string &name, const char *field) {
    if (!name.empty() && firstDeclaration(name) >= offset)
      names_.pendingRouteEndpoints.push_back({name, field, offset, route.sourceLine});
  };
  check(route.fromNode, "fromNode");
  check(route.toNode, "toNode");
}

void AuthoredNames::captureImport(runtime::Import statement, std::size_t offset,
                                  std::vector<runtime::Import> &imports,
                                  std::vector<runtime::ReaderWarning> &warnings) {
  // From X3D 4.1 on, an IMPORT may also come before its Inline; checkScope looks.
  if (!forward_.anyOrder() && !statement.inlineDEF.empty() && !statement.importedDEF.empty() &&
      !names_.defs.contains(statement.inlineDEF)) {
    warnings.push_back({runtime::ReaderWarning::Kind::Syntax,
        "IMPORT must follow the Inline DEF '" + statement.inlineDEF +
            "' in the same scope (alias '" + statement.alias() + "' discarded)",
        false, {runtime::extract::ResourceDiagnostic::Reason::Malformed, {}, {}, "IMPORT",
                statement.inlineDEF, "inlineDEF"}});
    return;
  }
  if (statement.inlineDEF.empty() || statement.importedDEF.empty()) {
    warnings.push_back({runtime::ReaderWarning::Kind::Syntax,
        "IMPORT names no " + std::string(statement.inlineDEF.empty() ? "inlineDEF" : "importedDEF") +
            " and imports nothing", true,
        {runtime::extract::ResourceDiagnostic::Reason::Malformed, {}, {}, "IMPORT",
         statement.inlineDEF, "importedDEF"}});
  } else {
    const auto [entry, inserted] = names_.imports.try_emplace(statement.alias(), offset);
    if (!inserted) entry->second = std::min(entry->second, offset);
  }
  imports.push_back(std::move(statement));
}

void AuthoredNames::checkScope(std::vector<runtime::Import> &imports,
                                std::span<runtime::Export> exports,
                                std::vector<runtime::ReaderWarning> &warnings) const {
  const auto report = [&](const char *statement, const std::string &name, std::uint32_t line) {
    warnings.push_back({runtime::ReaderWarning::Kind::NameConflict,
        std::string(statement) + " alias '" + name + "' conflicts in the same scope", true,
        {runtime::extract::ResourceDiagnostic::Reason::Malformed, {}, {}, statement, name, "AS"},
        line});
  };
  std::erase_if(imports, [&](const runtime::Import &entry) {
    if (entry.inlineDEF.empty() || entry.importedDEF.empty() || names_.defs.contains(entry.inlineDEF))
      return false;
    warnings.push_back({runtime::ReaderWarning::Kind::Syntax,
        "IMPORT names no Inline DEF '" + entry.inlineDEF + "' in the same scope (alias '" +
            entry.alias() + "' discarded)",
        false, {runtime::extract::ResourceDiagnostic::Reason::Malformed, {}, {}, "IMPORT",
                entry.inlineDEF, "inlineDEF"}, entry.sourceLine});
    return true;
  });
  std::unordered_set<std::string> imported, exported;
  for (auto &entry : imports) {
    const auto &alias = entry.alias();
    if (alias.empty()) continue;
    entry.aliasConflict = names_.defs.contains(alias) || !imported.insert(alias).second;
    if (entry.aliasConflict) report("IMPORT", alias, entry.sourceLine);
  }
  for (auto &entry : exports) {
    const auto &alias = entry.alias();
    if (alias.empty()) continue;
    entry.aliasConflict = (alias != entry.localDEF && names_.defs.contains(alias)) ||
                          imported.contains(alias) || !exported.insert(alias).second;
    if (entry.aliasConflict) report("EXPORT", alias, entry.sourceLine);
  }
  // Check after the scope is read. XML and JSON can build nodes in field
  // defaults before visiting an earlier statement. Unresolved names have
  // their own ROUTE diagnostics.
  for (const auto &[name, field, offset, line] : names_.pendingRouteEndpoints) {
    const auto declaration = firstDeclaration(name);
    if (declaration != std::numeric_limits<std::size_t>::max() && declaration >= offset)
      warnings.push_back({runtime::ReaderWarning::Kind::Syntax,
          std::string("ROUTE ") + field + " '" + name +
              "' must follow its DEF or IMPORT in the same scope",
          true, {runtime::extract::ResourceDiagnostic::Reason::Malformed, {}, {},
                 "ROUTE", name, field}, line});
  }
}

namespace {
bool xmlNameChar(std::uint32_t cp) {
  // XML 1.0 NameChar, used by the X3D XML schema's NMTOKEN type.
  return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
         (cp >= '0' && cp <= '9') || cp == ':' || cp == '_' ||
         cp == '-' || cp == '.' || cp == 0xB7 ||
         (cp >= 0xC0 && cp <= 0xD6) || (cp >= 0xD8 && cp <= 0xF6) ||
         (cp >= 0xF8 && cp <= 0x37D) || (cp >= 0x37F && cp <= 0x1FFF) ||
         (cp >= 0x200C && cp <= 0x200D) || (cp >= 0x203F && cp <= 0x2040) ||
         (cp >= 0x2070 && cp <= 0x218F) || (cp >= 0x2C00 && cp <= 0x2FEF) ||
         (cp >= 0x3001 && cp <= 0xD7FF) || (cp >= 0xF900 && cp <= 0xFDCF) ||
         (cp >= 0xFDF0 && cp <= 0xFFFD) || (cp >= 0x10000 && cp <= 0xEFFFF);
}

bool isFieldIdentifier(std::string_view name, InterfaceIdentifierSyntax syntax, bool quoted) {
  if (name.empty() || utf8::firstInvalid(name) != std::string_view::npos)
    return false;
  if (syntax != InterfaceIdentifierSyntax::XmlNameToken) {
    // ISO/IEC 19776-2 Annex A IdFirstChar and IdRestChars. The byte-level
    // checks are sufficient after UTF-8 validation because all exclusions are ASCII.
    const char first = name.front();
    if (quoted || (first >= '0' && first <= '9') || first == '+' || first == '-')
      return false;
    // Classic VRML §4.3.1 added keywords for the X3D 4.0 encoding draft.
    // Keep identifiers from earlier documents valid under their own edition.
    constexpr std::string_view classicKeywords[] = {
        "AS", "COMPONENT", "DEF", "EXPORT", "EXTERNPROTO", "FALSE", "false", "head",
        "IMPORT", "initializeOnly", "inputOnly", "inputOutput", "IS", "META", "NULL",
        "outputOnly", "PROFILE", "PROTO", "ROUTE", "Scene", "TO", "TRUE", "true",
        "UNIT", "USE", "X3D"};
    constexpr std::string_view classic4Keywords[] = {
        "class", "component", "ExternProtoDeclare", "id", "meta", "profile",
        "ProtoDeclare", "style", "unit"};
    if (syntax != InterfaceIdentifierSyntax::Vrml97 &&
        std::ranges::find(classicKeywords, name) != std::end(classicKeywords))
      return false;
    if (syntax == InterfaceIdentifierSyntax::Classic4 &&
        std::ranges::find(classic4Keywords, name) != std::end(classic4Keywords))
      return false;
    return std::ranges::none_of(name, [](unsigned char ch) {
      constexpr std::string_view excluded = "\"#',.:[]\\{}";
      return ch <= 0x20 || ch == 0x7F || excluded.find(ch) != std::string_view::npos;
    });
  }
  return std::ranges::all_of(utf8::codepoints(name), xmlNameChar);
}

void addFieldNames(std::unordered_set<std::string> &names, const std::string &name,
                   AccessType access) {
  names.insert(name);
  if (access == AccessType::InputOutput) {
    names.insert("set_" + name);
    names.insert(name + "_changed");
  }
}
} // namespace

bool claimInterfaceFieldName(std::unordered_set<std::string> &names,
                             const std::string &name, AccessType access) {
  if (names.contains(name) || (access == AccessType::InputOutput &&
      (names.contains("set_" + name) || names.contains(name + "_changed"))))
    return false;
  addFieldNames(names, name, access);
  return true;
}

void checkPrototypeFieldName(const std::string &name, const std::string &prototype,
                             const char *nodeType, InterfaceIdentifierSyntax syntax,
                             std::vector<runtime::ReaderWarning> &warnings, bool quoted) {
  if (isFieldIdentifier(name, syntax, quoted)) return;
  warnings.push_back({runtime::ReaderWarning::Kind::Syntax,
      std::string(nodeType) + " '" + prototype + "' has invalid interface field identifier '" + name + "'",
      true, {runtime::extract::ResourceDiagnostic::Reason::Malformed, {}, {}, nodeType, prototype, "field"}});
}

void checkPrototypeFieldNames(std::span<const runtime::ProtoField> fields,
                              const std::string &prototype, const char *nodeType,
                              InterfaceIdentifierSyntax syntax, std::vector<runtime::ReaderWarning> &warnings) {
  for (const auto &field : fields)
    checkPrototypeFieldName(field.name, prototype, nodeType, syntax, warnings);
}

ScriptFieldNames::ScriptFieldNames(const x3d::nodes::X3DNode &node, const std::string &version)
    : node_(node) {
  if (node_.nodeTypeName() != "Script") return;
  const auto edition = runtime::parseX3DVersion(version);
  for (const auto &field : node_.fields())
    if (!edition || field.since <= *edition)
      addFieldNames(names_, field.x3dName, field.access);
}

bool ScriptFieldNames::accept(const std::string &name, AccessType access, InterfaceIdentifierSyntax syntax,
                              std::vector<runtime::ReaderWarning> &warnings, bool quoted) {
  if (node_.nodeTypeName() != "Script") return true;

  const char *problem = nullptr;
  if (!isFieldIdentifier(name, syntax, quoted))
    problem = "is not a valid identifier";
  else if (!claimInterfaceFieldName(names_, name, access))
    problem = "conflicts with another field or event name on this node";

  if (problem) {
    warnings.push_back({runtime::ReaderWarning::Kind::Syntax,
        "Script interface field '" + name + "' " + problem, false,
        {runtime::extract::ResourceDiagnostic::Reason::Malformed, {}, {}, "Script",
         node_.getDEF(), "name"}});
    return false;
  }

  return true;
}

void rejectProtoExports(const std::vector<runtime::Export> &exports,
                        std::vector<runtime::ReaderWarning> &warnings) {
  for (const auto &statement : exports)
    warnings.push_back({runtime::ReaderWarning::Kind::Syntax,
        "EXPORT inside a PROTO body discarded (§9.2.6): '" + statement.localDEF + "'",
        false, {runtime::extract::ResourceDiagnostic::Reason::Malformed, {}, {}, "EXPORT",
                statement.localDEF, "localDEF"}});
}

void bindAuthoredProto(runtime::ProtoInstance &instance, const runtime::Scene &scope,
                       std::vector<runtime::ProtoWarning> &warnings) {
  instance.declaration = scope.findProto(instance.name);
  if (instance.declaration) return;
  for (const auto &declaration : scope.externProtoDeclarations)
    if (declaration && declaration->name == instance.name) {
      instance.externDeclaration = declaration;
      return;
    }
  instance.declarationUnavailableAtRead = true;
  warnings.push_back({runtime::ProtoWarning::Kind::MissingDeclaration, instance.name,
      "no ProtoDeclare or ExternProtoDeclare of this name comes before the ProtoInstance",
      {runtime::extract::ResourceDiagnostic::Reason::Unresolved, {}, {},
       "ProtoInstance", instance.DEF, "name"}});
}

void checkInstanceField(const runtime::ProtoInstance &instance, const std::string &name,
                        std::vector<runtime::ProtoWarning> &warnings) {
  if ((!instance.declaration && !instance.externDeclaration) || instance.interfaceField(name))
    return;
  if (name == "metadata") return; // every X3DPrototypeInstance has this field
  warnings.push_back({runtime::ProtoWarning::Kind::UnknownField, instance.name,
                      "the prototype has no field '" + name + "'; the value is ignored"});
}

void checkInterfaceKeywords(const std::string &owner, const std::string &field,
                            std::string_view type, std::string_view access,
                            std::vector<runtime::ReaderWarning> &warnings) {
  const auto report = [&](std::string problem) {
    warnings.push_back({runtime::ReaderWarning::Kind::Syntax,
                        owner + " field '" + field + "' " + std::move(problem), true});
  };
  if (type != fieldTypeName(fieldTypeFromName(type)))
    report(type.empty() ? "has no type, read as SFString"
                        : "has unknown type '" + std::string(type) + "', read as SFString");
  if (!isAccessTypeName(access))
    report("has unknown accessType '" + std::string(access) + "', read as inputOutput");
}

const FieldInfo *findField(const FieldTable &table, std::string_view name) {
  for (const FieldInfo &f : table) {
    if (f.x3dName == name)
      return &f;
  }
  return nullptr;
}

std::shared_ptr<x3d::nodes::X3DNode> beginNode(std::string_view typeName) {
  auto node = x3d::nodes::X3DNodeFactory::create(std::string(typeName));
  if (node) parse_meter::chargeNode();
  return node;
}

bool applyField(x3d::nodes::X3DNode &node, std::string_view x3dName,
                const std::string &wire) {
  const FieldInfo *f = findField(node.fields(), x3dName);
  return f && applyField(node, *f, wire);
}

bool applyField(x3d::nodes::X3DNode &node, const FieldInfo &field,
                const std::string &wire) {
  if (field.isEnum()) {
    if (!field.isWritable() || !field.setEnumString) return false;
    const bool layout = node.nodeTypeName() == "Layout";
    if (layout) noteLayoutEnumSyntax(field, wire);
    const std::string token = enumInputTokens(wire, node.nodeTypeName(), field.x3dName);
    field.setEnumString(node, token);
    // Generated enum setters silently reject unknown tokens. A read-back
    // checks that an equal-to-default authored token was actually accepted.
    // An earlier version's spelling (SPHERE-LOCAL) reads back respelled.
    const bool accepted = field.getEnumString &&
                          field.getEnumString(node) == x3d::core::canonicalEnumTokens(token);
    if (!accepted && !layout) noteEnumValue(node.nodeTypeName(), field, wire);
    return accepted;
  }
  if (!field.isWritable())
    return false; // Skip outputOnly/inputOnly; initializeOnly has a reflection setter.
  const std::string type = node.nodeTypeName();
  if (field.type == X3DFieldType::MFInt32 && field.x3dName == "image" && type == "PixelTexture3D") {
    field.set(node, std::any(parsePixelTexture3DImage(wire)));
    return true;
  }
  std::any v = parseCheckedValue(type, field.x3dName, field.type, wire);
  if (!v.has_value()) return false;
  field.set(node, v);
  return true;
}

const FieldInfo *childField(const FieldTable &table, std::string_view slot, bool *guessed) {
  if (guessed) *guessed = false;
  if (!slot.empty()) {
    for (const FieldInfo &f : table)
      if (f.isNode() && f.containerField == slot) return &f;
    // Some authors put the field name in containerField even when it differs
    // from the reflected containerField.
    for (const FieldInfo &f : table)
      if (f.isNode() && f.x3dName == slot) return &f;
  }
  // With no slot, `children` is the default rather than a guess.
  if (guessed) *guessed = !slot.empty();
  for (const FieldInfo &f : table)
    if (f.isNode() && f.containerField == "children") return &f;
  if (guessed) *guessed = true;
  // A storage field only: IS is not one, metadata takes only metadata nodes
  // (which reach it by slot), and an input-only MFNode such as addChildren has
  // no getter to append through.
  for (const FieldInfo &f : table)
    if (f.isNode() && f.isWritable() && f.x3dName != "IS" && f.x3dName != "metadata" &&
        (f.type == X3DFieldType::SFNode || f.isReadable()))
      return &f;
  return nullptr;
}

bool attachChild(x3d::nodes::X3DNode &parent, std::string_view slot,
                 const std::shared_ptr<x3d::nodes::X3DNode> &child,
                 runtime::Scene *scene, std::vector<runtime::ReaderWarning> *warnings) {
  if (isOpenNode(child.get()))
    return false;
  // An unknown parent keeps every child with the field it was authored in;
  // the child's own default needs no record.
  if (typeid(parent) == typeid(runtime::UnknownNode)) {
    auto &opaque = static_cast<runtime::UnknownNode &>(parent);
    opaque.children.push_back(
        {slot == child->defaultContainerField() ? std::string() : std::string(slot), child});
    return true;
  }
  const FieldTable &table = parent.fields();
  // An unknown child the parent has no field for is parked beside it, as the
  // XML reader does, rather than displacing a real child in a fallback field.
  const auto *childNode = child.get();
  if (childNode && typeid(*childNode) == typeid(runtime::UnknownNode)) {
    const std::string_view named = slot.empty() ? std::string_view("children") : slot;
    const bool hasSlot = std::any_of(table.begin(), table.end(), [&](const FieldInfo &f) {
      return f.isNode() && f.isWritable() && (f.containerField == named || f.x3dName == named);
    });
    if (!hasSlot) {
      auto &unknown = static_cast<runtime::UnknownNode &>(*child);
      if (!slot.empty() && slot != unknown.defaultContainerField())
        unknown.containerField = std::string(slot);
      if (scene) scene->opaqueChildren[&parent].push_back(child);
      return true;
    }
  }
  bool guessed = false;
  const FieldInfo *target = childField(table, slot, &guessed);
  const auto authored = [&] {
    return child->nodeTypeName() +
           (slot.empty() ? std::string() : " in '" + std::string(slot) + "'");
  };
  // An MFNode is appended to, so it must be readable as well as writable.
  if (!target || !target->isWritable() ||
      (target->type != X3DFieldType::SFNode && !target->isReadable())) {
    if (warnings)
      warnings->push_back(
          {runtime::ReaderWarning::Kind::UnknownField,
           authored() + " dropped: " + parent.nodeTypeName() +
               (target ? " field '" + target->x3dName + "' cannot hold a child node"
                       : " has no field for a child node")});
    return true;
  }
  if (guessed && warnings)
    warnings->push_back({runtime::ReaderWarning::Kind::UnknownField,
                         authored() + " placed in '" + target->x3dName + "': " +
                             parent.nodeTypeName() + " has no field '" +
                             std::string(slot.empty() ? "children" : slot) + "'",
                         true});

  if (target->type == X3DFieldType::SFNode) {
    if (warnings && target->isReadable()) {
      const std::any held = target->get(parent);
      const auto *previous = std::any_cast<SFNode>(&held);
      if (previous && *previous && *previous != child)
        warnings->push_back({runtime::ReaderWarning::Kind::Syntax,
                             (*previous)->nodeTypeName() + " in '" + target->x3dName +
                                 "' dropped: " + parent.nodeTypeName() + " holds one node there and a later " +
                                 child->nodeTypeName() + " replaces it"});
    }
    target->set(parent, std::any(child));
  } else if (!ChildBatch::append(parent, *target, child)) { // MFNode: append
    auto value = target->get(parent);
    std::any_cast<MFNode &>(value).push_back(child);
    target->set(parent, value);
  }

  if (scene)
    scene->recordChildField(&parent, target->x3dName);
  return true;
}

namespace {
thread_local ChildBatch *innermostBatch = nullptr;
} // namespace

ChildBatch::ChildBatch(x3d::nodes::X3DNode &parent)
    : parent_(parent), outer_(innermostBatch) {
  innermostBatch = this;
}

ChildBatch::~ChildBatch() { innermostBatch = outer_; }

void ChildBatch::flush() {
  for (auto &p : pending_) {
    auto value = p.field->get(parent_);
    auto &children = std::any_cast<MFNode &>(value);
    if (children.empty())
      children = std::move(p.children);
    else
      children.insert(children.end(), std::make_move_iterator(p.children.begin()),
                      std::make_move_iterator(p.children.end()));
    p.field->set(parent_, value);
  }
  pending_.clear();
}

bool ChildBatch::append(x3d::nodes::X3DNode &parent, const FieldInfo &field,
                        const std::shared_ptr<x3d::nodes::X3DNode> &child) {
  ChildBatch *batch = innermostBatch;
  if (!batch || &batch->parent_ != &parent || !field.isReadable()) return false;
  for (auto &p : batch->pending_)
    if (p.field == &field) {
      p.children.push_back(child);
      return true;
    }
  batch->pending_.push_back({&field, {child}});
  return true;
}

void defineDef(runtime::Scene &scene, std::string_view def,
               const std::shared_ptr<x3d::nodes::X3DNode> &node) {
  if (!def.empty())
    scene.define(std::string(def), node);
}

int sfComponentCount(X3DFieldType type) {
  switch (type) {
  case X3DFieldType::SFBool:
  case X3DFieldType::SFInt32:
  case X3DFieldType::SFFloat:
  case X3DFieldType::SFDouble:
  case X3DFieldType::SFTime:
    return 1;
  case X3DFieldType::SFVec2f:
  case X3DFieldType::SFVec2d:
    return 2;
  case X3DFieldType::SFColor:
  case X3DFieldType::SFVec3f:
  case X3DFieldType::SFVec3d:
    return 3;
  case X3DFieldType::SFColorRGBA:
  case X3DFieldType::SFVec4f:
  case X3DFieldType::SFVec4d:
  case X3DFieldType::SFQuaternion:
  case X3DFieldType::SFRotation:
    return 4;
  case X3DFieldType::SFMatrix3f:
  case X3DFieldType::SFMatrix3d:
    return 9;
  case X3DFieldType::SFMatrix4f:
  case X3DFieldType::SFMatrix4d:
    return 16;
  default:
    return 1;
  }
}

int mfElementComponents(X3DFieldType type) {
  switch (type) {
  case X3DFieldType::MFBool:
  case X3DFieldType::MFInt32:
  case X3DFieldType::MFFloat:
  case X3DFieldType::MFDouble:
  case X3DFieldType::MFTime:
    return 1;
  case X3DFieldType::MFVec2f:
  case X3DFieldType::MFVec2d:
    return 2;
  case X3DFieldType::MFColor:
  case X3DFieldType::MFVec3f:
  case X3DFieldType::MFVec3d:
    return 3;
  case X3DFieldType::MFColorRGBA:
  case X3DFieldType::MFVec4f:
  case X3DFieldType::MFVec4d:
  case X3DFieldType::MFQuaternion:
  case X3DFieldType::MFRotation:
    return 4;
  case X3DFieldType::MFMatrix3f:
  case X3DFieldType::MFMatrix3d:
    return 9;
  case X3DFieldType::MFMatrix4f:
  case X3DFieldType::MFMatrix4d:
    return 16;
  default:
    return 1;
  }
}

std::string requote(const std::string &s) {
  std::string out = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\')
      out += '\\';
    out += c;
  }
  out += '"';
  return out;
}

std::string collectFieldValue(VrmlTokenizer &tok, X3DFieldType type) {
  // parseValue(SFString) takes the raw (unquoted) string verbatim, so we hand
  // back the token's already-unescaped contents — no surrounding quotes. (Only
  // MFString needs per-element quotes preserved, handled below.)
  if (type == X3DFieldType::SFString)
    return std::string(tok.next().text);
  if (isMF(type)) {
    std::string out;
    bool stringMF = (type == X3DFieldType::MFString);
    auto appendTok = [&](const VrmlToken &t) {
      if (!out.empty())
        out += ' ';
      if (stringMF)
        out += requote(std::string(t.text));
      else
        out += t.text;
    };

    if (tok.peek().isPunct('[')) {
      tok.next(); // consume '['
      while (!tok.atEnd() && !tok.peek().isPunct(']'))
        appendTok(tok.next());
      if (tok.peek().isPunct(']'))
        tok.next(); // consume ']'
      return out;
    }

    // Bare single element (VRML permits a one-element MF without brackets).
    if (stringMF) {
      appendTok(tok.next());
      return out;
    }
    if (type == X3DFieldType::MFImage)
      return collectFieldValue(tok, X3DFieldType::SFImage);
    int n = mfElementComponents(type);
    for (int i = 0; i < n && !tok.atEnd() && !tok.peek().isPunct('}') &&
                    !tok.peek().isPunct(']');
         ++i)
      appendTok(tok.next());
    return out;
  }
  // SFImage has a width/height/component header followed by width*height pixel words.
  if (type == X3DFieldType::SFImage) {
    std::string out;
    long w = 0, h = 0;
    for (int i = 0; i < 3 && !tok.atEnd() && !tok.peek().isPunct('}') &&
                    !tok.peek().isPunct(']');
         ++i) {
      const std::string t(tok.next().text);
      if (i == 0)
        w = std::any_cast<SFInt32>(parseValue(X3DFieldType::SFInt32, t));
      else if (i == 1)
        h = std::any_cast<SFInt32>(parseValue(X3DFieldType::SFInt32, t));
      if (!out.empty())
        out += ' ';
      out += t;
    }
    // Malformed headers (negative / absurd sizes) collect nothing further;
    // the atEnd/punct guards stop early on truncated pixel runs. The 2^20
    // per-axis cap keeps w*h from overflowing on hostile headers.
    constexpr long kMaxAxis = 1L << 20;
    const long long pixels = (w > 0 && h > 0 && w <= kMaxAxis && h <= kMaxAxis)
                                 ? static_cast<long long>(w) * h // 2^40 fits; long may be 32-bit
                                 : 0;
    for (long long p = 0; p < pixels && !tok.atEnd() && !tok.peek().isPunct('}') &&
                     !tok.peek().isPunct(']');
         ++p) {
      out += ' ';
      out += tok.next().text;
    }
    return out;
  }
  std::string out;
  int n = sfComponentCount(type);
  for (int i = 0; i < n && !tok.atEnd() && !tok.peek().isPunct('}') &&
                  !tok.peek().isPunct(']');
       ++i) {
    // A word after a number is the next field's name: the value is short.
    if (i > 0 && tok.peek().kind == VrmlToken::Kind::Identifier) break;
    if (!out.empty())
      out += ' ';
    out += tok.next().text;
  }
  return out;
}

} // namespace x3d::codec::build
