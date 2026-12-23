#include "x3d/nodes/Contact.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Contact::Contact()
    : _appliedParameters{getDefaultAppliedParameters()},
      _body1{getDefaultBody1()}, _body2{getDefaultBody2()},
      _bounce{getDefaultBounce()}, _contactNormal{getDefaultContactNormal()},
      _depth{getDefaultDepth()},
      _frictionCoefficients{getDefaultFrictionCoefficients()},
      _frictionDirection{getDefaultFrictionDirection()},
      _geometry1{getDefaultGeometry1()}, _geometry2{getDefaultGeometry2()},
      _minBounceSpeed{getDefaultMinBounceSpeed()},
      _position{getDefaultPosition()},
      _slipCoefficients{getDefaultSlipCoefficients()},
      _softnessConstantForceMix{getDefaultSoftnessConstantForceMix()},
      _softnessErrorCorrection{getDefaultSoftnessErrorCorrection()},
      _surfaceSpeed{getDefaultSurfaceSpeed()} {}

Contact::~Contact() {
  releaseNodeRefs(_body1);
  releaseNodeRefs(_body2);
  releaseNodeRefs(_geometry1);
  releaseNodeRefs(_geometry2);
}

std::string Contact::getContainerFieldType() { return "xs:NMTOKEN"; }

std::vector<AppliedParametersChoices> Contact::getDefaultAppliedParameters() {
  return std::vector<AppliedParametersChoices>{
      AppliedParametersChoices::BOUNCE};
}

void Contact::setAppliedParameters(
    const std::vector<AppliedParametersChoices> &value) {
  _appliedParameters = value;
}

void Contact::setAppliedParameters(
    std::vector<AppliedParametersChoices> &&value) {
  _appliedParameters = std::move(value);
}

SFNode Contact::getDefaultBody1() { return nullptr; }

const std::vector<std::string> &Contact::acceptableBody1NodeTypes() {
  static const std::vector<std::string> types = {"RigidBody"};
  return types;
}

void Contact::setBody1(const SFNode &value) { _body1 = value; }

void Contact::setBody1(SFNode &&value) { _body1 = std::move(value); }

SFNode Contact::getDefaultBody2() { return nullptr; }

const std::vector<std::string> &Contact::acceptableBody2NodeTypes() {
  static const std::vector<std::string> types = {"RigidBody"};
  return types;
}

void Contact::setBody2(const SFNode &value) { _body2 = value; }

void Contact::setBody2(SFNode &&value) { _body2 = std::move(value); }

SFFloat Contact::getDefaultBounce() { return 0; }

void Contact::validateBounce(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("bounce must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("bounce must be at most 1");
}

void Contact::setBounce(const SFFloat &value) {
  validateBounce(value);
  setBounceUnchecked(value);
}

void Contact::setBounceUnchecked(const SFFloat &value) { _bounce = value; }

SFVec3f Contact::getDefaultContactNormal() { return SFVec3f{0, 1, 0}; }

SFFloat Contact::getDefaultDepth() { return 0; }

SFVec2f Contact::getDefaultFrictionCoefficients() { return SFVec2f{0, 0}; }

void Contact::validateFrictionCoefficients(const SFVec2f &value) {
  if (value.x < 0.0f)
    throw std::out_of_range("frictionCoefficients.x must be at least 0");

  if (value.y < 0.0f)
    throw std::out_of_range("frictionCoefficients.y must be at least 0");
}

void Contact::setFrictionCoefficients(const SFVec2f &value) {
  validateFrictionCoefficients(value);
  setFrictionCoefficientsUnchecked(value);
}

void Contact::setFrictionCoefficientsUnchecked(const SFVec2f &value) {
  _frictionCoefficients = value;
}

void Contact::setFrictionCoefficients(SFVec2f &&value) {
  validateFrictionCoefficients(value);
  _frictionCoefficients = std::move(value);
}

SFVec3f Contact::getDefaultFrictionDirection() { return SFVec3f{0, 1, 0}; }

SFNode Contact::getDefaultGeometry1() { return nullptr; }

const std::vector<std::string> &Contact::acceptableGeometry1NodeTypes() {
  static const std::vector<std::string> types = {"X3DNBodyCollidableNode"};
  return types;
}

void Contact::setGeometry1(const SFNode &value) { _geometry1 = value; }

void Contact::setGeometry1(SFNode &&value) { _geometry1 = std::move(value); }

SFNode Contact::getDefaultGeometry2() { return nullptr; }

const std::vector<std::string> &Contact::acceptableGeometry2NodeTypes() {
  static const std::vector<std::string> types = {"X3DNBodyCollidableNode"};
  return types;
}

void Contact::setGeometry2(const SFNode &value) { _geometry2 = value; }

void Contact::setGeometry2(SFNode &&value) { _geometry2 = std::move(value); }

SFFloat Contact::getDefaultMinBounceSpeed() { return 0; }

void Contact::validateMinBounceSpeed(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("minBounceSpeed must be at least 0");
}

void Contact::setMinBounceSpeed(const SFFloat &value) {
  validateMinBounceSpeed(value);
  setMinBounceSpeedUnchecked(value);
}

void Contact::setMinBounceSpeedUnchecked(const SFFloat &value) {
  _minBounceSpeed = value;
}

SFVec3f Contact::getDefaultPosition() { return SFVec3f{0, 0, 0}; }

SFVec2f Contact::getDefaultSlipCoefficients() { return SFVec2f{0, 0}; }

SFFloat Contact::getDefaultSoftnessConstantForceMix() { return 0.0001f; }

void Contact::validateSoftnessConstantForceMix(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("softnessConstantForceMix must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("softnessConstantForceMix must be at most 1");
}

void Contact::setSoftnessConstantForceMix(const SFFloat &value) {
  validateSoftnessConstantForceMix(value);
  setSoftnessConstantForceMixUnchecked(value);
}

void Contact::setSoftnessConstantForceMixUnchecked(const SFFloat &value) {
  _softnessConstantForceMix = value;
}

SFFloat Contact::getDefaultSoftnessErrorCorrection() { return 0.8f; }

void Contact::validateSoftnessErrorCorrection(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("softnessErrorCorrection must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("softnessErrorCorrection must be at most 1");
}

void Contact::setSoftnessErrorCorrection(const SFFloat &value) {
  validateSoftnessErrorCorrection(value);
  setSoftnessErrorCorrectionUnchecked(value);
}

void Contact::setSoftnessErrorCorrectionUnchecked(const SFFloat &value) {
  _softnessErrorCorrection = value;
}

SFVec2f Contact::getDefaultSurfaceSpeed() { return SFVec2f{0, 0}; }

std::string Contact::nodeTypeName() const { return "Contact"; }

std::string Contact::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Contact::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &Contact::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "appliedParameters", X3DFieldType::MFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getAppliedParameters());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setAppliedParameters(
              std::any_cast<std::vector<AppliedParametersChoices>>(v));
        },

        [](const X3DNode &n) -> std::string {
          const auto &vec = nodeCast<const Contact>(n).getAppliedParameters();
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
          nodeCast<Contact>(n).setAppliedParameters(std::move(vec));
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getAppliedParameters(),
                  &typeid(std::vector<AppliedParametersChoices>)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<AppliedParametersChoices>::values)});

    t.push_back(FieldInfo{
        "body1", X3DFieldType::SFNode, AccessType::InputOutput, "body1",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getBody1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setBody1(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getBody1(), &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2", X3DFieldType::SFNode, AccessType::InputOutput, "body2",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getBody2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setBody2(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getBody2(), &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bounce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getBounce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setBounceUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getBounce(), &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "contactNormal", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getContactNormal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setContactNormal(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getContactNormal(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "depth", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getDepth());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setDepth(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getDepth(), &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "frictionCoefficients", X3DFieldType::SFVec2f, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getFrictionCoefficients());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setFrictionCoefficientsUnchecked(
              std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getFrictionCoefficients(),
                  &typeid(SFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "frictionDirection", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getFrictionDirection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setFrictionDirection(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getFrictionDirection(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "geometry1", X3DFieldType::SFNode, AccessType::InputOutput, "geometry1",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getGeometry1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setGeometry1(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getGeometry1(), &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "geometry2", X3DFieldType::SFNode, AccessType::InputOutput, "geometry2",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getGeometry2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setGeometry2(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getGeometry2(), &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "minBounceSpeed", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getMinBounceSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setMinBounceSpeedUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getMinBounceSpeed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "position", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getPosition());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setPosition(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getPosition(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "slipCoefficients", X3DFieldType::SFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getSlipCoefficients());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setSlipCoefficients(std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getSlipCoefficients(),
                  &typeid(SFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "softnessConstantForceMix", X3DFieldType::SFFloat,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Contact>(n).getSoftnessConstantForceMix());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setSoftnessConstantForceMixUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getSoftnessConstantForceMix(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "softnessErrorCorrection", X3DFieldType::SFFloat,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Contact>(n).getSoftnessErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setSoftnessErrorCorrectionUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getSoftnessErrorCorrection(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "surfaceSpeed", X3DFieldType::SFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).getSurfaceSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).setSurfaceSpeed(std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).getSurfaceSpeed(),
                  &typeid(SFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Contact>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Contact>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Contact>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Contact::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Contact::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesBounce(getBounce(), nodeTypeName(), getDEF(), out);

  checkRangesFrictionCoefficients(getFrictionCoefficients(), nodeTypeName(),
                                  getDEF(), out);

  checkRangesMinBounceSpeed(getMinBounceSpeed(), nodeTypeName(), getDEF(), out);

  checkRangesSoftnessConstantForceMix(getSoftnessConstantForceMix(),
                                      nodeTypeName(), getDEF(), out);

  checkRangesSoftnessErrorCorrection(getSoftnessErrorCorrection(),
                                     nodeTypeName(), getDEF(), out);
}

void Contact::checkRangesBounce(const SFFloat &value,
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

void Contact::checkRangesFrictionCoefficients(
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

void Contact::checkRangesMinBounceSpeed(const SFFloat &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "minBounceSpeed",
        x3d::core::rangeDetail("minBounceSpeed", value, "must be at least 0")});
}

void Contact::checkRangesSoftnessConstantForceMix(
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

void Contact::checkRangesSoftnessErrorCorrection(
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
std::shared_ptr<X3DNode> createContact() { return std::make_shared<Contact>(); }

static void cloneFields(const Contact &src, Contact &dst, Remap &remap) {
  dst.setAppliedParameters(src.getAppliedParameters());
  dst.setBody1(remap(src.getBody1()));
  dst.setBody2(remap(src.getBody2()));
  dst.setBounceUnchecked(src.getBounce());
  dst.setContactNormal(src.getContactNormal());
  dst.setDepth(src.getDepth());
  dst.setFrictionCoefficientsUnchecked(src.getFrictionCoefficients());
  dst.setFrictionDirection(src.getFrictionDirection());
  dst.setGeometry1(remap(src.getGeometry1()));
  dst.setGeometry2(remap(src.getGeometry2()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMinBounceSpeedUnchecked(src.getMinBounceSpeed());
  dst.setPosition(src.getPosition());
  dst.setSlipCoefficients(src.getSlipCoefficients());
  dst.setSoftnessConstantForceMixUnchecked(src.getSoftnessConstantForceMix());
  dst.setSoftnessErrorCorrectionUnchecked(src.getSoftnessErrorCorrection());
  dst.setSurfaceSpeed(src.getSurfaceSpeed());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneContact(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Contact))
    return nullptr;
  auto dst = std::make_shared<Contact>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Contact>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
