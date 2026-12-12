#include "x3d/nodes/PhysicalMaterial.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

PhysicalMaterial::~PhysicalMaterial() {
  releaseNodeRefs(_baseTexture);
  releaseNodeRefs(_emissiveTexture);
  releaseNodeRefs(_metallicRoughnessTexture);
  releaseNodeRefs(_normalTexture);
  releaseNodeRefs(_occlusionTexture);
}

std::string PhysicalMaterial::nodeTypeName() const {
  return "PhysicalMaterial";
}

std::string PhysicalMaterial::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion PhysicalMaterial::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &PhysicalMaterial::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "baseColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PhysicalMaterial>(n).getBaseColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setBaseColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getBaseColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "baseTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "baseTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PhysicalMaterial>(n).getBaseTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setBaseTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getBaseTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "baseTextureMapping", X3DFieldType::SFString, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).getBaseTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setBaseTextureMapping(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getBaseTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "emissiveColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).getEmissiveColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setEmissiveColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getEmissiveColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "emissiveTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "emissiveTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).getEmissiveTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setEmissiveTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getEmissiveTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "emissiveTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n)
                  .X3DOneSidedMaterialNode::getEmissiveTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n)
              .X3DOneSidedMaterialNode::setEmissiveTextureMapping(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n)
                       .X3DOneSidedMaterialNode::getEmissiveTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PhysicalMaterial>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metallic", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PhysicalMaterial>(n).getMetallic());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setMetallicUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getMetallic(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(
        FieldInfo{"metallicRoughnessTexture", X3DFieldType::SFNode,
                  AccessType::InputOutput, "metallicRoughnessTexture",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const PhysicalMaterial>(n)
                                        .getMetallicRoughnessTexture());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<PhysicalMaterial>(n).setMetallicRoughnessTexture(
                        std::any_cast<SFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const PhysicalMaterial>(n)
                                 .getMetallicRoughnessTexture(),
                            &typeid(SFNode)};
                  },

                  X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metallicRoughnessTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PhysicalMaterial>(n)
                              .getMetallicRoughnessTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setMetallicRoughnessTextureMapping(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n)
                       .getMetallicRoughnessTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalScale", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PhysicalMaterial>(n)
                              .X3DOneSidedMaterialNode::getNormalScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n)
              .X3DOneSidedMaterialNode::setNormalScaleUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n)
                       .X3DOneSidedMaterialNode::getNormalScale(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "normalTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).getNormalTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setNormalTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getNormalTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalTextureMapping", X3DFieldType::SFString, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n)
                  .X3DOneSidedMaterialNode::getNormalTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n)
              .X3DOneSidedMaterialNode::setNormalTextureMapping(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n)
                       .X3DOneSidedMaterialNode::getNormalTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "occlusionStrength", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).getOcclusionStrength());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setOcclusionStrengthUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getOcclusionStrength(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "occlusionTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "occlusionTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).getOcclusionTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setOcclusionTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getOcclusionTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "occlusionTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).getOcclusionTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setOcclusionTextureMapping(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const PhysicalMaterial>(n).getOcclusionTextureMapping(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "roughness", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PhysicalMaterial>(n).getRoughness());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setRoughnessUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getRoughness(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "transparency", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).getTransparency());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).setTransparencyUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).getTransparency(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PhysicalMaterial>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PhysicalMaterial>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PhysicalMaterial>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PhysicalMaterial>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void PhysicalMaterial::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void PhysicalMaterial::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesBaseColor(getBaseColor(), nodeTypeName(), getDEF(), out);

  checkRangesEmissiveColor(getEmissiveColor(), nodeTypeName(), getDEF(), out);

  checkRangesMetallic(getMetallic(), nodeTypeName(), getDEF(), out);

  X3DOneSidedMaterialNode::checkRangesNormalScale(
      X3DOneSidedMaterialNode::getNormalScale(), nodeTypeName(), getDEF(), out);

  checkRangesOcclusionStrength(getOcclusionStrength(), nodeTypeName(), getDEF(),
                               out);

  checkRangesRoughness(getRoughness(), nodeTypeName(), getDEF(), out);

  checkRangesTransparency(getTransparency(), nodeTypeName(), getDEF(), out);
}

void PhysicalMaterial::checkRangesBaseColor(const SFColor &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "baseColor",
                                  "baseColor.r below minimum of 0"});
  if (value.r > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "baseColor",
                                  "baseColor.r above maximum of 1"});

  if (value.g < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "baseColor",
                                  "baseColor.g below minimum of 0"});
  if (value.g > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "baseColor",
                                  "baseColor.g above maximum of 1"});

  if (value.b < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "baseColor",
                                  "baseColor.b below minimum of 0"});
  if (value.b > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "baseColor",
                                  "baseColor.b above maximum of 1"});
}

void PhysicalMaterial::checkRangesEmissiveColor(
    const SFColor &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "emissiveColor",
                                  "emissiveColor.r below minimum of 0"});
  if (value.r > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "emissiveColor",
                                  "emissiveColor.r above maximum of 1"});

  if (value.g < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "emissiveColor",
                                  "emissiveColor.g below minimum of 0"});
  if (value.g > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "emissiveColor",
                                  "emissiveColor.g above maximum of 1"});

  if (value.b < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "emissiveColor",
                                  "emissiveColor.b below minimum of 0"});
  if (value.b > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "emissiveColor",
                                  "emissiveColor.b above maximum of 1"});
}

void PhysicalMaterial::checkRangesMetallic(const SFFloat &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "metallic",
                                  "metallic below minimum of 0"});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "metallic",
                                  "metallic above maximum of 1"});
}

void PhysicalMaterial::checkRangesOcclusionStrength(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "occlusionStrength",
                                  "occlusionStrength below minimum of 0"});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "occlusionStrength",
                                  "occlusionStrength above maximum of 1"});
}

void PhysicalMaterial::checkRangesRoughness(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "roughness",
                                  "roughness below minimum of 0"});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "roughness",
                                  "roughness above maximum of 1"});
}

void PhysicalMaterial::checkRangesTransparency(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "transparency",
                                  "transparency below minimum of 0"});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "transparency",
                                  "transparency above maximum of 1"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createPhysicalMaterial() {
  return std::make_shared<PhysicalMaterial>();
}

static void cloneFields(const PhysicalMaterial &src, PhysicalMaterial &dst,
                        Remap &remap) {
  dst.setBaseColorUnchecked(src.getBaseColor());
  dst.setBaseTexture(remap(src.getBaseTexture()));
  dst.setBaseTextureMapping(src.getBaseTextureMapping());
  dst.setEmissiveColorUnchecked(src.getEmissiveColor());
  dst.setEmissiveTexture(remap(src.getEmissiveTexture()));
  dst.X3DOneSidedMaterialNode::setEmissiveTextureMapping(
      src.X3DOneSidedMaterialNode::getEmissiveTextureMapping());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMetallicUnchecked(src.getMetallic());
  dst.setMetallicRoughnessTexture(remap(src.getMetallicRoughnessTexture()));
  dst.setMetallicRoughnessTextureMapping(
      src.getMetallicRoughnessTextureMapping());
  dst.X3DOneSidedMaterialNode::setNormalScaleUnchecked(
      src.X3DOneSidedMaterialNode::getNormalScale());
  dst.setNormalTexture(remap(src.getNormalTexture()));
  dst.X3DOneSidedMaterialNode::setNormalTextureMapping(
      src.X3DOneSidedMaterialNode::getNormalTextureMapping());
  dst.setOcclusionStrengthUnchecked(src.getOcclusionStrength());
  dst.setOcclusionTexture(remap(src.getOcclusionTexture()));
  dst.setOcclusionTextureMapping(src.getOcclusionTextureMapping());
  dst.setRoughnessUnchecked(src.getRoughness());
  dst.setTransparencyUnchecked(src.getTransparency());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode clonePhysicalMaterial(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(PhysicalMaterial))
    return nullptr;
  auto dst = std::make_shared<PhysicalMaterial>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const PhysicalMaterial>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
