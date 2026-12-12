#include "x3d/nodes/CoordinateInterpolator2D.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

CoordinateInterpolator2D::CoordinateInterpolator2D() noexcept
    : _keyValue{}, _value_changed{} {}

CoordinateInterpolator2D::~CoordinateInterpolator2D() = default;

std::string CoordinateInterpolator2D::getContainerFieldType() {
  return "xs:NMTOKEN";
}

void CoordinateInterpolator2D::setKeyValue(const MFVec2f &value) {
  _keyValue = value;
}

void CoordinateInterpolator2D::setKeyValue(MFVec2f &&value) {
  _keyValue = std::move(value);
}

void CoordinateInterpolator2D::emitValue_changed(const MFVec2f &value) {
  _value_changed = value;
}

std::string CoordinateInterpolator2D::nodeTypeName() const {
  return "CoordinateInterpolator2D";
}

std::string CoordinateInterpolator2D::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion CoordinateInterpolator2D::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &CoordinateInterpolator2D::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "key", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CoordinateInterpolator2D>(n)
                              .X3DInterpolatorNode::getKey());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n).X3DInterpolatorNode::setKey(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateInterpolator2D>(n)
                       .X3DInterpolatorNode::getKey(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "keyValue", X3DFieldType::MFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateInterpolator2D>(n).getKeyValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n).setKeyValue(
              std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateInterpolator2D>(n).getKeyValue(),
                  &typeid(MFVec2f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CoordinateInterpolator2D>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateInterpolator2D>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_fraction", X3DFieldType::SFFloat, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n)
              .X3DInterpolatorNode::onSet_fraction(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "value_changed", X3DFieldType::MFVec2f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateInterpolator2D>(n).getValue_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n).emitValue_changed(
              std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const CoordinateInterpolator2D>(n).getValue_changed(),
              &typeid(MFVec2f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getDEF(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getUSE(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateInterpolator2D>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const CoordinateInterpolator2D>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void CoordinateInterpolator2D::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createCoordinateInterpolator2D() {
  return std::make_shared<CoordinateInterpolator2D>();
}

static void cloneFields(const CoordinateInterpolator2D &src,
                        CoordinateInterpolator2D &dst, Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DInterpolatorNode::setKey(src.X3DInterpolatorNode::getKey());
  dst.setKeyValue(src.getKeyValue());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitValue_changed(src.getValue_changed());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneCoordinateInterpolator2D(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(CoordinateInterpolator2D))
    return nullptr;
  auto dst = std::make_shared<CoordinateInterpolator2D>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const CoordinateInterpolator2D>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
