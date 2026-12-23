#include "x3d/nodes/CollisionCollection.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

CollisionCollection::CollisionCollection()
    : _appliedParameters{getDefaultAppliedParameters()},
      _bounce{getDefaultBounce()}, _collidables{}, _description{},
      _enabled{getDefaultEnabled()},
      _frictionCoefficients{getDefaultFrictionCoefficients()},
      _minBounceSpeed{getDefaultMinBounceSpeed()},
      _slipFactors{getDefaultSlipFactors()},
      _softnessConstantForceMix{getDefaultSoftnessConstantForceMix()},
      _softnessErrorCorrection{getDefaultSoftnessErrorCorrection()},
      _surfaceSpeed{getDefaultSurfaceSpeed()} {}

CollisionCollection::~CollisionCollection() { releaseNodeRefs(_collidables); }

std::string CollisionCollection::getContainerFieldType() {
  return "xs:NMTOKEN";
}

std::vector<AppliedParametersChoices>
CollisionCollection::getDefaultAppliedParameters() {
  return std::vector<AppliedParametersChoices>{
      AppliedParametersChoices::BOUNCE};
}

void CollisionCollection::setAppliedParameters(
    const std::vector<AppliedParametersChoices> &value) {
  _appliedParameters = value;
}

void CollisionCollection::setAppliedParameters(
    std::vector<AppliedParametersChoices> &&value) {
  _appliedParameters = std::move(value);
}

SFFloat CollisionCollection::getDefaultBounce() { return 0; }

void CollisionCollection::validateBounce(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("bounce must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("bounce must be at most 1");
}

void CollisionCollection::setBounce(const SFFloat &value) {
  validateBounce(value);
  setBounceUnchecked(value);
}

void CollisionCollection::setBounceUnchecked(const SFFloat &value) {
  _bounce = value;
}

const std::vector<std::string> &
CollisionCollection::acceptableCollidablesNodeTypes() {
  static const std::vector<std::string> types = {"X3DNBodyCollisionSpaceNode",
                                                 "X3DNBodyCollidableNode"};
  return types;
}

void CollisionCollection::setCollidables(const MFNode &value) {
  _collidables = value;
}

void CollisionCollection::setCollidables(MFNode &&value) {
  _collidables = std::move(value);
}

void CollisionCollection::setDescription(const SFString &value) {
  _description = value;
}

void CollisionCollection::setDescription(SFString &&value) {
  _description = std::move(value);
}

SFBool CollisionCollection::getDefaultEnabled() { return true; }

SFVec2f CollisionCollection::getDefaultFrictionCoefficients() {
  return SFVec2f{0, 0};
}

void CollisionCollection::validateFrictionCoefficients(const SFVec2f &value) {
  if (value.x < 0.0f)
    throw std::out_of_range("frictionCoefficients.x must be at least 0");

  if (value.y < 0.0f)
    throw std::out_of_range("frictionCoefficients.y must be at least 0");
}

void CollisionCollection::setFrictionCoefficients(const SFVec2f &value) {
  validateFrictionCoefficients(value);
  setFrictionCoefficientsUnchecked(value);
}

void CollisionCollection::setFrictionCoefficientsUnchecked(
    const SFVec2f &value) {
  _frictionCoefficients = value;
}

void CollisionCollection::setFrictionCoefficients(SFVec2f &&value) {
  validateFrictionCoefficients(value);
  _frictionCoefficients = std::move(value);
}

SFFloat CollisionCollection::getDefaultMinBounceSpeed() { return 0.1f; }

void CollisionCollection::validateMinBounceSpeed(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("minBounceSpeed must be at least 0");
}

void CollisionCollection::setMinBounceSpeed(const SFFloat &value) {
  validateMinBounceSpeed(value);
  setMinBounceSpeedUnchecked(value);
}

void CollisionCollection::setMinBounceSpeedUnchecked(const SFFloat &value) {
  _minBounceSpeed = value;
}

SFVec2f CollisionCollection::getDefaultSlipFactors() { return SFVec2f{0, 0}; }

SFFloat CollisionCollection::getDefaultSoftnessConstantForceMix() {
  return 0.0001f;
}

void CollisionCollection::validateSoftnessConstantForceMix(
    const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("softnessConstantForceMix must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("softnessConstantForceMix must be at most 1");
}

void CollisionCollection::setSoftnessConstantForceMix(const SFFloat &value) {
  validateSoftnessConstantForceMix(value);
  setSoftnessConstantForceMixUnchecked(value);
}

void CollisionCollection::setSoftnessConstantForceMixUnchecked(
    const SFFloat &value) {
  _softnessConstantForceMix = value;
}

SFFloat CollisionCollection::getDefaultSoftnessErrorCorrection() {
  return 0.8f;
}

void CollisionCollection::validateSoftnessErrorCorrection(
    const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("softnessErrorCorrection must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("softnessErrorCorrection must be at most 1");
}

void CollisionCollection::setSoftnessErrorCorrection(const SFFloat &value) {
  validateSoftnessErrorCorrection(value);
  setSoftnessErrorCorrectionUnchecked(value);
}

void CollisionCollection::setSoftnessErrorCorrectionUnchecked(
    const SFFloat &value) {
  _softnessErrorCorrection = value;
}

SFVec2f CollisionCollection::getDefaultSurfaceSpeed() { return SFVec2f{0, 0}; }

std::string CollisionCollection::nodeTypeName() const {
  return "CollisionCollection";
}

std::string CollisionCollection::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion CollisionCollection::introducedIn() const {
  return X3DVersion{3, 2};
}

const FieldTable &CollisionCollection::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "appliedParameters", X3DFieldType::MFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).getAppliedParameters());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setAppliedParameters(
              std::any_cast<std::vector<AppliedParametersChoices>>(v));
        },

        [](const X3DNode &n) -> std::string {
          const auto &vec =
              nodeCast<const CollisionCollection>(n).getAppliedParameters();
          std::string out;
          for (std::size_t i = 0; i < vec.size(); ++i) {
            if (i)
              out += ' ';
            out += to_string(vec[i]);
          }
          return out;
        },

        [](X3DNode &n, const std::string &s) {
          std::vector<AppliedParametersChoices> vec;
          for (const auto &tok : parseEnumTokens(s)) {
            AppliedParametersChoices ev;
            if (from_string(tok, ev))
              vec.push_back(ev);
          }
          nodeCast<CollisionCollection>(n).setAppliedParameters(std::move(vec));
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const CollisionCollection>(n).getAppliedParameters(),
              &typeid(std::vector<AppliedParametersChoices>)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<AppliedParametersChoices>::values)});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionCollection>(n)
                              .X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n)
              .X3DBoundedObject::setBboxCenterUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n)
                       .X3DBoundedObject::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionCollection>(n)
                              .X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n)
                       .X3DBoundedObject::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionCollection>(n)
                              .X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n)
              .X3DBoundedObject::setBboxSizeUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n)
                       .X3DBoundedObject::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bounce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionCollection>(n).getBounce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setBounceUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).getBounce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "collidables", X3DFieldType::MFNode, AccessType::InputOutput,
        "collidables",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).getCollidables());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setCollidables(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).getCollidables(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionCollection>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "frictionCoefficients", X3DFieldType::SFVec2f, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).getFrictionCoefficients());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setFrictionCoefficientsUnchecked(
              std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const CollisionCollection>(n).getFrictionCoefficients(),
              &typeid(SFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const CollisionCollection>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "minBounceSpeed", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).getMinBounceSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setMinBounceSpeedUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).getMinBounceSpeed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "slipFactors", X3DFieldType::SFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).getSlipFactors());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setSlipFactors(
              std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).getSlipFactors(),
                  &typeid(SFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "softnessConstantForceMix", X3DFieldType::SFFloat,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionCollection>(n)
                              .getSoftnessConstantForceMix());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setSoftnessConstantForceMixUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n)
                       .getSoftnessConstantForceMix(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "softnessErrorCorrection", X3DFieldType::SFFloat,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionCollection>(n)
                              .getSoftnessErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setSoftnessErrorCorrectionUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n)
                       .getSoftnessErrorCorrection(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "surfaceSpeed", X3DFieldType::SFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).getSurfaceSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).setSurfaceSpeed(
              std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).getSurfaceSpeed(),
                  &typeid(SFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionCollection>(n)
                              .X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n)
                       .X3DBoundedObject::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionCollection>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionCollection>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionCollection>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void CollisionCollection::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void CollisionCollection::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesBounce(getBounce(), nodeTypeName(), getDEF(), out);

  checkRangesFrictionCoefficients(getFrictionCoefficients(), nodeTypeName(),
                                  getDEF(), out);

  checkRangesMinBounceSpeed(getMinBounceSpeed(), nodeTypeName(), getDEF(), out);

  checkRangesSoftnessConstantForceMix(getSoftnessConstantForceMix(),
                                      nodeTypeName(), getDEF(), out);

  checkRangesSoftnessErrorCorrection(getSoftnessErrorCorrection(),
                                     nodeTypeName(), getDEF(), out);
}

void CollisionCollection::checkRangesBounce(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "bounce",
        x3d::core::rangeDetail("bounce", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "bounce",
        x3d::core::rangeDetail("bounce", value, "must be at most 1")});
}

void CollisionCollection::checkRangesFrictionCoefficients(
    const SFVec2f &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.x < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "frictionCoefficients",
                        x3d::core::rangeDetail("frictionCoefficients.x",
                                               value.x, "must be at least 0")});

  if (value.y < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "frictionCoefficients",
                        x3d::core::rangeDetail("frictionCoefficients.y",
                                               value.y, "must be at least 0")});
}

void CollisionCollection::checkRangesMinBounceSpeed(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "minBounceSpeed",
        x3d::core::rangeDetail("minBounceSpeed", value, "must be at least 0")});
}

void CollisionCollection::checkRangesSoftnessConstantForceMix(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "softnessConstantForceMix",
                        x3d::core::rangeDetail("softnessConstantForceMix",
                                               value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "softnessConstantForceMix",
                        x3d::core::rangeDetail("softnessConstantForceMix",
                                               value, "must be at most 1")});
}

void CollisionCollection::checkRangesSoftnessErrorCorrection(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "softnessErrorCorrection",
                        x3d::core::rangeDetail("softnessErrorCorrection", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "softnessErrorCorrection",
                        x3d::core::rangeDetail("softnessErrorCorrection", value,
                                               "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createCollisionCollection() {
  return std::make_shared<CollisionCollection>();
}

static void cloneFields(const CollisionCollection &src,
                        CollisionCollection &dst, Remap &remap) {
  dst.setAppliedParameters(src.getAppliedParameters());
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.setBounceUnchecked(src.getBounce());
  dst.setCollidables(remap(src.getCollidables()));
  dst.setDescription(src.getDescription());
  dst.setEnabled(src.getEnabled());
  dst.setFrictionCoefficientsUnchecked(src.getFrictionCoefficients());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMinBounceSpeedUnchecked(src.getMinBounceSpeed());
  dst.setSlipFactors(src.getSlipFactors());
  dst.setSoftnessConstantForceMixUnchecked(src.getSoftnessConstantForceMix());
  dst.setSoftnessErrorCorrectionUnchecked(src.getSoftnessErrorCorrection());
  dst.setSurfaceSpeed(src.getSurfaceSpeed());
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneCollisionCollection(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(CollisionCollection))
    return nullptr;
  auto dst = std::make_shared<CollisionCollection>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const CollisionCollection>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
