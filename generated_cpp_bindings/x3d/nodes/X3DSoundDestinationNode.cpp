#include "x3d/nodes/X3DSoundDestinationNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DSoundDestinationNode::X3DSoundDestinationNode() noexcept
    : _channelCount{}, _gain{getDefaultGain()}, _isActive{}, _mediaDeviceID{} {}

X3DSoundDestinationNode::~X3DSoundDestinationNode() = default;

ChannelCountModeChoices X3DSoundDestinationNode::getDefaultChannelCountMode() {
  return ChannelCountModeChoices::MAX;
}

ChannelInterpretationChoices
X3DSoundDestinationNode::getDefaultChannelInterpretation() {
  return ChannelInterpretationChoices::SPEAKERS;
}

SFFloat X3DSoundDestinationNode::getDefaultGain() { return 1; }

void X3DSoundDestinationNode::setMediaDeviceID(const SFString &value) {
  _mediaDeviceID = value;
}

void X3DSoundDestinationNode::setMediaDeviceID(SFString &&value) {
  _mediaDeviceID = std::move(value);
}

std::string X3DSoundDestinationNode::nodeTypeName() const {
  return "X3DSoundDestinationNode";
}

std::string X3DSoundDestinationNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DSoundDestinationNode::introducedIn() const {
  return X3DVersion{4, 0};
}

const FieldTable &X3DSoundDestinationNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "channelCount", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DSoundDestinationNode>(n).getChannelCount());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).emitChannelCount(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n).getChannelCount(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "channelCountMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DSoundDestinationNode>(n).getChannelCountMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).setChannelCountMode(
              std::any_cast<ChannelCountModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const X3DSoundDestinationNode>(n).getChannelCountMode());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelCountModeChoices ev;
          if (from_string(s, ev))
            nodeCast<X3DSoundDestinationNode>(n).setChannelCountMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DSoundDestinationNode>(n).getChannelCountMode(),
              &typeid(ChannelCountModeChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(
            EnumTokens<ChannelCountModeChoices>::values)});

    t.push_back(FieldInfo{
        "channelInterpretation", X3DFieldType::SFEnum, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DSoundDestinationNode>(n)
                              .getChannelInterpretation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).setChannelInterpretation(
              std::any_cast<ChannelInterpretationChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const X3DSoundDestinationNode>(n)
                               .getChannelInterpretation());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelInterpretationChoices ev;
          if (from_string(s, ev))
            nodeCast<X3DSoundDestinationNode>(n).setChannelInterpretation(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n)
                       .getChannelInterpretation(),
                  &typeid(ChannelInterpretationChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(
            EnumTokens<ChannelInterpretationChoices>::values)});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DSoundDestinationNode>(n)
                              .X3DSoundNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).X3DSoundNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n)
                       .X3DSoundNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DSoundDestinationNode>(n)
                              .X3DSoundNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).X3DSoundNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n)
                       .X3DSoundNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "gain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DSoundDestinationNode>(n).getGain());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).setGain(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n).getGain(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DSoundDestinationNode>(n).getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n).getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "mediaDeviceID", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DSoundDestinationNode>(n).getMediaDeviceID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).setMediaDeviceID(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DSoundDestinationNode>(n).getMediaDeviceID(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DSoundDestinationNode>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DSoundDestinationNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DSoundDestinationNode>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DSoundDestinationNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

} // namespace x3d::nodes
