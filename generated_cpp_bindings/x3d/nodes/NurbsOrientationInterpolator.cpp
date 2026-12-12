#include "x3d/nodes/NurbsOrientationInterpolator.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

NurbsOrientationInterpolator::NurbsOrientationInterpolator() noexcept
    : _controlPoint{getDefaultControlPoint()}, _knot{},
      _order{getDefaultOrder()}, _value_changed{SFRotation{0, 0, 1, 0}},
      _weight{} {}

NurbsOrientationInterpolator::~NurbsOrientationInterpolator() {
  releaseNodeRefs(_controlPoint);
}

std::string NurbsOrientationInterpolator::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFNode NurbsOrientationInterpolator::getDefaultControlPoint() {
  return nullptr;
}

const std::vector<std::string> &
NurbsOrientationInterpolator::acceptableControlPointNodeTypes() {
  static const std::vector<std::string> types = {"Coordinate",
                                                 "CoordinateDouble"};
  return types;
}

void NurbsOrientationInterpolator::setControlPoint(const SFNode &value) {
  _controlPoint = value;
}

void NurbsOrientationInterpolator::setControlPoint(SFNode &&value) {
  _controlPoint = std::move(value);
}

void NurbsOrientationInterpolator::setKnot(const MFDouble &value) {
  _knot = value;
}

void NurbsOrientationInterpolator::setKnot(MFDouble &&value) {
  _knot = std::move(value);
}

SFInt32 NurbsOrientationInterpolator::getDefaultOrder() { return 3; }

void NurbsOrientationInterpolator::validateOrder(const SFInt32 &value) {
  if (value < 2)
    throw std::out_of_range("order below minimum of 2");
}

void NurbsOrientationInterpolator::setOrder(const SFInt32 &value) {
  validateOrder(value);
  setOrderUnchecked(value);
}

void NurbsOrientationInterpolator::setOrderUnchecked(const SFInt32 &value) {
  _order = value;
}

void NurbsOrientationInterpolator::onSet_fraction(const SFFloat &value) {
  if (_onSet_fractionHandler)
    _onSet_fractionHandler(value);
}

void NurbsOrientationInterpolator::setOnSet_fractionHandler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_fractionHandler = std::move(handler);
}

void NurbsOrientationInterpolator::setWeight(const MFDouble &value) {
  _weight = value;
}

void NurbsOrientationInterpolator::setWeight(MFDouble &&value) {
  _weight = std::move(value);
}

std::string NurbsOrientationInterpolator::nodeTypeName() const {
  return "NurbsOrientationInterpolator";
}

std::string NurbsOrientationInterpolator::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion NurbsOrientationInterpolator::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &NurbsOrientationInterpolator::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "controlPoint", X3DFieldType::SFNode, AccessType::InputOutput,
        "controlPoint",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsOrientationInterpolator>(n)
                              .getControlPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).setControlPoint(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsOrientationInterpolator>(n)
                       .getControlPoint(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsOrientationInterpolator>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsOrientationInterpolator>(n).X3DNode::getIS(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "knot", X3DFieldType::MFDouble, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsOrientationInterpolator>(n).getKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).setKnot(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsOrientationInterpolator>(n).getKnot(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsOrientationInterpolator>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsOrientationInterpolator>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "order", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsOrientationInterpolator>(n).getOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).setOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsOrientationInterpolator>(n).getOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_fraction", X3DFieldType::SFFloat, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).onSet_fraction(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "value_changed", X3DFieldType::SFRotation, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsOrientationInterpolator>(n)
                              .getValue_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).emitValue_changed(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsOrientationInterpolator>(n)
                       .getValue_changed(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "weight", X3DFieldType::MFDouble, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsOrientationInterpolator>(n).getWeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).setWeight(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsOrientationInterpolator>(n).getWeight(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsOrientationInterpolator>(n)
                              .X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsOrientationInterpolator>(n)
                       .X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsOrientationInterpolator>(n)
                              .X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsOrientationInterpolator>(n)
                       .X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsOrientationInterpolator>(n)
                              .X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsOrientationInterpolator>(n)
                       .X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsOrientationInterpolator>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsOrientationInterpolator>(n).X3DNode::getId(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsOrientationInterpolator>(n)
                              .X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsOrientationInterpolator>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsOrientationInterpolator>(n)
                       .X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void NurbsOrientationInterpolator::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void NurbsOrientationInterpolator::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesOrder(getOrder(), nodeTypeName(), getDEF(), out);
}

void NurbsOrientationInterpolator::checkRangesOrder(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 2)
    out.push_back(RangeDiagnostic{nodeType, defName, "order",
                                  "order below minimum of 2"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createNurbsOrientationInterpolator() {
  return std::make_shared<NurbsOrientationInterpolator>();
}

static void cloneFields(const NurbsOrientationInterpolator &src,
                        NurbsOrientationInterpolator &dst, Remap &remap) {
  dst.setControlPoint(remap(src.getControlPoint()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setKnot(src.getKnot());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setOrderUnchecked(src.getOrder());
  dst.emitValue_changed(src.getValue_changed());
  dst.setWeight(src.getWeight());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneNurbsOrientationInterpolator(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(NurbsOrientationInterpolator))
    return nullptr;
  auto dst = std::make_shared<NurbsOrientationInterpolator>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const NurbsOrientationInterpolator>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
