#include "x3d/nodes/TwoSidedMaterial.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

TwoSidedMaterial::TwoSidedMaterial() noexcept
    : _ambientIntensity{getDefaultAmbientIntensity()},
      _backAmbientIntensity{getDefaultBackAmbientIntensity()},
      _backDiffuseColor{getDefaultBackDiffuseColor()},
      _backEmissiveColor{getDefaultBackEmissiveColor()},
      _backShininess{getDefaultBackShininess()},
      _backSpecularColor{getDefaultBackSpecularColor()},
      _backTransparency{getDefaultBackTransparency()},
      _diffuseColor{getDefaultDiffuseColor()},
      _emissiveColor{getDefaultEmissiveColor()},
      _separateBackColor{getDefaultSeparateBackColor()},
      _shininess{getDefaultShininess()},
      _specularColor{getDefaultSpecularColor()},
      _transparency{getDefaultTransparency()} {}

TwoSidedMaterial::~TwoSidedMaterial() = default;

std::string TwoSidedMaterial::getContainerFieldType() { return "xs:NMTOKEN"; }

SFFloat TwoSidedMaterial::getDefaultAmbientIntensity() { return 0.2f; }

void TwoSidedMaterial::validateAmbientIntensity(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("ambientIntensity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("ambientIntensity must be at most 1");
}

void TwoSidedMaterial::setAmbientIntensity(const SFFloat &value) {
  validateAmbientIntensity(value);
  setAmbientIntensityUnchecked(value);
}

void TwoSidedMaterial::setAmbientIntensityUnchecked(const SFFloat &value) {
  _ambientIntensity = value;
}

SFFloat TwoSidedMaterial::getDefaultBackAmbientIntensity() { return 0.2f; }

void TwoSidedMaterial::validateBackAmbientIntensity(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("backAmbientIntensity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("backAmbientIntensity must be at most 1");
}

void TwoSidedMaterial::setBackAmbientIntensity(const SFFloat &value) {
  validateBackAmbientIntensity(value);
  setBackAmbientIntensityUnchecked(value);
}

void TwoSidedMaterial::setBackAmbientIntensityUnchecked(const SFFloat &value) {
  _backAmbientIntensity = value;
}

SFColor TwoSidedMaterial::getDefaultBackDiffuseColor() {
  return SFColor{0.8f, 0.8f, 0.8f};
}

void TwoSidedMaterial::validateBackDiffuseColor(const SFColor &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("backDiffuseColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("backDiffuseColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("backDiffuseColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("backDiffuseColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("backDiffuseColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("backDiffuseColor.b must be at most 1");
}

void TwoSidedMaterial::setBackDiffuseColor(const SFColor &value) {
  validateBackDiffuseColor(value);
  setBackDiffuseColorUnchecked(value);
}

void TwoSidedMaterial::setBackDiffuseColorUnchecked(const SFColor &value) {
  _backDiffuseColor = value;
}

void TwoSidedMaterial::setBackDiffuseColor(SFColor &&value) {
  validateBackDiffuseColor(value);
  _backDiffuseColor = std::move(value);
}

SFColor TwoSidedMaterial::getDefaultBackEmissiveColor() {
  return SFColor{0, 0, 0};
}

void TwoSidedMaterial::validateBackEmissiveColor(const SFColor &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("backEmissiveColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("backEmissiveColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("backEmissiveColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("backEmissiveColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("backEmissiveColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("backEmissiveColor.b must be at most 1");
}

void TwoSidedMaterial::setBackEmissiveColor(const SFColor &value) {
  validateBackEmissiveColor(value);
  setBackEmissiveColorUnchecked(value);
}

void TwoSidedMaterial::setBackEmissiveColorUnchecked(const SFColor &value) {
  _backEmissiveColor = value;
}

void TwoSidedMaterial::setBackEmissiveColor(SFColor &&value) {
  validateBackEmissiveColor(value);
  _backEmissiveColor = std::move(value);
}

SFFloat TwoSidedMaterial::getDefaultBackShininess() { return 0.2f; }

void TwoSidedMaterial::validateBackShininess(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("backShininess must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("backShininess must be at most 1");
}

void TwoSidedMaterial::setBackShininess(const SFFloat &value) {
  validateBackShininess(value);
  setBackShininessUnchecked(value);
}

void TwoSidedMaterial::setBackShininessUnchecked(const SFFloat &value) {
  _backShininess = value;
}

SFColor TwoSidedMaterial::getDefaultBackSpecularColor() {
  return SFColor{0, 0, 0};
}

void TwoSidedMaterial::validateBackSpecularColor(const SFColor &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("backSpecularColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("backSpecularColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("backSpecularColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("backSpecularColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("backSpecularColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("backSpecularColor.b must be at most 1");
}

void TwoSidedMaterial::setBackSpecularColor(const SFColor &value) {
  validateBackSpecularColor(value);
  setBackSpecularColorUnchecked(value);
}

void TwoSidedMaterial::setBackSpecularColorUnchecked(const SFColor &value) {
  _backSpecularColor = value;
}

void TwoSidedMaterial::setBackSpecularColor(SFColor &&value) {
  validateBackSpecularColor(value);
  _backSpecularColor = std::move(value);
}

SFFloat TwoSidedMaterial::getDefaultBackTransparency() { return 0; }

void TwoSidedMaterial::validateBackTransparency(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("backTransparency must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("backTransparency must be at most 1");
}

void TwoSidedMaterial::setBackTransparency(const SFFloat &value) {
  validateBackTransparency(value);
  setBackTransparencyUnchecked(value);
}

void TwoSidedMaterial::setBackTransparencyUnchecked(const SFFloat &value) {
  _backTransparency = value;
}

SFColor TwoSidedMaterial::getDefaultDiffuseColor() {
  return SFColor{0.8f, 0.8f, 0.8f};
}

void TwoSidedMaterial::validateDiffuseColor(const SFColor &value) {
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

void TwoSidedMaterial::setDiffuseColor(const SFColor &value) {
  validateDiffuseColor(value);
  setDiffuseColorUnchecked(value);
}

void TwoSidedMaterial::setDiffuseColorUnchecked(const SFColor &value) {
  _diffuseColor = value;
}

void TwoSidedMaterial::setDiffuseColor(SFColor &&value) {
  validateDiffuseColor(value);
  _diffuseColor = std::move(value);
}

SFColor TwoSidedMaterial::getDefaultEmissiveColor() { return SFColor{0, 0, 0}; }

void TwoSidedMaterial::validateEmissiveColor(const SFColor &value) {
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

void TwoSidedMaterial::setEmissiveColor(const SFColor &value) {
  validateEmissiveColor(value);
  setEmissiveColorUnchecked(value);
}

void TwoSidedMaterial::setEmissiveColorUnchecked(const SFColor &value) {
  _emissiveColor = value;
}

void TwoSidedMaterial::setEmissiveColor(SFColor &&value) {
  validateEmissiveColor(value);
  _emissiveColor = std::move(value);
}

SFBool TwoSidedMaterial::getDefaultSeparateBackColor() { return false; }

SFFloat TwoSidedMaterial::getDefaultShininess() { return 0.2f; }

void TwoSidedMaterial::validateShininess(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("shininess must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("shininess must be at most 1");
}

void TwoSidedMaterial::setShininess(const SFFloat &value) {
  validateShininess(value);
  setShininessUnchecked(value);
}

void TwoSidedMaterial::setShininessUnchecked(const SFFloat &value) {
  _shininess = value;
}

SFColor TwoSidedMaterial::getDefaultSpecularColor() { return SFColor{0, 0, 0}; }

void TwoSidedMaterial::validateSpecularColor(const SFColor &value) {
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

void TwoSidedMaterial::setSpecularColor(const SFColor &value) {
  validateSpecularColor(value);
  setSpecularColorUnchecked(value);
}

void TwoSidedMaterial::setSpecularColorUnchecked(const SFColor &value) {
  _specularColor = value;
}

void TwoSidedMaterial::setSpecularColor(SFColor &&value) {
  validateSpecularColor(value);
  _specularColor = std::move(value);
}

SFFloat TwoSidedMaterial::getDefaultTransparency() { return 0; }

void TwoSidedMaterial::validateTransparency(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("transparency must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("transparency must be at most 1");
}

void TwoSidedMaterial::setTransparency(const SFFloat &value) {
  validateTransparency(value);
  setTransparencyUnchecked(value);
}

void TwoSidedMaterial::setTransparencyUnchecked(const SFFloat &value) {
  _transparency = value;
}

std::string TwoSidedMaterial::nodeTypeName() const {
  return "TwoSidedMaterial";
}

std::string TwoSidedMaterial::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TwoSidedMaterial::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &TwoSidedMaterial::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ambientIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getAmbientIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setAmbientIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getAmbientIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "backAmbientIntensity", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getBackAmbientIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setBackAmbientIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TwoSidedMaterial>(n).getBackAmbientIntensity(),
              &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "backDiffuseColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getBackDiffuseColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setBackDiffuseColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getBackDiffuseColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "backEmissiveColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getBackEmissiveColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setBackEmissiveColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getBackEmissiveColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "backShininess", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getBackShininess());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setBackShininessUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getBackShininess(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "backSpecularColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getBackSpecularColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setBackSpecularColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getBackSpecularColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "backTransparency", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getBackTransparency());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setBackTransparencyUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getBackTransparency(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "diffuseColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getDiffuseColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setDiffuseColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getDiffuseColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "emissiveColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getEmissiveColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setEmissiveColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getEmissiveColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TwoSidedMaterial>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "separateBackColor", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getSeparateBackColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setSeparateBackColor(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getSeparateBackColor(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "shininess", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TwoSidedMaterial>(n).getShininess());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setShininessUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getShininess(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "specularColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getSpecularColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setSpecularColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getSpecularColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "transparency", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).getTransparency());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).setTransparencyUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).getTransparency(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TwoSidedMaterial>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TwoSidedMaterial>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TwoSidedMaterial>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TwoSidedMaterial>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TwoSidedMaterial::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void TwoSidedMaterial::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesAmbientIntensity(getAmbientIntensity(), nodeTypeName(), getDEF(),
                              out);

  checkRangesBackAmbientIntensity(getBackAmbientIntensity(), nodeTypeName(),
                                  getDEF(), out);

  checkRangesBackDiffuseColor(getBackDiffuseColor(), nodeTypeName(), getDEF(),
                              out);

  checkRangesBackEmissiveColor(getBackEmissiveColor(), nodeTypeName(), getDEF(),
                               out);

  checkRangesBackShininess(getBackShininess(), nodeTypeName(), getDEF(), out);

  checkRangesBackSpecularColor(getBackSpecularColor(), nodeTypeName(), getDEF(),
                               out);

  checkRangesBackTransparency(getBackTransparency(), nodeTypeName(), getDEF(),
                              out);

  checkRangesDiffuseColor(getDiffuseColor(), nodeTypeName(), getDEF(), out);

  checkRangesEmissiveColor(getEmissiveColor(), nodeTypeName(), getDEF(), out);

  checkRangesShininess(getShininess(), nodeTypeName(), getDEF(), out);

  checkRangesSpecularColor(getSpecularColor(), nodeTypeName(), getDEF(), out);

  checkRangesTransparency(getTransparency(), nodeTypeName(), getDEF(), out);
}

void TwoSidedMaterial::checkRangesAmbientIntensity(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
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

void TwoSidedMaterial::checkRangesBackAmbientIntensity(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backAmbientIntensity",
                        x3d::core::rangeDetail("backAmbientIntensity", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backAmbientIntensity",
                        x3d::core::rangeDetail("backAmbientIntensity", value,
                                               "must be at most 1")});
}

void TwoSidedMaterial::checkRangesBackDiffuseColor(
    const SFColor &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backDiffuseColor",
                        x3d::core::rangeDetail("backDiffuseColor.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backDiffuseColor",
                        x3d::core::rangeDetail("backDiffuseColor.r", value.r,
                                               "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backDiffuseColor",
                        x3d::core::rangeDetail("backDiffuseColor.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backDiffuseColor",
                        x3d::core::rangeDetail("backDiffuseColor.g", value.g,
                                               "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backDiffuseColor",
                        x3d::core::rangeDetail("backDiffuseColor.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backDiffuseColor",
                        x3d::core::rangeDetail("backDiffuseColor.b", value.b,
                                               "must be at most 1")});
}

void TwoSidedMaterial::checkRangesBackEmissiveColor(
    const SFColor &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backEmissiveColor",
                        x3d::core::rangeDetail("backEmissiveColor.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backEmissiveColor",
                        x3d::core::rangeDetail("backEmissiveColor.r", value.r,
                                               "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backEmissiveColor",
                        x3d::core::rangeDetail("backEmissiveColor.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backEmissiveColor",
                        x3d::core::rangeDetail("backEmissiveColor.g", value.g,
                                               "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backEmissiveColor",
                        x3d::core::rangeDetail("backEmissiveColor.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backEmissiveColor",
                        x3d::core::rangeDetail("backEmissiveColor.b", value.b,
                                               "must be at most 1")});
}

void TwoSidedMaterial::checkRangesBackShininess(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "backShininess",
        x3d::core::rangeDetail("backShininess", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "backShininess",
        x3d::core::rangeDetail("backShininess", value, "must be at most 1")});
}

void TwoSidedMaterial::checkRangesBackSpecularColor(
    const SFColor &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backSpecularColor",
                        x3d::core::rangeDetail("backSpecularColor.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backSpecularColor",
                        x3d::core::rangeDetail("backSpecularColor.r", value.r,
                                               "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backSpecularColor",
                        x3d::core::rangeDetail("backSpecularColor.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backSpecularColor",
                        x3d::core::rangeDetail("backSpecularColor.g", value.g,
                                               "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backSpecularColor",
                        x3d::core::rangeDetail("backSpecularColor.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backSpecularColor",
                        x3d::core::rangeDetail("backSpecularColor.b", value.b,
                                               "must be at most 1")});
}

void TwoSidedMaterial::checkRangesBackTransparency(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backTransparency",
                        x3d::core::rangeDetail("backTransparency", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "backTransparency",
                        x3d::core::rangeDetail("backTransparency", value,
                                               "must be at most 1")});
}

void TwoSidedMaterial::checkRangesDiffuseColor(
    const SFColor &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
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

void TwoSidedMaterial::checkRangesEmissiveColor(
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

void TwoSidedMaterial::checkRangesShininess(const SFFloat &value,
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

void TwoSidedMaterial::checkRangesSpecularColor(
    const SFColor &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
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

void TwoSidedMaterial::checkRangesTransparency(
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
std::shared_ptr<X3DNode> createTwoSidedMaterial() {
  return std::make_shared<TwoSidedMaterial>();
}

static void cloneFields(const TwoSidedMaterial &src, TwoSidedMaterial &dst,
                        Remap &remap) {
  dst.setAmbientIntensityUnchecked(src.getAmbientIntensity());
  dst.setBackAmbientIntensityUnchecked(src.getBackAmbientIntensity());
  dst.setBackDiffuseColorUnchecked(src.getBackDiffuseColor());
  dst.setBackEmissiveColorUnchecked(src.getBackEmissiveColor());
  dst.setBackShininessUnchecked(src.getBackShininess());
  dst.setBackSpecularColorUnchecked(src.getBackSpecularColor());
  dst.setBackTransparencyUnchecked(src.getBackTransparency());
  dst.setDiffuseColorUnchecked(src.getDiffuseColor());
  dst.setEmissiveColorUnchecked(src.getEmissiveColor());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSeparateBackColor(src.getSeparateBackColor());
  dst.setShininessUnchecked(src.getShininess());
  dst.setSpecularColorUnchecked(src.getSpecularColor());
  dst.setTransparencyUnchecked(src.getTransparency());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneTwoSidedMaterial(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TwoSidedMaterial))
    return nullptr;
  auto dst = std::make_shared<TwoSidedMaterial>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TwoSidedMaterial>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
