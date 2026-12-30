#include "ValidateInternal.hpp"
#include "HAnimNames.hpp"
#include "RouteDiagnostics.hpp"
#include "X3DVersionFit.hpp"
#include "x3d/core/X3Denums.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"

#include <algorithm>
#include <any>
#include <map>
#include <string>
#include <unordered_set>
#include <set>
#include <utility>
#include <vector>

namespace x3d::runtime {

using namespace validation_detail;

std::string_view categoryName(DiagnosticCategory category) {
  switch (category) {
  case Category::Range: return "range";
  case Category::Proto: return "proto";
  case Category::Inline: return "inline";
  case Category::UnknownNode: return "node";
  case Category::Value: return "value";
  case Category::CyclicUse: return "use";
  case Category::Version: return "version";
  case Category::ProfileToken:
  case Category::ProfileExceeded: return "profile";
  case Category::Route: return "route";
  case Category::DuplicateMeta: return "dup-meta";
  case Category::UnusedProto: return "unused-proto";
  case Category::IfsCoordIndex: return "ifs-coord-index";
  case Category::IlsCoordIndex: return "ils-coord-index";
  case Category::HAnim: return "hanim";
  case Category::DefName: return "def";
  case Category::UnknownField: return "field";
  case Category::Syntax: return "syntax";
  case Category::ProfileLimit: return "limit";
  case Category::Asset: return "asset";
  case Category::Hint: return "hint";
  }
  return "unknown";
}

std::string_view severityName(DiagnosticSeverity severity) {
  switch (severity) {
  case Severity::Warning: return "warning";
  case Severity::Error: return "error";
  case Severity::Hint: return "hint";
  }
  return "unknown";
}

namespace {

// --- reader diagnostics ------------------------------------------------------

void readerDiagnostics(const X3DDocument &doc, Diagnostics &out) {
  using Reason = extract::ResourceDiagnostic::Reason;
  const auto authoredError = [&](const auto &warning) {
    if (!warning.resource.isAuthoredDocumentError()) return false;
    const auto category = warning.resource.isAuthoredNameConflict() ? Category::DefName
                        : warning.resource.isAuthoredRouteOrderError() ? Category::Route
                        : warning.resource.isAuthoredProtoFieldNameError() ? Category::Proto
                        : Category::Syntax;
    add(out, category, Severity::Error, warning.detail, &warning.resource, warning.line);
    return true;
  };
  const bool requireDeclaredProto = parseX3DVersion(doc.version) == core::X3DVersion{4, 0};
  const auto isProtoError = [requireDeclaredProto](const auto &resource) {
    if (resource.reason == Reason::InterfaceMismatch) return true;
    if (resource.nodeType == "ProtoInstance")
      return requireDeclaredProto && resource.reason == Reason::Unresolved;
    if (resource.nodeType == "ProtoDeclare" || resource.nodeType == "ExternProtoDeclare")
      return resource.reason == Reason::Cycle ||
             (resource.reason == Reason::Malformed && resource.field == "name");
    return false;
  };
  for (const auto &w : doc.rangeWarnings) add(out, Category::Range, Severity::Warning, w.message(), nullptr, w.line);
  for (const auto &w : doc.protoWarnings) {
    if (w.resource.reason == Reason::CapabilityMismatch) continue;
    if (authoredError(w)) continue;
    const auto severity = isProtoError(w.resource) ? Severity::Error : Severity::Warning;
    add(out, Category::Proto, severity, w.instanceName + ": " + w.detail, &w.resource, w.line);
  }
  for (const auto &w : doc.inlineWarnings) {
    if (w.resource.reason == Reason::CapabilityMismatch) continue;
    if (authoredError(w)) continue;
    if (isProtoError(w.resource)) {
      add(out, Category::Proto, Severity::Error, w.resource.nodeDEF + ": " + w.detail, &w.resource, w.line);
      continue;
    }
    std::string message = w.detail;
    // A SourceWarning names the loaded file instead.
    if (w.kind != InlineWarning::Kind::SourceWarning)
      message = (w.resource.nodeType.empty() ? "Inline" : w.resource.nodeType) +
                (w.inlineDEF.empty() ? "" : " '" + w.inlineDEF + "'") + ": " + message;
    add(out, Category::Inline, Severity::Warning, std::move(message), &w.resource, w.line);
  }
  // Content newer than the declared version is an error, like a profile
  // exceedance: the document is not valid X3D at the version it declares.
  for (const auto &w : doc.readerWarnings) {
    using Kind = ReaderWarning::Kind;
    if (authoredError(w)) continue;
    const Category category = w.kind == Kind::UnknownNode    ? Category::UnknownNode
                              : w.kind == Kind::Value        ? Category::Value
                              : w.kind == Kind::CyclicUse    ? Category::CyclicUse
                              : w.kind == Kind::Version      ? Category::Version
                              : w.kind == Kind::UnknownField ? Category::UnknownField
                              : w.kind == Kind::Syntax       ? Category::Syntax
                                                             : Category::ProfileToken;
    add(out, category, w.kind == Kind::Version ? Severity::Error : Severity::Warning, w.detail,
        nullptr, w.line);
  }
}

// --- duplicate <meta> --------------------------------------------------------

void duplicateMeta(const X3DDocument &doc, Diagnostics &out) {
  const auto &metas = doc.head.meta;
  for (size_t i = 0; i < metas.size(); ++i)
    for (size_t j = i + 1; j < metas.size(); ++j)
      if (metas[i].name == metas[j].name && metas[i].content == metas[j].content)
        add(out, Category::DuplicateMeta, Severity::Warning,
            "duplicate <meta name='" + metas[i].name + "' content='" + metas[i].content + "'/>");
}

// --- routes ---------------------------------------------------------------------

void routes(const X3DDocument &doc, Diagnostics &out) {
  const Scene &scene = doc.scene;
  if (scene.routes.empty() && scene.resolvedProtoRoutes.empty() &&
      scene.resolvedInlineRoutes.empty())
    return;
  // Binding writes the route endpoints, so it runs on a copy.
  Scene copy = scene;
  for (auto &problem : routeDiagnostics(copy))
    add(out, Category::Route, Severity::Error, std::move(problem.message), nullptr, problem.line);
}

// --- HAnim ---------------------------------------------------------------------

void humanoids(const X3DDocument &doc, Diagnostics &out) {
  const auto edition = parseX3DVersion(doc.version);
  const bool legacy = edition && edition->major < 4;
  auto check = [&](const std::shared_ptr<X3DNode> &node) {
    const auto *humanoid = dynamic_cast<const x3d::nodes::HAnimHumanoid *>(node.get());
    if (!humanoid) return;
    // X3D 3.x defaults to HAnim 1.0. The generated enum can only store 2.x,
    // so check whether the reader accepted an explicit version.
    if (legacy && !doc.scene.authoredScalarFields.contains(node, "version")) return;
    const auto firstIssue = out.size();
    const auto &label = humanoid->getDEF().empty() ? humanoid->getName() : humanoid->getDEF();
    for (const auto &d : hanim::validateHAnim(*humanoid)) {
      using Kind = hanim::HAnimDiagnostic::Kind;
      const bool customName = d.kind == Kind::NonStandardJointName ||
                              d.kind == Kind::NonStandardSegmentName ||
                              d.kind == Kind::NonStandardSiteName;
      add(out, Category::HAnim, customName ? Severity::Warning : Severity::Error,
          "HAnimHumanoid" + (label.empty() ? "" : " '" + label + "'") + ": " + d.detail);
    }
    locate(out, firstIssue, *node);
  };
  std::unordered_set<const X3DNode *> seen;
  auto visit = [&](auto &&self, const std::shared_ptr<X3DNode> &node) -> void {
    if (!node || !seen.insert(node.get()).second) return;
    check(node);
    forEachChildNode(*node, [&](const auto &, const auto &child) { self(self, child); });
  };
  for (const auto &root : doc.scene.rootNodes) visit(visit, root);
  for (const auto &peer : doc.scene.protoPeerNodes) visit(visit, peer);
}

// --- profile --------------------------------------------------------------------

// §7.2.5.4. Readers retain these declarations for repair and round-tripping.
void componentDeclarations(const X3DDocument &doc, Diagnostics &out) {
  for (const auto &component : doc.head.components) {
    if (component.name.empty() || component.name.find_first_of(" \t\r\n\v\f") != std::string::npos) {
      add(out, Category::Syntax, Severity::Error, "COMPONENT requires a nonempty name without whitespace");
    }
    if (component.level < 1)
      add(out, Category::Syntax, Severity::Error,
          "COMPONENT '" + component.name + "' requires a positive level");
  }
}

// §7.2.5.3. The reader preserves an absent profile and still builds the scene
// with its fallback. Hand-built documents and unversioned fragments can use
// the authoring defaults.
void profileDeclaration(const X3DDocument &doc, bool fileHeader, Diagnostics &out) {
  const auto edition = doc.scene.sourceVersion;
  if (!doc.versionDeclared || !edition || (!fileHeader && edition->major < 4) || !doc.profileRaw.empty()) return;
  if (std::ranges::none_of(doc.readerWarnings, [](const auto &warning) {
        return warning.kind == ReaderWarning::Kind::ProfileCoerced;
      }))
    add(out, Category::ProfileToken, Severity::Error, "X3D document requires a PROFILE declaration");
}

void fileHeaderDeclaration(const X3DDocument &doc, Diagnostics &out) {
  if (!doc.fileHeaderError.empty()) {
    add(out, Category::Syntax, Severity::Error, doc.fileHeaderError);
  } else if (doc.versionDeclared) {
    constexpr auto &versions = core::EnumTokens<core::X3dVersionChoices>::values;
    if (std::ranges::find(versions, doc.version) == std::end(versions))
      add(out, Category::Version, Severity::Error, "Unsupported X3D header version '" + doc.version + "'");
  }
}

// --- DEF names ------------------------------------------------------------------

void defNames(const X3DDocument &doc, Diagnostics &out) {
  std::vector<std::string> bad;
  for (const auto &[name, node] : doc.scene.defs)
    if (!isValidDefName(name)) bad.push_back(name);
  std::sort(bad.begin(), bad.end());
  for (const auto &name : bad) {
    const auto node = doc.scene.resolve(name);
    addAt(out, node ? node->sourceLine() : 0, Category::DefName, Severity::Warning,
        "DEF '" + name + "' is not an XML Name (start with a letter or '_'; then letters, "
        "digits, '_', '.', '-')");
  }
}

// A relative path or a file: url. Other schemes (http:, data:, ecmascript:,
// java:) are not files on disk; a one-letter prefix is a drive letter.
bool isLocalFileUrl(const std::string &url) {
  const auto colon = url.find_first_of(":/?#");
  if (colon == std::string::npos || url[colon] != ':' || colon < 2) return true;
  return url.compare(0, colon, "file") == 0;
}

// ValidateOptions.assetFiles: texture, movie, sound and Script url lists whose local
// candidates all fail to resolve. Walks each loaded document once.
void missingAssetFiles(const Scene &root, const extract::ResourceResolver &resolver,
                       Diagnostics &out) {
  using Reason = extract::ResourceDiagnostic::Reason;
  std::map<std::pair<std::string, std::string>, bool> found; // (base, url) -> not failed
  std::vector<const Scene *> scopes{&root};
  std::unordered_set<const Scene *> checkedScopes;
  std::unordered_set<const X3DNode *> visited;
  // The clips that the profile check has already reported: (base, first url).
  std::set<std::pair<std::string, std::string>> reportedClips;
  for (const Diagnostic &d : out)
    if (d.resource && d.resource->reason == Reason::Unresolved && d.resource->nodeType == "AudioClip")
      reportedClips.emplace(d.resource->sourceUrl, d.resource->url);
  for (std::size_t s = 0; s < scopes.size(); ++s) {
    const Scene &scene = *scopes[s];
    if (!checkedScopes.insert(&scene).second) continue;
    for (const auto &[_, child] : scene.expandedInlineScenes)
      if (child) scopes.push_back(child.get());
    Surroundings around(scene);
    std::vector<core::SFNode> nodes(scene.rootNodes.rbegin(), scene.rootNodes.rend());
    while (!nodes.empty()) {
      auto node = std::move(nodes.back());
      nodes.pop_back();
      // Loaded Inline content is checked in its own scope, with its own base.
      if (const auto inlined = scene.expandedInlines.find(node.get());
          inlined != scene.expandedInlines.end())
        node = inlined->second;
      if (!node || !visited.insert(node.get()).second) continue;
      forEachChild(*node, [&](const auto &child) { nodes.push_back(child); });

      const std::string type = node->nodeTypeName();
      const bool script = type == "Script";
      const bool movie = type == "MovieTexture";
      const bool audio = type == "AudioClip" || type == "BufferAudioSource";
      if (!script && !movie && !audio && type != "ImageTexture" && type != "ImageTexture3D" &&
          type != "ImageCubeMapTexture" && type != "Background")
        continue;
      bool load = true, inlineSource = false;
      for (const auto &field : node->fields()) {
        if (!field.get || !field.isReadable()) continue;
        if (field.x3dName == "load" && field.type == core::X3DFieldType::SFBool)
          load = std::any_cast<bool>(field.get(*node));
        if (script && field.x3dName == "sourceCode")
          inlineSource = !std::any_cast<std::string>(field.get(*node)).empty();
      }
      if (!load || inlineSource) continue;
      const std::string base = scene.baseUrlOf(node, {});
      for (const auto &field : node->fields()) {
        if (field.type != core::X3DFieldType::MFString || !field.get || !field.isReadable() ||
            (field.x3dName != "url" && !field.x3dName.ends_with("Url")))
          continue;
        const auto urls = std::any_cast<core::MFString>(field.get(*node));
        std::string first;
        std::size_t candidates = 0;
        bool satisfied = false;
        for (std::size_t i = 0; i < urls.size() && !satisfied; ++i) {
          const auto &url = urls[i];
          if (url.empty()) continue;
          if (!isLocalFileUrl(url)) {
            satisfied = true;
            break;
          }
          if (candidates++ == 0) first = url;
          auto [entry, fresh] = found.try_emplace({base, url}, false);
          if (fresh) {
            const auto kind = script  ? extract::AssetKind::Script
                              : movie ? extract::AssetKind::Movie
                              : audio ? extract::AssetKind::Audio
                                      : extract::AssetKind::Texture;
            extract::ResourceRequest request{url, base, kind, node.get(), field.x3dName, i,
                                             urls.size()};
            entry->second = !resolver(request).failed();
          }
          satisfied = entry->second;
        }
        if (satisfied || candidates == 0) continue;
        if (type == "AudioClip" && reportedClips.contains({base, first})) continue;
        std::string message = type + "." + field.x3dName + " could not be resolved: " + first;
        if (candidates > 1) message += " (or " + std::to_string(candidates - 1) + " more)";
        const extract::ResourceDiagnostic resource{Reason::Unresolved, base, first, type,
                                                   node->getDEF(), field.x3dName};
        add(out, Category::Asset, Severity::Warning, std::move(message), &resource);
        locate(out, out.size() - 1, *node, &around);
      }
    }
  }
}

} // namespace

ValidationReport validate(const X3DDocument &doc, const ValidateOptions &options) {
  ValidationReport report;
  auto &out = report.diagnostics;
  readerDiagnostics(doc, out);
  if (options.fileHeader) fileHeaderDeclaration(doc, out);
  profileDeclaration(doc, options.fileHeader, out);
  componentDeclarations(doc, out);
  duplicateMeta(doc, out);
  indexedGeometry(doc, out);
  const auto apiProfile = parseX3DVersion(doc.version) == core::X3DVersion{4, 0}
      ? std::optional{doc.profile} : std::nullopt;
  sceneStructure(doc.scene, options, apiProfile, out);
  if (options.routes) routes(doc, out);
  if (options.hanim) humanoids(doc, out);
  if (options.profile) profileExceedances(doc, options.resourceResolver, apiProfile, out);
  if (options.defNames) defNames(doc, out);
  if (options.assetFiles && options.resourceResolver)
    missingAssetFiles(doc.scene, options.resourceResolver, out);
  if (options.fits) {
    report.profileFit = fittingProfile(doc.scene);
    report.versionFit = requiredVersion(doc.scene);
  }
  return report;
}

} // namespace x3d::runtime
