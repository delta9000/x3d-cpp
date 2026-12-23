#include "x3d/nodes/HAnimJoint.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

HAnimJoint::HAnimJoint()
    : _center{getDefaultCenter()}, _description{}, _displacers{},
      _limitOrientation{getDefaultLimitOrientation()},
      _llimit{getDefaultLlimit()}, _maxAngle{getDefaultMaxAngle()},
      _minAngle{getDefaultMinAngle()}, _name{}, _rotation{getDefaultRotation()},
      _scale{getDefaultScale()},
      _scaleOrientation{getDefaultScaleOrientation()}, _skinCoordIndex{},
      _skinCoordWeight{}, _stiffness{getDefaultStiffness()},
      _translation{getDefaultTranslation()}, _ulimit{getDefaultUlimit()} {}

HAnimJoint::~HAnimJoint() { releaseNodeRefs(_displacers); }

std::string HAnimJoint::getContainerFieldType() {
  return "containerFieldChoicesHAnimJoint";
}

SFVec3f HAnimJoint::getDefaultCenter() { return SFVec3f{0, 0, 0}; }

void HAnimJoint::setDescription(const SFString &value) { _description = value; }

void HAnimJoint::setDescription(SFString &&value) {
  _description = std::move(value);
}

const std::vector<std::string> &HAnimJoint::acceptableDisplacersNodeTypes() {
  static const std::vector<std::string> types = {"HAnimDisplacer"};
  return types;
}

void HAnimJoint::setDisplacers(const MFNode &value) { _displacers = value; }

void HAnimJoint::setDisplacers(MFNode &&value) {
  _displacers = std::move(value);
}

SFRotation HAnimJoint::getDefaultLimitOrientation() {
  return SFRotation{0, 0, 1, 0};
}

MFFloat HAnimJoint::getDefaultLlimit() { return std::vector<float>{0, 0, 0}; }

void HAnimJoint::setLlimit(const MFFloat &value) { _llimit = value; }

void HAnimJoint::setLlimit(MFFloat &&value) { _llimit = std::move(value); }

SFFloat HAnimJoint::getDefaultMaxAngle() { return 0; }

SFFloat HAnimJoint::getDefaultMinAngle() { return 0; }

void HAnimJoint::setName(const SFString &value) { _name = value; }

void HAnimJoint::setName(SFString &&value) { _name = std::move(value); }

SFRotation HAnimJoint::getDefaultRotation() { return SFRotation{0, 0, 1, 0}; }

SFVec3f HAnimJoint::getDefaultScale() { return SFVec3f{1, 1, 1}; }

void HAnimJoint::validateScale(const SFVec3f &value) {
  if (value.x <= 0.0f)
    throw std::out_of_range("scale.x must be greater than 0");

  if (value.y <= 0.0f)
    throw std::out_of_range("scale.y must be greater than 0");

  if (value.z <= 0.0f)
    throw std::out_of_range("scale.z must be greater than 0");
}

void HAnimJoint::setScale(const SFVec3f &value) {
  validateScale(value);
  setScaleUnchecked(value);
}

void HAnimJoint::setScaleUnchecked(const SFVec3f &value) { _scale = value; }

void HAnimJoint::setScale(SFVec3f &&value) {
  validateScale(value);
  _scale = std::move(value);
}

SFRotation HAnimJoint::getDefaultScaleOrientation() {
  return SFRotation{0, 0, 1, 0};
}

void HAnimJoint::validateSkinCoordIndex(const MFInt32 &value) {
  for (const auto &v : value) {

    if (v < 0)
      throw std::out_of_range("skinCoordIndex must be at least 0");
  }
}

void HAnimJoint::setSkinCoordIndex(const MFInt32 &value) {
  validateSkinCoordIndex(value);
  setSkinCoordIndexUnchecked(value);
}

void HAnimJoint::setSkinCoordIndexUnchecked(const MFInt32 &value) {
  _skinCoordIndex = value;
}

void HAnimJoint::setSkinCoordIndex(MFInt32 &&value) {
  validateSkinCoordIndex(value);
  _skinCoordIndex = std::move(value);
}

void HAnimJoint::setSkinCoordWeight(const MFFloat &value) {
  _skinCoordWeight = value;
}

void HAnimJoint::setSkinCoordWeight(MFFloat &&value) {
  _skinCoordWeight = std::move(value);
}

MFFloat HAnimJoint::getDefaultStiffness() {
  return std::vector<float>{0, 0, 0};
}

void HAnimJoint::validateStiffness(const MFFloat &value) {
  for (const auto &v : value) {

    if (v < 0.0f)
      throw std::out_of_range("stiffness must be at least 0");
    if (v > 1.0f)
      throw std::out_of_range("stiffness must be at most 1");
  }
}

void HAnimJoint::setStiffness(const MFFloat &value) {
  validateStiffness(value);
  setStiffnessUnchecked(value);
}

void HAnimJoint::setStiffnessUnchecked(const MFFloat &value) {
  _stiffness = value;
}

void HAnimJoint::setStiffness(MFFloat &&value) {
  validateStiffness(value);
  _stiffness = std::move(value);
}

SFVec3f HAnimJoint::getDefaultTranslation() { return SFVec3f{0, 0, 0}; }

MFFloat HAnimJoint::getDefaultUlimit() { return std::vector<float>{0, 0, 0}; }

void HAnimJoint::setUlimit(const MFFloat &value) { _ulimit = value; }

void HAnimJoint::setUlimit(MFFloat &&value) { _ulimit = std::move(value); }

std::string HAnimJoint::nodeTypeName() const { return "HAnimJoint"; }

std::string HAnimJoint::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion HAnimJoint::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &HAnimJoint::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(
        FieldInfo{"addChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "addChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<HAnimJoint>(n).X3DGroupingNode::onAddChildren(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimJoint>(n).X3DGroupingNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DGroupingNode::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const HAnimJoint>(n).X3DGroupingNode::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimJoint>(n).X3DGroupingNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DGroupingNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const HAnimJoint>(n).X3DGroupingNode::getBboxDisplay(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimJoint>(n).X3DGroupingNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DGroupingNode::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).X3DGroupingNode::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setCenter(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getCenter(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimJoint>(n).X3DGroupingNode::getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DGroupingNode::setChildren(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).X3DGroupingNode::getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setDescription(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "displacers", X3DFieldType::MFNode, AccessType::InputOutput,
        "displacers",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getDisplacers());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setDisplacers(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getDisplacers(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "limitOrientation", X3DFieldType::SFRotation, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getLimitOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setLimitOrientation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getLimitOrientation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "llimit", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getLlimit());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setLlimit(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getLlimit(), &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "maxAngle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getMaxAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setMaxAngle(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getMaxAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "minAngle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getMinAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setMinAngle(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getMinAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setName(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getName(), &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"removeChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "removeChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<HAnimJoint>(n).X3DGroupingNode::onRemoveChildren(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setRotation(std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scale", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setScaleUnchecked(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getScale(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scaleOrientation", X3DFieldType::SFRotation, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getScaleOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setScaleOrientation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getScaleOrientation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skinCoordIndex", X3DFieldType::MFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getSkinCoordIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setSkinCoordIndexUnchecked(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getSkinCoordIndex(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skinCoordWeight", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getSkinCoordWeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setSkinCoordWeight(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getSkinCoordWeight(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "stiffness", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getStiffness());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setStiffnessUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getStiffness(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "translation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getTranslation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setTranslation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getTranslation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "ulimit", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).getUlimit());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).setUlimit(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).getUlimit(), &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimJoint>(n).X3DGroupingNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DGroupingNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).X3DGroupingNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimJoint>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimJoint>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimJoint>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void HAnimJoint::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void HAnimJoint::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesScale(getScale(), nodeTypeName(), getDEF(), out);

  checkRangesSkinCoordIndex(getSkinCoordIndex(), nodeTypeName(), getDEF(), out);

  checkRangesStiffness(getStiffness(), nodeTypeName(), getDEF(), out);
}

void HAnimJoint::checkRangesScale(const SFVec3f &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out) {
  if (value.x <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "scale",
        x3d::core::rangeDetail("scale.x", value.x, "must be greater than 0")});

  if (value.y <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "scale",
        x3d::core::rangeDetail("scale.y", value.y, "must be greater than 0")});

  if (value.z <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "scale",
        x3d::core::rangeDetail("scale.z", value.z, "must be greater than 0")});
}

void HAnimJoint::checkRangesSkinCoordIndex(const MFInt32 &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "skinCoordIndex",
          x3d::core::rangeDetail("skinCoordIndex", v, "must be at least 0")});
  }
}

void HAnimJoint::checkRangesStiffness(const MFFloat &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "stiffness",
          x3d::core::rangeDetail("stiffness", v, "must be at least 0")});
    if (v > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "stiffness",
          x3d::core::rangeDetail("stiffness", v, "must be at most 1")});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createHAnimJoint() {
  return std::make_shared<HAnimJoint>();
}

static void cloneFields(const HAnimJoint &src, HAnimJoint &dst, Remap &remap) {
  dst.X3DGroupingNode::setBboxCenterUnchecked(
      src.X3DGroupingNode::getBboxCenter());
  dst.X3DGroupingNode::setBboxDisplay(src.X3DGroupingNode::getBboxDisplay());
  dst.X3DGroupingNode::setBboxSizeUnchecked(src.X3DGroupingNode::getBboxSize());
  dst.setCenter(src.getCenter());
  dst.X3DGroupingNode::setChildren(remap(src.X3DGroupingNode::getChildren()));
  dst.setDescription(src.getDescription());
  dst.setDisplacers(remap(src.getDisplacers()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLimitOrientation(src.getLimitOrientation());
  dst.shareLlimit(src);
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMaxAngle(src.getMaxAngle());
  dst.setMinAngle(src.getMinAngle());
  dst.setName(src.getName());
  dst.setRotation(src.getRotation());
  dst.setScaleUnchecked(src.getScale());
  dst.setScaleOrientation(src.getScaleOrientation());
  dst.shareSkinCoordIndex(src);
  dst.shareSkinCoordWeight(src);
  dst.shareStiffness(src);
  dst.setTranslation(src.getTranslation());
  dst.shareUlimit(src);
  dst.X3DGroupingNode::setVisible(src.X3DGroupingNode::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneHAnimJoint(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(HAnimJoint))
    return nullptr;
  auto dst = std::make_shared<HAnimJoint>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const HAnimJoint>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
