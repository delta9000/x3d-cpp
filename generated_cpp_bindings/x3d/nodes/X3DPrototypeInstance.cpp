#include "x3d/nodes/X3DPrototypeInstance.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DPrototypeInstance::X3DPrototypeInstance() noexcept = default;

X3DPrototypeInstance::~X3DPrototypeInstance() = default;

SFNode X3DPrototypeInstance::getDefaultIS() { return nullptr; }

const std::vector<std::string> &X3DPrototypeInstance::acceptableISNodeTypes() {
  static const std::vector<std::string> types = {"IS"};
  return types;
}

void X3DPrototypeInstance::setIS(const SFNode &value) { X3DNode::setIS(value); }

void X3DPrototypeInstance::setIS(SFNode &&value) {
  X3DNode::setIS(std::move(value));
}

SFNode X3DPrototypeInstance::getDefaultMetadata() { return nullptr; }

const std::vector<std::string> &
X3DPrototypeInstance::acceptableMetadataNodeTypes() {
  static const std::vector<std::string> types = {"X3DMetadataObject"};
  return types;
}

void X3DPrototypeInstance::setMetadata(const SFNode &value) {
  X3DNode::setMetadata(value);
}

void X3DPrototypeInstance::setMetadata(SFNode &&value) {
  X3DNode::setMetadata(std::move(value));
}

std::string X3DPrototypeInstance::nodeTypeName() const {
  return "X3DPrototypeInstance";
}

std::string X3DPrototypeInstance::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DPrototypeInstance::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &X3DPrototypeInstance::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DPrototypeInstance>(n).getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPrototypeInstance>(n).setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPrototypeInstance>(n).getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPrototypeInstance>(n).getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPrototypeInstance>(n).setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPrototypeInstance>(n).getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    return t;
  }();
  return table;
}

void X3DPrototypeInstance::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

} // namespace x3d::nodes
