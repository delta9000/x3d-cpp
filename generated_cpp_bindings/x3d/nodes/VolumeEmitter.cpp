#include "x3d/nodes/VolumeEmitter.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

VolumeEmitter::VolumeEmitter()
    : _coord{getDefaultCoord()}, _coordIndex{getDefaultCoordIndex()},
      _direction{getDefaultDirection()}, _internal{getDefaultInternal()} {}

VolumeEmitter::~VolumeEmitter() { releaseNodeRefs(_coord); }

std::string VolumeEmitter::getContainerFieldType() { return "xs:NMTOKEN"; }

SFNode VolumeEmitter::getDefaultCoord() { return nullptr; }

const std::vector<std::string> &VolumeEmitter::acceptableCoordNodeTypes() {
  static const std::vector<std::string> types = {"X3DCoordinateNode"};
  return types;
}

void VolumeEmitter::setCoord(const SFNode &value) { _coord = value; }

void VolumeEmitter::setCoord(SFNode &&value) { _coord = std::move(value); }

MFInt32 VolumeEmitter::getDefaultCoordIndex() { return std::vector<int>{-1}; }

void VolumeEmitter::setCoordIndexUnchecked(const MFInt32 &value) {
  _coordIndex = value;
}

SFVec3f VolumeEmitter::getDefaultDirection() { return SFVec3f{0, 1, 0}; }

void VolumeEmitter::validateDirection(const SFVec3f &value) {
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

void VolumeEmitter::setDirection(const SFVec3f &value) {
  validateDirection(value);
  setDirectionUnchecked(value);
}

void VolumeEmitter::setDirectionUnchecked(const SFVec3f &value) {
  _direction = value;
}

void VolumeEmitter::setDirection(SFVec3f &&value) {
  validateDirection(value);
  _direction = std::move(value);
}

SFBool VolumeEmitter::getDefaultInternal() { return true; }

void VolumeEmitter::onSet_coordIndex(const MFInt32 &value) {
  if (_onSet_coordIndexHandler)
    _onSet_coordIndexHandler(value);
}

void VolumeEmitter::setOnSet_coordIndexHandler(
    std::function<void(const MFInt32 &)> handler) {
  _onSet_coordIndexHandler = std::move(handler);
}

std::string VolumeEmitter::nodeTypeName() const { return "VolumeEmitter"; }

std::string VolumeEmitter::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion VolumeEmitter::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &VolumeEmitter::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "coord", X3DFieldType::SFNode, AccessType::InputOutput, "coord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n).getCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).setCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).getCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "coordIndex", X3DFieldType::MFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n).getCoordIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).setCoordIndexUnchecked(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).getCoordIndex(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "direction", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n).getDirection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).setDirectionUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).getDirection(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "internal", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n).getInternal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).setInternalUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).getInternal(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "mass", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n)
                              .X3DParticleEmitterNode::getMass());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).X3DParticleEmitterNode::setMassUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n)
                       .X3DParticleEmitterNode::getMass(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const VolumeEmitter>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "on", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const VolumeEmitter>(n).X3DParticleEmitterNode::getOn());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).X3DParticleEmitterNode::setOn(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const VolumeEmitter>(n).X3DParticleEmitterNode::getOn(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{"set_coordIndex", X3DFieldType::MFInt32,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<VolumeEmitter>(n).onSet_coordIndex(
                                std::any_cast<MFInt32>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "speed", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n)
                              .X3DParticleEmitterNode::getSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).X3DParticleEmitterNode::setSpeedUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n)
                       .X3DParticleEmitterNode::getSpeed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "surfaceArea", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n)
                              .X3DParticleEmitterNode::getSurfaceArea());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n)
              .X3DParticleEmitterNode::setSurfaceAreaUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n)
                       .X3DParticleEmitterNode::getSurfaceArea(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "variation", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n)
                              .X3DParticleEmitterNode::getVariation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n)
              .X3DParticleEmitterNode::setVariationUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n)
                       .X3DParticleEmitterNode::getVariation(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const VolumeEmitter>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeEmitter>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeEmitter>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeEmitter>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void VolumeEmitter::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void VolumeEmitter::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesCoordIndex(getCoordIndex(), nodeTypeName(), getDEF(), out);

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

void VolumeEmitter::checkRangesCoordIndex(const MFInt32 &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < -1)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "coordIndex",
          x3d::core::rangeDetail("coordIndex", v, "must be at least -1")});
  }
}

void VolumeEmitter::checkRangesDirection(const SFVec3f &value,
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
std::shared_ptr<X3DNode> createVolumeEmitter() {
  return std::make_shared<VolumeEmitter>();
}

static void cloneFields(const VolumeEmitter &src, VolumeEmitter &dst,
                        Remap &remap) {
  dst.setCoord(remap(src.getCoord()));
  dst.shareCoordIndex(src);
  dst.setDirectionUnchecked(src.getDirection());
  dst.setInternalUnchecked(src.getInternal());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DParticleEmitterNode::setMassUnchecked(
      src.X3DParticleEmitterNode::getMass());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DParticleEmitterNode::setOn(src.X3DParticleEmitterNode::getOn());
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

SFNode cloneVolumeEmitter(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(VolumeEmitter))
    return nullptr;
  auto dst = std::make_shared<VolumeEmitter>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const VolumeEmitter>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
