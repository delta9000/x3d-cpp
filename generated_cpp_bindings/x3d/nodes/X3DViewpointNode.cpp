#include "x3d/nodes/X3DViewpointNode.hpp"

namespace x3d::nodes {
using namespace x3d::core;

std::string X3DViewpointNode::nodeTypeName() const {
  return "X3DViewpointNode";
}

std::string X3DViewpointNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DViewpointNode::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &X3DViewpointNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bindTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const X3DViewpointNode &>(n)
                              .X3DBindableNode::getBindTime());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).X3DBindableNode::emitBindTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n)
                       .X3DBindableNode::getBindTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "farDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).getFarDistance());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).setFarDistance(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n).getFarDistance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "isBound", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const X3DViewpointNode &>(n)
                              .X3DBindableNode::getIsBound());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).X3DBindableNode::emitIsBound(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n)
                       .X3DBindableNode::getIsBound(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "jump", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const X3DViewpointNode &>(n).getJump());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).setJump(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n).getJump(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "navigationInfo", X3DFieldType::SFNode, AccessType::InputOutput,
        "navigationInfo",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).getNavigationInfo());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).setNavigationInfo(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const X3DViewpointNode &>(n).getNavigationInfo(),
              &typeid(SFNode)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "nearDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).getNearDistance());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).setNearDistance(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n).getNearDistance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "orientation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).getOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).setOrientation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n).getOrientation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "retainUserOffsets", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).getRetainUserOffsets());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).setRetainUserOffsets(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const X3DViewpointNode &>(n).getRetainUserOffsets(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "set_bind", X3DFieldType::SFBool, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).X3DBindableNode::onSet_bind(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "viewAll", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).getViewAll());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).setViewAll(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n).getViewAll(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DViewpointNode &>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const X3DViewpointNode &>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    return t;
  }();
  return table;
}

void X3DViewpointNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

} // namespace x3d::nodes
