#include "x3d/nodes/ProtoInstance.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ProtoInstance::ProtoInstance() noexcept : _fieldValue{}, _name{} {}

ProtoInstance::~ProtoInstance() { releaseNodeRefs(_fieldValue); }

std::string ProtoInstance::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &ProtoInstance::acceptableFieldValueNodeTypes() {
  static const std::vector<std::string> types = {"fieldValue"};
  return types;
}

void ProtoInstance::setFieldValue(const MFNode &value) { _fieldValue = value; }

void ProtoInstance::setFieldValue(MFNode &&value) {
  _fieldValue = std::move(value);
}

void ProtoInstance::setName(const SFString &value) { _name = value; }

void ProtoInstance::setName(SFString &&value) { _name = std::move(value); }

std::string ProtoInstance::nodeTypeName() const { return "ProtoInstance"; }

std::string ProtoInstance::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ProtoInstance::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &ProtoInstance::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "fieldValue", X3DFieldType::MFNode, AccessType::InputOutput,
        "fieldValue",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ProtoInstance>(n).getFieldValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProtoInstance>(n).setFieldValue(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProtoInstance>(n).getFieldValue(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ProtoInstance>(n).X3DPrototypeInstance::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProtoInstance>(n).X3DPrototypeInstance::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ProtoInstance>(n).X3DPrototypeInstance::getIS(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ProtoInstance>(n)
                              .X3DPrototypeInstance::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProtoInstance>(n).X3DPrototypeInstance::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProtoInstance>(n)
                       .X3DPrototypeInstance::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ProtoInstance>(n).getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProtoInstance>(n).setName(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProtoInstance>(n).getName(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ProtoInstance>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProtoInstance>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProtoInstance>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ProtoInstance>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProtoInstance>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProtoInstance>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ProtoInstance>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProtoInstance>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProtoInstance>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ProtoInstance>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProtoInstance>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProtoInstance>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ProtoInstance>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProtoInstance>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProtoInstance>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ProtoInstance::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createProtoInstance() {
  return std::make_shared<ProtoInstance>();
}

static void cloneFields(const ProtoInstance &src, ProtoInstance &dst,
                        Remap &remap) {
  dst.setFieldValue(remap(src.getFieldValue()));
  dst.X3DPrototypeInstance::setIS(remap(src.X3DPrototypeInstance::getIS()));
  dst.X3DPrototypeInstance::setMetadata(
      remap(src.X3DPrototypeInstance::getMetadata()));
  dst.setName(src.getName());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneProtoInstance(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ProtoInstance))
    return nullptr;
  auto dst = std::make_shared<ProtoInstance>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ProtoInstance>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
