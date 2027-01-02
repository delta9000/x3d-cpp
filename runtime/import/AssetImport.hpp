// AssetImport.hpp
// Mesh import front door: glTF, BVH, splat captures, OBJ, FBX, USD, ... -> X3D document.
//
//   namespace imp = x3d::runtime::importer;
//   imp::ImportOptions opts;
//   opts.outputPath = "out/model.x3d";          // textures go to out/assets/
//   imp::ImportResult r = imp::importFile("model.glb", opts);
//   std::string xml = x3d::codec::XmlWriter{}.writeDocument(r.document);
//
// The glTF, BVH and splat (.spz, 3DGS and SuperSplat .ply) backends are always
// built. Assimp (OBJ, FBX, Collada, PLY, STL, 3DS, ...) and
// USD (USDA, USDC, USDZ) are optional source-tree backends: link
// x3d_import_assimp / x3d_import_usd and call addAssimpBackend() /
// addUsdBackend() on the registry.
#ifndef X3D_RUNTIME_IMPORT_ASSET_IMPORT_HPP
#define X3D_RUNTIME_IMPORT_ASSET_IMPORT_HPP

#include "ImportEmit.hpp"
#include "ImportScene.hpp"
#include "ImportSource.hpp"
#include "MaterialGlsl.hpp"
#include "TexturePlan.hpp"
#include "AssetResolver.hpp"
#include "TextureResolver.hpp"
#include "X3DDocument.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace x3d::runtime::importer {

struct ImportOptions {
  /// Backend name ("gltf", "bvh", "splats", "assimp", "usd"); empty picks by extension.
  std::string backend;
  /// Where the document will be written. Texture urls are relative to its
  /// directory; empty means the current directory.
  std::string outputPath;
  /// Textures go to <assetsRoot>/assets/; empty means the output directory.
  std::string assetsRoot;
  /// External texture files are read only inside this directory; empty means
  /// the model's directory (TexturePlanOptions::textureRoot).
  std::string textureRoot;
  /// Write texture images and reference them. false: no ImageTexture nodes.
  bool textures = true;
  /// Re-encode PNG and JPEG images as PNG too (needs `decoder`).
  bool recompress = false;
  /// Decoder for images that are not PNG or JPEG; they are then written as
  /// PNG. x3d::runtime::io::stb::makeStbTextureResolver() is one.
  x3d::runtime::extract::TextureResolver decoder;
  Autoplay autoplay = Autoplay::First;
  int samplesPerInterval = 8;
  /// Metres per BVH length unit, for offsets and position channels.
  double bvhMetresPerUnit = 0.01;
  /// Map skin joints to HAnim 2.0 names and bake the scene's Y-up, metre
  /// basis into the humanoid's rest frame.
  bool hanim = false;
  /// Keep morph targets as HAnimDisplacer nodes, one per target with its name and
  /// a weight that events can set, instead of baking the weights into the points.
  /// A mesh gets an HAnimSegment; a skin's go on its HAnimHumanoid (X3D 4.1).
  bool liveMorphs = false;
};

struct ImportReport {
  std::string backend;               ///< the backend that read the file
  ImportWarnings warnings;           ///< from the backend
  TexturePlanReport textures;
  EmitReport emit;

  /// Every warning: the backend's, the emitter's, then the textures'.
  ImportWarnings allWarnings() const;
};

struct ImportResult {
  x3d::runtime::X3DDocument document;
  ImportScene scene; ///< the intermediate scene, for materialGlsl() and tools
  ImportReport report;
};

/// The glTF backend under the name "gltf" (.gltf, .glb).
void addGltfBackend(BackendRegistry &registry);

/// A registry holding the backends built into the import library (glTF, BVH, splats).
BackendRegistry builtinBackends();

/// Reads `path` with the selected backend, writes its textures and builds the
/// document. Throws std::runtime_error when no backend reads the file or the
/// backend fails; content it cannot map is reported, not thrown.
ImportResult importFile(const std::string &path, const ImportOptions &opts = {},
                        const BackendRegistry &registry = builtinBackends());

/// Imports a .gltf or .glb a host fetched, for use in place (no files
/// written). Relative uris in it resolve against `baseDir`. External buffers
/// and an external metadata schema come through `assets` as AssetKind::Inline
/// (a Pending answer throws InlinePendingError); external images become
/// ImageTexture urls and embedded images base64 data: urls, both resolved by
/// the host like any other texture. `opts.backend`, output paths and
/// `textures` are ignored.
ImportResult importGltf(std::span<const std::uint8_t> bytes, const std::string &name,
                        const std::string &baseDir,
                        const x3d::runtime::extract::AssetResolver &assets,
                        const ImportOptions &opts = {});

/// Imports a Gaussian splat .ply or .spz a host fetched (isSplatBytes tells
/// them from other files). No import option applies to one.
ImportResult importSplats(std::span<const std::uint8_t> bytes, const std::string &name);

/// importFile after the backend, for a scene a caller already built or read.
ImportResult importScene(ImportScene scene, const std::string &modelDir,
                         const ImportOptions &opts = {});

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_ASSET_IMPORT_HPP
