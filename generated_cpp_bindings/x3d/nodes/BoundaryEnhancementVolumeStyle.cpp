#include "x3d/nodes/BoundaryEnhancementVolumeStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

BoundaryEnhancementVolumeStyle::BoundaryEnhancementVolumeStyle() noexcept
    : _boundaryOpacity{getDefaultBoundaryOpacity()},
      _opacityFactor{getDefaultOpacityFactor()},
      _retainedOpacity{getDefaultRetainedOpacity()},
      _surfaceNormals{getDefaultSurfaceNormals()} {}

BoundaryEnhancementVolumeStyle::~BoundaryEnhancementVolumeStyle() {
  releaseNodeRefs(_surfaceNormals);
}

std::string BoundaryEnhancementVolumeStyle::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFFloat BoundaryEnhancementVolumeStyle::getDefaultBoundaryOpacity() {
  return 0.9f;
}

void BoundaryEnhancementVolumeStyle::validateBoundaryOpacity(
    const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("boundaryOpacity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("boundaryOpacity must be at most 1");
}

void BoundaryEnhancementVolumeStyle::setBoundaryOpacity(const SFFloat &value) {
  validateBoundaryOpacity(value);
  setBoundaryOpacityUnchecked(value);
}

void BoundaryEnhancementVolumeStyle::setBoundaryOpacityUnchecked(
    const SFFloat &value) {
  _boundaryOpacity = value;
}

SFFloat BoundaryEnhancementVolumeStyle::getDefaultOpacityFactor() { return 2; }

void BoundaryEnhancementVolumeStyle::validateOpacityFactor(
    const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("opacityFactor must be at least 0");
}

void BoundaryEnhancementVolumeStyle::setOpacityFactor(const SFFloat &value) {
  validateOpacityFactor(value);
  setOpacityFactorUnchecked(value);
}

void BoundaryEnhancementVolumeStyle::setOpacityFactorUnchecked(
    const SFFloat &value) {
  _opacityFactor = value;
}

SFFloat BoundaryEnhancementVolumeStyle::getDefaultRetainedOpacity() {
  return 0.2f;
}

void BoundaryEnhancementVolumeStyle::validateRetainedOpacity(
    const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("retainedOpacity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("retainedOpacity must be at most 1");
}

void BoundaryEnhancementVolumeStyle::setRetainedOpacity(const SFFloat &value) {
  validateRetainedOpacity(value);
  setRetainedOpacityUnchecked(value);
}

void BoundaryEnhancementVolumeStyle::setRetainedOpacityUnchecked(
    const SFFloat &value) {
  _retainedOpacity = value;
}

SFNode BoundaryEnhancementVolumeStyle::getDefaultSurfaceNormals() {
  return nullptr;
}

const std::vector<std::string> &
BoundaryEnhancementVolumeStyle::acceptableSurfaceNormalsNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture3DNode"};
  return types;
}

void BoundaryEnhancementVolumeStyle::setSurfaceNormals(const SFNode &value) {
  _surfaceNormals = value;
}

void BoundaryEnhancementVolumeStyle::setSurfaceNormals(SFNode &&value) {
  _surfaceNormals = std::move(value);
}

std::string BoundaryEnhancementVolumeStyle::nodeTypeName() const {
  return "BoundaryEnhancementVolumeStyle";
}

std::string BoundaryEnhancementVolumeStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion BoundaryEnhancementVolumeStyle::introducedIn() const {
  return X3DVersion{3, 3};
}

const FieldTable &BoundaryEnhancementVolumeStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "boundaryOpacity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .getBoundaryOpacity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n)
              .setBoundaryOpacityUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .getBoundaryOpacity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .X3DVolumeRenderStyleNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n)
              .X3DVolumeRenderStyleNode::setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .X3DVolumeRenderStyleNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "opacityFactor", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .getOpacityFactor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n).setOpacityFactorUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .getOpacityFactor(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "retainedOpacity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .getRetainedOpacity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n)
              .setRetainedOpacityUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .getRetainedOpacity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "surfaceNormals", X3DFieldType::SFNode, AccessType::InputOutput,
        "surfaceNormals",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                              .getSurfaceNormals());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundaryEnhancementVolumeStyle>(n).setSurfaceNormals(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundaryEnhancementVolumeStyle>(n)
                       .getSurfaceNormals(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    return t;
  }();
  return table;
}

void BoundaryEnhancementVolumeStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void BoundaryEnhancementVolumeStyle::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesBoundaryOpacity(getBoundaryOpacity(), nodeTypeName(), getDEF(),
                             out);

  checkRangesOpacityFactor(getOpacityFactor(), nodeTypeName(), getDEF(), out);

  checkRangesRetainedOpacity(getRetainedOpacity(), nodeTypeName(), getDEF(),
                             out);
}

void BoundaryEnhancementVolumeStyle::checkRangesBoundaryOpacity(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "boundaryOpacity",
                        x3d::core::rangeDetail("boundaryOpacity", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "boundaryOpacity",
        x3d::core::rangeDetail("boundaryOpacity", value, "must be at most 1")});
}

void BoundaryEnhancementVolumeStyle::checkRangesOpacityFactor(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "opacityFactor",
        x3d::core::rangeDetail("opacityFactor", value, "must be at least 0")});
}

void BoundaryEnhancementVolumeStyle::checkRangesRetainedOpacity(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "retainedOpacity",
                        x3d::core::rangeDetail("retainedOpacity", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "retainedOpacity",
        x3d::core::rangeDetail("retainedOpacity", value, "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createBoundaryEnhancementVolumeStyle() {
  return std::make_shared<BoundaryEnhancementVolumeStyle>();
}

static void cloneFields(const BoundaryEnhancementVolumeStyle &src,
                        BoundaryEnhancementVolumeStyle &dst, Remap &remap) {
  dst.setBoundaryOpacityUnchecked(src.getBoundaryOpacity());
  dst.X3DVolumeRenderStyleNode::setEnabled(
      src.X3DVolumeRenderStyleNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setOpacityFactorUnchecked(src.getOpacityFactor());
  dst.setRetainedOpacityUnchecked(src.getRetainedOpacity());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
  dst.setSurfaceNormals(remap(src.getSurfaceNormals()));
}

SFNode cloneBoundaryEnhancementVolumeStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(BoundaryEnhancementVolumeStyle))
    return nullptr;
  auto dst = std::make_shared<BoundaryEnhancementVolumeStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const BoundaryEnhancementVolumeStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
