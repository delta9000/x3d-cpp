// Import models and resolve mesh references with x3d_cpp::sdk.
#ifndef X3D_SDK_IMPORT_HPP
#define X3D_SDK_IMPORT_HPP

#include "x3d/document.hpp"

#include "AssetImport.hpp"
#include "ImportInlineResolver.hpp"

namespace x3d::sdk {

/// Model import with built-in glTF, BVH and splat backends and optional Assimp and USD ones.
namespace importer = x3d::runtime::importer;
using x3d::runtime::importer::importFile; ///< glTF / BVH / splats / OBJ / FBX / USD -> X3D
using x3d::runtime::importer::ImportOptions;
using x3d::runtime::importer::ImportResult;
using x3d::runtime::importer::meshInlineResolver; ///< Inline/InlineGeometry loader that imports mesh files
using x3d::runtime::importer::importGltf; ///< glTF bytes a host fetched -> X3D, used in place
using x3d::runtime::importer::importSplats; ///< .ply / .spz splat bytes a host fetched -> X3D
using x3d::runtime::importer::assetResolversWithGltf; ///< asset-policy loaders whose Inlines read glTF and splats

} // namespace x3d::sdk

#endif // X3D_SDK_IMPORT_HPP
