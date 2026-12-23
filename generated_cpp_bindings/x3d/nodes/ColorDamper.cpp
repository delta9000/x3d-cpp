#include "x3d/nodes/ColorDamper.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ColorDamper::ColorDamper() noexcept
    : _initialDestination{getDefaultInitialDestination()},
      _initialValue{getDefaultInitialValue()}, _value_changed{} {}

ColorDamper::~ColorDamper() = default;

std::string ColorDamper::getContainerFieldType() { return "xs:NMTOKEN"; }

SFColor ColorDamper::getDefaultInitialDestination() {
  return SFColor{0.8f, 0.8f, 0.8f};
}

SFColor ColorDamper::getDefaultInitialValue() {
  return SFColor{0.8f, 0.8f, 0.8f};
}

void ColorDamper::onSet_destination(const SFColor &value) {
  if (_onSet_destinationHandler)
    _onSet_destinationHandler(value);
}

void ColorDamper::setOnSet_destinationHandler(
    std::function<void(const SFColor &)> handler) {
  _onSet_destinationHandler = std::move(handler);
}

void ColorDamper::onSet_value(const SFColor &value) {
  if (_onSet_valueHandler)
    _onSet_valueHandler(value);
}

void ColorDamper::setOnSet_valueHandler(
    std::function<void(const SFColor &)> handler) {
  _onSet_valueHandler = std::move(handler);
}

std::string ColorDamper::nodeTypeName() const { return "ColorDamper"; }

std::string ColorDamper::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ColorDamper::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &ColorDamper::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "initialDestination", X3DFieldType::SFColor, AccessType::InitializeOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorDamper>(n).getInitialDestination());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).setInitialDestinationUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).getInitialDestination(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "initialValue", X3DFieldType::SFColor, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorDamper>(n).getInitialValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).setInitialValueUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).getInitialValue(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorDamper>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorDamper>(n).X3DFollowerNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DFollowerNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ColorDamper>(n).X3DFollowerNode::getIsActive(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorDamper>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "order", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorDamper>(n).X3DDamperNode::getOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DDamperNode::setOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).X3DDamperNode::getOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "set_destination", X3DFieldType::SFColor, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).onSet_destination(std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "set_value", X3DFieldType::SFColor, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).onSet_value(std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "tau", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorDamper>(n).X3DDamperNode::getTau());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DDamperNode::setTauUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).X3DDamperNode::getTau(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "tolerance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorDamper>(n).X3DDamperNode::getTolerance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DDamperNode::setTolerance(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).X3DDamperNode::getTolerance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "value_changed", X3DFieldType::SFColor, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorDamper>(n).getValue_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).emitValue_changed(std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).getValue_changed(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorDamper>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorDamper>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorDamper>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorDamper>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorDamper>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorDamper>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorDamper>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ColorDamper::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ColorDamper::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesInitialDestination(getInitialDestination(), nodeTypeName(),
                                getDEF(), out);

  checkRangesInitialValue(getInitialValue(), nodeTypeName(), getDEF(), out);

  X3DDamperNode::checkRangesOrder(X3DDamperNode::getOrder(), nodeTypeName(),
                                  getDEF(), out);

  X3DDamperNode::checkRangesTau(X3DDamperNode::getTau(), nodeTypeName(),
                                getDEF(), out);
}

void ColorDamper::checkRangesInitialDestination(
    const SFColor &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialDestination",
                        x3d::core::rangeDetail("initialDestination.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialDestination",
                        x3d::core::rangeDetail("initialDestination.r", value.r,
                                               "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialDestination",
                        x3d::core::rangeDetail("initialDestination.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialDestination",
                        x3d::core::rangeDetail("initialDestination.g", value.g,
                                               "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialDestination",
                        x3d::core::rangeDetail("initialDestination.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialDestination",
                        x3d::core::rangeDetail("initialDestination.b", value.b,
                                               "must be at most 1")});
}

void ColorDamper::checkRangesInitialValue(const SFColor &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialValue",
                        x3d::core::rangeDetail("initialValue.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialValue",
                        x3d::core::rangeDetail("initialValue.r", value.r,
                                               "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialValue",
                        x3d::core::rangeDetail("initialValue.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialValue",
                        x3d::core::rangeDetail("initialValue.g", value.g,
                                               "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialValue",
                        x3d::core::rangeDetail("initialValue.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "initialValue",
                        x3d::core::rangeDetail("initialValue.b", value.b,
                                               "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createColorDamper() {
  return std::make_shared<ColorDamper>();
}

static void cloneFields(const ColorDamper &src, ColorDamper &dst,
                        Remap &remap) {
  dst.setInitialDestinationUnchecked(src.getInitialDestination());
  dst.setInitialValueUnchecked(src.getInitialValue());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DFollowerNode::emitIsActive(src.X3DFollowerNode::getIsActive());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DDamperNode::setOrderUnchecked(src.X3DDamperNode::getOrder());
  dst.X3DDamperNode::setTauUnchecked(src.X3DDamperNode::getTau());
  dst.X3DDamperNode::setTolerance(src.X3DDamperNode::getTolerance());
  dst.emitValue_changed(src.getValue_changed());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneColorDamper(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ColorDamper))
    return nullptr;
  auto dst = std::make_shared<ColorDamper>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ColorDamper>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
