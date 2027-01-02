// The version of the extras.x3d objects that the glTF writer puts in a file and
// the importer reads back.
#ifndef X3D_RUNTIME_EXTRACT_GLTF_EXTRAS_HPP
#define X3D_RUNTIME_EXTRACT_GLTF_EXTRAS_HPP

namespace x3d::runtime::extract {

/// The `format` of every extras.x3d object. What raises it:
/// docs/wiki/reference/subsystems/gltf-export.md, section Extras format.
inline constexpr int kGltfExtrasFormat = 1;

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_GLTF_EXTRAS_HPP
