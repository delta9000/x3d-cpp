#include "x3d/nodes/WindPhysicsModel.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

std::string WindPhysicsModel::nodeTypeName() const {
  return "WindPhysicsModel";
}

std::string WindPhysicsModel::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion WindPhysicsModel::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &WindPhysicsModel::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "direction", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const WindPhysicsModel>(n).getDirection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).setDirection(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).getDirection(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const WindPhysicsModel>(n)
                              .X3DParticlePhysicsModelNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).X3DParticlePhysicsModelNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n)
                       .X3DParticlePhysicsModelNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "gustiness", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const WindPhysicsModel>(n).getGustiness());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).setGustinessUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).getGustiness(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const WindPhysicsModel>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const WindPhysicsModel>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "speed", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const WindPhysicsModel>(n).getSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).setSpeedUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).getSpeed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "turbulence", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const WindPhysicsModel>(n).getTurbulence());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).setTurbulenceUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).getTurbulence(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const WindPhysicsModel>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const WindPhysicsModel>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const WindPhysicsModel>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const WindPhysicsModel>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const WindPhysicsModel>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<WindPhysicsModel>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const WindPhysicsModel>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void WindPhysicsModel::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void WindPhysicsModel::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesGustiness(getGustiness(), nodeTypeName(), getDEF(), out);

  checkRangesSpeed(getSpeed(), nodeTypeName(), getDEF(), out);

  checkRangesTurbulence(getTurbulence(), nodeTypeName(), getDEF(), out);
}

void WindPhysicsModel::checkRangesGustiness(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "gustiness",
                                  "gustiness below minimum of 0"});
}

void WindPhysicsModel::checkRangesSpeed(const SFFloat &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "speed",
                                  "speed below minimum of 0"});
}

void WindPhysicsModel::checkRangesTurbulence(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "turbulence",
                                  "turbulence below minimum of 0"});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "turbulence",
                                  "turbulence above maximum of 1"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createWindPhysicsModel() {
  return std::make_shared<WindPhysicsModel>();
}

static void cloneFields(const WindPhysicsModel &src, WindPhysicsModel &dst,
                        Remap &remap) {
  dst.setDirection(src.getDirection());
  dst.X3DParticlePhysicsModelNode::setEnabled(
      src.X3DParticlePhysicsModelNode::getEnabled());
  dst.setGustinessUnchecked(src.getGustiness());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSpeedUnchecked(src.getSpeed());
  dst.setTurbulenceUnchecked(src.getTurbulence());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneWindPhysicsModel(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(WindPhysicsModel))
    return nullptr;
  auto dst = std::make_shared<WindPhysicsModel>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const WindPhysicsModel>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
