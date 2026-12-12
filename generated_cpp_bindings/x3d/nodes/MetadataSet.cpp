#include "x3d/nodes/MetadataSet.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

MetadataSet::MetadataSet() noexcept
    : _IS{getDefaultIS()}, _metadata{getDefaultMetadata()}, _value{} {}

MetadataSet::~MetadataSet() {
  releaseNodeRefs(_IS);
  releaseNodeRefs(_metadata);
  releaseNodeRefs(_value);
}

std::string MetadataSet::getContainerFieldType() {
  return "containerFieldChoicesMetadata";
}

SFNode MetadataSet::getDefaultIS() { return nullptr; }

const std::vector<std::string> &MetadataSet::acceptableISNodeTypes() {
  static const std::vector<std::string> types = {"IS"};
  return types;
}

void MetadataSet::setIS(const SFNode &value) { _IS = value; }

void MetadataSet::setIS(SFNode &&value) { _IS = std::move(value); }

SFNode MetadataSet::getDefaultMetadata() { return nullptr; }

const std::vector<std::string> &MetadataSet::acceptableMetadataNodeTypes() {
  static const std::vector<std::string> types = {"X3DMetadataObject"};
  return types;
}

void MetadataSet::setMetadata(const SFNode &value) { _metadata = value; }

void MetadataSet::setMetadata(SFNode &&value) { _metadata = std::move(value); }

const std::vector<std::string> &MetadataSet::acceptableValueNodeTypes() {
  static const std::vector<std::string> types = {"X3DMetadataObject"};
  return types;
}

void MetadataSet::setValue(const MFNode &value) { _value = value; }

void MetadataSet::setValue(MFNode &&value) { _value = std::move(value); }

std::string MetadataSet::nodeTypeName() const { return "MetadataSet"; }

std::string MetadataSet::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion MetadataSet::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &MetadataSet::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MetadataSet>(n).getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MetadataSet>(n).setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MetadataSet>(n).getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MetadataSet>(n).getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MetadataSet>(n).setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MetadataSet>(n).getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MetadataSet>(n).X3DMetadataObject::getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MetadataSet>(n).X3DMetadataObject::setName(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MetadataSet>(n).X3DMetadataObject::getName(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "reference", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MetadataSet>(n).X3DMetadataObject::getReference());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MetadataSet>(n).X3DMetadataObject::setReference(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const MetadataSet>(n).X3DMetadataObject::getReference(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "value", X3DFieldType::MFNode, AccessType::InputOutput, "value",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MetadataSet>(n).getValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MetadataSet>(n).setValue(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MetadataSet>(n).getValue(), &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MetadataSet>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MetadataSet>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MetadataSet>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MetadataSet>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MetadataSet>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MetadataSet>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MetadataSet>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MetadataSet>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MetadataSet>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MetadataSet>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MetadataSet>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MetadataSet>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MetadataSet>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MetadataSet>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MetadataSet>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void MetadataSet::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createMetadataSet() {
  return std::make_shared<MetadataSet>();
}

static void cloneFields(const MetadataSet &src, MetadataSet &dst,
                        Remap &remap) {
  dst.setIS(remap(src.getIS()));
  dst.setMetadata(remap(src.getMetadata()));
  dst.X3DMetadataObject::setName(src.X3DMetadataObject::getName());
  dst.X3DMetadataObject::setReference(src.X3DMetadataObject::getReference());
  dst.setValue(remap(src.getValue()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneMetadataSet(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(MetadataSet))
    return nullptr;
  auto dst = std::make_shared<MetadataSet>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const MetadataSet>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
