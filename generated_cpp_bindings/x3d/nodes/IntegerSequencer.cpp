#include "x3d/nodes/IntegerSequencer.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

IntegerSequencer::IntegerSequencer() noexcept : _keyValue{}, _value_changed{} {}

IntegerSequencer::~IntegerSequencer() = default;

std::string IntegerSequencer::getContainerFieldType() { return "xs:NMTOKEN"; }

void IntegerSequencer::setKeyValue(const MFInt32 &value) { _keyValue = value; }

void IntegerSequencer::setKeyValue(MFInt32 &&value) {
  _keyValue = std::move(value);
}

std::string IntegerSequencer::nodeTypeName() const {
  return "IntegerSequencer";
}

std::string IntegerSequencer::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion IntegerSequencer::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &IntegerSequencer::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IntegerSequencer>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IntegerSequencer>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "key", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IntegerSequencer>(n).X3DSequencerNode::getKey());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).X3DSequencerNode::setKey(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const IntegerSequencer>(n).X3DSequencerNode::getKey(),
              &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "keyValue", X3DFieldType::MFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IntegerSequencer>(n).getKeyValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).setKeyValue(std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IntegerSequencer>(n).getKeyValue(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IntegerSequencer>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IntegerSequencer>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"next", X3DFieldType::SFBool, AccessType::InputOnly, "",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<IntegerSequencer>(n).X3DSequencerNode::onNext(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"previous", X3DFieldType::SFBool, AccessType::InputOnly, "",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<IntegerSequencer>(n).X3DSequencerNode::onPrevious(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_fraction", X3DFieldType::SFFloat, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).X3DSequencerNode::onSet_fraction(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "value_changed", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IntegerSequencer>(n).getValue_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).emitValue_changed(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IntegerSequencer>(n).getValue_changed(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IntegerSequencer>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IntegerSequencer>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IntegerSequencer>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IntegerSequencer>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IntegerSequencer>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IntegerSequencer>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IntegerSequencer>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IntegerSequencer>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IntegerSequencer>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IntegerSequencer>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IntegerSequencer>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void IntegerSequencer::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createIntegerSequencer() {
  return std::make_shared<IntegerSequencer>();
}

static void cloneFields(const IntegerSequencer &src, IntegerSequencer &dst,
                        Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSequencerNode::setKey(src.X3DSequencerNode::getKey());
  dst.setKeyValue(src.getKeyValue());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitValue_changed(src.getValue_changed());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneIntegerSequencer(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(IntegerSequencer))
    return nullptr;
  auto dst = std::make_shared<IntegerSequencer>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const IntegerSequencer>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
