#include "x3d/nodes/ToneMappedVolumeStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ToneMappedVolumeStyle::ToneMappedVolumeStyle() noexcept
    : _coolColor{getDefaultCoolColor()},
      _surfaceNormals{getDefaultSurfaceNormals()},
      _warmColor{getDefaultWarmColor()} {}

ToneMappedVolumeStyle::~ToneMappedVolumeStyle() {
  releaseNodeRefs(_surfaceNormals);
}

std::string ToneMappedVolumeStyle::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFColorRGBA ToneMappedVolumeStyle::getDefaultCoolColor() {
  return SFColorRGBA{0, 0, 1, 0};
}

void ToneMappedVolumeStyle::validateCoolColor(const SFColorRGBA &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("coolColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("coolColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("coolColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("coolColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("coolColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("coolColor.b must be at most 1");

  if (value.a < 0.0f)
    throw std::out_of_range("coolColor.a must be at least 0");
  if (value.a > 1.0f)
    throw std::out_of_range("coolColor.a must be at most 1");
}

void ToneMappedVolumeStyle::setCoolColor(const SFColorRGBA &value) {
  validateCoolColor(value);
  setCoolColorUnchecked(value);
}

void ToneMappedVolumeStyle::setCoolColorUnchecked(const SFColorRGBA &value) {
  _coolColor = value;
}

void ToneMappedVolumeStyle::setCoolColor(SFColorRGBA &&value) {
  validateCoolColor(value);
  _coolColor = std::move(value);
}

SFNode ToneMappedVolumeStyle::getDefaultSurfaceNormals() { return nullptr; }

const std::vector<std::string> &
ToneMappedVolumeStyle::acceptableSurfaceNormalsNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture3DNode"};
  return types;
}

void ToneMappedVolumeStyle::setSurfaceNormals(const SFNode &value) {
  _surfaceNormals = value;
}

void ToneMappedVolumeStyle::setSurfaceNormals(SFNode &&value) {
  _surfaceNormals = std::move(value);
}

SFColorRGBA ToneMappedVolumeStyle::getDefaultWarmColor() {
  return SFColorRGBA{1, 1, 0, 0};
}

void ToneMappedVolumeStyle::validateWarmColor(const SFColorRGBA &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("warmColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("warmColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("warmColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("warmColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("warmColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("warmColor.b must be at most 1");

  if (value.a < 0.0f)
    throw std::out_of_range("warmColor.a must be at least 0");
  if (value.a > 1.0f)
    throw std::out_of_range("warmColor.a must be at most 1");
}

void ToneMappedVolumeStyle::setWarmColor(const SFColorRGBA &value) {
  validateWarmColor(value);
  setWarmColorUnchecked(value);
}

void ToneMappedVolumeStyle::setWarmColorUnchecked(const SFColorRGBA &value) {
  _warmColor = value;
}

void ToneMappedVolumeStyle::setWarmColor(SFColorRGBA &&value) {
  validateWarmColor(value);
  _warmColor = std::move(value);
}

std::string ToneMappedVolumeStyle::nodeTypeName() const {
  return "ToneMappedVolumeStyle";
}

std::string ToneMappedVolumeStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ToneMappedVolumeStyle::introducedIn() const {
  return X3DVersion{3, 3};
}

const FieldTable &ToneMappedVolumeStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "coolColor", X3DFieldType::SFColorRGBA, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ToneMappedVolumeStyle>(n).getCoolColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n).setCoolColorUnchecked(
              std::any_cast<SFColorRGBA>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ToneMappedVolumeStyle>(n).getCoolColor(),
                  &typeid(SFColorRGBA)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ToneMappedVolumeStyle>(n)
                              .X3DVolumeRenderStyleNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n)
              .X3DVolumeRenderStyleNode::setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ToneMappedVolumeStyle>(n)
                       .X3DVolumeRenderStyleNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "surfaceNormals", X3DFieldType::SFNode, AccessType::InputOutput,
        "surfaceNormals",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ToneMappedVolumeStyle>(n).getSurfaceNormals());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n).setSurfaceNormals(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ToneMappedVolumeStyle>(n).getSurfaceNormals(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "warmColor", X3DFieldType::SFColorRGBA, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ToneMappedVolumeStyle>(n).getWarmColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n).setWarmColorUnchecked(
              std::any_cast<SFColorRGBA>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ToneMappedVolumeStyle>(n).getWarmColor(),
                  &typeid(SFColorRGBA)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ToneMappedVolumeStyle>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ToneMappedVolumeStyle>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ToneMappedVolumeStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ToneMappedVolumeStyle::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesCoolColor(getCoolColor(), nodeTypeName(), getDEF(), out);

  checkRangesWarmColor(getWarmColor(), nodeTypeName(), getDEF(), out);
}

void ToneMappedVolumeStyle::checkRangesCoolColor(
    const SFColorRGBA &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "coolColor",
        x3d::core::rangeDetail("coolColor.r", value.r, "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "coolColor",
        x3d::core::rangeDetail("coolColor.r", value.r, "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "coolColor",
        x3d::core::rangeDetail("coolColor.g", value.g, "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "coolColor",
        x3d::core::rangeDetail("coolColor.g", value.g, "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "coolColor",
        x3d::core::rangeDetail("coolColor.b", value.b, "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "coolColor",
        x3d::core::rangeDetail("coolColor.b", value.b, "must be at most 1")});

  if (value.a < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "coolColor",
        x3d::core::rangeDetail("coolColor.a", value.a, "must be at least 0")});
  if (value.a > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "coolColor",
        x3d::core::rangeDetail("coolColor.a", value.a, "must be at most 1")});
}

void ToneMappedVolumeStyle::checkRangesWarmColor(
    const SFColorRGBA &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "warmColor",
        x3d::core::rangeDetail("warmColor.r", value.r, "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "warmColor",
        x3d::core::rangeDetail("warmColor.r", value.r, "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "warmColor",
        x3d::core::rangeDetail("warmColor.g", value.g, "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "warmColor",
        x3d::core::rangeDetail("warmColor.g", value.g, "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "warmColor",
        x3d::core::rangeDetail("warmColor.b", value.b, "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "warmColor",
        x3d::core::rangeDetail("warmColor.b", value.b, "must be at most 1")});

  if (value.a < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "warmColor",
        x3d::core::rangeDetail("warmColor.a", value.a, "must be at least 0")});
  if (value.a > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "warmColor",
        x3d::core::rangeDetail("warmColor.a", value.a, "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createToneMappedVolumeStyle() {
  return std::make_shared<ToneMappedVolumeStyle>();
}

static void cloneFields(const ToneMappedVolumeStyle &src,
                        ToneMappedVolumeStyle &dst, Remap &remap) {
  dst.setCoolColorUnchecked(src.getCoolColor());
  dst.X3DVolumeRenderStyleNode::setEnabled(
      src.X3DVolumeRenderStyleNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSurfaceNormals(remap(src.getSurfaceNormals()));
  dst.setWarmColorUnchecked(src.getWarmColor());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneToneMappedVolumeStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ToneMappedVolumeStyle))
    return nullptr;
  auto dst = std::make_shared<ToneMappedVolumeStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ToneMappedVolumeStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
