#include "x3d/nodes/StringSensor.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

StringSensor::StringSensor() noexcept
    : _deletionAllowed{getDefaultDeletionAllowed()}, _enteredText{},
      _finalText{} {}

StringSensor::~StringSensor() = default;

std::string StringSensor::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool StringSensor::getDefaultDeletionAllowed() { return true; }

void StringSensor::emitEnteredText(const SFString &value) {
  _enteredText = value;
}

void StringSensor::emitFinalText(const SFString &value) { _finalText = value; }

std::string StringSensor::nodeTypeName() const { return "StringSensor"; }

std::string StringSensor::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion StringSensor::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &StringSensor::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "deletionAllowed", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StringSensor>(n).getDeletionAllowed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).setDeletionAllowed(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).getDeletionAllowed(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StringSensor>(n).X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const StringSensor>(n).X3DSensorNode::getDescription(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StringSensor>(n).X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).X3DSensorNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "enteredText", X3DFieldType::SFString, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StringSensor>(n).getEnteredText());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).emitEnteredText(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).getEnteredText(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "finalText", X3DFieldType::SFString, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StringSensor>(n).getFinalText());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).emitFinalText(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).getFinalText(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StringSensor>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StringSensor>(n).X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).X3DSensorNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StringSensor>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StringSensor>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StringSensor>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StringSensor>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StringSensor>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StringSensor>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StringSensor>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StringSensor>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void StringSensor::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createStringSensor() {
  return std::make_shared<StringSensor>();
}

static void cloneFields(const StringSensor &src, StringSensor &dst,
                        Remap &remap) {
  dst.setDeletionAllowed(src.getDeletionAllowed());
  dst.X3DSensorNode::setDescription(src.X3DSensorNode::getDescription());
  dst.X3DSensorNode::setEnabled(src.X3DSensorNode::getEnabled());
  dst.emitEnteredText(src.getEnteredText());
  dst.emitFinalText(src.getFinalText());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSensorNode::emitIsActive(src.X3DSensorNode::getIsActive());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneStringSensor(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(StringSensor))
    return nullptr;
  auto dst = std::make_shared<StringSensor>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const StringSensor>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
