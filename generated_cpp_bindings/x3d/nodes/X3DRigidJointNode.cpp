#include "x3d/nodes/X3DRigidJointNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DRigidJointNode::X3DRigidJointNode()
    : _body1{getDefaultBody1()}, _body2{getDefaultBody2()},
      _forceOutput{getDefaultForceOutput()} {}

X3DRigidJointNode::~X3DRigidJointNode() {
  releaseNodeRefs(_body1);
  releaseNodeRefs(_body2);
}

SFNode X3DRigidJointNode::getDefaultBody1() { return nullptr; }

const std::vector<std::string> &X3DRigidJointNode::acceptableBody1NodeTypes() {
  static const std::vector<std::string> types = {"RigidBody"};
  return types;
}

void X3DRigidJointNode::setBody1(const SFNode &value) { _body1 = value; }

void X3DRigidJointNode::setBody1(SFNode &&value) { _body1 = std::move(value); }

SFNode X3DRigidJointNode::getDefaultBody2() { return nullptr; }

const std::vector<std::string> &X3DRigidJointNode::acceptableBody2NodeTypes() {
  static const std::vector<std::string> types = {"RigidBody"};
  return types;
}

void X3DRigidJointNode::setBody2(const SFNode &value) { _body2 = value; }

void X3DRigidJointNode::setBody2(SFNode &&value) { _body2 = std::move(value); }

MFString X3DRigidJointNode::getDefaultForceOutput() {
  return std::vector<std::string>{"NONE"};
}

void X3DRigidJointNode::setForceOutput(const MFString &value) {
  _forceOutput = value;
}

void X3DRigidJointNode::setForceOutput(MFString &&value) {
  _forceOutput = std::move(value);
}

std::string X3DRigidJointNode::nodeTypeName() const {
  return "X3DRigidJointNode";
}

std::string X3DRigidJointNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DRigidJointNode::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &X3DRigidJointNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "body1", X3DFieldType::SFNode, AccessType::InputOutput, "body1",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DRigidJointNode>(n).getBody1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DRigidJointNode>(n).setBody1(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DRigidJointNode>(n).getBody1(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2", X3DFieldType::SFNode, AccessType::InputOutput, "body2",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DRigidJointNode>(n).getBody2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DRigidJointNode>(n).setBody2(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DRigidJointNode>(n).getBody2(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "forceOutput", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DRigidJointNode>(n).getForceOutput());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DRigidJointNode>(n).setForceOutput(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DRigidJointNode>(n).getForceOutput(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DRigidJointNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DRigidJointNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DRigidJointNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DRigidJointNode>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DRigidJointNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DRigidJointNode>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DRigidJointNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DRigidJointNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DRigidJointNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DRigidJointNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DRigidJointNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DRigidJointNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DRigidJointNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DRigidJointNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DRigidJointNode>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DRigidJointNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DRigidJointNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DRigidJointNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DRigidJointNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DRigidJointNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DRigidJointNode>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DRigidJointNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

} // namespace x3d::nodes
