#include "x3d/nodes/HAnimHumanoid.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

HAnimHumanoid::~HAnimHumanoid() {
  releaseNodeRefs(_children);
  releaseNodeRefs(_displacers);
  releaseNodeRefs(_joints);
  releaseNodeRefs(_motions);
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
    out.push_back(
        RangeDiagnostic{nodeType, defName, "loa", "loa below minimum of -1"});
  if (value > 5)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "loa", "loa above maximum of 5"});
}

void HAnimHumanoid::checkRangesScale(const SFVec3f &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out) {
  if (value.x <= 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "scale",
                                  "scale.x not above exclusive minimum of 0"});

  if (value.y <= 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "scale",
                                  "scale.y not above exclusive minimum of 0"});

  if (value.z <= 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "scale",
                                  "scale.z not above exclusive minimum of 0"});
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
  dst.setInfo(src.getInfo());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setJointBindingPositions(src.getJointBindingPositions());
  dst.setJointBindingRotations(src.getJointBindingRotations());
  dst.setJointBindingScales(src.getJointBindingScales());
  dst.setJoints(remap(src.getJoints()));
  dst.setLoaUnchecked(src.getLoa());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMotions(remap(src.getMotions()));
  dst.setMotionsEnabled(src.getMotionsEnabled());
  dst.setName(src.getName());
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
