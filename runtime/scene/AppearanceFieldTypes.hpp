// X3D 4.0 §12.4.2 node-valued Appearance field restrictions.
#ifndef X3D_RUNTIME_APPEARANCE_FIELD_TYPES_HPP
#define X3D_RUNTIME_APPEARANCE_FIELD_TYPES_HPP

#include "x3d/nodes/AcousticProperties.hpp"
#include "x3d/nodes/FillProperties.hpp"
#include "x3d/nodes/LineProperties.hpp"
#include "x3d/nodes/PointProperties.hpp"
#include "x3d/nodes/X3DMaterialNode.hpp"
#include "x3d/nodes/X3DMetadataObject.hpp"
#include "x3d/nodes/X3DOneSidedMaterialNode.hpp"
#include "x3d/nodes/X3DShaderNode.hpp"
#include "x3d/nodes/X3DTextureNode.hpp"
#include "x3d/nodes/X3DTextureTransformNode.hpp"

#include <string_view>

namespace x3d::runtime {

// Empty when the child fits its field, otherwise the required X3D node type.
inline std::string_view incompatibleAppearanceChild(std::string_view field,
                                                     const nodes::X3DNode &child) {
  const auto check = [&]<class T>(std::string_view expected) -> std::string_view {
    return dynamic_cast<const T *>(&child) ? std::string_view{} : expected;
  };
  if (field == "material") return check.operator()<nodes::X3DMaterialNode>("X3DMaterialNode");
  if (field == "backMaterial")
    return check.operator()<nodes::X3DOneSidedMaterialNode>("X3DOneSidedMaterialNode");
  if (field == "acousticProperties")
    return check.operator()<nodes::AcousticProperties>("AcousticProperties");
  if (field == "fillProperties") return check.operator()<nodes::FillProperties>("FillProperties");
  if (field == "lineProperties") return check.operator()<nodes::LineProperties>("LineProperties");
  if (field == "pointProperties") return check.operator()<nodes::PointProperties>("PointProperties");
  if (field == "shaders") return check.operator()<nodes::X3DShaderNode>("X3DShaderNode");
  if (field == "texture") return check.operator()<nodes::X3DTextureNode>("X3DTextureNode");
  if (field == "textureTransform")
    return check.operator()<nodes::X3DTextureTransformNode>("X3DTextureTransformNode");
  if (field == "metadata")
    return check.operator()<nodes::X3DMetadataObject>("X3DMetadataObject");
  return {};
}

} // namespace x3d::runtime
#endif
