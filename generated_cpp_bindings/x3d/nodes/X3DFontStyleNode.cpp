#include "x3d/nodes/X3DFontStyleNode.hpp"

namespace x3d::nodes {
using namespace x3d::core;

X3DFontStyleNode::~X3DFontStyleNode() {
  releaseNodeRefs(_IS);
  releaseNodeRefs(_metadata);
}

std::string X3DFontStyleNode::nodeTypeName() const {
  return "X3DFontStyleNode";
}

std::string X3DFontStyleNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DFontStyleNode::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &X3DFontStyleNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DFontStyleNode &>(n).getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DFontStyleNode &>(n).setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DFontStyleNode &>(n).getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const X3DFontStyleNode &>(n).getId());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DFontStyleNode &>(n).setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DFontStyleNode &>(n).getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const X3DFontStyleNode &>(n).getIS());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DFontStyleNode &>(n).setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DFontStyleNode &>(n).getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DFontStyleNode &>(n).getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DFontStyleNode &>(n).setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DFontStyleNode &>(n).getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DFontStyleNode &>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DFontStyleNode &>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DFontStyleNode &>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const X3DFontStyleNode &>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<X3DFontStyleNode &>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const X3DFontStyleNode &>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    return t;
  }();
  return table;
}

void X3DFontStyleNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

} // namespace x3d::nodes
