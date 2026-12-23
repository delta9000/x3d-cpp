#include "x3d/nodes/PhysicalMaterial.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

PhysicalMaterial::PhysicalMaterial() noexcept
    : _baseColor{getDefaultBaseColor()}, _baseTexture{getDefaultBaseTexture()},
      _baseTextureMapping{}, _emissiveColor{getDefaultEmissiveColor()},
      _emissiveTexture{getDefaultEmissiveTexture()},
      _metallic{getDefaultMetallic()},
      _metallicRoughnessTexture{getDefaultMetallicRoughnessTexture()},
      _metallicRoughnessTextureMapping{},
      _normalTexture{getDefaultNormalTexture()},
      _occlusionStrength{getDefaultOcclusionStrength()},
      _occlusionTexture{getDefaultOcclusionTexture()},
      _occlusionTextureMapping{}, _roughness{getDefaultRoughness()},
      _transparency{getDefaultTransparency()} {}

PhysicalMaterial::~PhysicalMaterial() {
  releaseNodeRefs(_baseTexture);
  releaseNodeRefs(_emissiveTexture);
  releaseNodeRefs(_metallicRoughnessTexture);
  releaseNodeRefs(_normalTexture);
  releaseNodeRefs(_occlusionTexture);
}

std::string PhysicalMaterial::getContainerFieldType() { return "xs:NMTOKEN"; }

SFColor PhysicalMaterial::getDefaultBaseColor() { return SFColor{1, 1, 1}; }

void PhysicalMaterial::validateBaseColor(const SFColor &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("baseColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("baseColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("baseColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("baseColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("baseColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("baseColor.b must be at most 1");
}

void PhysicalMaterial::setBaseColor(const SFColor &value) {
  validateBaseColor(value);
  setBaseColorUnchecked(value);
}

void PhysicalMaterial::setBaseColorUnchecked(const SFColor &value) {
  _baseColor = value;
}

void PhysicalMaterial::setBaseColor(SFColor &&value) {
  validateBaseColor(value);
  _baseColor = std::move(value);
}

SFNode PhysicalMaterial::getDefaultBaseTexture() { return nullptr; }

const std::vector<std::string> &
PhysicalMaterial::acceptableBaseTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void PhysicalMaterial::setBaseTexture(const SFNode &value) {
  _baseTexture = value;
}

void PhysicalMaterial::setBaseTexture(SFNode &&value) {
  _baseTexture = std::move(value);
}

void PhysicalMaterial::setBaseTextureMapping(const SFString &value) {
  _baseTextureMapping = value;
}

void PhysicalMaterial::setBaseTextureMapping(SFString &&value) {
  _baseTextureMapping = std::move(value);
}

SFColor PhysicalMaterial::getDefaultEmissiveColor() { return SFColor{0, 0, 0}; }

void PhysicalMaterial::validateEmissiveColor(const SFColor &value) {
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

void PhysicalMaterial::setEmissiveColor(const SFColor &value) {
  validateEmissiveColor(value);
  setEmissiveColorUnchecked(value);
}

void PhysicalMaterial::setEmissiveColorUnchecked(const SFColor &value) {
  _emissiveColor = value;
}

void PhysicalMaterial::setEmissiveColor(SFColor &&value) {
  validateEmissiveColor(value);
  _emissiveColor = std::move(value);
}

SFNode PhysicalMaterial::getDefaultEmissiveTexture() { return nullptr; }

const std::vector<std::string> &
PhysicalMaterial::acceptableEmissiveTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void PhysicalMaterial::setEmissiveTexture(const SFNode &value) {
  _emissiveTexture = value;
}

void PhysicalMaterial::setEmissiveTexture(SFNode &&value) {
  _emissiveTexture = std::move(value);
}

SFFloat PhysicalMaterial::getDefaultMetallic() { return 1; }

void PhysicalMaterial::validateMetallic(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("metallic must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("metallic must be at most 1");
}

void PhysicalMaterial::setMetallic(const SFFloat &value) {
  validateMetallic(value);
  setMetallicUnchecked(value);
}

void PhysicalMaterial::setMetallicUnchecked(const SFFloat &value) {
  _metallic = value;
}

SFNode PhysicalMaterial::getDefaultMetallicRoughnessTexture() {
  return nullptr;
}

const std::vector<std::string> &
PhysicalMaterial::acceptableMetallicRoughnessTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void PhysicalMaterial::setMetallicRoughnessTexture(const SFNode &value) {
  _metallicRoughnessTexture = value;
}

void PhysicalMaterial::setMetallicRoughnessTexture(SFNode &&value) {
  _metallicRoughnessTexture = std::move(value);
}

void PhysicalMaterial::setMetallicRoughnessTextureMapping(
    const SFString &value) {
  _metallicRoughnessTextureMapping = value;
}

void PhysicalMaterial::setMetallicRoughnessTextureMapping(SFString &&value) {
  _metallicRoughnessTextureMapping = std::move(value);
}

SFNode PhysicalMaterial::getDefaultNormalTexture() { return nullptr; }

const std::vector<std::string> &
PhysicalMaterial::acceptableNormalTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void PhysicalMaterial::setNormalTexture(const SFNode &value) {
  _normalTexture = value;
}

void PhysicalMaterial::setNormalTexture(SFNode &&value) {
  _normalTexture = std::move(value);
}

SFFloat PhysicalMaterial::getDefaultOcclusionStrength() { return 1; }

void PhysicalMaterial::validateOcclusionStrength(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("occlusionStrength must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("occlusionStrength must be at most 1");
}

void PhysicalMaterial::setOcclusionStrength(const SFFloat &value) {
  validateOcclusionStrength(value);
  setOcclusionStrengthUnchecked(value);
}

void PhysicalMaterial::setOcclusionStrengthUnchecked(const SFFloat &value) {
  _occlusionStrength = value;
}

SFNode PhysicalMaterial::getDefaultOcclusionTexture() { return nullptr; }

const std::vector<std::string> &
PhysicalMaterial::acceptableOcclusionTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void PhysicalMaterial::setOcclusionTexture(const SFNode &value) {
  _occlusionTexture = value;
}

void PhysicalMaterial::setOcclusionTexture(SFNode &&value) {
  _occlusionTexture = std::move(value);
}

void PhysicalMaterial::setOcclusionTextureMapping(const SFString &value) {
  _occlusionTextureMapping = value;
}

void PhysicalMaterial::setOcclusionTextureMapping(SFString &&value) {
  _occlusionTextureMapping = std::move(value);
}

SFFloat PhysicalMaterial::getDefaultRoughness() { return 1; }

void PhysicalMaterial::validateRoughness(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("roughness must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("roughness must be at most 1");
}

void PhysicalMaterial::setRoughness(const SFFloat &value) {
  validateRoughness(value);
  setRoughnessUnchecked(value);
}

void PhysicalMaterial::setRoughnessUnchecked(const SFFloat &value) {
  _roughness = value;
}

SFFloat PhysicalMaterial::getDefaultTransparency() { return 0; }

void PhysicalMaterial::validateTransparency(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("transparency must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("transparency must be at most 1");
}

void PhysicalMaterial::setTransparency(const SFFloat &value) {
  validateTransparency(value);
  setTransparencyUnchecked(value);
}

void PhysicalMaterial::setTransparencyUnchecked(const SFFloat &value) {
  _transparency = value;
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
    out.push_back(RangeDiagnostic{
        nodeType, defName, "baseColor",
        x3d::core::rangeDetail("baseColor.r", value.r, "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "baseColor",
        x3d::core::rangeDetail("baseColor.r", value.r, "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "baseColor",
        x3d::core::rangeDetail("baseColor.g", value.g, "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "baseColor",
        x3d::core::rangeDetail("baseColor.g", value.g, "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "baseColor",
        x3d::core::rangeDetail("baseColor.b", value.b, "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "baseColor",
        x3d::core::rangeDetail("baseColor.b", value.b, "must be at most 1")});
}

void PhysicalMaterial::checkRangesEmissiveColor(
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

void PhysicalMaterial::checkRangesMetallic(const SFFloat &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "metallic",
        x3d::core::rangeDetail("metallic", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "metallic",
        x3d::core::rangeDetail("metallic", value, "must be at most 1")});
}

void PhysicalMaterial::checkRangesOcclusionStrength(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "occlusionStrength",
                        x3d::core::rangeDetail("occlusionStrength", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "occlusionStrength",
                        x3d::core::rangeDetail("occlusionStrength", value,
                                               "must be at most 1")});
}

void PhysicalMaterial::checkRangesRoughness(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "roughness",
        x3d::core::rangeDetail("roughness", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "roughness",
        x3d::core::rangeDetail("roughness", value, "must be at most 1")});
}

void PhysicalMaterial::checkRangesTransparency(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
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
