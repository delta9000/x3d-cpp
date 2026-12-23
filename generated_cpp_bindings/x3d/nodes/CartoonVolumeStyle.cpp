#include "x3d/nodes/CartoonVolumeStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

CartoonVolumeStyle::CartoonVolumeStyle() noexcept
    : _colorSteps{getDefaultColorSteps()},
      _orthogonalColor{getDefaultOrthogonalColor()},
      _parallelColor{getDefaultParallelColor()},
      _surfaceNormals{getDefaultSurfaceNormals()} {}

CartoonVolumeStyle::~CartoonVolumeStyle() { releaseNodeRefs(_surfaceNormals); }

std::string CartoonVolumeStyle::getContainerFieldType() { return "xs:NMTOKEN"; }

SFInt32 CartoonVolumeStyle::getDefaultColorSteps() { return 4; }

void CartoonVolumeStyle::validateColorSteps(const SFInt32 &value) {
  if (value < 1)
    throw std::out_of_range("colorSteps must be at least 1");
  if (value > 64)
    throw std::out_of_range("colorSteps must be at most 64");
}

void CartoonVolumeStyle::setColorSteps(const SFInt32 &value) {
  validateColorSteps(value);
  setColorStepsUnchecked(value);
}

void CartoonVolumeStyle::setColorStepsUnchecked(const SFInt32 &value) {
  _colorSteps = value;
}

SFColorRGBA CartoonVolumeStyle::getDefaultOrthogonalColor() {
  return SFColorRGBA{1, 1, 1, 1};
}

void CartoonVolumeStyle::validateOrthogonalColor(const SFColorRGBA &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("orthogonalColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("orthogonalColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("orthogonalColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("orthogonalColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("orthogonalColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("orthogonalColor.b must be at most 1");

  if (value.a < 0.0f)
    throw std::out_of_range("orthogonalColor.a must be at least 0");
  if (value.a > 1.0f)
    throw std::out_of_range("orthogonalColor.a must be at most 1");
}

void CartoonVolumeStyle::setOrthogonalColor(const SFColorRGBA &value) {
  validateOrthogonalColor(value);
  setOrthogonalColorUnchecked(value);
}

void CartoonVolumeStyle::setOrthogonalColorUnchecked(const SFColorRGBA &value) {
  _orthogonalColor = value;
}

void CartoonVolumeStyle::setOrthogonalColor(SFColorRGBA &&value) {
  validateOrthogonalColor(value);
  _orthogonalColor = std::move(value);
}

SFColorRGBA CartoonVolumeStyle::getDefaultParallelColor() {
  return SFColorRGBA{0, 0, 0, 1};
}

void CartoonVolumeStyle::validateParallelColor(const SFColorRGBA &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("parallelColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("parallelColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("parallelColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("parallelColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("parallelColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("parallelColor.b must be at most 1");

  if (value.a < 0.0f)
    throw std::out_of_range("parallelColor.a must be at least 0");
  if (value.a > 1.0f)
    throw std::out_of_range("parallelColor.a must be at most 1");
}

void CartoonVolumeStyle::setParallelColor(const SFColorRGBA &value) {
  validateParallelColor(value);
  setParallelColorUnchecked(value);
}

void CartoonVolumeStyle::setParallelColorUnchecked(const SFColorRGBA &value) {
  _parallelColor = value;
}

void CartoonVolumeStyle::setParallelColor(SFColorRGBA &&value) {
  validateParallelColor(value);
  _parallelColor = std::move(value);
}

SFNode CartoonVolumeStyle::getDefaultSurfaceNormals() { return nullptr; }

const std::vector<std::string> &
CartoonVolumeStyle::acceptableSurfaceNormalsNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture3DNode"};
  return types;
}

void CartoonVolumeStyle::setSurfaceNormals(const SFNode &value) {
  _surfaceNormals = value;
}

void CartoonVolumeStyle::setSurfaceNormals(SFNode &&value) {
  _surfaceNormals = std::move(value);
}

std::string CartoonVolumeStyle::nodeTypeName() const {
  return "CartoonVolumeStyle";
}

std::string CartoonVolumeStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion CartoonVolumeStyle::introducedIn() const { return X3DVersion{3, 3}; }

const FieldTable &CartoonVolumeStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "colorSteps", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).getColorSteps());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).setColorStepsUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).getColorSteps(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CartoonVolumeStyle>(n)
                              .X3DVolumeRenderStyleNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).X3DVolumeRenderStyleNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n)
                       .X3DVolumeRenderStyleNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "orthogonalColor", X3DFieldType::SFColorRGBA, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).getOrthogonalColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).setOrthogonalColorUnchecked(
              std::any_cast<SFColorRGBA>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).getOrthogonalColor(),
                  &typeid(SFColorRGBA)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "parallelColor", X3DFieldType::SFColorRGBA, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).getParallelColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).setParallelColorUnchecked(
              std::any_cast<SFColorRGBA>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).getParallelColor(),
                  &typeid(SFColorRGBA)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "surfaceNormals", X3DFieldType::SFNode, AccessType::InputOutput,
        "surfaceNormals",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).getSurfaceNormals());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).setSurfaceNormals(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).getSurfaceNormals(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CartoonVolumeStyle>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CartoonVolumeStyle>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CartoonVolumeStyle>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void CartoonVolumeStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void CartoonVolumeStyle::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesColorSteps(getColorSteps(), nodeTypeName(), getDEF(), out);

  checkRangesOrthogonalColor(getOrthogonalColor(), nodeTypeName(), getDEF(),
                             out);

  checkRangesParallelColor(getParallelColor(), nodeTypeName(), getDEF(), out);
}

void CartoonVolumeStyle::checkRangesColorSteps(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 1)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "colorSteps",
        x3d::core::rangeDetail("colorSteps", value, "must be at least 1")});
  if (value > 64)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "colorSteps",
        x3d::core::rangeDetail("colorSteps", value, "must be at most 64")});
}

void CartoonVolumeStyle::checkRangesOrthogonalColor(
    const SFColorRGBA &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "orthogonalColor",
                        x3d::core::rangeDetail("orthogonalColor.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "orthogonalColor",
                        x3d::core::rangeDetail("orthogonalColor.r", value.r,
                                               "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "orthogonalColor",
                        x3d::core::rangeDetail("orthogonalColor.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "orthogonalColor",
                        x3d::core::rangeDetail("orthogonalColor.g", value.g,
                                               "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "orthogonalColor",
                        x3d::core::rangeDetail("orthogonalColor.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "orthogonalColor",
                        x3d::core::rangeDetail("orthogonalColor.b", value.b,
                                               "must be at most 1")});

  if (value.a < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "orthogonalColor",
                        x3d::core::rangeDetail("orthogonalColor.a", value.a,
                                               "must be at least 0")});
  if (value.a > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "orthogonalColor",
                        x3d::core::rangeDetail("orthogonalColor.a", value.a,
                                               "must be at most 1")});
}

void CartoonVolumeStyle::checkRangesParallelColor(
    const SFColorRGBA &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "parallelColor",
                        x3d::core::rangeDetail("parallelColor.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "parallelColor",
                        x3d::core::rangeDetail("parallelColor.r", value.r,
                                               "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "parallelColor",
                        x3d::core::rangeDetail("parallelColor.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "parallelColor",
                        x3d::core::rangeDetail("parallelColor.g", value.g,
                                               "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "parallelColor",
                        x3d::core::rangeDetail("parallelColor.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "parallelColor",
                        x3d::core::rangeDetail("parallelColor.b", value.b,
                                               "must be at most 1")});

  if (value.a < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "parallelColor",
                        x3d::core::rangeDetail("parallelColor.a", value.a,
                                               "must be at least 0")});
  if (value.a > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "parallelColor",
                        x3d::core::rangeDetail("parallelColor.a", value.a,
                                               "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createCartoonVolumeStyle() {
  return std::make_shared<CartoonVolumeStyle>();
}

static void cloneFields(const CartoonVolumeStyle &src, CartoonVolumeStyle &dst,
                        Remap &remap) {
  dst.setColorStepsUnchecked(src.getColorSteps());
  dst.X3DVolumeRenderStyleNode::setEnabled(
      src.X3DVolumeRenderStyleNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setOrthogonalColorUnchecked(src.getOrthogonalColor());
  dst.setParallelColorUnchecked(src.getParallelColor());
  dst.setSurfaceNormals(remap(src.getSurfaceNormals()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneCartoonVolumeStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(CartoonVolumeStyle))
    return nullptr;
  auto dst = std::make_shared<CartoonVolumeStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const CartoonVolumeStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
