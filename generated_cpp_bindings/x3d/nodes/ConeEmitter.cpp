#include "x3d/nodes/ConeEmitter.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ConeEmitter::ConeEmitter() noexcept
    : _angle{getDefaultAngle()}, _direction{getDefaultDirection()},
      _position{getDefaultPosition()} {}

ConeEmitter::~ConeEmitter() = default;

std::string ConeEmitter::getContainerFieldType() { return "xs:NMTOKEN"; }

SFFloat ConeEmitter::getDefaultAngle() { return 0.7854f; }

void ConeEmitter::validateAngle(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("angle must be at least 0");
  if (value > 3.1416f)
    throw std::out_of_range("angle must be at most 3.1416");
}

void ConeEmitter::setAngle(const SFFloat &value) {
  validateAngle(value);
  setAngleUnchecked(value);
}

void ConeEmitter::setAngleUnchecked(const SFFloat &value) { _angle = value; }

SFVec3f ConeEmitter::getDefaultDirection() { return SFVec3f{0, 1, 0}; }

void ConeEmitter::validateDirection(const SFVec3f &value) {
  if (value.x < -1.0f)
    throw std::out_of_range("direction.x must be at least -1");
  if (value.x > 1.0f)
    throw std::out_of_range("direction.x must be at most 1");

  if (value.y < -1.0f)
    throw std::out_of_range("direction.y must be at least -1");
  if (value.y > 1.0f)
    throw std::out_of_range("direction.y must be at most 1");

  if (value.z < -1.0f)
    throw std::out_of_range("direction.z must be at least -1");
  if (value.z > 1.0f)
    throw std::out_of_range("direction.z must be at most 1");
}

void ConeEmitter::setDirection(const SFVec3f &value) {
  validateDirection(value);
  setDirectionUnchecked(value);
}

void ConeEmitter::setDirectionUnchecked(const SFVec3f &value) {
  _direction = value;
}

void ConeEmitter::setDirection(SFVec3f &&value) {
  validateDirection(value);
  _direction = std::move(value);
}

SFVec3f ConeEmitter::getDefaultPosition() { return SFVec3f{0, 0, 0}; }

std::string ConeEmitter::nodeTypeName() const { return "ConeEmitter"; }

std::string ConeEmitter::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ConeEmitter::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &ConeEmitter::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "angle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n).getAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).setAngleUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n).getAngle(), &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "direction", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n).getDirection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).setDirectionUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n).getDirection(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "mass", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ConeEmitter>(n).X3DParticleEmitterNode::getMass());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).X3DParticleEmitterNode::setMassUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ConeEmitter>(n).X3DParticleEmitterNode::getMass(),
              &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ConeEmitter>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "on", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ConeEmitter>(n).X3DParticleEmitterNode::getOn());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).X3DParticleEmitterNode::setOn(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ConeEmitter>(n).X3DParticleEmitterNode::getOn(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "position", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n).getPosition());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).setPosition(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n).getPosition(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "speed", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n)
                              .X3DParticleEmitterNode::getSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).X3DParticleEmitterNode::setSpeedUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n)
                       .X3DParticleEmitterNode::getSpeed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "surfaceArea", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n)
                              .X3DParticleEmitterNode::getSurfaceArea());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n)
              .X3DParticleEmitterNode::setSurfaceAreaUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n)
                       .X3DParticleEmitterNode::getSurfaceArea(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "variation", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n)
                              .X3DParticleEmitterNode::getVariation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n)
              .X3DParticleEmitterNode::setVariationUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n)
                       .X3DParticleEmitterNode::getVariation(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ConeEmitter>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ConeEmitter>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ConeEmitter>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ConeEmitter::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ConeEmitter::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesAngle(getAngle(), nodeTypeName(), getDEF(), out);

  checkRangesDirection(getDirection(), nodeTypeName(), getDEF(), out);

  X3DParticleEmitterNode::checkRangesMass(X3DParticleEmitterNode::getMass(),
                                          nodeTypeName(), getDEF(), out);

  X3DParticleEmitterNode::checkRangesSpeed(X3DParticleEmitterNode::getSpeed(),
                                           nodeTypeName(), getDEF(), out);

  X3DParticleEmitterNode::checkRangesSurfaceArea(
      X3DParticleEmitterNode::getSurfaceArea(), nodeTypeName(), getDEF(), out);

  X3DParticleEmitterNode::checkRangesVariation(
      X3DParticleEmitterNode::getVariation(), nodeTypeName(), getDEF(), out);
}

void ConeEmitter::checkRangesAngle(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "angle",
        x3d::core::rangeDetail("angle", value, "must be at least 0")});
  if (value > 3.1416f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "angle",
        x3d::core::rangeDetail("angle", value, "must be at most 3.1416")});
}

void ConeEmitter::checkRangesDirection(const SFVec3f &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out) {
  if (value.x < -1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "direction",
        x3d::core::rangeDetail("direction.x", value.x, "must be at least -1")});
  if (value.x > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "direction",
        x3d::core::rangeDetail("direction.x", value.x, "must be at most 1")});

  if (value.y < -1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "direction",
        x3d::core::rangeDetail("direction.y", value.y, "must be at least -1")});
  if (value.y > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "direction",
        x3d::core::rangeDetail("direction.y", value.y, "must be at most 1")});

  if (value.z < -1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "direction",
        x3d::core::rangeDetail("direction.z", value.z, "must be at least -1")});
  if (value.z > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "direction",
        x3d::core::rangeDetail("direction.z", value.z, "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createConeEmitter() {
  return std::make_shared<ConeEmitter>();
}

static void cloneFields(const ConeEmitter &src, ConeEmitter &dst,
                        Remap &remap) {
  dst.setAngleUnchecked(src.getAngle());
  dst.setDirectionUnchecked(src.getDirection());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DParticleEmitterNode::setMassUnchecked(
      src.X3DParticleEmitterNode::getMass());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DParticleEmitterNode::setOn(src.X3DParticleEmitterNode::getOn());
  dst.setPosition(src.getPosition());
  dst.X3DParticleEmitterNode::setSpeedUnchecked(
      src.X3DParticleEmitterNode::getSpeed());
  dst.X3DParticleEmitterNode::setSurfaceAreaUnchecked(
      src.X3DParticleEmitterNode::getSurfaceArea());
  dst.X3DParticleEmitterNode::setVariationUnchecked(
      src.X3DParticleEmitterNode::getVariation());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneConeEmitter(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ConeEmitter))
    return nullptr;
  auto dst = std::make_shared<ConeEmitter>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ConeEmitter>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
