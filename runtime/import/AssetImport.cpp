// AssetImport.cpp — backend selection, texture plan and emit in one call.
#include "AssetImport.hpp"

#include "bvh/BvhSource.hpp"
#include "gltf/CgltfSource.hpp"
#include "splats/SplatSource.hpp"
#include "AssetDocumentResolvers.hpp"
#include "FilePath.hpp"
#include "InlineResolver.hpp"

#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace x3d::runtime::importer {

void addGltfBackend(BackendRegistry &registry) {
  registry.add({"gltf",
                {".gltf", ".glb"},
                [](const std::string &p) { return hasExtension(p, {".gltf", ".glb"}) ? 100 : -1; },
                [] { return std::unique_ptr<ImportSource>(std::make_unique<CgltfSource>()); }});
}

namespace {
// A .ply is a mesh or a splat capture; its header says which. Splats win over
// Assimp, which also claims the extension and would read only the points.
int splatPriority(const std::string &path) {
  if (hasExtension(path, {".spz"})) return 100;
  if (!hasExtension(path, {".ply"})) return -1;
  std::vector<std::uint8_t> head(kSplatSniffBytes);
  std::ifstream in(utf8Path(path), std::ios::binary);
  in.read(reinterpret_cast<char *>(head.data()), static_cast<std::streamsize>(head.size()));
  head.resize(static_cast<std::size_t>(std::max<std::streamsize>(in.gcount(), 0)));
  return isSplatBytes(head) ? 110 : -1;
}
} // namespace

BackendRegistry builtinBackends() {
  BackendRegistry r;
  addGltfBackend(r);
  r.add({"bvh",
         {".bvh"},
         [](const std::string &p) { return hasExtension(p, {".bvh"}) ? 100 : -1; },
         [] { return std::make_unique<BvhSource>(); }});
  r.add({"splats", {".spz", ".ply"}, splatPriority, [] { return std::make_unique<SplatSource>(); }});
  return r;
}

const char *contentName(ImportWarning::Content content) {
  switch (content) {
    case ImportWarning::Content::File: return "file";
    case ImportWarning::Content::Extension: return "extension";
    case ImportWarning::Content::Hierarchy: return "hierarchy";
    case ImportWarning::Content::Geometry: return "geometry";
    case ImportWarning::Content::Material: return "material";
    case ImportWarning::Content::Texture: return "texture";
    case ImportWarning::Content::Light: return "light";
    case ImportWarning::Content::Camera: return "camera";
    case ImportWarning::Content::Environment: return "environment";
    case ImportWarning::Content::Animation: return "animation";
    case ImportWarning::Content::Skin: return "skin";
  }
  return "";
}

const char *effectName(ImportWarning::Effect effect) {
  return effect == ImportWarning::Effect::Dropped ? "dropped" : "approximated";
}

ImportWarnings TexturePlanReport::warnings() const {
  using enum ImportWarning::Effect;
  ImportWarnings out;
  const auto add = [&](ImportWarning::Effect effect, std::string message, std::size_t count = 1) {
    out.push_back({ImportWarning::Content::Texture, effect, std::move(message), count});
  };
  for (const auto &k : missing) add(Dropped, "texture not found: " + k);
  for (const auto &k : failed) add(Dropped, "texture not written: " + k);
  if (!unpacked.empty())
    add(Approximated,
        std::to_string(unpacked.size()) + " textures are used as they are: they have to be packed from separate "
        "images, or changed by the scale and bias of a normal map, and an image is missing or cannot be decoded",
        unpacked.size());
  for (const auto &k : notWebSafe) add(Approximated, "texture copied as it is, in a format that X3D browsers need not read: " + k);
  return out;
}

ImportWarnings ImportReport::allWarnings() const {
  auto out = warnings;
  out.insert(out.end(), emit.warnings.begin(), emit.warnings.end());
  const auto images = textures.warnings();
  out.insert(out.end(), images.begin(), images.end());
  return out;
}

ImportResult importScene(ImportScene scene, const std::string &modelDir,
                         const ImportOptions &opts) {
  namespace fs = std::filesystem;
  ImportResult out;
  out.report.warnings = scene.warnings;
  std::string docDir = opts.outputPath.empty() ? "." : pathText(utf8Path(opts.outputPath).parent_path());
  if (docDir.empty()) docDir = ".";
  TexturePlan plan;
  if (opts.textures) {
    TexturePlanOptions t;
    t.assetsRoot = opts.assetsRoot.empty() ? docDir : opts.assetsRoot;
    t.modelDir = modelDir;
    t.textureRoot = opts.textureRoot;
    t.documentDir = docDir;
    t.recompress = opts.recompress;
    t.decoder = opts.decoder;
    plan = planTextures(scene, t, &out.report.textures);
  }
  EmitOptions e;
  e.textures = opts.textures ? &plan : nullptr;
  e.autoplay = opts.autoplay;
  e.samplesPerInterval = opts.samplesPerInterval;
  e.hanim = opts.hanim;
  e.liveMorphs = opts.liveMorphs;
  out.document = emitDocument(scene, e, &out.report.emit);
  out.scene = std::move(scene);
  return out;
}

ImportResult importGltf(std::span<const std::uint8_t> bytes, const std::string &name,
                        const std::string &baseDir,
                        const x3d::runtime::extract::AssetResolver &assets,
                        const ImportOptions &opts) {
  GltfReader read = [&](const std::string &uri) -> std::optional<std::vector<std::uint8_t>> {
    const std::string url = x3d::codec::asset_document_detail::resolveUrl(uri, baseDir);
    if (!assets) return std::nullopt;
    auto result = assets(url, x3d::runtime::extract::AssetKind::Inline);
    if (result.pending()) throw InlinePendingError(url);
    if (!result.ready()) return std::nullopt;
    return std::move(result.bytes);
  };
  ImportScene scene = CgltfSource().loadMemory(bytes, name, read);
  ImportResult out;
  out.report.backend = "gltf";
  out.report.warnings = scene.warnings;
  const TexturePlan plan = planTextureUrls(scene, baseDir);
  EmitOptions e;
  e.textures = &plan;
  e.autoplay = opts.autoplay;
  e.samplesPerInterval = opts.samplesPerInterval;
  e.hanim = opts.hanim;
  e.liveMorphs = opts.liveMorphs;
  out.document = emitDocument(scene, e, &out.report.emit);
  out.scene = std::move(scene);
  return out;
}

ImportResult importSplats(std::span<const std::uint8_t> bytes, const std::string &name) {
  ImportOptions opts;
  opts.textures = false;
  ImportResult out = importScene(SplatSource::loadMemory(bytes, name), "", opts);
  out.report.backend = "splats";
  return out;
}

namespace {
bool isX3DFile(const std::string &path) {
  const std::string e = lowerExtension(path);
  for (const char *x : {".x3d", ".x3db", ".x3dv", ".x3dz", ".x3dvz", ".x3dj", ".json", ".wrl", ".wrz"})
    if (e == x) return true;
  return false;
}
// The optional backend that reads `path` (or is named `backend`) and is not in
// this build's registry, as a hint naming its CMake option.
std::string missingBackendHint(const std::string &path, const std::string &backend,
                               const BackendRegistry &registry) {
  const auto wants = [&](const char *name, std::initializer_list<const char *> extensions) {
    if (registry.byName(name)) return false;
    return backend.empty() ? hasExtension(path, extensions) : backend == name;
  };
  if (wants("assimp", {".obj", ".fbx", ".dae", ".ply", ".stl", ".3ds"}))
    return "; the Assimp backend reads it, built with -DX3D_CPP_BUILD_ASSIMP=ON";
  if (wants("usd", {".usd", ".usda", ".usdc", ".usdz"}))
    return "; the USD backend reads it, built with -DX3D_CPP_BUILD_USD=ON";
  return "";
}
} // namespace

ImportResult importFile(const std::string &path, const ImportOptions &opts,
                        const BackendRegistry &registry) {
  const ImportBackend *b = opts.backend.empty() ? registry.select(path) : registry.byName(opts.backend);
  if (!b) {
    std::string names;
    for (const auto &x : registry.backends()) names += (names.empty() ? "" : ", ") + x.name;
    throw std::runtime_error(
        (opts.backend.empty() ? "no import backend reads '" + path + "'"
                              : "unknown import backend '" + opts.backend + "'") +
        " (available: " + (names.empty() ? "none" : names) + ")" +
        missingBackendHint(path, opts.backend, registry) +
        (isX3DFile(path) ? "; X3D and VRML files are read by the parser (x3d convert), not imported"
                         : ""));
  }
  std::unique_ptr<ImportSource> source = b->make();
  ImportScene scene = source->loadWithOptions(path, opts);
  ImportResult r = importScene(std::move(scene), pathText(utf8Path(path).parent_path()), opts);
  r.report.backend = b->name;
  return r;
}

} // namespace x3d::runtime::importer
