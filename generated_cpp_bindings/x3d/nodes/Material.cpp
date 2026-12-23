#include "x3d/nodes/Material.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Material::Material() noexcept
    : _ambientIntensity{getDefaultAmbientIntensity()},
      _ambientTexture{getDefaultAmbientTexture()}, _ambientTextureMapping{},
      _diffuseColor{getDefaultDiffuseColor()},
      _diffuseTexture{getDefaultDiffuseTexture()}, _diffuseTextureMapping{},
      _emissiveColor{getDefaultEmissiveColor()},
      _emissiveTexture{getDefaultEmissiveTexture()},
      _normalTexture{getDefaultNormalTexture()},
      _occlusionStrength{getDefaultOcclusionStrength()},
      _occlusionTexture{getDefaultOcclusionTexture()},
      _occlusionTextureMapping{}, _shininess{getDefaultShininess()},
      _shininessTexture{getDefaultShininessTexture()},
      _shininessTextureMapping{}, _specularColor{getDefaultSpecularColor()},
      _specularTexture{getDefaultSpecularTexture()}, _specularTextureMapping{},
      _transparency{getDefaultTransparency()} {}

Material::~Material() {
  releaseNodeRefs(_ambientTexture);
  releaseNodeRefs(_diffuseTexture);
  releaseNodeRefs(_emissiveTexture);
  releaseNodeRefs(_normalTexture);
  releaseNodeRefs(_occlusionTexture);
  releaseNodeRefs(_shininessTexture);
  releaseNodeRefs(_specularTexture);
}

std::string Material::getContainerFieldType() { return "xs:NMTOKEN"; }

SFFloat Material::getDefaultAmbientIntensity() { return 0.2f; }

void Material::validateAmbientIntensity(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("ambientIntensity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("ambientIntensity must be at most 1");
}

void Material::setAmbientIntensity(const SFFloat &value) {
  validateAmbientIntensity(value);
  setAmbientIntensityUnchecked(value);
}

void Material::setAmbientIntensityUnchecked(const SFFloat &value) {
  _ambientIntensity = value;
}

SFNode Material::getDefaultAmbientTexture() { return nullptr; }

const std::vector<std::string> &Material::acceptableAmbientTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void Material::setAmbientTexture(const SFNode &value) {
  _ambientTexture = value;
}

void Material::setAmbientTexture(SFNode &&value) {
  _ambientTexture = std::move(value);
}

void Material::setAmbientTextureMapping(const SFString &value) {
  _ambientTextureMapping = value;
}

void Material::setAmbientTextureMapping(SFString &&value) {
  _ambientTextureMapping = std::move(value);
}

SFColor Material::getDefaultDiffuseColor() { return SFColor{0.8f, 0.8f, 0.8f}; }

void Material::validateDiffuseColor(const SFColor &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("diffuseColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("diffuseColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("diffuseColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("diffuseColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("diffuseColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("diffuseColor.b must be at most 1");
}

void Material::setDiffuseColor(const SFColor &value) {
  validateDiffuseColor(value);
  setDiffuseColorUnchecked(value);
}

void Material::setDiffuseColorUnchecked(const SFColor &value) {
  _diffuseColor = value;
}

void Material::setDiffuseColor(SFColor &&value) {
  validateDiffuseColor(value);
  _diffuseColor = std::move(value);
}

SFNode Material::getDefaultDiffuseTexture() { return nullptr; }

const std::vector<std::string> &Material::acceptableDiffuseTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void Material::setDiffuseTexture(const SFNode &value) {
  _diffuseTexture = value;
}

void Material::setDiffuseTexture(SFNode &&value) {
  _diffuseTexture = std::move(value);
}

void Material::setDiffuseTextureMapping(const SFString &value) {
  _diffuseTextureMapping = value;
}

void Material::setDiffuseTextureMapping(SFString &&value) {
  _diffuseTextureMapping = std::move(value);
}

SFColor Material::getDefaultEmissiveColor() { return SFColor{0, 0, 0}; }

void Material::validateEmissiveColor(const SFColor &value) {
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

void Material::setEmissiveColor(const SFColor &value) {
  validateEmissiveColor(value);
  setEmissiveColorUnchecked(value);
}

void Material::setEmissiveColorUnchecked(const SFColor &value) {
  _emissiveColor = value;
}

void Material::setEmissiveColor(SFColor &&value) {
  validateEmissiveColor(value);
  _emissiveColor = std::move(value);
}

SFNode Material::getDefaultEmissiveTexture() { return nullptr; }

const std::vector<std::string> &Material::acceptableEmissiveTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void Material::setEmissiveTexture(const SFNode &value) {
  _emissiveTexture = value;
}

void Material::setEmissiveTexture(SFNode &&value) {
  _emissiveTexture = std::move(value);
}

SFNode Material::getDefaultNormalTexture() { return nullptr; }

const std::vector<std::string> &Material::acceptableNormalTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void Material::setNormalTexture(const SFNode &value) { _normalTexture = value; }

void Material::setNormalTexture(SFNode &&value) {
  _normalTexture = std::move(value);
}

SFFloat Material::getDefaultOcclusionStrength() { return 1; }

void Material::validateOcclusionStrength(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("occlusionStrength must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("occlusionStrength must be at most 1");
}

void Material::setOcclusionStrength(const SFFloat &value) {
  validateOcclusionStrength(value);
  setOcclusionStrengthUnchecked(value);
}

void Material::setOcclusionStrengthUnchecked(const SFFloat &value) {
  _occlusionStrength = value;
}

SFNode Material::getDefaultOcclusionTexture() { return nullptr; }

const std::vector<std::string> &
Material::acceptableOcclusionTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void Material::setOcclusionTexture(const SFNode &value) {
  _occlusionTexture = value;
}

void Material::setOcclusionTexture(SFNode &&value) {
  _occlusionTexture = std::move(value);
}

void Material::setOcclusionTextureMapping(const SFString &value) {
  _occlusionTextureMapping = value;
}

void Material::setOcclusionTextureMapping(SFString &&value) {
  _occlusionTextureMapping = std::move(value);
}

SFFloat Material::getDefaultShininess() { return 0.2f; }

void Material::validateShininess(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("shininess must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("shininess must be at most 1");
}

void Material::setShininess(const SFFloat &value) {
  validateShininess(value);
  setShininessUnchecked(value);
}

void Material::setShininessUnchecked(const SFFloat &value) {
  _shininess = value;
}

SFNode Material::getDefaultShininessTexture() { return nullptr; }

const std::vector<std::string> &
Material::acceptableShininessTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void Material::setShininessTexture(const SFNode &value) {
  _shininessTexture = value;
}

void Material::setShininessTexture(SFNode &&value) {
  _shininessTexture = std::move(value);
}

void Material::setShininessTextureMapping(const SFString &value) {
  _shininessTextureMapping = value;
}

void Material::setShininessTextureMapping(SFString &&value) {
  _shininessTextureMapping = std::move(value);
}

SFColor Material::getDefaultSpecularColor() { return SFColor{0, 0, 0}; }

void Material::validateSpecularColor(const SFColor &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("specularColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("specularColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("specularColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("specularColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("specularColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("specularColor.b must be at most 1");
}

void Material::setSpecularColor(const SFColor &value) {
  validateSpecularColor(value);
  setSpecularColorUnchecked(value);
}

void Material::setSpecularColorUnchecked(const SFColor &value) {
  _specularColor = value;
}

void Material::setSpecularColor(SFColor &&value) {
  validateSpecularColor(value);
  _specularColor = std::move(value);
}

SFNode Material::getDefaultSpecularTexture() { return nullptr; }

const std::vector<std::string> &Material::acceptableSpecularTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void Material::setSpecularTexture(const SFNode &value) {
  _specularTexture = value;
}

void Material::setSpecularTexture(SFNode &&value) {
  _specularTexture = std::move(value);
}

void Material::setSpecularTextureMapping(const SFString &value) {
  _specularTextureMapping = value;
}

void Material::setSpecularTextureMapping(SFString &&value) {
  _specularTextureMapping = std::move(value);
}

SFFloat Material::getDefaultTransparency() { return 0; }

void Material::validateTransparency(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("transparency must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("transparency must be at most 1");
}

void Material::setTransparency(const SFFloat &value) {
  validateTransparency(value);
  setTransparencyUnchecked(value);
}

void Material::setTransparencyUnchecked(const SFFloat &value) {
  _transparency = value;
}

std::string Material::nodeTypeName() const { return "Material"; }

std::string Material::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Material::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Material::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ambientIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getAmbientIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setAmbientIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getAmbientIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "ambientTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "ambientTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getAmbientTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setAmbientTexture(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getAmbientTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "ambientTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Material>(n).getAmbientTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setAmbientTextureMapping(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getAmbientTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "diffuseColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getDiffuseColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setDiffuseColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getDiffuseColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "diffuseTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "diffuseTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getDiffuseTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setDiffuseTexture(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getDiffuseTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "diffuseTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Material>(n).getDiffuseTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setDiffuseTextureMapping(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getDiffuseTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "emissiveColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getEmissiveColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setEmissiveColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getEmissiveColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "emissiveTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "emissiveTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getEmissiveTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setEmissiveTexture(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getEmissiveTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "emissiveTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Material>(n)
                  .X3DOneSidedMaterialNode::getEmissiveTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n)
              .X3DOneSidedMaterialNode::setEmissiveTextureMapping(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n)
                       .X3DOneSidedMaterialNode::getEmissiveTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normalScale", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n)
                              .X3DOneSidedMaterialNode::getNormalScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n)
              .X3DOneSidedMaterialNode::setNormalScaleUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n)
                       .X3DOneSidedMaterialNode::getNormalScale(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "normalTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getNormalTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setNormalTexture(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getNormalTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalTextureMapping", X3DFieldType::SFString, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Material>(n)
                  .X3DOneSidedMaterialNode::getNormalTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n)
              .X3DOneSidedMaterialNode::setNormalTextureMapping(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n)
                       .X3DOneSidedMaterialNode::getNormalTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "occlusionStrength", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getOcclusionStrength());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setOcclusionStrengthUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getOcclusionStrength(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "occlusionTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "occlusionTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getOcclusionTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setOcclusionTexture(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getOcclusionTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "occlusionTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Material>(n).getOcclusionTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setOcclusionTextureMapping(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getOcclusionTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shininess", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getShininess());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setShininessUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getShininess(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "shininessTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "shininessTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getShininessTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setShininessTexture(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getShininessTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shininessTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Material>(n).getShininessTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setShininessTextureMapping(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getShininessTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "specularColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getSpecularColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setSpecularColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getSpecularColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "specularTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "specularTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getSpecularTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setSpecularTexture(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getSpecularTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "specularTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Material>(n).getSpecularTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setSpecularTextureMapping(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getSpecularTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "transparency", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).getTransparency());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).setTransparencyUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).getTransparency(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Material>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Material>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Material>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Material::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Material::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesAmbientIntensity(getAmbientIntensity(), nodeTypeName(), getDEF(),
                              out);

  checkRangesDiffuseColor(getDiffuseColor(), nodeTypeName(), getDEF(), out);

  checkRangesEmissiveColor(getEmissiveColor(), nodeTypeName(), getDEF(), out);

  X3DOneSidedMaterialNode::checkRangesNormalScale(
      X3DOneSidedMaterialNode::getNormalScale(), nodeTypeName(), getDEF(), out);

  checkRangesOcclusionStrength(getOcclusionStrength(), nodeTypeName(), getDEF(),
                               out);

  checkRangesShininess(getShininess(), nodeTypeName(), getDEF(), out);

  checkRangesSpecularColor(getSpecularColor(), nodeTypeName(), getDEF(), out);

  checkRangesTransparency(getTransparency(), nodeTypeName(), getDEF(), out);
}

void Material::checkRangesAmbientIntensity(const SFFloat &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "ambientIntensity",
                        x3d::core::rangeDetail("ambientIntensity", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "ambientIntensity",
                        x3d::core::rangeDetail("ambientIntensity", value,
                                               "must be at most 1")});
}

void Material::checkRangesDiffuseColor(const SFColor &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "diffuseColor",
                        x3d::core::rangeDetail("diffuseColor.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "diffuseColor",
                        x3d::core::rangeDetail("diffuseColor.r", value.r,
                                               "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "diffuseColor",
                        x3d::core::rangeDetail("diffuseColor.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "diffuseColor",
                        x3d::core::rangeDetail("diffuseColor.g", value.g,
                                               "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "diffuseColor",
                        x3d::core::rangeDetail("diffuseColor.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "diffuseColor",
                        x3d::core::rangeDetail("diffuseColor.b", value.b,
                                               "must be at most 1")});
}

void Material::checkRangesEmissiveColor(const SFColor &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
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

void Material::checkRangesOcclusionStrength(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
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

void Material::checkRangesShininess(const SFFloat &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "shininess",
        x3d::core::rangeDetail("shininess", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "shininess",
        x3d::core::rangeDetail("shininess", value, "must be at most 1")});
}

void Material::checkRangesSpecularColor(const SFColor &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "specularColor",
                        x3d::core::rangeDetail("specularColor.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "specularColor",
                        x3d::core::rangeDetail("specularColor.r", value.r,
                                               "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "specularColor",
                        x3d::core::rangeDetail("specularColor.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "specularColor",
                        x3d::core::rangeDetail("specularColor.g", value.g,
                                               "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "specularColor",
                        x3d::core::rangeDetail("specularColor.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "specularColor",
                        x3d::core::rangeDetail("specularColor.b", value.b,
                                               "must be at most 1")});
}

void Material::checkRangesTransparency(const SFFloat &value,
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
std::shared_ptr<X3DNode> createMaterial() {
  return std::make_shared<Material>();
}

static void cloneFields(const Material &src, Material &dst, Remap &remap) {
  dst.setAmbientIntensityUnchecked(src.getAmbientIntensity());
  dst.setAmbientTexture(remap(src.getAmbientTexture()));
  dst.setAmbientTextureMapping(src.getAmbientTextureMapping());
  dst.setDiffuseColorUnchecked(src.getDiffuseColor());
  dst.setDiffuseTexture(remap(src.getDiffuseTexture()));
  dst.setDiffuseTextureMapping(src.getDiffuseTextureMapping());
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
  dst.setOcclusionStrengthUnchecked(src.getOcclusionStrength());
  dst.setOcclusionTexture(remap(src.getOcclusionTexture()));
  dst.setOcclusionTextureMapping(src.getOcclusionTextureMapping());
  dst.setShininessUnchecked(src.getShininess());
  dst.setShininessTexture(remap(src.getShininessTexture()));
  dst.setShininessTextureMapping(src.getShininessTextureMapping());
  dst.setSpecularColorUnchecked(src.getSpecularColor());
  dst.setSpecularTexture(remap(src.getSpecularTexture()));
  dst.setSpecularTextureMapping(src.getSpecularTextureMapping());
  dst.setTransparencyUnchecked(src.getTransparency());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneMaterial(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Material))
    return nullptr;
  auto dst = std::make_shared<Material>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Material>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
