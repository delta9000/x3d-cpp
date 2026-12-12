#include "x3d/nodes/TexCoordDamper2D.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

TexCoordDamper2D::TexCoordDamper2D() noexcept
    : _initialDestination{}, _initialValue{}, _value_changed{} {}

TexCoordDamper2D::~TexCoordDamper2D() = default;

std::string TexCoordDamper2D::getContainerFieldType() { return "xs:NMTOKEN"; }

void TexCoordDamper2D::setInitialDestinationUnchecked(const MFVec2f &value) {
  _initialDestination = value;
}

void TexCoordDamper2D::setInitialValueUnchecked(const MFVec2f &value) {
  _initialValue = value;
}

void TexCoordDamper2D::onSet_destination(const MFVec2f &value) {
  if (_onSet_destinationHandler)
    _onSet_destinationHandler(value);
}

void TexCoordDamper2D::setOnSet_destinationHandler(
    std::function<void(const MFVec2f &)> handler) {
  _onSet_destinationHandler = std::move(handler);
}

void TexCoordDamper2D::onSet_value(const MFVec2f &value) {
  if (_onSet_valueHandler)
    _onSet_valueHandler(value);
}

void TexCoordDamper2D::setOnSet_valueHandler(
    std::function<void(const MFVec2f &)> handler) {
  _onSet_valueHandler = std::move(handler);
}

void TexCoordDamper2D::emitValue_changed(const MFVec2f &value) {
  _value_changed = value;
}

std::string TexCoordDamper2D::nodeTypeName() const {
  return "TexCoordDamper2D";
}

std::string TexCoordDamper2D::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TexCoordDamper2D::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &TexCoordDamper2D::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "initialDestination", X3DFieldType::MFVec2f, AccessType::InitializeOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TexCoordDamper2D>(n).getInitialDestination());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).setInitialDestinationUnchecked(
              std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).getInitialDestination(),
                  &typeid(MFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "initialValue", X3DFieldType::MFVec2f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TexCoordDamper2D>(n).getInitialValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).setInitialValueUnchecked(
              std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).getInitialValue(),
                  &typeid(MFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TexCoordDamper2D>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(
        FieldInfo{"isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const TexCoordDamper2D>(n)
                                        .X3DFollowerNode::getIsActive());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<TexCoordDamper2D>(n).X3DFollowerNode::emitIsActive(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const TexCoordDamper2D>(n)
                                 .X3DFollowerNode::getIsActive(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TexCoordDamper2D>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "order", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TexCoordDamper2D>(n).X3DDamperNode::getOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).X3DDamperNode::setOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TexCoordDamper2D>(n).X3DDamperNode::getOrder(),
              &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{"set_destination", X3DFieldType::MFVec2f,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<TexCoordDamper2D>(n).onSet_destination(
                                std::any_cast<MFVec2f>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "set_value", X3DFieldType::MFVec2f, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).onSet_value(std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "tau", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TexCoordDamper2D>(n).X3DDamperNode::getTau());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).X3DDamperNode::setTauUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).X3DDamperNode::getTau(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "tolerance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TexCoordDamper2D>(n)
                              .X3DDamperNode::getTolerance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).X3DDamperNode::setTolerance(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n)
                       .X3DDamperNode::getTolerance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "value_changed", X3DFieldType::MFVec2f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TexCoordDamper2D>(n).getValue_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).emitValue_changed(
              std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).getValue_changed(),
                  &typeid(MFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TexCoordDamper2D>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TexCoordDamper2D>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TexCoordDamper2D>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TexCoordDamper2D>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TexCoordDamper2D>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TexCoordDamper2D>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TexCoordDamper2D>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TexCoordDamper2D::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void TexCoordDamper2D::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DDamperNode::checkRangesOrder(X3DDamperNode::getOrder(), nodeTypeName(),
                                  getDEF(), out);

  X3DDamperNode::checkRangesTau(X3DDamperNode::getTau(), nodeTypeName(),
                                getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTexCoordDamper2D() {
  return std::make_shared<TexCoordDamper2D>();
}

static void cloneFields(const TexCoordDamper2D &src, TexCoordDamper2D &dst,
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

SFNode cloneTexCoordDamper2D(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TexCoordDamper2D))
    return nullptr;
  auto dst = std::make_shared<TexCoordDamper2D>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TexCoordDamper2D>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
