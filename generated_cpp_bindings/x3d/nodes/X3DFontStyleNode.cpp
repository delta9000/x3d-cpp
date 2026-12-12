#include "x3d/nodes/X3DFontStyleNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DFontStyleNode::X3DFontStyleNode() noexcept
    : _class_{}, _id{}, _IS{getDefaultIS()}, _metadata{getDefaultMetadata()} {}

X3DFontStyleNode::~X3DFontStyleNode() {
  releaseNodeRefs(_IS);
  releaseNodeRefs(_metadata);
}

void X3DFontStyleNode::setClass_(const SFString &value) { _class_ = value; }

void X3DFontStyleNode::setClass_(SFString &&value) {
  _class_ = std::move(value);
}

void X3DFontStyleNode::setId(const SFString &value) { _id = value; }

void X3DFontStyleNode::setId(SFString &&value) { _id = std::move(value); }

SFNode X3DFontStyleNode::getDefaultIS() { return nullptr; }

const std::vector<std::string> &X3DFontStyleNode::acceptableISNodeTypes() {
  static const std::vector<std::string> types = {"IS"};
  return types;
}

void X3DFontStyleNode::setIS(const SFNode &value) { _IS = value; }

void X3DFontStyleNode::setIS(SFNode &&value) { _IS = std::move(value); }

SFNode X3DFontStyleNode::getDefaultMetadata() { return nullptr; }

const std::vector<std::string> &
X3DFontStyleNode::acceptableMetadataNodeTypes() {
  static const std::vector<std::string> types = {"X3DMetadataObject"};
  return types;
}

void X3DFontStyleNode::setMetadata(const SFNode &value) { _metadata = value; }

void X3DFontStyleNode::setMetadata(SFNode &&value) {
  _metadata = std::move(value);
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
          return std::any(nodeCast<const X3DFontStyleNode>(n).getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DFontStyleNode>(n).setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DFontStyleNode>(n).getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DFontStyleNode>(n).getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DFontStyleNode>(n).setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DFontStyleNode>(n).getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DFontStyleNode>(n).getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DFontStyleNode>(n).setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DFontStyleNode>(n).getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DFontStyleNode>(n).getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DFontStyleNode>(n).setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DFontStyleNode>(n).getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DFontStyleNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DFontStyleNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DFontStyleNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DFontStyleNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DFontStyleNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DFontStyleNode>(n).X3DNode::getUSE(),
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
