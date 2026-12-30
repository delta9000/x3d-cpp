#include "X3DParse.hpp"
#include "Utf8.hpp"

#include "../FilePath.hpp"
#include "../InlineExpand.hpp"
#include "ClassicVrmlReader.hpp"
#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "Inflate.hpp"
#include "JsonReader.hpp"
#include "PathConfine.hpp"
#include "ResourceBudget.hpp"
#include "SourceLines.hpp"
#include "Vrml97Reader.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DRangeValidate.hpp"
#include "X3DVersionFit.hpp"
#include "XmlReaderAdapter.hpp"
#include "NodeTypeChecks.hpp"
#include "XmlWriter.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/InlineGeometry.hpp"
#include "x3d/nodes/SpotLight.hpp"
#include "x3d/nodes/TextureProjector.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cctype>
#include <filesystem>
#include <functional>
#include <fstream>
#include <new>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::codec {

namespace {

struct ParseSession {
  explicit ParseSession(const ParseLimits &l) : limits(l) {}
  ParseLimits limits;
  std::size_t depth = 0;
  std::size_t bytes = 0;
  parse_meter::Meter meter = meterFor(limits);
  // Raw bytes of every file read in this parse, by path: an Inline or
  // EXTERNPROTO fan-out of one file reads it once and parses each use afresh.
  std::unordered_map<std::string, std::string> files;
  void spend(std::size_t amount) {
    if (amount > limits.maxInputBytes - bytes)
      throw ParseResourceLimitError("parse: cumulative input byte limit exceeded");
    bytes += amount;
  }
};
thread_local ParseSession *activeSession = nullptr;
struct ParseScope {
  ParseSession local;
  bool owns;
  parse_meter::Meter *outerMeter = nullptr; // of an EXTERNPROTO retry
  explicit ParseScope(const ParseLimits &limits)
      : local{limits}, owns(activeSession == nullptr) {
    if (owns) {
      activeSession = &local;
      outerMeter = std::exchange(parse_meter::active(), &local.meter);
    }
    if (activeSession->depth >= activeSession->limits.maxDocumentDepth) {
      if (owns) release();
      throw ParseResourceLimitError("parse: document include depth limit exceeded");
    }
    try {
      activeSession->limits.budget.check("parse");
    } catch (...) {
      if (owns) release(); // a throwing constructor runs no destructor
      throw;
    }
    ++activeSession->depth;
  }
  void release() {
    activeSession = nullptr;
    parse_meter::active() = outerMeter;
  }
  /// The outermost scope's counts, recorded on the document it returns.
  runtime::X3DDocument finish(runtime::X3DDocument doc) const {
    if (owns) doc.parseStats = local.meter.counts;
    return doc;
  }
  ParseScope(const ParseScope &) = delete;
  ParseScope &operator=(const ParseScope &) = delete;
  ~ParseScope() {
    --activeSession->depth;
    if (owns) release();
  }
};

} // namespace

std::unordered_map<std::string, std::string> *detail::activeParseSources() {
  if (!activeSession) return nullptr;
  return &activeSession->files;
}

namespace {

// SEC-4 companion: RAII push/pop for the default resolvers' thread-local
// active-file stack. A manual push_back/pop_back is balanced only on the happy
// path and on std::exception-derived throws: anything else unwinding past the
// pop_back leaves a stale entry, which silently refuses that path for the rest
// of the thread's life. The destructor always runs.
// Files the default resolvers and documents parseDocumentImpl has open on this
// thread. Either means that the next document is included by another one.
thread_local std::size_t includedFiles = 0;
thread_local std::size_t openDocuments = 0;

struct ActiveFileGuard {
  std::vector<std::string> &files;
  ActiveFileGuard(std::vector<std::string> &f, const std::string &path)
      : files(f) {
    files.push_back(path);
    ++includedFiles;
  }
  ~ActiveFileGuard() {
    files.pop_back();
    --includedFiles;
  }
  ActiveFileGuard(const ActiveFileGuard &) = delete;
  ActiveFileGuard &operator=(const ActiveFileGuard &) = delete;
};

// UNIT is a header declaration, so validate it once before any scene expansion.
// In particular, a malformed factor must never reach a runtime as a scale.
void validateUnits(const runtime::X3DDocument &doc) {
  if (doc.head.units.empty()) return;
  unsigned major = 0, minor = 0;
  const char *begin = doc.version.data();
  const char *end = begin + doc.version.size();
  const char *dot = std::find(begin, end, '.');
  const auto majorResult = std::from_chars(begin, dot, major);
  const auto minorResult = dot == end
      ? std::from_chars(end, end, minor)
      : std::from_chars(dot + 1, end, minor);
  if (dot == begin || dot == end || majorResult.ec != std::errc{} ||
      majorResult.ptr != dot || minorResult.ec != std::errc{} ||
      minorResult.ptr != end ||
      major < 3 || (major == 3 && minor < 3))
    throw std::runtime_error("UNIT requires X3D version 3.3 or later, but the document declares " +
                             doc.version);

  std::unordered_set<std::string> categories;
  for (const auto &unit : doc.head.units) {
    if (unit.category != "angle" && unit.category != "force" &&
        unit.category != "length" && unit.category != "mass")
      throw std::runtime_error("UNIT has unknown category '" + unit.category +
                               "' (use angle, force, length or mass)");
    if (!categories.insert(unit.category).second)
      throw std::runtime_error("duplicate UNIT category '" + unit.category + "'");
    if (unit.name.empty() ||
        std::any_of(unit.name.begin(), unit.name.end(), [](unsigned char c) {
          return std::isspace(c) != 0;
        }))
      throw std::runtime_error("UNIT " + unit.category +
                               " needs a name without whitespace, not '" + unit.name + "'");
    if (!std::isfinite(unit.conversionFactor) || unit.conversionFactor <= 0.0)
      throw std::runtime_error("UNIT " + unit.category +
                               " conversionFactor must be finite and positive");
  }
}

struct SourceFeatures {
  bool hasProtos = false;
  bool hasInlines = false;
  // A node whose children the provenance walk does not enter.
  bool hasOpaqueNode = false;
  // A node type with a version-dependent default (applyVersionDefaults).
  bool hasVersionedDefault = false;
};

// Reader-created declarations can also be reached through instances inside a
// ProtoBody's local scope. Walk those handles before expansion, while every
// declaration still belongs to this parsed document. External declarations
// are resolved later and retain source units and URL provenance from their
// own parseDocument call.
// An `included` document's nodes and statements forget their lines: they join
// another document, where a bare line number would name the wrong file.
SourceFeatures snapshotSourceProvenance(runtime::X3DDocument &doc,
                                        const std::string &baseUrl, bool included) {
  // A host that parses without a base leaves it unknown. For an included
  // document, an empty one is the working directory it was loaded from.
  const auto base = included || !baseUrl.empty() ? std::optional(baseUrl) : std::nullopt;
  const auto origin = base ? runtime::SharedUrl(*base) : runtime::SharedUrl(); // one string for the document
  SourceFeatures features{!doc.scene.protoDeclarations.empty() ||
                          !doc.scene.externProtoDeclarations.empty() ||
                          !doc.scene.protoInstances.empty()};
  if (runtime::isKnownProfileToken(doc.profileRaw))
    doc.scene.sourceProfile = doc.profile;
  doc.scene.sourceVersion = runtime::parseX3DVersion(doc.version);
  doc.scene.sourceComponents = doc.head.components;
  doc.scene.sourceUnits = doc.head.units;
  std::unordered_set<runtime::ExternProtoDeclaration *> visitedExterns;
  const auto visitExtern = [&](const std::shared_ptr<runtime::ExternProtoDeclaration> &decl) {
    if (!decl || !visitedExterns.insert(decl.get()).second) return;
    decl->sourceBaseUrl = base;
    if (included) decl->sourceLine = 0;
    decl->sourceProfile = doc.scene.sourceProfile;
    decl->sourceVersion = doc.scene.sourceVersion;
    decl->sourceComponents = doc.scene.sourceComponents;
  };
  std::unordered_set<runtime::ProtoDeclaration *> visited;
  runtime::validation_detail::NodeTypeChecks<
      runtime::ProtoInstanceTemplate, runtime::UnknownNode, nodes::TextureProjector,
      nodes::SpotLight, nodes::Inline, nodes::InlineGeometry> checks;
  const bool oldDefaults = doc.scene.sourceVersion &&
                           *doc.scene.sourceVersion < core::X3DVersion{4, 1};
  auto visitNode = [&](auto &&self,
                       const std::shared_ptr<x3d::nodes::X3DNode> &node,
                       auto &&visitDecl) -> void {
    // Reader-created nodes have one owner identity, shared by every USE.
    // The provenance map starts empty and doubles as the visitation guard.
    if (!node) return;
    // Nodes made in reading order mostly sort last. The hint makes those O(1).
    auto &origins = doc.scene.nodeBaseUrls;
    const auto known = origins.size();
    origins.try_emplace(origins.end(), node, origin);
    if (origins.size() == known) return;
    if (included) node->setSourceLine(0);
    const auto type = checks(*node);
    if (type.template is<runtime::ProtoInstanceTemplate>()) {
      auto *wrapper = static_cast<runtime::ProtoInstanceTemplate *>(node.get());
      features.hasProtos = true;
      if (included) wrapper->instance.sourceLine = 0;
      visitDecl(wrapper->instance.declaration);
      visitExtern(wrapper->instance.externDeclaration);
      for (auto &value : wrapper->instance.fieldValues) {
        value.sourceUnits = doc.head.units;
        value.sourceBaseUrl = base;
        for (const auto &child : value.nodeValue)
          self(self, child, visitDecl);
      }
    }
    features.hasOpaqueNode |= type.template is<runtime::UnknownNode>();
    if (oldDefaults)
      features.hasVersionedDefault |= type.template is<nodes::TextureProjector>() ||
                                      type.template is<nodes::SpotLight>();
    features.hasInlines |= type.template is<nodes::Inline>() ||
                           type.template is<nodes::InlineGeometry>();
    runtime::forEachChildNode(*node, [&](const core::FieldInfo &, const auto &child) {
      self(self, child, visitDecl);
    });
  };
  auto visit = [&](auto &&self,
                   const std::shared_ptr<runtime::ProtoDeclaration> &decl) -> void {
    if (!decl || !visited.insert(decl.get()).second) return;
    decl->sourceUnits = doc.head.units;
    decl->sourceProfile = doc.scene.sourceProfile;
    decl->sourceVersion = doc.scene.sourceVersion;
    decl->sourceComponents = doc.scene.sourceComponents;
    decl->sourceBaseUrl = base;
    if (included) {
      decl->sourceLine = 0;
      for (auto &route : decl->body.routes) route.sourceLine = 0;
    }
    auto visitDecl = [&](const auto &nested) { self(self, nested); };
    for (const auto &field : decl->interface)
      for (const auto &node : field.nodeDefault)
        visitNode(visitNode, node, visitDecl);
    for (const auto &node : decl->body.nodes)
      visitNode(visitNode, node, visitDecl);
    for (const auto &statement : decl->body.statements)
      if (statement.kind == runtime::ProtoBodyStatement::Kind::Proto)
        self(self, statement.proto);
      else
        visitExtern(statement.externProto);
    for (const auto &[parent, statements] : decl->body.nodeStatements) {
      if (parent.expired()) continue;
      for (const auto &statement : statements) {
        if (statement.kind == runtime::ProtoBodyStatement::Kind::Proto)
          self(self, statement.proto);
        else
          visitExtern(statement.externProto);
      }
    }
    for (auto &nested : decl->body.nestedInstances) {
      if (included) nested.sourceLine = 0;
      self(self, nested.declaration);
      visitExtern(nested.externDeclaration);
      for (auto &value : nested.fieldValues) {
        value.sourceUnits = doc.head.units;
        value.sourceBaseUrl = base;
        for (const auto &node : value.nodeValue)
          visitNode(visitNode, node, visitDecl);
      }
    }
  };
  for (const auto &decl : doc.scene.protoDeclarations)
    visit(visit, decl);
  for (const auto &decl : doc.scene.externProtoDeclarations)
    visitExtern(decl);
  if (included)
    for (auto &route : doc.scene.routes) route.sourceLine = 0;
  for (auto &inst : doc.scene.protoInstances) {
    if (included) inst.sourceLine = 0;
    visit(visit, inst.declaration);
    visitExtern(inst.externDeclaration);
    auto visitDecl = [&](const auto &nested) { visit(visit, nested); };
    for (auto &value : inst.fieldValues) {
      value.sourceUnits = doc.head.units;
      value.sourceBaseUrl = base;
      for (const auto &node : value.nodeValue)
        visitNode(visitNode, node, visitDecl);
    }
  }
  auto visitDecl = [&](const auto &nested) { visit(visit, nested); };
  for (const auto &root : doc.scene.rootNodes)
    visitNode(visitNode, root, visitDecl);
  return features;
}

/// Quarantine PROTO/EXTERNPROTO declarations that reuse a built-in node type
/// name (ADR-0033, §4.4.4: node type names shall be unique; shadowing a built-in
/// is rejected — the built-in keeps the name). Detection is centralized here so
/// every encoding gets the same policy from the single front door. Lenient: the
/// rogue declaration is dropped and a BuiltinShadow diagnostic is recorded; the
/// scene still loads (a strict embedder may treat any such warning as fatal).
void quarantineBuiltinShadowingProtos(runtime::X3DDocument &doc) {
  const auto &registry = x3d::nodes::X3DNodeFactory::registry();
  auto isBuiltin = [&](const std::string &name) {
    return !name.empty() && registry.count(name) != 0;
  };
  auto &decls = doc.scene.protoDeclarations;
  decls.erase(std::remove_if(decls.begin(), decls.end(),
                             [&](const std::shared_ptr<runtime::ProtoDeclaration> &p) {
                               if (p && isBuiltin(p->name)) {
                                 doc.protoWarnings.push_back(
                                     {runtime::ProtoWarning::Kind::BuiltinShadow,
                                      p->name,
                                      "PROTO '" + p->name +
                                          "' shadows a built-in node type; "
                                          "declaration ignored"});
                                 runtime::setWarningLine(doc.protoWarnings.back(), p->sourceLine);
                                 return true;
                               }
                               return false;
                             }),
              decls.end());
  auto &externs = doc.scene.externProtoDeclarations;
  externs.erase(
      std::remove_if(
          externs.begin(), externs.end(),
          [&](const std::shared_ptr<runtime::ExternProtoDeclaration> &p) {
            if (p && isBuiltin(p->name)) {
              doc.protoWarnings.push_back(
                  {runtime::ProtoWarning::Kind::BuiltinShadow, p->name,
                   "EXTERNPROTO '" + p->name +
                       "' shadows a built-in node type; declaration ignored"});
              runtime::setWarningLine(doc.protoWarnings.back(), p->sourceLine);
              return true;
            }
            return false;
          }),
      externs.end());

  // Instances bound to a dropped declaration at read time resolve to the
  // built-in instead (ADR-0033: "as if the rogue PROTO were absent").
  for (runtime::ProtoInstance &inst : doc.scene.protoInstances) {
    if (!isBuiltin(inst.name)) continue;
    const bool localGone =
        inst.declaration &&
        std::find(decls.begin(), decls.end(), inst.declaration) == decls.end();
    const bool externGone =
        inst.externDeclaration &&
        std::find(externs.begin(), externs.end(), inst.externDeclaration) == externs.end();
    if (localGone || externGone) {
      inst.declaration.reset();
      inst.externDeclaration.reset();
      inst.builtinFallback = true;
    }
  }

  // The same policy one level down and below: a PROTO body can declare its own
  // PROTOs, and instances sit in bodies and in node fieldValues, bound to their
  // declaration at read time. Every built-in-named declaration was dropped, so
  // an instance with a built-in name and a bound declaration falls back.
  std::unordered_set<const runtime::ProtoDeclaration *> visitedDecls;
  std::unordered_set<const x3d::nodes::X3DNode *> visitedNodes;
  // The readers already cap nesting; this bounds the mutual recursion below
  // (node -> instance -> declaration -> node) on its own, stopping descent.
  std::size_t depth = 0;
  struct Level {
    std::size_t &d;
    explicit Level(std::size_t &v) : d(v) { ++d; }
    ~Level() { --d; }
  };
  auto shadows = [&](const runtime::ProtoBodyStatement &st) {
    using Kind = runtime::ProtoBodyStatement::Kind;
    const bool proto = st.kind == Kind::Proto && st.proto && isBuiltin(st.proto->name);
    const bool ext =
        st.kind == Kind::ExternProto && st.externProto && isBuiltin(st.externProto->name);
    if (proto || ext) {
      const std::string &name = proto ? st.proto->name : st.externProto->name;
      doc.protoWarnings.push_back(
          {runtime::ProtoWarning::Kind::BuiltinShadow, name,
           std::string(proto ? "PROTO '" : "EXTERNPROTO '") + name +
               "' shadows a built-in node type; declaration ignored"});
      runtime::setWarningLine(doc.protoWarnings.back(), proto ? st.proto->sourceLine : st.externProto->sourceLine);
    }
    return proto || ext;
  };
  std::function<void(const std::shared_ptr<runtime::ProtoDeclaration> &)> visitDecl;
  std::function<void(runtime::ProtoInstance &)> visitInst;
  std::function<void(const std::shared_ptr<x3d::nodes::X3DNode> &)> visitNode;
  visitNode = [&](const std::shared_ptr<x3d::nodes::X3DNode> &node) {
    if (!node || depth >= kMaxNestingDepth || !visitedNodes.insert(node.get()).second) return;
    const Level level(depth);
    if (auto wrapper = std::dynamic_pointer_cast<runtime::ProtoInstanceTemplate>(node))
      visitInst(wrapper->instance);
    for (const auto &field : node->fields()) {
      if (!field.isReadable() || !field.isNode() || !field.get) continue;
      auto value = field.get(*node);
      if (field.type == core::X3DFieldType::SFNode) {
        if (auto child = std::any_cast<std::shared_ptr<x3d::nodes::X3DNode>>(value))
          visitNode(child);
      } else {
        for (const auto &child :
             std::any_cast<std::vector<std::shared_ptr<x3d::nodes::X3DNode>>>(value))
          visitNode(child);
      }
    }
  };
  visitInst = [&](runtime::ProtoInstance &inst) {
    if (isBuiltin(inst.name) && (inst.declaration || inst.externDeclaration)) {
      inst.declaration.reset();
      inst.externDeclaration.reset();
      inst.builtinFallback = true;
    }
    visitDecl(inst.declaration);
    for (auto &value : inst.fieldValues)
      for (const auto &node : value.nodeValue) visitNode(node);
  };
  visitDecl = [&](const std::shared_ptr<runtime::ProtoDeclaration> &decl) {
    if (!decl || depth >= kMaxNestingDepth || !visitedDecls.insert(decl.get()).second) return;
    const Level level(depth);
    for (const auto &field : decl->interface)
      for (const auto &node : field.nodeDefault) visitNode(node);
    for (const auto &node : decl->body.nodes) visitNode(node);
    auto &statements = decl->body.statements;
    statements.erase(std::remove_if(statements.begin(), statements.end(), shadows),
                     statements.end());
    for (auto &[parent, list] : decl->body.nodeStatements)
      list.erase(std::remove_if(list.begin(), list.end(), shadows), list.end());
    for (const auto &st : statements)
      if (st.kind == runtime::ProtoBodyStatement::Kind::Proto) visitDecl(st.proto);
    for (const auto &[parent, list] : decl->body.nodeStatements)
      for (const auto &st : list)
        if (st.kind == runtime::ProtoBodyStatement::Kind::Proto) visitDecl(st.proto);
    for (auto &nested : decl->body.nestedInstances) visitInst(nested);
  };
  for (const auto &decl : decls) visitDecl(decl);
  for (runtime::ProtoInstance &inst : doc.scene.protoInstances) visitInst(inst);
  for (const auto &root : doc.scene.rootNodes) visitNode(root);
}

} // namespace

void stripUtf8Bom(std::string &s) {
  if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF &&
      static_cast<unsigned char>(s[1]) == 0xBB &&
      static_cast<unsigned char>(s[2]) == 0xBF)
    s.erase(0, 3);
}

std::unique_ptr<X3DReader> makeReader(Encoding enc) {
  switch (enc) {
  case Encoding::XML:
    return std::make_unique<XmlReaderAdapter>();
  case Encoding::ClassicVRML:
    return std::make_unique<ClassicVrmlReader>();
  case Encoding::VRML97:
    return std::make_unique<Vrml97Reader>();
  case Encoding::JSON:
    return std::make_unique<JsonReader>();
  case Encoding::Unknown:
  default:
    return nullptr;
  }
}

static runtime::X3DDocument
parseDocumentImpl(const std::string &text, Encoding hint,
              const std::string &baseUrl,
              const ProtoDeclarationResolver &resolver,
              const runtime::InlineResolver &inlineResolver,
              const std::string &confineRoot, const std::string &documentUrl = {},
              bool fetched = false) {
  // Establish the confinement root (ADR-0038) for the default resolvers
  // on the outermost entry; nested re-parses inherit it. When reached via
  // parseFile the root is already set (so this is a no-op); a direct
  // parseDocument call from a tool handling a trusted content tree passes the
  // tree root here.
  const bool outermostConfine = detail::activeConfineRoot().empty();
  struct ConfineRootScope {
    bool owns;
    ~ConfineRootScope() {
      if (owns)
        detail::activeConfineRoot().clear();
    }
  } confineScope{outermostConfine};
  struct OpenDocument {
    OpenDocument() { ++openDocuments; }
    ~OpenDocument() { --openDocuments; }
  } openDocument;
  if (outermostConfine && !(confineRoot.empty() && baseUrl.empty()))
    detail::activeConfineRoot() = !confineRoot.empty() ? confineRoot : baseUrl;
  std::string stripped;
  const bool packed = isGzip(text);
  if (packed) {
    const auto remaining = activeSession->limits.maxInputBytes - activeSession->bytes;
    stripped = inflateGzip(text, std::min(remaining, kMaxDecompressedBytes));
    activeSession->spend(stripped.size());
  }
  // Strip a leading UTF-8 BOM up front so every reader sees BOM-free bytes. The
  // bundled XmlLite byte-level parser does not skip a BOM (it expects '<' or
  // ASCII space at the head), so a BOM-prefixed XML document would otherwise be
  // rejected with "expected root element". Sniffing already ignores a BOM, so
  // doing this first is harmless and idempotent.
  // Copy only when there is a BOM to strip; big documents stay single-copy.
  const bool bom = (packed ? stripped : text).starts_with("\xEF\xBB\xBF");
  if (bom) {
    if (!packed) stripped = text;
    stripUtf8Bom(stripped);
  }
  const std::string &body = packed || bom ? stripped : text;
  Encoding enc = hint;
  if (enc == Encoding::Unknown)
    enc = sniffByContent(body);
  std::unique_ptr<X3DReader> reader = makeReader(enc);
  if (!reader)
    throw std::runtime_error(
        "parseDocument: could not determine X3D encoding from content");
  std::vector<ValueDiagnostic> valueDiagnostics;
  runtime::X3DDocument doc = [&] {
    ValueDiagnosticScope valueScope(valueDiagnostics);
    return reader->readDocument(body);
  }();
  for (const auto &d : valueDiagnostics)
    doc.readerWarnings.push_back(
        {runtime::ReaderWarning::Kind::Value, d.message(), d.preserved, {}, d.line});
  // Strings keep malformed bytes as read; the writers replace each with U+FFFD.
  if (const auto bad = utf8::firstInvalid(body); bad != std::string_view::npos) {
    runtime::ReaderWarning warning{
        runtime::ReaderWarning::Kind::Value,
        "input is not valid UTF-8 from byte offset " + std::to_string(bad) +
            "; writers replace each malformed byte with U+FFFD"};
    runtime::setWarningLine(warning, SourceLines(body).lineAt(bad));
    doc.readerWarnings.push_back(std::move(warning));
  }
  validateUnits(doc);
  const auto sourceFeatures = snapshotSourceProvenance(
      doc, baseUrl, includedFiles > 0 || openDocuments > 1 || fetched);
  for (auto &warning : doc.readerWarnings) {
    if (!warning.resource.present()) continue;
    warning.resource.sourceUrl = baseUrl;
    warning.resource.url = documentUrl;
  }
  if (!documentUrl.empty())
    for (const auto &declaration : doc.scene.protoDeclarations)
      declaration->sourceDocumentUrl = documentUrl;
  // ADR-0033: drop any PROTO/EXTERNPROTO that reuses a built-in node name (the
  // built-in keeps precedence) before instances are expanded against it.
  if (sourceFeatures.hasProtos) quarantineBuiltinShadowingProtos(doc);
  // Authored nodes and fields newer than the declared version (ADR-0077). Run
  // before expansion so only authored content counts, not PROTO/Inline output.
  runtime::collectVersionWarnings(doc);
  // Defaults that changed between versions take the declared version's value
  // (TextureProjector.upVector, SpotLight.beamWidth).
  if (sourceFeatures.hasVersionedDefault) runtime::applyVersionDefaults(doc);
  // Surface out-of-range values the lenient readers kept (structured channel;
  // parseFile flows through here, so this is the single collection site).
  const auto angleUnit = std::ranges::find_if(doc.head.units, [](const auto &unit) {
    return unit.category == "angle";
  });
  const double angleScale = angleUnit == doc.head.units.end() ? 1.0 : angleUnit->conversionFactor;
  runtime::collectRangeWarnings(doc.scene.rootNodes, doc.rangeWarnings,
                                &doc.scene.authoredScalarFields, angleScale);
  // Expand captured PROTO/EXTERNPROTO instances after range-warning collection,
  // splicing primaries into their parent slots. Local PROTOs always expand;
  // EXTERN instances resolve through `resolver` (default: sibling-file lookup).
  // An instance can also sit where the provenance walk does not go: in an
  // author field, or under an unknown node.
  if (sourceFeatures.hasProtos || sourceFeatures.hasOpaqueNode ||
      doc.scene.authorFields->hasNodeFields())
    runtime::expandScene(doc.scene, resolver, baseUrl, doc.protoWarnings);
  // PROTO expansion can introduce Inlines even when the authored graph has
  // none. Otherwise the provenance walk already checked for Inline sites.
  if (sourceFeatures.hasProtos || sourceFeatures.hasInlines)
    runtime::expandInlines(doc.scene, inlineResolver, baseUrl, doc.inlineWarnings);
  // Bind IMPORT names to retained Inline exports before resolving ROUTEs.
  runtime::wireInlineImports(doc.scene);
  doc.scene.resolveRoutes();
  return doc;
}

runtime::X3DDocument parseDocument(
    const std::string &text, Encoding hint, const std::string &baseUrl,
    const ProtoDeclarationResolver &resolver,
    const runtime::InlineResolver &inlineResolver,
    const std::string &confineRoot, const ParseLimits &limits) {
  ParseScope scope(limits);
  activeSession->spend(text.size());
  return scope.finish(
      parseDocumentImpl(text, hint, baseUrl, resolver, inlineResolver, confineRoot));
}

void detail::requireX3D(const runtime::X3DDocument &doc, const std::string &source) {
  if (!doc.rootMissing) return;
  const auto &scene = doc.scene;
  // Text of another format can still read as nodes of an unknown type, as a
  // style sheet's `body { ... }` does.
  const bool content = !scene.protoDeclarations.empty() || !scene.externProtoDeclarations.empty() ||
      std::any_of(scene.rootNodes.begin(), scene.rootNodes.end(), [](const auto &node) {
        return node && !dynamic_cast<const runtime::UnknownNode *>(node.get());
      });
  if (!content) throw std::runtime_error("not an X3D document: " + source);
}

runtime::X3DDocument detail::parseFetchedDocument(
    const std::string &text, Encoding hint, const std::string &baseUrl,
    const std::string &documentUrl, const ProtoDeclarationResolver &resolver,
    const runtime::InlineResolver &inlineResolver) {
  ParseScope scope(LoadLimitsScope::current());
  activeSession->spend(text.size());
  return scope.finish(parseDocumentImpl(text, hint, baseUrl, resolver, inlineResolver, {}, documentUrl,
                                        /*fetched=*/true));
}

static std::shared_ptr<runtime::ProtoDeclaration>
loadLocalProto(const std::vector<std::string> &urls, const std::string &baseUrl,
               const ProtoFileObserver &observer) {
  static thread_local std::vector<std::string> activeFiles;
  for (const std::string &u : urls) {
    std::string url = u, frag;
    if (auto h = url.find('#'); h != std::string::npos) {
      frag = url.substr(h + 1);
      url = url.substr(0, h);
    }
    if (url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0 ||
        url.rfind("urn:", 0) == 0)
      continue; // embedder override territory; default resolver stays local
    // Reject absolute paths and root escapes; canonical paths give stable cycle keys.
    // See docs/wiki/explanation/decisions/0038-local-resolver-path-confinement.md (ADR-0038).
    auto confined =
        confineLocalFile(url, baseUrl, detail::activeConfineRoot());
    if (!confined)
      continue; // absolute / escaping / not a regular file -> skip this candidate
    const std::string path = std::move(*confined);
    if (std::find(activeFiles.begin(), activeFiles.end(), path) !=
        activeFiles.end())
      continue; // cycle: this file is already being resolved up the stack
    ActiveFileGuard guard(activeFiles, path);
    std::shared_ptr<runtime::ProtoDeclaration> found;
    try {
      runtime::X3DDocument sub = parseFile(path, "", LoadLimitsScope::current());
      if (!frag.empty())
        found = sub.scene.findProto(frag);
      else if (!sub.scene.protoDeclarations.empty())
        found = sub.scene.protoDeclarations.front();
      if (found) {
        if (observer) observer(path, sub);
        for (auto &warning : sub.readerWarnings) {
          if (!warning.resource.isAuthoredDocumentError()) continue;
          found->sourceWarnings.push_back({runtime::ProtoWarning::Kind::SourceWarning,
              {}, path + ": " + warning.detail, std::move(warning.resource)});
        }
        for (auto &warning : sub.protoWarnings)
          if (warning.resource.isAuthoredDocumentError())
            found->sourceWarnings.push_back(std::move(warning));
        for (auto &warning : sub.inlineWarnings)
          if (warning.resource.isAuthoredDocumentError())
            found->sourceWarnings.push_back({runtime::ProtoWarning::Kind::SourceWarning,
                {}, std::move(warning.detail), std::move(warning.resource)});
      }
    } catch (const ParseResourceLimitError &) {
      throw;
    } catch (const std::bad_alloc &) {
      throw; // out of memory is fatal, not a lenient candidate failure
    } catch (const FileReadError &) {
      // lenient: a file that cannot be read is as good as missing
    } catch (const std::exception &error) {
      runtime::LoadFailureScope::note(u, error.what()); // lenient: try the next candidate url
    }
    if (found)
      return found;
  }
  return nullptr;
}

std::shared_ptr<runtime::ProtoDeclaration>
localFileProtoResolver(const std::vector<std::string> &urls, const std::string &baseUrl) {
  return loadLocalProto(urls, baseUrl, {});
}

ProtoDeclarationResolver makeLocalFileProtoResolver(ProtoFileObserver observer) {
  return [observer = std::move(observer)](const auto &urls, const auto &baseUrl) {
    return loadLocalProto(urls, baseUrl, observer);
  };
}

namespace {

// The batch keeps a clone made with no meter, so the first use is not charged
// twice. A copy that would charge more nodes than the parse did is not kept.
std::shared_ptr<const runtime::Scene> keepInlineParse(const runtime::Scene &parsed,
                                                      std::size_t parsedNodes) {
  struct Unmetered {
    parse_meter::Meter *meter = std::exchange(parse_meter::active(), nullptr);
    ~Unmetered() { parse_meter::active() = meter; }
  } unmetered;
  if (!runtime::canCloneInlineScene(parsed)) return nullptr;
  std::size_t nodes = 0;
  auto kept = runtime::cloneInlineScene(parsed, &nodes);
  return nodes <= parsedNodes ? std::move(kept) : nullptr;
}

// Charge what parsing the document again would charge, then copy it.
std::shared_ptr<runtime::Scene> reuseInlineParse(const runtime::InlineLoadBatch::Entry &entry) {
  ParseScope scope(LoadLimitsScope::current());
  activeSession->spend(entry.bytes);
  std::size_t nodes = 0;
  auto copy = runtime::cloneInlineScene(*entry.scene, &nodes);
  for (; nodes < entry.nodes; ++nodes) parse_meter::chargeNode();
  return copy;
}

} // namespace

// A url inside a loaded file that gave nothing: missing, unreadable or a cycle.
static bool isLoadFailure(const runtime::extract::ResourceDiagnostic &resource) {
  using Reason = runtime::extract::ResourceDiagnostic::Reason;
  return resource.field == "url" &&
         (resource.reason == Reason::Unresolved || resource.reason == Reason::Malformed ||
          resource.reason == Reason::Unsupported || resource.reason == Reason::Cycle);
}

static std::string nestedDetail(const std::string &path, const std::string &name,
                                const std::string &detail) {
  return path + ": " + (name.empty() ? "" : name + ": ") + detail;
}

void detail::keepChildWarnings(runtime::X3DDocument &sub, const std::string &path) {
  using Kind = runtime::InlineWarning::Kind;
  using Reason = runtime::extract::ResourceDiagnostic::Reason;
  auto &kept = sub.scene.pendingInlineWarnings;
  // Every instance of an EXTERNPROTO repeats what is wrong with it: once is enough.
  std::unordered_set<std::string> texts;
  const auto keepOnce = [&](std::string detail, runtime::extract::ResourceDiagnostic &resource) {
    if (texts.insert(detail).second)
      kept.push_back({Kind::SourceWarning, {}, std::move(detail), std::move(resource)});
  };
  for (auto &warning : sub.readerWarnings)
    if (warning.resource.isAuthoredDocumentError())
      kept.push_back({Kind::SourceWarning, {}, path + ": " + warning.detail, std::move(warning.resource)});
  for (auto &warning : sub.inlineWarnings)
    if (warning.kind == Kind::CapabilityMismatch) {
      kept.push_back({Kind::SourceWarning, {}, nestedDetail(path, warning.inlineDEF, warning.detail),
                      std::move(warning.resource)});
    } else if (warning.resource.reason == Reason::CapabilityMismatch ||
               warning.resource.reason == Reason::InterfaceMismatch ||
               warning.resource.isAuthoredDocumentError()) {
      kept.push_back(std::move(warning));
    } else if (isLoadFailure(warning.resource)) {
      keepOnce(warning.kind == Kind::SourceWarning
                   ? std::move(warning.detail)
                   : nestedDetail(path, warning.inlineDEF, warning.detail),
               warning.resource);
    }
  for (auto &warning : sub.protoWarnings) {
    const auto reason = warning.resource.reason;
    if (isLoadFailure(warning.resource) || reason == Reason::CapabilityMismatch ||
        reason == Reason::InterfaceMismatch || warning.resource.isAuthoredDocumentError())
      keepOnce(warning.kind == runtime::ProtoWarning::Kind::SourceWarning
                   ? std::move(warning.detail)
                   : nestedDetail(path, warning.instanceName, warning.detail),
               warning.resource);
  }
}

static std::shared_ptr<runtime::Scene>
loadLocalInline(const std::vector<std::string> &urls, const std::string &baseUrl,
                const std::string &confineRoot) {
  static thread_local std::vector<std::string> activeFiles;
  std::string cycle;
  for (const std::string &u : urls) {
    std::string url = u;
    if (auto h = url.find('#'); h != std::string::npos)
      url = url.substr(0, h);
    if (url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0 ||
        url.rfind("urn:", 0) == 0)
      continue;
    auto confined =
        confineLocalFile(url, baseUrl, confineRoot);
    if (!confined)
      continue; // absolute / escaping / not a regular file -> skip this candidate
    const std::string path = std::move(*confined);
    if (std::find(activeFiles.begin(), activeFiles.end(), path) !=
        activeFiles.end()) {
      cycle = url; // this file is already being resolved up the stack
      continue;
    }
    ActiveFileGuard guard(activeFiles, path);
    // Inlines of one pass that name this file share one parse (ADR-0115).
    auto *batch = runtime::InlineLoadBatch::active();
    const std::string key = batch ? confineRoot + '\n' + path : std::string();
    const runtime::InlineLoadBatch::Entry *shared = nullptr;
    if (batch)
      if (const auto it = batch->entries.find(key); it != batch->entries.end() &&
          it->second.scene && it->second.metered == (activeSession != nullptr))
        shared = &it->second;
    std::shared_ptr<runtime::Scene> result;
    try {
      if (shared) {
        result = reuseInlineParse(*shared);
        return result;
      }
      const std::size_t bytesBefore = activeSession ? activeSession->bytes : 0;
      const std::size_t nodesBefore = activeSession ? activeSession->meter.counts.nodes : 0;
      runtime::X3DDocument sub =
          parseFile(path, confineRoot, LoadLimitsScope::current()); // recurses (expands sub-Inlines)
      detail::requireX3D(sub, path);
      detail::keepChildWarnings(sub, path);
      result = std::make_shared<runtime::Scene>(std::move(sub.scene));
      if (batch && !batch->entries.contains(key)) {
        runtime::InlineLoadBatch::Entry entry;
        entry.metered = activeSession != nullptr;
        entry.bytes = activeSession ? activeSession->bytes - bytesBefore : 0;
        entry.nodes = activeSession ? activeSession->meter.counts.nodes - nodesBefore
                                    : sub.parseStats.nodes;
        entry.scene = keepInlineParse(*result, entry.nodes);
        batch->entries.emplace(key, std::move(entry));
      }
    } catch (const ParseResourceLimitError &) {
      throw;
    } catch (const std::bad_alloc &) {
      throw; // out of memory is fatal, not a lenient candidate failure
    } catch (const FileReadError &) {
      // lenient: a file that cannot be read is as good as missing
    } catch (const std::exception &error) {
      runtime::LoadFailureScope::note(u, error.what()); // lenient: try the next candidate url
    }
    if (result)
      return result;
  }
  if (!cycle.empty())
    throw runtime::InlineCycleError("Inline cycle rejected: " + cycle, cycle);
  return nullptr;
}

std::shared_ptr<runtime::Scene>
localFileInlineResolver(const std::vector<std::string> &urls,
                        const std::string &baseUrl) {
  return loadLocalInline(urls, baseUrl, detail::activeConfineRoot());
}

runtime::InlineResolver makeLocalFileInlineResolver(std::string confineRoot) {
  return [root = std::move(confineRoot)](const auto &urls, const auto &baseUrl) {
    return loadLocalInline(urls, baseUrl, root);
  };
}

runtime::X3DDocument parseFile(const std::string &path,
                               const std::string &confineRoot, const ParseLimits &limits) {
  return parseFile(path, confineRoot, limits, localFileProtoResolver, localFileInlineResolver);
}

runtime::X3DDocument parseFile(const std::string &path, const std::string &confineRoot,
                               const ParseLimits &limits,
                               const ProtoDeclarationResolver &resolver,
                               const runtime::InlineResolver &inlineResolver) {
  ParseScope scope(limits);
  // Establish the confinement root on the outermost call; inner resolver-driven
  // re-parses (activeConfineRoot already set) inherit it and restore nothing.
  const bool outermostConfine = detail::activeConfineRoot().empty();
  struct ConfineRootScope {
    bool owns;
    ~ConfineRootScope() {
      if (owns)
        detail::activeConfineRoot().clear();
    }
  } confineScope{outermostConfine};

  // The session's copy is the only one: an uncompressed, BOM-free file is
  // parsed in place, others are rewritten into `decoded`.
  const std::string *source = nullptr;
  if (const auto cached = activeSession->files.find(path); cached != activeSession->files.end()) {
    activeSession->spend(cached->second.size()); // each use still counts as input
    source = &cached->second;
  } else {
    std::ifstream in(runtime::utf8Path(path), std::ios::binary);
    if (!in)
      throw FileReadError("parseFile: cannot open file: " + path);
    std::string read;
    char chunk[8192];
    while (in.read(chunk, sizeof(chunk)) || in.gcount()) {
      const auto count = static_cast<std::size_t>(in.gcount());
      activeSession->spend(count); // check before growing the input buffer
      read.append(chunk, count);
    }
    if (in.bad()) throw FileReadError("parseFile: read failed: " + path);
    ++activeSession->meter.counts.fileReads;
    source = &activeSession->files.emplace(path, std::move(read)).first->second;
  }
  std::string decoded;
  // Inflate first: sniffByExtension already strips .gz/.gzip and the inflated
  // bytes content-sniff correctly, so no further branching is needed below.
  if (isGzip(*source)) {
    const auto remaining = activeSession->limits.maxInputBytes - activeSession->bytes;
    decoded = inflateGzip(*source, std::min(remaining, kMaxDecompressedBytes));
    activeSession->spend(decoded.size());
    source = &decoded;
  }
  // Strip a leading UTF-8 BOM before sniffing/dispatch (see stripUtf8Bom). This
  // covers every encoding at the front door; parseDocument also strips, so this
  // is belt-and-suspenders and keeps sniff(path, bytes) BOM-insensitive.
  if (source->starts_with("\xEF\xBB\xBF")) {
    if (source != &decoded) decoded = *source;
    stripUtf8Bom(decoded);
    source = &decoded;
  }
  const std::string &bytes = *source;
  Encoding enc = sniff(path, bytes);
  if (enc == Encoding::Unknown)
    throw std::runtime_error("parseFile: could not determine X3D encoding: " +
                             path);
  // Derive the base directory so relative EXTERNPROTO urls resolve against the
  // source file's location rather than the process cwd.
  // Generic ('/') spellings: these are URLs in diagnostics and base URLs, on
  // Windows too.
  const auto base = runtime::genericPathText(runtime::utf8Path(path).parent_path());
  // Default the confinement root to this top-level file's directory (secure
  // per-file default) unless a trusted caller widened it. `.` when base is
  // empty (a bare filename) so the root is never the empty "fall back to
  // baseUrl" key.
  if (outermostConfine)
    detail::activeConfineRoot() =
        !confineRoot.empty() ? confineRoot
                             : (base.empty() ? std::string(".") : base);
  std::error_code canonicalError;
  const auto canonical = std::filesystem::weakly_canonical(runtime::utf8Path(path), canonicalError);
  const auto documentUrl = canonicalError ? path : runtime::genericPathText(canonical);
  return scope.finish(parseDocumentImpl(bytes, enc, base, resolver, inlineResolver, {}, documentUrl));
}

namespace {

template <class Parse> LoadResult load(Parse &&parse) {
  LoadResult result;
  try {
    result.document = parse();
    const auto &pending = result.document.scene.pendingExternProtos;
    if (!pending.empty()) {
      result.status = LoadResult::Status::Pending;
      result.message = "EXTERNPROTO declarations pending:";
      for (const auto &url : pending) result.message += " " + url;
    }
  } catch (const FileReadError &e) {
    result = {LoadResult::Status::IoError, e.what(), {}};
  } catch (const OperationCancelled &e) {
    result = {LoadResult::Status::Cancelled, e.what(), {}};
  } catch (const ParseResourceLimitError &e) {
    result = {LoadResult::Status::LimitExceeded, e.what(), {}};
  } catch (const std::length_error &e) {
    result = {LoadResult::Status::LimitExceeded, e.what(), {}};
  } catch (const std::bad_alloc &) {
    throw;
  } catch (const ParseError &e) {
    result = {LoadResult::Status::ParseError, e.what(), {}, e.line()};
  } catch (const std::exception &e) {
    result = {LoadResult::Status::ParseError, e.what(), {}};
  }
  return result;
}

} // namespace

const char *loadStatusName(LoadResult::Status status) {
  switch (status) {
  case LoadResult::Status::Ok: return "ok";
  case LoadResult::Status::IoError: return "io-error";
  case LoadResult::Status::ParseError: return "parse-error";
  case LoadResult::Status::LimitExceeded: return "limit-exceeded";
  case LoadResult::Status::Cancelled: return "cancelled";
  case LoadResult::Status::Pending: return "pending";
  }
  return "parse-error";
}

LoadResult loadFile(const std::string &path, const std::string &confineRoot,
                    const ParseLimits &limits) {
  return load([&] { return parseFile(path, confineRoot, limits); });
}

LoadResult loadFile(const std::string &path, const std::string &confineRoot,
                    const ParseLimits &limits, const ProtoDeclarationResolver &resolver,
                    const runtime::InlineResolver &inlineResolver) {
  return load([&] { return parseFile(path, confineRoot, limits, resolver, inlineResolver); });
}

LoadResult loadDocument(const std::string &text, Encoding hint, const std::string &baseUrl,
                        const ParseLimits &limits) {
  return load([&] {
    return parseDocument(text, hint, baseUrl, localFileProtoResolver, localFileInlineResolver,
                         "", limits);
  });
}

LoadResult loadDocument(const std::string &text, Encoding hint, const std::string &baseUrl,
                        const ProtoDeclarationResolver &resolver,
                        const runtime::InlineResolver &inlineResolver,
                        const ParseLimits &limits) {
  return load([&] {
    return parseDocument(text, hint, baseUrl, resolver, inlineResolver, "", limits);
  });
}

namespace {

runtime::X3DDocument parseText(const std::string &text, const ParseLimits &limits,
                               runtime::ModelCapabilities containing,
                               const runtime::SceneTextFactory::References &references) {
  std::string source = text;
  stripUtf8Bom(source);
  const auto first = source.find_first_not_of(" \t\r\n");
  if (first == std::string::npos)
    throw std::runtime_error("createX3DFromString: empty text");
  Encoding encoding = Encoding::Unknown;
  bool fragment = false;
  if (source[first] == '<') {
    encoding = Encoding::XML;
    fragment = source.find("<X3D") == std::string::npos;
  } else if (source[first] == '{') {
    encoding = Encoding::JSON;
  } else if (source[first] != '#') {
    encoding = Encoding::ClassicVRML;
    fragment = true;
  }
  if (fragment) {
    const auto scope = containing.limitsReferences() ? containing : runtime::ModelCapabilities{};
    const auto version = scope.version.value_or(x3d::core::X3DVersion{4, 1});
    const auto token = std::to_string(version.major) + "." + std::to_string(version.minor);
    const auto profile = runtime::toString(scope.profile.value_or(runtime::Profile::Full));
    if (encoding == Encoding::XML)
      source = "<X3D profile='" + profile + "' version='" + token + "'><Scene>" + source +
               "</Scene></X3D>";
    else
      source.insert(0, "#X3D V" + token + " utf8 " + std::string(VrmlTokenizer::fragmentHeader) +
                           "\nPROFILE " + profile + " ");
  }
  // Text created at run time reads only what the caller's resolver gives it. Its
  // Inlines load once they are in the scene.
  const ProtoDeclarationResolver noProtos =
      [](const std::vector<std::string> &, const std::string &) {
        return ProtoDeclarationResolver::result_type{};
      };
  const runtime::InlineResolver noInlines =
      [](const std::vector<std::string> &, const std::string &) {
        return runtime::InlineResolver::result_type{};
      };
  runtime::X3DDocument doc =
      parseDocument(source, encoding, references.baseUrl,
                    references.protos ? references.protos : noProtos, noInlines, "", limits);
  if (containing.limitsReferences()) {
    const bool inherited = fragment ||
        (!doc.scene.sourceProfile && source.compare(first, 5, "#VRML") == 0);
    if (!inherited) {
      if (!doc.scene.sourceProfile)
        throw std::invalid_argument("scene creation requires an X3D profile declaration");
      const auto missing = runtime::modelComponentShortfalls(containing,
          {doc.scene.sourceProfile, doc.scene.sourceVersion, doc.scene.sourceComponents});
      if (!missing.empty())
        throw std::invalid_argument("scene creation exceeds containing X3D capabilities: " +
            missing.front().name + ":" + std::to_string(missing.front().level));
    }
    // Fragments and legacy VRML97 use the containing declarations.
    const auto profile = inherited ? *containing.profile : doc.profile;
    const auto components = inherited ? containing.components
                                      : std::span<const runtime::Component>(doc.head.components);
    const auto edition = inherited ? containing.version : doc.scene.sourceVersion;
    const auto undeclared = runtime::profileShortfalls(doc.scene, profile, components, edition);
    if (!undeclared.empty())
      throw std::invalid_argument("scene content exceeds declared X3D capabilities: " +
          undeclared.front().component + ":" + std::to_string(undeclared.front().level));
  }
  return doc;
}

bool hasNodes(const runtime::X3DDocument &doc) {
  return std::any_of(doc.scene.rootNodes.begin(), doc.scene.rootNodes.end(),
                     [](const auto &node) { return bool(node); });
}

} // namespace

// ISO/IEC 19775-2 6.3.16. A recovery that kept the content (a child moved to
// `children`, an assumed header) stays accepted, except an unknown node type.
std::vector<runtime::SceneTextProblem> sceneTextProblems(const runtime::X3DDocument &doc) {
  using Kind = runtime::ReaderWarning::Kind;
  std::vector<runtime::SceneTextProblem> out;
  for (const auto &w : doc.readerWarnings) {
    const bool lost = !w.preserved && (w.kind == Kind::UnknownField || w.kind == Kind::Value ||
                                       w.kind == Kind::Syntax);
    if (lost || w.kind == Kind::UnknownNode || w.kind == Kind::CyclicUse) out.push_back({w.line, w.detail});
  }
  for (const auto &w : doc.protoWarnings)
    if (w.kind == runtime::ProtoWarning::Kind::MissingDeclaration)
      out.push_back({w.line, "ProtoInstance '" + w.instanceName + "' has no declaration"});
  return out;
}

runtime::X3DDocument parseSceneText(const std::string &text, const ParseLimits &limits,
                                    runtime::ModelCapabilities containing,
                                    const runtime::SceneTextFactory::References &references) {
  auto doc = parseText(text, limits, containing, references);
  if (!hasNodes(doc))
    throw runtime::SceneTextFactory::NoNodes("createX3DFromString: the text contains no nodes");
  return doc;
}

runtime::SceneTextFactory::Simple makeStringSceneFactory() {
  const auto parse = [](const std::string &text, const Budget &budget, runtime::ModelCapabilities containing,
                        const runtime::SceneTextFactory::References &references) {
    ParseLimits limits;
    limits.budget = budget;
    runtime::X3DDocument doc = parseText(text, limits, containing, references);
    if (!hasNodes(doc) && doc.scene.protoDeclarations.empty() && doc.scene.externProtoDeclarations.empty())
      throw runtime::SceneTextFactory::NoNodes("createX3DFromString: the text contains no nodes");
    runtime::SceneTextFactory::Content content;
    for (const auto &node : doc.scene.rootNodes)
      if (node)
        content.roots.push_back(node);
    for (const auto &[name, node] : doc.scene.defs)
      if (node)
        content.names.emplace(name, node);
    for (auto &problem : sceneTextProblems(doc)) content.problems.push_back(std::move(problem.message));
    for (const auto &w : doc.protoWarnings)
      if (w.kind == runtime::ProtoWarning::Kind::UnresolvedExtern)
        content.unresolved.push_back("EXTERNPROTO " + w.instanceName + " could not be loaded: " + w.detail);
    content.scene = std::make_shared<runtime::Scene>(std::move(doc.scene));
    return content;
  };
  return runtime::SceneTextFactory::withNames(parse);
}

runtime::X3DDocument documentFromNodes(
    const std::vector<std::shared_ptr<x3d::nodes::X3DNode>> &roots,
    std::shared_ptr<runtime::DynamicFieldStore> authorFields,
    const std::string &baseUrl, const ProtoDeclarationResolver &protoResolver,
    const runtime::InlineResolver &inlineResolver, const ParseLimits &limits) {
  runtime::X3DDocument source;
  source.profile = runtime::Profile::Full;
  if (authorFields) source.scene.authorFields = std::move(authorFields);
  for (const auto &node : roots)
    if (node) source.scene.rootNodes.push_back(node);
  const std::string text = XmlWriter{}.writeDocument(source);
  return parseDocument(text, Encoding::XML, baseUrl, protoResolver, inlineResolver, "",
                       limits);
}

} // namespace x3d::codec
