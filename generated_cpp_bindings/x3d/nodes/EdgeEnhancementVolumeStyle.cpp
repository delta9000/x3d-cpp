#include "x3d/nodes/EdgeEnhancementVolumeStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

EdgeEnhancementVolumeStyle::EdgeEnhancementVolumeStyle() noexcept
    : _edgeColor{getDefaultEdgeColor()},
      _gradientThreshold{getDefaultGradientThreshold()},
      _surfaceNormals{getDefaultSurfaceNormals()} {}

EdgeEnhancementVolumeStyle::~EdgeEnhancementVolumeStyle() {
  releaseNodeRefs(_surfaceNormals);
}

std::string EdgeEnhancementVolumeStyle::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFColorRGBA EdgeEnhancementVolumeStyle::getDefaultEdgeColor() {
  return SFColorRGBA{0, 0, 0, 1};
}

void EdgeEnhancementVolumeStyle::validateEdgeColor(const SFColorRGBA &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("edgeColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("edgeColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("edgeColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("edgeColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("edgeColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("edgeColor.b must be at most 1");

  if (value.a < 0.0f)
    throw std::out_of_range("edgeColor.a must be at least 0");
  if (value.a > 1.0f)
    throw std::out_of_range("edgeColor.a must be at most 1");
}

void EdgeEnhancementVolumeStyle::setEdgeColor(const SFColorRGBA &value) {
  validateEdgeColor(value);
  setEdgeColorUnchecked(value);
}

void EdgeEnhancementVolumeStyle::setEdgeColorUnchecked(
    const SFColorRGBA &value) {
  _edgeColor = value;
}

void EdgeEnhancementVolumeStyle::setEdgeColor(SFColorRGBA &&value) {
  validateEdgeColor(value);
  _edgeColor = std::move(value);
}

SFFloat EdgeEnhancementVolumeStyle::getDefaultGradientThreshold() {
  return 0.4f;
}

void EdgeEnhancementVolumeStyle::validateGradientThreshold(
    const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("gradientThreshold must be at least 0");
  if (value > 3.1416f)
    throw std::out_of_range("gradientThreshold must be at most 3.1416");
}

void EdgeEnhancementVolumeStyle::setGradientThreshold(const SFFloat &value) {
  validateGradientThreshold(value);
  setGradientThresholdUnchecked(value);
}

void EdgeEnhancementVolumeStyle::setGradientThresholdUnchecked(
    const SFFloat &value) {
  _gradientThreshold = value;
}

SFNode EdgeEnhancementVolumeStyle::getDefaultSurfaceNormals() {
  return nullptr;
}

const std::vector<std::string> &
EdgeEnhancementVolumeStyle::acceptableSurfaceNormalsNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture3DNode"};
  return types;
}

void EdgeEnhancementVolumeStyle::setSurfaceNormals(const SFNode &value) {
  _surfaceNormals = value;
}

void EdgeEnhancementVolumeStyle::setSurfaceNormals(SFNode &&value) {
  _surfaceNormals = std::move(value);
}

std::string EdgeEnhancementVolumeStyle::nodeTypeName() const {
  return "EdgeEnhancementVolumeStyle";
}

std::string EdgeEnhancementVolumeStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion EdgeEnhancementVolumeStyle::introducedIn() const {
  return X3DVersion{3, 3};
}

const FieldTable &EdgeEnhancementVolumeStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "edgeColor", X3DFieldType::SFColorRGBA, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EdgeEnhancementVolumeStyle>(n).getEdgeColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n).setEdgeColorUnchecked(
              std::any_cast<SFColorRGBA>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EdgeEnhancementVolumeStyle>(n).getEdgeColor(),
                  &typeid(SFColorRGBA)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EdgeEnhancementVolumeStyle>(n)
                              .X3DVolumeRenderStyleNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n)
              .X3DVolumeRenderStyleNode::setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EdgeEnhancementVolumeStyle>(n)
                       .X3DVolumeRenderStyleNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "gradientThreshold", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EdgeEnhancementVolumeStyle>(n)
                              .getGradientThreshold());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n).setGradientThresholdUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EdgeEnhancementVolumeStyle>(n)
                       .getGradientThreshold(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EdgeEnhancementVolumeStyle>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const EdgeEnhancementVolumeStyle>(n).X3DNode::getIS(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EdgeEnhancementVolumeStyle>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EdgeEnhancementVolumeStyle>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "surfaceNormals", X3DFieldType::SFNode, AccessType::InputOutput,
        "surfaceNormals",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EdgeEnhancementVolumeStyle>(n)
                              .getSurfaceNormals());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n).setSurfaceNormals(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EdgeEnhancementVolumeStyle>(n)
                       .getSurfaceNormals(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EdgeEnhancementVolumeStyle>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const EdgeEnhancementVolumeStyle>(n).X3DNode::getDEF(),
              &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EdgeEnhancementVolumeStyle>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const EdgeEnhancementVolumeStyle>(n).X3DNode::getUSE(),
              &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EdgeEnhancementVolumeStyle>(n)
                              .X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EdgeEnhancementVolumeStyle>(n)
                       .X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EdgeEnhancementVolumeStyle>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const EdgeEnhancementVolumeStyle>(n).X3DNode::getId(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EdgeEnhancementVolumeStyle>(n)
                              .X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EdgeEnhancementVolumeStyle>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EdgeEnhancementVolumeStyle>(n)
                       .X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void EdgeEnhancementVolumeStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void EdgeEnhancementVolumeStyle::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesEdgeColor(getEdgeColor(), nodeTypeName(), getDEF(), out);

  checkRangesGradientThreshold(getGradientThreshold(), nodeTypeName(), getDEF(),
                               out);
}

void EdgeEnhancementVolumeStyle::checkRangesEdgeColor(
    const SFColorRGBA &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "edgeColor",
        x3d::core::rangeDetail("edgeColor.r", value.r, "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "edgeColor",
        x3d::core::rangeDetail("edgeColor.r", value.r, "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "edgeColor",
        x3d::core::rangeDetail("edgeColor.g", value.g, "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "edgeColor",
        x3d::core::rangeDetail("edgeColor.g", value.g, "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "edgeColor",
        x3d::core::rangeDetail("edgeColor.b", value.b, "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "edgeColor",
        x3d::core::rangeDetail("edgeColor.b", value.b, "must be at most 1")});

  if (value.a < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "edgeColor",
        x3d::core::rangeDetail("edgeColor.a", value.a, "must be at least 0")});
  if (value.a > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "edgeColor",
        x3d::core::rangeDetail("edgeColor.a", value.a, "must be at most 1")});
}

void EdgeEnhancementVolumeStyle::checkRangesGradientThreshold(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "gradientThreshold",
                        x3d::core::rangeDetail("gradientThreshold", value,
                                               "must be at least 0")});
  if (value > 3.1416f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "gradientThreshold",
                        x3d::core::rangeDetail("gradientThreshold", value,
                                               "must be at most 3.1416")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createEdgeEnhancementVolumeStyle() {
  return std::make_shared<EdgeEnhancementVolumeStyle>();
}

static void cloneFields(const EdgeEnhancementVolumeStyle &src,
                        EdgeEnhancementVolumeStyle &dst, Remap &remap) {
  dst.setEdgeColorUnchecked(src.getEdgeColor());
  dst.X3DVolumeRenderStyleNode::setEnabled(
      src.X3DVolumeRenderStyleNode::getEnabled());
  dst.setGradientThresholdUnchecked(src.getGradientThreshold());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSurfaceNormals(remap(src.getSurfaceNormals()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneEdgeEnhancementVolumeStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(EdgeEnhancementVolumeStyle))
    return nullptr;
  auto dst = std::make_shared<EdgeEnhancementVolumeStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const EdgeEnhancementVolumeStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
