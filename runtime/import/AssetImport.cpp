// AssetImport.cpp — backend selection, texture plan and emit in one call.
#include "AssetImport.hpp"

#include "bvh/BvhSource.hpp"
#include "gltf/CgltfSource.hpp"

#include <filesystem>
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

BackendRegistry builtinBackends() {
  BackendRegistry r;
  addGltfBackend(r);
  r.add({"bvh",
         {".bvh"},
         [](const std::string &p) { return hasExtension(p, {".bvh"}) ? 100 : -1; },
         [] { return std::make_unique<BvhSource>(); }});
  return r;
}

ImportResult importScene(ImportScene scene, const std::string &modelDir,
                         const ImportOptions &opts) {
  namespace fs = std::filesystem;
  ImportResult out;
  out.report.warnings = scene.warnings;
  std::string docDir = opts.outputPath.empty() ? "." : fs::path(opts.outputPath).parent_path().string();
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
  out.document = emitDocument(scene, e, &out.report.emit);
  out.scene = std::move(scene);
  return out;
}

namespace {
bool isX3DFile(const std::string &path) {
  const std::string e = lowerExtension(path);
  for (const char *x : {".x3d", ".x3db", ".x3dv", ".x3dz", ".x3dvz", ".x3dj", ".json", ".wrl", ".wrz"})
    if (e == x) return true;
  return false;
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
        (isX3DFile(path) ? "; X3D and VRML files are read by the parser (x3d convert), not imported"
                         : ""));
  }
  std::unique_ptr<ImportSource> source = b->make();
  ImportScene scene = source->loadWithOptions(path, opts);
  ImportResult r = importScene(std::move(scene), std::filesystem::path(path).parent_path().string(), opts);
  r.report.backend = b->name;
  return r;
}

} // namespace x3d::runtime::importer
