#include "x3d/nodes/X3DDamperNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DDamperNode::X3DDamperNode() noexcept
    : _order{getDefaultOrder()}, _tau{getDefaultTau()},
      _tolerance{getDefaultTolerance()} {}

X3DDamperNode::~X3DDamperNode() = default;

SFInt32 X3DDamperNode::getDefaultOrder() { return 3; }

SFTime X3DDamperNode::getDefaultTau() { return 0.3; }

void X3DDamperNode::validateTau(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("tau must be at least 0");
}

void X3DDamperNode::setTau(const SFTime &value) {
  validateTau(value);
  setTauUnchecked(value);
}

void X3DDamperNode::setTauUnchecked(const SFTime &value) { _tau = value; }

void X3DDamperNode::setTau(SFTime &&value) {
  validateTau(value);
  _tau = std::move(value);
}

SFFloat X3DDamperNode::getDefaultTolerance() { return -1; }

std::string X3DDamperNode::nodeTypeName() const { return "X3DDamperNode"; }

std::string X3DDamperNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DDamperNode::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &X3DDamperNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DDamperNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DDamperNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DDamperNode>(n).X3DFollowerNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).X3DFollowerNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DDamperNode>(n).X3DFollowerNode::getIsActive(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DDamperNode>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DDamperNode>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "order", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DDamperNode>(n).getOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).setOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DDamperNode>(n).getOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "tau", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DDamperNode>(n).getTau());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).setTauUnchecked(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DDamperNode>(n).getTau(), &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "tolerance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DDamperNode>(n).getTolerance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).setTolerance(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DDamperNode>(n).getTolerance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DDamperNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DDamperNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DDamperNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DDamperNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DDamperNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DDamperNode>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DDamperNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DDamperNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DDamperNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DDamperNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DDamperNode>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DDamperNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DDamperNode::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesOrder(getOrder(), nodeTypeName(), getDEF(), out);

  checkRangesTau(getTau(), nodeTypeName(), getDEF(), out);
}

void X3DDamperNode::checkRangesOrder(const SFInt32 &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "order",
        x3d::core::rangeDetail("order", value, "must be at least 0")});
  if (value > 5)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "order",
        x3d::core::rangeDetail("order", value, "must be at most 5")});
}

void X3DDamperNode::checkRangesTau(const SFTime &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "tau",
        x3d::core::rangeDetail("tau", value, "must be at least 0")});
}

} // namespace x3d::nodes
