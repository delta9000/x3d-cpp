#include "x3d/nodes/UnlitMaterial.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

UnlitMaterial::UnlitMaterial() noexcept
    : _emissiveColor{getDefaultEmissiveColor()},
      _emissiveTexture{getDefaultEmissiveTexture()},
      _normalTexture{getDefaultNormalTexture()},
      _transparency{getDefaultTransparency()} {}

UnlitMaterial::~UnlitMaterial() {
  releaseNodeRefs(_emissiveTexture);
  releaseNodeRefs(_normalTexture);
}

std::string UnlitMaterial::getContainerFieldType() { return "xs:NMTOKEN"; }

SFColor UnlitMaterial::getDefaultEmissiveColor() { return SFColor{1, 1, 1}; }

void UnlitMaterial::validateEmissiveColor(const SFColor &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("emissiveColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("emissiveColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("emissiveColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("emissiveColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("emissiveColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("emissiveColor.b must be at most 1");
}

void UnlitMaterial::setEmissiveColor(const SFColor &value) {
  validateEmissiveColor(value);
  setEmissiveColorUnchecked(value);
}

void UnlitMaterial::setEmissiveColorUnchecked(const SFColor &value) {
  _emissiveColor = value;
}

void UnlitMaterial::setEmissiveColor(SFColor &&value) {
  validateEmissiveColor(value);
  _emissiveColor = std::move(value);
}

SFNode UnlitMaterial::getDefaultEmissiveTexture() { return nullptr; }

const std::vector<std::string> &
UnlitMaterial::acceptableEmissiveTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void UnlitMaterial::setEmissiveTexture(const SFNode &value) {
  _emissiveTexture = value;
}

void UnlitMaterial::setEmissiveTexture(SFNode &&value) {
  _emissiveTexture = std::move(value);
}

SFNode UnlitMaterial::getDefaultNormalTexture() { return nullptr; }

const std::vector<std::string> &
UnlitMaterial::acceptableNormalTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void UnlitMaterial::setNormalTexture(const SFNode &value) {
  _normalTexture = value;
}

void UnlitMaterial::setNormalTexture(SFNode &&value) {
  _normalTexture = std::move(value);
}

SFFloat UnlitMaterial::getDefaultTransparency() { return 0; }

void UnlitMaterial::validateTransparency(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("transparency must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("transparency must be at most 1");
}

void UnlitMaterial::setTransparency(const SFFloat &value) {
  validateTransparency(value);
  setTransparencyUnchecked(value);
}

void UnlitMaterial::setTransparencyUnchecked(const SFFloat &value) {
  _transparency = value;
}

std::string UnlitMaterial::nodeTypeName() const { return "UnlitMaterial"; }

std::string UnlitMaterial::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion UnlitMaterial::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &UnlitMaterial::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "emissiveColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UnlitMaterial>(n).getEmissiveColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).setEmissiveColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).getEmissiveColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "emissiveTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "emissiveTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UnlitMaterial>(n).getEmissiveTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).setEmissiveTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).getEmissiveTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "emissiveTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UnlitMaterial>(n)
                  .X3DOneSidedMaterialNode::getEmissiveTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n)
              .X3DOneSidedMaterialNode::setEmissiveTextureMapping(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n)
                       .X3DOneSidedMaterialNode::getEmissiveTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UnlitMaterial>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UnlitMaterial>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalScale", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UnlitMaterial>(n)
                              .X3DOneSidedMaterialNode::getNormalScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n)
              .X3DOneSidedMaterialNode::setNormalScaleUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n)
                       .X3DOneSidedMaterialNode::getNormalScale(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "normalTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UnlitMaterial>(n).getNormalTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).setNormalTexture(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).getNormalTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalTextureMapping", X3DFieldType::SFString, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UnlitMaterial>(n)
                  .X3DOneSidedMaterialNode::getNormalTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n)
              .X3DOneSidedMaterialNode::setNormalTextureMapping(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n)
                       .X3DOneSidedMaterialNode::getNormalTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "transparency", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UnlitMaterial>(n).getTransparency());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).setTransparencyUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).getTransparency(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UnlitMaterial>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UnlitMaterial>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UnlitMaterial>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UnlitMaterial>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UnlitMaterial>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UnlitMaterial>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UnlitMaterial>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void UnlitMaterial::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void UnlitMaterial::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesEmissiveColor(getEmissiveColor(), nodeTypeName(), getDEF(), out);

  X3DOneSidedMaterialNode::checkRangesNormalScale(
      X3DOneSidedMaterialNode::getNormalScale(), nodeTypeName(), getDEF(), out);

  checkRangesTransparency(getTransparency(), nodeTypeName(), getDEF(), out);
}

void UnlitMaterial::checkRangesEmissiveColor(
    const SFColor &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "emissiveColor",
                        x3d::core::rangeDetail("emissiveColor.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "emissiveColor",
                        x3d::core::rangeDetail("emissiveColor.r", value.r,
                                               "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "emissiveColor",
                        x3d::core::rangeDetail("emissiveColor.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "emissiveColor",
                        x3d::core::rangeDetail("emissiveColor.g", value.g,
                                               "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "emissiveColor",
                        x3d::core::rangeDetail("emissiveColor.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "emissiveColor",
                        x3d::core::rangeDetail("emissiveColor.b", value.b,
                                               "must be at most 1")});
}

void UnlitMaterial::checkRangesTransparency(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "transparency",
        x3d::core::rangeDetail("transparency", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "transparency",
        x3d::core::rangeDetail("transparency", value, "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createUnlitMaterial() {
  return std::make_shared<UnlitMaterial>();
}

static void cloneFields(const UnlitMaterial &src, UnlitMaterial &dst,
                        Remap &remap) {
  dst.setEmissiveColorUnchecked(src.getEmissiveColor());
  dst.setEmissiveTexture(remap(src.getEmissiveTexture()));
  dst.X3DOneSidedMaterialNode::setEmissiveTextureMapping(
      src.X3DOneSidedMaterialNode::getEmissiveTextureMapping());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DOneSidedMaterialNode::setNormalScaleUnchecked(
      src.X3DOneSidedMaterialNode::getNormalScale());
  dst.setNormalTexture(remap(src.getNormalTexture()));
  dst.X3DOneSidedMaterialNode::setNormalTextureMapping(
      src.X3DOneSidedMaterialNode::getNormalTextureMapping());
  dst.setTransparencyUnchecked(src.getTransparency());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneUnlitMaterial(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(UnlitMaterial))
    return nullptr;
  auto dst = std::make_shared<UnlitMaterial>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const UnlitMaterial>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
