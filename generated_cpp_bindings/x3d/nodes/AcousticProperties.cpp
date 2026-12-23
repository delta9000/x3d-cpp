#include "x3d/nodes/AcousticProperties.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

AcousticProperties::AcousticProperties() noexcept
    : _absorption{getDefaultAbsorption()}, _description{},
      _diffuse{getDefaultDiffuse()}, _enabled{getDefaultEnabled()},
      _refraction{getDefaultRefraction()}, _specular{getDefaultSpecular()} {}

AcousticProperties::~AcousticProperties() = default;

std::string AcousticProperties::getContainerFieldType() { return "xs:NMTOKEN"; }

SFFloat AcousticProperties::getDefaultAbsorption() { return 0; }

void AcousticProperties::validateAbsorption(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("absorption must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("absorption must be at most 1");
}

void AcousticProperties::setAbsorption(const SFFloat &value) {
  validateAbsorption(value);
  setAbsorptionUnchecked(value);
}

void AcousticProperties::setAbsorptionUnchecked(const SFFloat &value) {
  _absorption = value;
}

void AcousticProperties::setDescription(const SFString &value) {
  _description = value;
}

void AcousticProperties::setDescription(SFString &&value) {
  _description = std::move(value);
}

SFFloat AcousticProperties::getDefaultDiffuse() { return 0; }

void AcousticProperties::validateDiffuse(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("diffuse must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("diffuse must be at most 1");
}

void AcousticProperties::setDiffuse(const SFFloat &value) {
  validateDiffuse(value);
  setDiffuseUnchecked(value);
}

void AcousticProperties::setDiffuseUnchecked(const SFFloat &value) {
  _diffuse = value;
}

SFBool AcousticProperties::getDefaultEnabled() { return true; }

SFFloat AcousticProperties::getDefaultRefraction() { return 0; }

void AcousticProperties::validateRefraction(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("refraction must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("refraction must be at most 1");
}

void AcousticProperties::setRefraction(const SFFloat &value) {
  validateRefraction(value);
  setRefractionUnchecked(value);
}

void AcousticProperties::setRefractionUnchecked(const SFFloat &value) {
  _refraction = value;
}

SFFloat AcousticProperties::getDefaultSpecular() { return 0; }

void AcousticProperties::validateSpecular(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("specular must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("specular must be at most 1");
}

void AcousticProperties::setSpecular(const SFFloat &value) {
  validateSpecular(value);
  setSpecularUnchecked(value);
}

void AcousticProperties::setSpecularUnchecked(const SFFloat &value) {
  _specular = value;
}

std::string AcousticProperties::nodeTypeName() const {
  return "AcousticProperties";
}

std::string AcousticProperties::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion AcousticProperties::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &AcousticProperties::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "absorption", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const AcousticProperties>(n).getAbsorption());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).setAbsorptionUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).getAbsorption(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const AcousticProperties>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "diffuse", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const AcousticProperties>(n).getDiffuse());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).setDiffuseUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).getDiffuse(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const AcousticProperties>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const AcousticProperties>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const AcousticProperties>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "refraction", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const AcousticProperties>(n).getRefraction());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).setRefractionUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).getRefraction(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "specular", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const AcousticProperties>(n).getSpecular());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).setSpecularUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).getSpecular(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const AcousticProperties>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const AcousticProperties>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const AcousticProperties>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const AcousticProperties>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const AcousticProperties>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<AcousticProperties>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const AcousticProperties>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void AcousticProperties::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void AcousticProperties::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesAbsorption(getAbsorption(), nodeTypeName(), getDEF(), out);

  checkRangesDiffuse(getDiffuse(), nodeTypeName(), getDEF(), out);

  checkRangesRefraction(getRefraction(), nodeTypeName(), getDEF(), out);

  checkRangesSpecular(getSpecular(), nodeTypeName(), getDEF(), out);
}

void AcousticProperties::checkRangesAbsorption(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "absorption",
        x3d::core::rangeDetail("absorption", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "absorption",
        x3d::core::rangeDetail("absorption", value, "must be at most 1")});
}

void AcousticProperties::checkRangesDiffuse(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "diffuse",
        x3d::core::rangeDetail("diffuse", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "diffuse",
        x3d::core::rangeDetail("diffuse", value, "must be at most 1")});
}

void AcousticProperties::checkRangesRefraction(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "refraction",
        x3d::core::rangeDetail("refraction", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "refraction",
        x3d::core::rangeDetail("refraction", value, "must be at most 1")});
}

void AcousticProperties::checkRangesSpecular(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "specular",
        x3d::core::rangeDetail("specular", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "specular",
        x3d::core::rangeDetail("specular", value, "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createAcousticProperties() {
  return std::make_shared<AcousticProperties>();
}

static void cloneFields(const AcousticProperties &src, AcousticProperties &dst,
                        Remap &remap) {
  dst.setAbsorptionUnchecked(src.getAbsorption());
  dst.setDescription(src.getDescription());
  dst.setDiffuseUnchecked(src.getDiffuse());
  dst.setEnabled(src.getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRefractionUnchecked(src.getRefraction());
  dst.setSpecularUnchecked(src.getSpecular());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneAcousticProperties(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(AcousticProperties))
    return nullptr;
  auto dst = std::make_shared<AcousticProperties>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const AcousticProperties>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
