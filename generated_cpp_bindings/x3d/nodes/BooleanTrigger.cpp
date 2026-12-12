#include "x3d/nodes/BooleanTrigger.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

BooleanTrigger::BooleanTrigger() noexcept : _triggerFalse{}, _triggerTrue{} {}

BooleanTrigger::~BooleanTrigger() = default;

std::string BooleanTrigger::getContainerFieldType() { return "xs:NMTOKEN"; }

void BooleanTrigger::onSet_triggerTime(const SFTime &value) {
  if (_onSet_triggerTimeHandler)
    _onSet_triggerTimeHandler(value);
}

void BooleanTrigger::setOnSet_triggerTimeHandler(
    std::function<void(const SFTime &)> handler) {
  _onSet_triggerTimeHandler = std::move(handler);
}

std::string BooleanTrigger::nodeTypeName() const { return "BooleanTrigger"; }

std::string BooleanTrigger::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion BooleanTrigger::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &BooleanTrigger::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BooleanTrigger>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BooleanTrigger>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BooleanTrigger>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BooleanTrigger>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BooleanTrigger>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BooleanTrigger>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{"set_triggerTime", X3DFieldType::SFTime,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<BooleanTrigger>(n).onSet_triggerTime(
                                std::any_cast<SFTime>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "triggerFalse", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BooleanTrigger>(n).getTriggerFalse());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BooleanTrigger>(n).emitTriggerFalse(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BooleanTrigger>(n).getTriggerFalse(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "triggerTrue", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BooleanTrigger>(n).getTriggerTrue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BooleanTrigger>(n).emitTriggerTrue(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BooleanTrigger>(n).getTriggerTrue(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BooleanTrigger>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BooleanTrigger>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BooleanTrigger>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BooleanTrigger>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BooleanTrigger>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BooleanTrigger>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BooleanTrigger>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BooleanTrigger>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BooleanTrigger>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BooleanTrigger>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BooleanTrigger>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BooleanTrigger>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BooleanTrigger>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BooleanTrigger>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BooleanTrigger>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void BooleanTrigger::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createBooleanTrigger() {
  return std::make_shared<BooleanTrigger>();
}

static void cloneFields(const BooleanTrigger &src, BooleanTrigger &dst,
                        Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitTriggerFalse(src.getTriggerFalse());
  dst.emitTriggerTrue(src.getTriggerTrue());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneBooleanTrigger(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(BooleanTrigger))
    return nullptr;
  auto dst = std::make_shared<BooleanTrigger>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const BooleanTrigger>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
