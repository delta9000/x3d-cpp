#include "x3d/nodes/HAnimHumanoid.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

HAnimHumanoid::HAnimHumanoid()
    : _center{getDefaultCenter()}, _children{}, _description{}, _displacers{},
      _info{}, _jointBindingPositions{}, _jointBindingRotations{},
      _jointBindingScales{}, _joints{}, _loa{getDefaultLoa()}, _motions{},
      _motionsEnabled{}, _name{}, _poses{}, _rotation{getDefaultRotation()},
      _scale{getDefaultScale()},
      _scaleOrientation{getDefaultScaleOrientation()}, _segments{}, _sites{},
      _skeletalConfiguration{getDefaultSkeletalConfiguration()}, _skeleton{},
      _skin{}, _skinBindingCoords{getDefaultSkinBindingCoords()},
      _skinBindingNormals{getDefaultSkinBindingNormals()},
      _skinCoord{getDefaultSkinCoord()}, _skinNormal{getDefaultSkinNormal()},
      _translation{getDefaultTranslation()}, _viewpoints{} {}

HAnimHumanoid::~HAnimHumanoid() {
  releaseNodeRefs(_children);
  releaseNodeRefs(_displacers);
  releaseNodeRefs(_joints);
  releaseNodeRefs(_motions);
  releaseNodeRefs(_poses);
  releaseNodeRefs(_segments);
  releaseNodeRefs(_sites);
  releaseNodeRefs(_skeleton);
  releaseNodeRefs(_skin);
  releaseNodeRefs(_skinBindingCoords);
  releaseNodeRefs(_skinBindingNormals);
  releaseNodeRefs(_skinCoord);
  releaseNodeRefs(_skinNormal);
  releaseNodeRefs(_viewpoints);
}

std::string HAnimHumanoid::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3f HAnimHumanoid::getDefaultCenter() { return SFVec3f{0, 0, 0}; }

const std::vector<std::string> &HAnimHumanoid::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"HAnimPose"};
  return types;
}

void HAnimHumanoid::setChildren(const MFNode &value) { _children = value; }

void HAnimHumanoid::setChildren(MFNode &&value) {
  _children = std::move(value);
}

void HAnimHumanoid::setDescription(const SFString &value) {
  _description = value;
}

void HAnimHumanoid::setDescription(SFString &&value) {
  _description = std::move(value);
}

const std::vector<std::string> &HAnimHumanoid::acceptableDisplacersNodeTypes() {
  static const std::vector<std::string> types = {"HAnimDisplacer"};
  return types;
}

void HAnimHumanoid::setDisplacers(const MFNode &value) { _displacers = value; }

void HAnimHumanoid::setDisplacers(MFNode &&value) {
  _displacers = std::move(value);
}

void HAnimHumanoid::setInfo(const MFString &value) { _info = value; }

void HAnimHumanoid::setInfo(MFString &&value) { _info = std::move(value); }

void HAnimHumanoid::setJointBindingPositions(const MFVec3f &value) {
  _jointBindingPositions = value;
}

void HAnimHumanoid::setJointBindingPositions(MFVec3f &&value) {
  _jointBindingPositions = std::move(value);
}

void HAnimHumanoid::setJointBindingRotations(const MFRotation &value) {
  _jointBindingRotations = value;
}

void HAnimHumanoid::setJointBindingRotations(MFRotation &&value) {
  _jointBindingRotations = std::move(value);
}

void HAnimHumanoid::setJointBindingScales(const MFVec3f &value) {
  _jointBindingScales = value;
}

void HAnimHumanoid::setJointBindingScales(MFVec3f &&value) {
  _jointBindingScales = std::move(value);
}

const std::vector<std::string> &HAnimHumanoid::acceptableJointsNodeTypes() {
  static const std::vector<std::string> types = {"HAnimJoint"};
  return types;
}

void HAnimHumanoid::setJoints(const MFNode &value) { _joints = value; }

void HAnimHumanoid::setJoints(MFNode &&value) { _joints = std::move(value); }

SFInt32 HAnimHumanoid::getDefaultLoa() { return -1; }

void HAnimHumanoid::validateLoa(const SFInt32 &value) {
  if (value < -1)
    throw std::out_of_range("loa must be at least -1");
  if (value > 5)
    throw std::out_of_range("loa must be at most 5");
}

void HAnimHumanoid::setLoa(const SFInt32 &value) {
  validateLoa(value);
  setLoaUnchecked(value);
}

void HAnimHumanoid::setLoaUnchecked(const SFInt32 &value) { _loa = value; }

const std::vector<std::string> &HAnimHumanoid::acceptableMotionsNodeTypes() {
  static const std::vector<std::string> types = {"HAnimMotion"};
  return types;
}

void HAnimHumanoid::setMotions(const MFNode &value) { _motions = value; }

void HAnimHumanoid::setMotions(MFNode &&value) { _motions = std::move(value); }

void HAnimHumanoid::setMotionsEnabled(const MFBool &value) {
  _motionsEnabled = value;
}

void HAnimHumanoid::setMotionsEnabled(MFBool &&value) {
  _motionsEnabled = std::move(value);
}

void HAnimHumanoid::setName(const SFString &value) { _name = value; }

void HAnimHumanoid::setName(SFString &&value) { _name = std::move(value); }

const std::vector<std::string> &HAnimHumanoid::acceptablePosesNodeTypes() {
  static const std::vector<std::string> types = {"HAnimPose"};
  return types;
}

void HAnimHumanoid::setPoses(const MFNode &value) { _poses = value; }

void HAnimHumanoid::setPoses(MFNode &&value) { _poses = std::move(value); }

SFRotation HAnimHumanoid::getDefaultRotation() {
  return SFRotation{0, 0, 1, 0};
}

SFVec3f HAnimHumanoid::getDefaultScale() { return SFVec3f{1, 1, 1}; }

void HAnimHumanoid::validateScale(const SFVec3f &value) {
  if (value.x <= 0.0f)
    throw std::out_of_range("scale.x must be greater than 0");

  if (value.y <= 0.0f)
    throw std::out_of_range("scale.y must be greater than 0");

  if (value.z <= 0.0f)
    throw std::out_of_range("scale.z must be greater than 0");
}

void HAnimHumanoid::setScale(const SFVec3f &value) {
  validateScale(value);
  setScaleUnchecked(value);
}

void HAnimHumanoid::setScaleUnchecked(const SFVec3f &value) { _scale = value; }

void HAnimHumanoid::setScale(SFVec3f &&value) {
  validateScale(value);
  _scale = std::move(value);
}

SFRotation HAnimHumanoid::getDefaultScaleOrientation() {
  return SFRotation{0, 0, 1, 0};
}

const std::vector<std::string> &HAnimHumanoid::acceptableSegmentsNodeTypes() {
  static const std::vector<std::string> types = {"HAnimSegment"};
  return types;
}

void HAnimHumanoid::setSegments(const MFNode &value) { _segments = value; }

void HAnimHumanoid::setSegments(MFNode &&value) {
  _segments = std::move(value);
}

const std::vector<std::string> &HAnimHumanoid::acceptableSitesNodeTypes() {
  static const std::vector<std::string> types = {"HAnimSite"};
  return types;
}

void HAnimHumanoid::setSites(const MFNode &value) { _sites = value; }

void HAnimHumanoid::setSites(MFNode &&value) { _sites = std::move(value); }

SFString HAnimHumanoid::getDefaultSkeletalConfiguration() { return "BASIC"; }

void HAnimHumanoid::setSkeletalConfiguration(const SFString &value) {
  _skeletalConfiguration = value;
}

void HAnimHumanoid::setSkeletalConfiguration(SFString &&value) {
  _skeletalConfiguration = std::move(value);
}

const std::vector<std::string> &HAnimHumanoid::acceptableSkeletonNodeTypes() {
  static const std::vector<std::string> types = {"HAnimJoint", "HAnimSite"};
  return types;
}

void HAnimHumanoid::setSkeleton(const MFNode &value) { _skeleton = value; }

void HAnimHumanoid::setSkeleton(MFNode &&value) {
  _skeleton = std::move(value);
}

const std::vector<std::string> &HAnimHumanoid::acceptableSkinNodeTypes() {
  static const std::vector<std::string> types = {"Group", "Transform", "Shape",
                                                 "IndexedFaceSet"};
  return types;
}

void HAnimHumanoid::setSkin(const MFNode &value) { _skin = value; }

void HAnimHumanoid::setSkin(MFNode &&value) { _skin = std::move(value); }

SFNode HAnimHumanoid::getDefaultSkinBindingCoords() { return nullptr; }

const std::vector<std::string> &
HAnimHumanoid::acceptableSkinBindingCoordsNodeTypes() {
  static const std::vector<std::string> types = {"Coordinate",
                                                 "CoordinateDouble"};
  return types;
}

void HAnimHumanoid::setSkinBindingCoords(const SFNode &value) {
  _skinBindingCoords = value;
}

void HAnimHumanoid::setSkinBindingCoords(SFNode &&value) {
  _skinBindingCoords = std::move(value);
}

SFNode HAnimHumanoid::getDefaultSkinBindingNormals() { return nullptr; }

const std::vector<std::string> &
HAnimHumanoid::acceptableSkinBindingNormalsNodeTypes() {
  static const std::vector<std::string> types = {"X3DNormalNode"};
  return types;
}

void HAnimHumanoid::setSkinBindingNormals(const SFNode &value) {
  _skinBindingNormals = value;
}

void HAnimHumanoid::setSkinBindingNormals(SFNode &&value) {
  _skinBindingNormals = std::move(value);
}

SFNode HAnimHumanoid::getDefaultSkinCoord() { return nullptr; }

const std::vector<std::string> &HAnimHumanoid::acceptableSkinCoordNodeTypes() {
  static const std::vector<std::string> types = {"Coordinate",
                                                 "CoordinateDouble"};
  return types;
}

void HAnimHumanoid::setSkinCoord(const SFNode &value) { _skinCoord = value; }

void HAnimHumanoid::setSkinCoord(SFNode &&value) {
  _skinCoord = std::move(value);
}

SFNode HAnimHumanoid::getDefaultSkinNormal() { return nullptr; }

const std::vector<std::string> &HAnimHumanoid::acceptableSkinNormalNodeTypes() {
  static const std::vector<std::string> types = {"X3DNormalNode"};
  return types;
}

void HAnimHumanoid::setSkinNormal(const SFNode &value) { _skinNormal = value; }

void HAnimHumanoid::setSkinNormal(SFNode &&value) {
  _skinNormal = std::move(value);
}

SFVec3f HAnimHumanoid::getDefaultTranslation() { return SFVec3f{0, 0, 0}; }

const std::vector<std::string> &HAnimHumanoid::acceptableViewpointsNodeTypes() {
  static const std::vector<std::string> types = {"HAnimSite"};
  return types;
}

void HAnimHumanoid::setViewpoints(const MFNode &value) { _viewpoints = value; }

void HAnimHumanoid::setViewpoints(MFNode &&value) {
  _viewpoints = std::move(value);
}

std::string HAnimHumanoid::nodeTypeName() const { return "HAnimHumanoid"; }

std::string HAnimHumanoid::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion HAnimHumanoid::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &HAnimHumanoid::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n)
                              .X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DBoundedObject::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n)
                       .X3DBoundedObject::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n)
                              .X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n)
                       .X3DBoundedObject::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DBoundedObject::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const HAnimHumanoid>(n).X3DBoundedObject::getBboxSize(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setCenter(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setDescription(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "displacers", X3DFieldType::MFNode, AccessType::InputOutput,
        "displacers",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getDisplacers());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setDisplacers(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getDisplacers(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "info", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getInfo());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setInfo(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getInfo(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "jointBindingPositions", X3DFieldType::MFVec3f, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).getJointBindingPositions());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setJointBindingPositions(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getJointBindingPositions(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "jointBindingRotations", X3DFieldType::MFRotation,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).getJointBindingRotations());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setJointBindingRotations(
              std::any_cast<MFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getJointBindingRotations(),
                  &typeid(MFRotation)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "jointBindingScales", X3DFieldType::MFVec3f, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).getJointBindingScales());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setJointBindingScales(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getJointBindingScales(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "joints", X3DFieldType::MFNode, AccessType::InputOutput, "joints",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getJoints());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setJoints(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getJoints(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "loa", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getLoa());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setLoaUnchecked(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getLoa(), &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "motions", X3DFieldType::MFNode, AccessType::InputOutput, "motions",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getMotions());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setMotions(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getMotions(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "motionsEnabled", X3DFieldType::MFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getMotionsEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setMotionsEnabled(
              std::any_cast<MFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getMotionsEnabled(),
                  &typeid(MFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setName(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getName(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "poses", X3DFieldType::MFNode, AccessType::InputOutput, "poses",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getPoses());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setPoses(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getPoses(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "rotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setRotation(std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scale", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setScaleUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getScale(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scaleOrientation", X3DFieldType::SFRotation, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).getScaleOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setScaleOrientation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getScaleOrientation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "segments", X3DFieldType::MFNode, AccessType::InputOutput, "segments",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getSegments());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setSegments(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getSegments(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "sites", X3DFieldType::MFNode, AccessType::InputOutput, "sites",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getSites());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setSites(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getSites(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skeletalConfiguration", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).getSkeletalConfiguration());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setSkeletalConfiguration(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getSkeletalConfiguration(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "skeleton", X3DFieldType::MFNode, AccessType::InputOutput, "skeleton",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getSkeleton());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setSkeleton(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getSkeleton(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skin", X3DFieldType::MFNode, AccessType::InputOutput, "skin",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getSkin());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setSkin(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getSkin(), &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skinBindingCoords", X3DFieldType::SFNode, AccessType::InputOutput,
        "skinBindingCoords",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).getSkinBindingCoords());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setSkinBindingCoords(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getSkinBindingCoords(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "skinBindingNormals", X3DFieldType::SFNode, AccessType::InputOutput,
        "skinBindingNormals",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).getSkinBindingNormals());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setSkinBindingNormals(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getSkinBindingNormals(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "skinCoord", X3DFieldType::SFNode, AccessType::InputOutput, "skinCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getSkinCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setSkinCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getSkinCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skinNormal", X3DFieldType::SFNode, AccessType::InputOutput,
        "skinNormal",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getSkinNormal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setSkinNormal(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getSkinNormal(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "translation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getTranslation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setTranslation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getTranslation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "version", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getVersion());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setVersion(
              std::any_cast<HanimVersionChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const HAnimHumanoid>(n).getVersion());
        },

        [](X3DNode &n, const std::string &s) {
          HanimVersionChoices ev;
          if (from_string(s, ev))
            nodeCast<HAnimHumanoid>(n).setVersion(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getVersion(),
                  &typeid(HanimVersionChoices)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<HanimVersionChoices>::values)});

    t.push_back(FieldInfo{
        "viewpoints", X3DFieldType::MFNode, AccessType::InputOutput,
        "viewpoints",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).getViewpoints());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).setViewpoints(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).getViewpoints(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const HAnimHumanoid>(n).X3DBoundedObject::getVisible(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimHumanoid>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimHumanoid>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimHumanoid>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimHumanoid>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void HAnimHumanoid::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void HAnimHumanoid::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesLoa(getLoa(), nodeTypeName(), getDEF(), out);

  checkRangesScale(getScale(), nodeTypeName(), getDEF(), out);
}

void HAnimHumanoid::checkRangesLoa(const SFInt32 &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out) {
  if (value < -1)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "loa",
        x3d::core::rangeDetail("loa", value, "must be at least -1")});
  if (value > 5)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "loa",
        x3d::core::rangeDetail("loa", value, "must be at most 5")});
}

void HAnimHumanoid::checkRangesScale(const SFVec3f &value,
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

namespace factory_detail {
std::shared_ptr<X3DNode> createHAnimHumanoid() {
  return std::make_shared<HAnimHumanoid>();
}

static void cloneFields(const HAnimHumanoid &src, HAnimHumanoid &dst,
                        Remap &remap) {
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.setCenter(src.getCenter());
  dst.setChildren(remap(src.getChildren()));
  dst.setDescription(src.getDescription());
  dst.setDisplacers(remap(src.getDisplacers()));
  dst.shareInfo(src);
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.shareJointBindingPositions(src);
  dst.shareJointBindingRotations(src);
  dst.shareJointBindingScales(src);
  dst.setJoints(remap(src.getJoints()));
  dst.setLoaUnchecked(src.getLoa());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMotions(remap(src.getMotions()));
  dst.shareMotionsEnabled(src);
  dst.setName(src.getName());
  dst.setPoses(remap(src.getPoses()));
  dst.setRotation(src.getRotation());
  dst.setScaleUnchecked(src.getScale());
  dst.setScaleOrientation(src.getScaleOrientation());
  dst.setSegments(remap(src.getSegments()));
  dst.setSites(remap(src.getSites()));
  dst.setSkeletalConfiguration(src.getSkeletalConfiguration());
  dst.setSkeleton(remap(src.getSkeleton()));
  dst.setSkin(remap(src.getSkin()));
  dst.setSkinBindingCoords(remap(src.getSkinBindingCoords()));
  dst.setSkinBindingNormals(remap(src.getSkinBindingNormals()));
  dst.setSkinCoord(remap(src.getSkinCoord()));
  dst.setSkinNormal(remap(src.getSkinNormal()));
  dst.setTranslation(src.getTranslation());
  dst.setVersion(src.getVersion());
  dst.setViewpoints(remap(src.getViewpoints()));
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneHAnimHumanoid(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(HAnimHumanoid))
    return nullptr;
  auto dst = std::make_shared<HAnimHumanoid>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const HAnimHumanoid>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
