#include "x3d/nodes/SplinePositionInterpolator2D.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

SplinePositionInterpolator2D::SplinePositionInterpolator2D() noexcept
    : _closed{getDefaultClosed()}, _keyValue{}, _keyVelocity{},
      _normalizeVelocity{getDefaultNormalizeVelocity()}, _value_changed{} {}

SplinePositionInterpolator2D::~SplinePositionInterpolator2D() = default;

std::string SplinePositionInterpolator2D::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFBool SplinePositionInterpolator2D::getDefaultClosed() { return false; }

void SplinePositionInterpolator2D::setKeyValue(const MFVec2f &value) {
  _keyValue = value;
}

void SplinePositionInterpolator2D::setKeyValue(MFVec2f &&value) {
  _keyValue = std::move(value);
}

void SplinePositionInterpolator2D::setKeyVelocity(const MFVec2f &value) {
  _keyVelocity = value;
}

void SplinePositionInterpolator2D::setKeyVelocity(MFVec2f &&value) {
  _keyVelocity = std::move(value);
}

SFBool SplinePositionInterpolator2D::getDefaultNormalizeVelocity() {
  return false;
}

std::string SplinePositionInterpolator2D::nodeTypeName() const {
  return "SplinePositionInterpolator2D";
}

std::string SplinePositionInterpolator2D::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion SplinePositionInterpolator2D::introducedIn() const {
  return X3DVersion{3, 2};
}

const FieldTable &SplinePositionInterpolator2D::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "closed", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SplinePositionInterpolator2D>(n).getClosed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).setClosed(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SplinePositionInterpolator2D>(n).getClosed(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SplinePositionInterpolator2D>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SplinePositionInterpolator2D>(n).X3DNode::getIS(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "key", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SplinePositionInterpolator2D>(n)
                              .X3DInterpolatorNode::getKey());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).X3DInterpolatorNode::setKey(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SplinePositionInterpolator2D>(n)
                       .X3DInterpolatorNode::getKey(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "keyValue", X3DFieldType::MFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SplinePositionInterpolator2D>(n).getKeyValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).setKeyValue(
              std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SplinePositionInterpolator2D>(n).getKeyValue(),
              &typeid(MFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "keyVelocity", X3DFieldType::MFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SplinePositionInterpolator2D>(n).getKeyVelocity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).setKeyVelocity(
              std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SplinePositionInterpolator2D>(n).getKeyVelocity(),
              &typeid(MFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SplinePositionInterpolator2D>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SplinePositionInterpolator2D>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "normalizeVelocity", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SplinePositionInterpolator2D>(n)
                              .getNormalizeVelocity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).setNormalizeVelocity(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SplinePositionInterpolator2D>(n)
                       .getNormalizeVelocity(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "set_fraction", X3DFieldType::SFFloat, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n)
              .X3DInterpolatorNode::onSet_fraction(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "value_changed", X3DFieldType::SFVec2f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SplinePositionInterpolator2D>(n)
                              .getValue_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).emitValue_changed(
              std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SplinePositionInterpolator2D>(n)
                       .getValue_changed(),
                  &typeid(SFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SplinePositionInterpolator2D>(n)
                              .X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SplinePositionInterpolator2D>(n)
                       .X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SplinePositionInterpolator2D>(n)
                              .X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SplinePositionInterpolator2D>(n)
                       .X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SplinePositionInterpolator2D>(n)
                              .X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SplinePositionInterpolator2D>(n)
                       .X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SplinePositionInterpolator2D>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SplinePositionInterpolator2D>(n).X3DNode::getId(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SplinePositionInterpolator2D>(n)
                              .X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SplinePositionInterpolator2D>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SplinePositionInterpolator2D>(n)
                       .X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void SplinePositionInterpolator2D::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createSplinePositionInterpolator2D() {
  return std::make_shared<SplinePositionInterpolator2D>();
}

static void cloneFields(const SplinePositionInterpolator2D &src,
                        SplinePositionInterpolator2D &dst, Remap &remap) {
  dst.setClosed(src.getClosed());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DInterpolatorNode::setKey(src.X3DInterpolatorNode::getKey());
  dst.setKeyValue(src.getKeyValue());
  dst.setKeyVelocity(src.getKeyVelocity());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setNormalizeVelocity(src.getNormalizeVelocity());
  dst.emitValue_changed(src.getValue_changed());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneSplinePositionInterpolator2D(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(SplinePositionInterpolator2D))
    return nullptr;
  auto dst = std::make_shared<SplinePositionInterpolator2D>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const SplinePositionInterpolator2D>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
