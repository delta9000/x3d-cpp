#include "x3d/nodes/SurfaceEmitter.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

SurfaceEmitter::SurfaceEmitter() noexcept : _surface{getDefaultSurface()} {}

SurfaceEmitter::~SurfaceEmitter() { releaseNodeRefs(_surface); }

std::string SurfaceEmitter::getContainerFieldType() { return "xs:NMTOKEN"; }

SFNode SurfaceEmitter::getDefaultSurface() { return nullptr; }

const std::vector<std::string> &SurfaceEmitter::acceptableSurfaceNodeTypes() {
  static const std::vector<std::string> types = {"X3DGeometryNode"};
  return types;
}

void SurfaceEmitter::setSurfaceUnchecked(const SFNode &value) {
  _surface = value;
}

std::string SurfaceEmitter::nodeTypeName() const { return "SurfaceEmitter"; }

std::string SurfaceEmitter::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion SurfaceEmitter::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &SurfaceEmitter::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SurfaceEmitter>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "mass", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SurfaceEmitter>(n)
                              .X3DParticleEmitterNode::getMass());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n).X3DParticleEmitterNode::setMassUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n)
                       .X3DParticleEmitterNode::getMass(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SurfaceEmitter>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(
        FieldInfo{"on", X3DFieldType::SFBool, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const SurfaceEmitter>(n)
                                        .X3DParticleEmitterNode::getOn());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<SurfaceEmitter>(n).X3DParticleEmitterNode::setOn(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const SurfaceEmitter>(n)
                                 .X3DParticleEmitterNode::getOn(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "speed", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SurfaceEmitter>(n)
                              .X3DParticleEmitterNode::getSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n).X3DParticleEmitterNode::setSpeedUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n)
                       .X3DParticleEmitterNode::getSpeed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "surface", X3DFieldType::SFNode, AccessType::InitializeOnly, "surface",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SurfaceEmitter>(n).getSurface());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n).setSurfaceUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n).getSurface(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "surfaceArea", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SurfaceEmitter>(n)
                              .X3DParticleEmitterNode::getSurfaceArea());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n)
              .X3DParticleEmitterNode::setSurfaceAreaUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n)
                       .X3DParticleEmitterNode::getSurfaceArea(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "variation", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SurfaceEmitter>(n)
                              .X3DParticleEmitterNode::getVariation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n)
              .X3DParticleEmitterNode::setVariationUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n)
                       .X3DParticleEmitterNode::getVariation(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SurfaceEmitter>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SurfaceEmitter>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SurfaceEmitter>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SurfaceEmitter>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SurfaceEmitter>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SurfaceEmitter>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SurfaceEmitter>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void SurfaceEmitter::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void SurfaceEmitter::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DParticleEmitterNode::checkRangesMass(X3DParticleEmitterNode::getMass(),
                                          nodeTypeName(), getDEF(), out);

  X3DParticleEmitterNode::checkRangesSpeed(X3DParticleEmitterNode::getSpeed(),
                                           nodeTypeName(), getDEF(), out);

  X3DParticleEmitterNode::checkRangesSurfaceArea(
      X3DParticleEmitterNode::getSurfaceArea(), nodeTypeName(), getDEF(), out);

  X3DParticleEmitterNode::checkRangesVariation(
      X3DParticleEmitterNode::getVariation(), nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createSurfaceEmitter() {
  return std::make_shared<SurfaceEmitter>();
}

static void cloneFields(const SurfaceEmitter &src, SurfaceEmitter &dst,
                        Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DParticleEmitterNode::setMassUnchecked(
      src.X3DParticleEmitterNode::getMass());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DParticleEmitterNode::setOn(src.X3DParticleEmitterNode::getOn());
  dst.X3DParticleEmitterNode::setSpeedUnchecked(
      src.X3DParticleEmitterNode::getSpeed());
  dst.setSurfaceUnchecked(remap(src.getSurface()));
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

SFNode cloneSurfaceEmitter(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(SurfaceEmitter))
    return nullptr;
  auto dst = std::make_shared<SurfaceEmitter>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const SurfaceEmitter>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
