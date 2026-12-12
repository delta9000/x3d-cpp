// Extract material descriptors from Appearance fields without loading assets.
#ifndef X3D_RUNTIME_EXTRACT_MATERIAL_SYSTEM_HPP
#define X3D_RUNTIME_EXTRACT_MATERIAL_SYSTEM_HPP

#include <string>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime::extract {

enum class AlphaMode;
struct MaterialDesc;
struct TextureRef;

namespace matsys {

AlphaMode alphaModeFromToken(const std::string &token);
std::string backMaterialIssue(const nodes::X3DNode *front, const nodes::X3DNode *back);

} // namespace matsys

// An absent Appearance or material defaults to unlit white (§12.2.5).
MaterialDesc materialOf(const nodes::X3DNode *appearance, const nodes::X3DNode *geometry = nullptr);

// Appearance.texture supplies the colour slot when the material leaves it empty.
std::vector<TextureRef> texturesOf(const nodes::X3DNode *appearance, bool pointSprite = false);

} // namespace x3d::runtime::extract
#endif // X3D_RUNTIME_EXTRACT_MATERIAL_SYSTEM_HPP
