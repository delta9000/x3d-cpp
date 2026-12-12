#include "x3d/nodes/OrientationChaser.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

OrientationChaser::OrientationChaser() noexcept
    : _initialDestination{getDefaultInitialDestination()},
      _initialValue{getDefaultInitialValue()},
      _value_changed{SFRotation{0, 0, 1, 0}} {}

OrientationChaser::~OrientationChaser() = default;

std::string OrientationChaser::getContainerFieldType() { return "xs:NMTOKEN"; }

SFRotation OrientationChaser::getDefaultInitialDestination() {
  return SFRotation{0, 1, 0, 0};
}

SFRotation OrientationChaser::getDefaultInitialValue() {
  return SFRotation{0, 1, 0, 0};
}

void OrientationChaser::onSet_destination(const SFRotation &value) {
  if (_onSet_destinationHandler)
    _onSet_destinationHandler(value);
}

void OrientationChaser::setOnSet_destinationHandler(
    std::function<void(const SFRotation &)> handler) {
  _onSet_destinationHandler = std::move(handler);
}

void OrientationChaser::onSet_value(const SFRotation &value) {
  if (_onSet_valueHandler)
    _onSet_valueHandler(value);
}

void OrientationChaser::setOnSet_valueHandler(
    std::function<void(const SFRotation &)> handler) {
  _onSet_valueHandler = std::move(handler);
}

std::string OrientationChaser::nodeTypeName() const {
  return "OrientationChaser";
}

std::string OrientationChaser::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion OrientationChaser::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &OrientationChaser::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "duration", X3DFieldType::SFTime, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OrientationChaser>(n)
                              .X3DChaserNode::getDuration());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).X3DChaserNode::setDurationUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n)
                       .X3DChaserNode::getDuration(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "initialDestination", X3DFieldType::SFRotation,
        AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OrientationChaser>(n).getInitialDestination());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).setInitialDestinationUnchecked(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n).getInitialDestination(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "initialValue", X3DFieldType::SFRotation, AccessType::InitializeOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OrientationChaser>(n).getInitialValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).setInitialValueUnchecked(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n).getInitialValue(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OrientationChaser>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OrientationChaser>(n)
                              .X3DFollowerNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).X3DFollowerNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n)
                       .X3DFollowerNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OrientationChaser>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{"set_destination", X3DFieldType::SFRotation,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<OrientationChaser>(n).onSet_destination(
                                std::any_cast<SFRotation>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 2}});

    t.push_back(FieldInfo{"set_value", X3DFieldType::SFRotation,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<OrientationChaser>(n).onSet_value(
                                std::any_cast<SFRotation>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "value_changed", X3DFieldType::SFRotation, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OrientationChaser>(n).getValue_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).emitValue_changed(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n).getValue_changed(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OrientationChaser>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OrientationChaser>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OrientationChaser>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OrientationChaser>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OrientationChaser>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OrientationChaser>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OrientationChaser>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void OrientationChaser::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void OrientationChaser::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  X3DChaserNode::checkRangesDuration(X3DChaserNode::getDuration(),
                                     nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createOrientationChaser() {
  return std::make_shared<OrientationChaser>();
}

static void cloneFields(const OrientationChaser &src, OrientationChaser &dst,
                        Remap &remap) {
  dst.X3DChaserNode::setDurationUnchecked(src.X3DChaserNode::getDuration());
  dst.setInitialDestinationUnchecked(src.getInitialDestination());
  dst.setInitialValueUnchecked(src.getInitialValue());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DFollowerNode::emitIsActive(src.X3DFollowerNode::getIsActive());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitValue_changed(src.getValue_changed());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneOrientationChaser(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(OrientationChaser))
    return nullptr;
  auto dst = std::make_shared<OrientationChaser>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const OrientationChaser>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
