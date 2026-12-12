#include "x3d/nodes/CoordinateDamper.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

CoordinateDamper::CoordinateDamper()
    : _initialDestination{getDefaultInitialDestination()},
      _initialValue{getDefaultInitialValue()}, _value_changed{} {}

CoordinateDamper::~CoordinateDamper() = default;

std::string CoordinateDamper::getContainerFieldType() { return "xs:NMTOKEN"; }

MFVec3f CoordinateDamper::getDefaultInitialDestination() {
  return std::vector<SFVec3f>{SFVec3f{0, 0, 0}};
}

void CoordinateDamper::setInitialDestinationUnchecked(const MFVec3f &value) {
  _initialDestination = value;
}

MFVec3f CoordinateDamper::getDefaultInitialValue() {
  return std::vector<SFVec3f>{SFVec3f{0, 0, 0}};
}

void CoordinateDamper::setInitialValueUnchecked(const MFVec3f &value) {
  _initialValue = value;
}

void CoordinateDamper::onSet_destination(const MFVec3f &value) {
  if (_onSet_destinationHandler)
    _onSet_destinationHandler(value);
}

void CoordinateDamper::setOnSet_destinationHandler(
    std::function<void(const MFVec3f &)> handler) {
  _onSet_destinationHandler = std::move(handler);
}

void CoordinateDamper::onSet_value(const MFVec3f &value) {
  if (_onSet_valueHandler)
    _onSet_valueHandler(value);
}

void CoordinateDamper::setOnSet_valueHandler(
    std::function<void(const MFVec3f &)> handler) {
  _onSet_valueHandler = std::move(handler);
}

void CoordinateDamper::emitValue_changed(const MFVec3f &value) {
  _value_changed = value;
}

std::string CoordinateDamper::nodeTypeName() const {
  return "CoordinateDamper";
}

std::string CoordinateDamper::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion CoordinateDamper::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &CoordinateDamper::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "initialDestination", X3DFieldType::MFVec3f, AccessType::InitializeOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateDamper>(n).getInitialDestination());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).setInitialDestinationUnchecked(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).getInitialDestination(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "initialValue", X3DFieldType::MFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateDamper>(n).getInitialValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).setInitialValueUnchecked(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).getInitialValue(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CoordinateDamper>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(
        FieldInfo{"isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const CoordinateDamper>(n)
                                        .X3DFollowerNode::getIsActive());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<CoordinateDamper>(n).X3DFollowerNode::emitIsActive(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const CoordinateDamper>(n)
                                 .X3DFollowerNode::getIsActive(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateDamper>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "order", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateDamper>(n).X3DDamperNode::getOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).X3DDamperNode::setOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const CoordinateDamper>(n).X3DDamperNode::getOrder(),
              &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{"set_destination", X3DFieldType::MFVec3f,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<CoordinateDamper>(n).onSet_destination(
                                std::any_cast<MFVec3f>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "set_value", X3DFieldType::MFVec3f, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).onSet_value(std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "tau", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateDamper>(n).X3DDamperNode::getTau());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).X3DDamperNode::setTauUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).X3DDamperNode::getTau(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "tolerance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CoordinateDamper>(n)
                              .X3DDamperNode::getTolerance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).X3DDamperNode::setTolerance(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n)
                       .X3DDamperNode::getTolerance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "value_changed", X3DFieldType::MFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateDamper>(n).getValue_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).emitValue_changed(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).getValue_changed(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateDamper>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateDamper>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateDamper>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CoordinateDamper>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CoordinateDamper>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CoordinateDamper>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CoordinateDamper>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void CoordinateDamper::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void CoordinateDamper::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DDamperNode::checkRangesOrder(X3DDamperNode::getOrder(), nodeTypeName(),
                                  getDEF(), out);

  X3DDamperNode::checkRangesTau(X3DDamperNode::getTau(), nodeTypeName(),
                                getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createCoordinateDamper() {
  return std::make_shared<CoordinateDamper>();
}

static void cloneFields(const CoordinateDamper &src, CoordinateDamper &dst,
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

SFNode cloneCoordinateDamper(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(CoordinateDamper))
    return nullptr;
  auto dst = std::make_shared<CoordinateDamper>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const CoordinateDamper>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
