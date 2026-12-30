// ImportInlineResolver.hpp — an Inline loader that also reads mesh files, so
// an X3D 4.1 InlineGeometry (or an Inline) can name a glTF, OBJ, STL, PLY, SPZ,
// USD ... file directly.
//
//   auto doc = x3d::codec::parseFile(path, "", {}, x3d::codec::localFileProtoResolver,
//                                    importer::meshInlineResolver());
//
// Header-only: it joins the parser and the import library, so a program that
// uses it links both (x3d_cpp::sdk does). Local files only, confined like the
// parser's own local loader (ADR-0038).
#ifndef X3D_RUNTIME_IMPORT_IMPORT_INLINE_RESOLVER_HPP
#define X3D_RUNTIME_IMPORT_IMPORT_INLINE_RESOLVER_HPP

#include "AssetDocumentResolvers.hpp"
#include "AssetImport.hpp"
#include "InlineResolver.hpp"
#include "ShaderExtract.hpp"
#include "PathConfine.hpp"
#include "RecursionLimits.hpp"
#include "X3DParse.hpp"
#include "splats/SplatSource.hpp"

#include <algorithm>
#include <cctype>
#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <new>
#include <utility>
#include <vector>

namespace x3d::runtime::importer {

/// Called with each local file an Inline loaded, before its scene is spliced
/// in: the document with its warnings, and the import report of a model file
/// (null for an X3D document). A file that several Inlines name is seen each
/// time it is loaded.
using InlineObserver = std::function<void(const std::string &path, const X3DDocument &document,
                                          const ImportReport *import)>;

namespace inline_import_detail {

struct MeshInlineLoader {
  std::shared_ptr<const BackendRegistry> registry;
  InlineObserver observer{};
  x3d::codec::ProtoDeclarationResolver protos = x3d::codec::localFileProtoResolver;

  std::shared_ptr<Scene> operator()(const std::vector<std::string> &urls,
                                    const std::string &baseUrl) const {
    // Files being loaded up the stack: a document that names itself, directly
    // or through others, is skipped (ISO/IEC 19775-1 §9.4.2).
    static thread_local std::vector<std::string> active;
    std::string cycle;
    for (const std::string &raw : urls) {
      const std::string url = raw.substr(0, raw.find('#'));
      if (url.empty() || url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0 ||
          url.rfind("urn:", 0) == 0 || url.rfind("data:", 0) == 0)
        continue;
      const auto path = x3d::codec::confineLocalFile(
          url, baseUrl, x3d::codec::detail::activeConfineRoot());
      if (!path) continue;
      if (std::find(active.begin(), active.end(), *path) != active.end()) {
        cycle = url;
        continue;
      }
      active.push_back(*path);
      struct Pop {
        ~Pop() { active.pop_back(); }
      } pop;
      try {
        if (registry->select(*path)) {
          ImportOptions options;
          options.textures = false; // the content is used in place, not written out
          ImportResult result = importFile(*path, options, *registry);
          if (observer) observer(*path, result.document, &result.report);
          return std::make_shared<Scene>(std::move(result.document.scene));
        }
        auto doc = x3d::codec::parseFile(*path, "", x3d::codec::LoadLimitsScope::current(),
                                         protos, InlineResolver(*this));
        x3d::codec::detail::requireX3D(doc, *path);
        if (observer) observer(*path, doc, nullptr);
        x3d::codec::detail::keepChildWarnings(doc, *path);
        return std::make_shared<Scene>(std::move(doc.scene));
      } catch (const ::x3d::ParseResourceLimitError &) {
        throw;
      } catch (const std::bad_alloc &) {
        throw;
      } catch (const x3d::codec::FileReadError &) {
        // lenient: a file that cannot be read is as good as missing
      } catch (const std::exception &error) {
        LoadFailureScope::note(raw, error.what()); // lenient: try the next candidate
      }
    }
    if (!cycle.empty()) throw InlineCycleError("Inline cycle rejected: " + cycle, cycle);
    return nullptr;
  }
};

enum class ModelUrl { None, Gltf, Splats };

inline ModelUrl modelUrl(const std::string &url) {
  std::string lower = url.substr(0, url.find_first_of("?#"));
  std::transform(lower.begin(), lower.end(), lower.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (lower.rfind("data:", 0) == 0)
    return lower.rfind("data:model/gltf", 0) == 0 ? ModelUrl::Gltf : ModelUrl::None;
  if (lower.ends_with(".glb") || lower.ends_with(".gltf")) return ModelUrl::Gltf;
  return lower.ends_with(".spz") || lower.ends_with(".ply") ? ModelUrl::Splats : ModelUrl::None;
}

// GLB magic, or a JSON object whose first key is not X3D's JSON encoding root.
inline bool isGltfBytes(const std::vector<std::uint8_t> &bytes) {
  if (bytes.size() >= 4 && std::equal(bytes.begin(), bytes.begin() + 4, "glTF")) return true;
  auto it = std::find_if_not(bytes.begin(), bytes.end(),
                             [](std::uint8_t c) { return std::isspace(c) != 0; });
  if (it == bytes.end() || *it != '{') return false;
  it = std::find_if_not(it + 1, bytes.end(), [](std::uint8_t c) { return std::isspace(c) != 0; });
  static constexpr char x3dKey[] = "\"X3D\"";
  return !(bytes.end() - it >= 5 && std::equal(it, it + 5, x3dKey));
}

struct AssetGltfPolicy {
  extract::AssetResolver assets;
  x3d::codec::Encoding hint;
  x3d::codec::ProtoResolverDecorator decorateProto;
  x3d::codec::InlineExternProtos inlineExternProtos;
};

// Every Inline, nested ones included, comes back here: the parser's loaders
// get this as their Inline override. That resets their own cycle list, so the
// urls that led to a document are kept here. An Inline that loads later keeps
// the loader of its document, and with it these urls (ADR-0070).
struct AssetGltfLoader {
  std::shared_ptr<const AssetGltfPolicy> policy;
  std::vector<std::string> active;

  x3d::codec::AssetDocumentResolvers parser(std::vector<std::string> open) const {
    return x3d::codec::asset_document_detail::makeResolvers(
        {policy->assets, policy->hint, {}, InlineResolver(AssetGltfLoader{policy, std::move(open)}),
         policy->decorateProto,
         policy->inlineExternProtos});
  }

  std::shared_ptr<Scene> operator()(const std::vector<std::string> &urls,
                                    const std::string &baseUrl) const {
    namespace detail = x3d::codec::asset_document_detail;
    if (active.size() >= kMaxNestingDepth) return nullptr;
    std::string cycleUrl;
    for (const std::string &raw : urls) {
      const std::string candidate = raw.substr(0, raw.find('#'));
      if (candidate.empty()) continue;
      const std::string url = detail::resolveUrl(candidate, baseUrl);
      if (std::find(active.begin(), active.end(), url) != active.end()) {
        cycleUrl = url;
        continue;
      }
      const auto parse = [&] {
        auto open = active;
        open.push_back(url);
        return parser(std::move(open)).inlineScene({raw}, baseUrl);
      };
      const ModelUrl kind = modelUrl(url);
      if (kind == ModelUrl::None) {
        if (auto scene = parse()) return scene;
        continue;
      }
      std::vector<std::uint8_t> bytes;
      try {
        std::string source = url;
        if (url.rfind("data:", 0) == 0) {
          auto decoded = extract::shader_detail::decodeDataUrl(url);
          if (!decoded) continue;
          bytes.assign(decoded->begin(), decoded->end());
        } else {
          auto result = policy->assets(url, extract::AssetKind::Inline);
          if (result.pending()) throw InlinePendingError(url);
          if (!result.ready()) continue;
          bytes = std::move(result.bytes);
          if (!result.finalUrl.empty()) source = std::move(result.finalUrl);
          // An X3D document served under a model name is parsed as one.
          if (!(kind == ModelUrl::Gltf ? isGltfBytes(bytes) : isSplatBytes(bytes))) {
            if (auto scene = parse()) return scene;
            continue;
          }
        }
        if (kind == ModelUrl::Splats)
          return std::make_shared<Scene>(std::move(importSplats(bytes, url).document.scene));
        // A data: model has no directory of its own; its relative uris use
        // the including document's.
        const std::string dir = url.rfind("data:", 0) == 0 ? baseUrl : detail::documentBaseDir(source);
        ImportOptions options;
        auto imported = importGltf(bytes, url.rfind("data:", 0) == 0 ? "data:model/gltf" : url,
                                   dir, policy->assets, options);
        return std::make_shared<Scene>(std::move(imported.document.scene));
      } catch (const InlinePendingError &) {
        throw;
      } catch (const InlineCycleError &) {
        throw;
      } catch (const ::x3d::ParseResourceLimitError &) {
        throw;
      } catch (const std::bad_alloc &) {
        throw;
      } catch (const std::exception &error) {
        if (!bytes.empty()) LoadFailureScope::note(raw, error.what()); // lenient: try the next candidate
      }
    }
    if (!cycleUrl.empty()) throw InlineCycleError("Inline cycle rejected: " + cycleUrl, cycleUrl);
    return nullptr;
  }
};

} // namespace inline_import_detail

/// An InlineResolver for local files: a url a backend in `registry` claims is
/// imported (without textures) as a scene; any other url is parsed as an X3D
/// document whose own Inline and InlineGeometry urls load the same way.
/// Fragments are left to the caller (InlineGeometry selects its node by one).
/// `observer`, when set, sees what each loaded file warned about. `protos` loads
/// the EXTERNPROTOs of those documents.
inline InlineResolver meshInlineResolver(
    BackendRegistry registry = builtinBackends(), InlineObserver observer = {},
    x3d::codec::ProtoDeclarationResolver protos = x3d::codec::localFileProtoResolver) {
  return inline_import_detail::MeshInlineLoader{
      std::make_shared<const BackendRegistry>(std::move(registry)), std::move(observer), std::move(protos)};
}

/// Document loaders over a host asset policy (x3d::codec::assetResolversFrom)
/// whose Inline loader also reads glTF and Gaussian splats: a url ending in
/// .gltf, .glb, .spz or .ply, or a data:model/gltf url, is fetched through
/// `assets` and imported in memory (importGltf, importSplats); any other url is
/// parsed as an X3D document whose own Inlines load the same way.
inline x3d::codec::AssetDocumentResolvers assetResolversWithGltf(
    extract::AssetResolver assets, x3d::codec::Encoding hint = x3d::codec::Encoding::Unknown,
    x3d::codec::ProtoResolverDecorator decorateProto = {},
    x3d::codec::InlineExternProtos inlineExternProtos = x3d::codec::InlineExternProtos::Wait) {
  if (!assets) assets = extract::makeNullAssetResolver();
  inline_import_detail::AssetGltfLoader loader{
      std::make_shared<const inline_import_detail::AssetGltfPolicy>(inline_import_detail::AssetGltfPolicy{
          std::move(assets), hint, std::move(decorateProto), inlineExternProtos}), {}};
  auto parser = loader.parser({});
  return {std::move(parser.proto), InlineResolver(std::move(loader))};
}

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_IMPORT_INLINE_RESOLVER_HPP
