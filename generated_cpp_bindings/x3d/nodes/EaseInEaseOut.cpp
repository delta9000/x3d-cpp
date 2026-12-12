#include "x3d/nodes/EaseInEaseOut.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

EaseInEaseOut::EaseInEaseOut() noexcept
    : _easeInEaseOut{}, _key{}, _modifiedFraction_changed{} {}

EaseInEaseOut::~EaseInEaseOut() = default;

std::string EaseInEaseOut::getContainerFieldType() { return "xs:NMTOKEN"; }

void EaseInEaseOut::setEaseInEaseOut(const MFVec2f &value) {
  _easeInEaseOut = value;
}

void EaseInEaseOut::setEaseInEaseOut(MFVec2f &&value) {
  _easeInEaseOut = std::move(value);
}

void EaseInEaseOut::setKey(const MFFloat &value) { _key = value; }

void EaseInEaseOut::setKey(MFFloat &&value) { _key = std::move(value); }

void EaseInEaseOut::onSet_fraction(const SFFloat &value) {
  if (_onSet_fractionHandler)
    _onSet_fractionHandler(value);
}

void EaseInEaseOut::setOnSet_fractionHandler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_fractionHandler = std::move(handler);
}

std::string EaseInEaseOut::nodeTypeName() const { return "EaseInEaseOut"; }

std::string EaseInEaseOut::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion EaseInEaseOut::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &EaseInEaseOut::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "easeInEaseOut", X3DFieldType::MFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EaseInEaseOut>(n).getEaseInEaseOut());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).setEaseInEaseOut(
              std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EaseInEaseOut>(n).getEaseInEaseOut(),
                  &typeid(MFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EaseInEaseOut>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EaseInEaseOut>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "key", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EaseInEaseOut>(n).getKey());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).setKey(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EaseInEaseOut>(n).getKey(), &typeid(MFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EaseInEaseOut>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EaseInEaseOut>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "modifiedFraction_changed", X3DFieldType::SFFloat,
        AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EaseInEaseOut>(n).getModifiedFraction_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).emitModifiedFraction_changed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const EaseInEaseOut>(n).getModifiedFraction_changed(),
              &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "set_fraction", X3DFieldType::SFFloat, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).onSet_fraction(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EaseInEaseOut>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EaseInEaseOut>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EaseInEaseOut>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EaseInEaseOut>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EaseInEaseOut>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EaseInEaseOut>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EaseInEaseOut>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EaseInEaseOut>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EaseInEaseOut>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EaseInEaseOut>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EaseInEaseOut>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void EaseInEaseOut::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createEaseInEaseOut() {
  return std::make_shared<EaseInEaseOut>();
}

static void cloneFields(const EaseInEaseOut &src, EaseInEaseOut &dst,
                        Remap &remap) {
  dst.setEaseInEaseOut(src.getEaseInEaseOut());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setKey(src.getKey());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitModifiedFraction_changed(src.getModifiedFraction_changed());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneEaseInEaseOut(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(EaseInEaseOut))
    return nullptr;
  auto dst = std::make_shared<EaseInEaseOut>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const EaseInEaseOut>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
