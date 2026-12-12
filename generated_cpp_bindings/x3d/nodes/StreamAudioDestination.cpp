#include "x3d/nodes/StreamAudioDestination.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

StreamAudioDestination::StreamAudioDestination() noexcept
    : _children{}, _streamIdentifier{} {}

StreamAudioDestination::~StreamAudioDestination() {
  releaseNodeRefs(_children);
}

std::string StreamAudioDestination::getContainerFieldType() {
  return "containerFieldChoicesAudioGraph";
}

const std::vector<std::string> &
StreamAudioDestination::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"Analyser",
                                                 "AudioClip",
                                                 "AudioDestination",
                                                 "BiquadFilter",
                                                 "BufferAudioSource",
                                                 "ChannelMerger",
                                                 "ChannelSelector",
                                                 "ChannelSplitter",
                                                 "Convolver",
                                                 "Delay",
                                                 "DynamicsCompressor",
                                                 "Gain",
                                                 "ListenerPointSource",
                                                 "MicrophoneSource",
                                                 "MovieTexture",
                                                 "OscillatorSource",
                                                 "Sound",
                                                 "SpatialSound",
                                                 "StreamAudioDestination",
                                                 "StreamAudioSource",
                                                 "WaveShaper"};
  return types;
}

void StreamAudioDestination::setChildren(const MFNode &value) {
  _children = value;
}

void StreamAudioDestination::setChildren(MFNode &&value) {
  _children = std::move(value);
}

void StreamAudioDestination::setStreamIdentifier(const MFString &value) {
  _streamIdentifier = value;
}

void StreamAudioDestination::setStreamIdentifier(MFString &&value) {
  _streamIdentifier = std::move(value);
}

std::string StreamAudioDestination::nodeTypeName() const {
  return "StreamAudioDestination";
}

std::string StreamAudioDestination::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion StreamAudioDestination::introducedIn() const {
  return X3DVersion{4, 0};
}

const FieldTable &StreamAudioDestination::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "channelCount", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StreamAudioDestination>(n)
                              .X3DSoundDestinationNode::getChannelCount());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n)
              .X3DSoundDestinationNode::emitChannelCount(
                  std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n)
                       .X3DSoundDestinationNode::getChannelCount(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "channelCountMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StreamAudioDestination>(n)
                              .X3DSoundDestinationNode::getChannelCountMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n)
              .X3DSoundDestinationNode::setChannelCountMode(
                  std::any_cast<ChannelCountModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const StreamAudioDestination>(n)
                               .X3DSoundDestinationNode::getChannelCountMode());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelCountModeChoices ev;
          if (from_string(s, ev))
            nodeCast<StreamAudioDestination>(n)
                .X3DSoundDestinationNode::setChannelCountMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n)
                       .X3DSoundDestinationNode::getChannelCountMode(),
                  &typeid(ChannelCountModeChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(
            EnumTokens<ChannelCountModeChoices>::values)});

    t.push_back(FieldInfo{
        "channelInterpretation", X3DFieldType::SFEnum, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StreamAudioDestination>(n)
                  .X3DSoundDestinationNode::getChannelInterpretation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n)
              .X3DSoundDestinationNode::setChannelInterpretation(
                  std::any_cast<ChannelInterpretationChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const StreamAudioDestination>(n)
                  .X3DSoundDestinationNode::getChannelInterpretation());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelInterpretationChoices ev;
          if (from_string(s, ev))
            nodeCast<StreamAudioDestination>(n)
                .X3DSoundDestinationNode::setChannelInterpretation(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n)
                       .X3DSoundDestinationNode::getChannelInterpretation(),
                  &typeid(ChannelInterpretationChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(
            EnumTokens<ChannelInterpretationChoices>::values)});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StreamAudioDestination>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).setChildren(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StreamAudioDestination>(n)
                              .X3DSoundNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).X3DSoundNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n)
                       .X3DSoundNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StreamAudioDestination>(n)
                              .X3DSoundNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).X3DSoundNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n)
                       .X3DSoundNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "gain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StreamAudioDestination>(n)
                              .X3DSoundDestinationNode::getGain());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).X3DSoundDestinationNode::setGain(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n)
                       .X3DSoundDestinationNode::getGain(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StreamAudioDestination>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StreamAudioDestination>(n)
                              .X3DSoundDestinationNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n)
              .X3DSoundDestinationNode::emitIsActive(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n)
                       .X3DSoundDestinationNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "mediaDeviceID", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StreamAudioDestination>(n)
                              .X3DSoundDestinationNode::getMediaDeviceID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n)
              .X3DSoundDestinationNode::setMediaDeviceID(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n)
                       .X3DSoundDestinationNode::getMediaDeviceID(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StreamAudioDestination>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const StreamAudioDestination>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "streamIdentifier", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StreamAudioDestination>(n).getStreamIdentifier());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).setStreamIdentifier(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const StreamAudioDestination>(n).getStreamIdentifier(),
              &typeid(MFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StreamAudioDestination>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StreamAudioDestination>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StreamAudioDestination>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const StreamAudioDestination>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StreamAudioDestination>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StreamAudioDestination>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StreamAudioDestination>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StreamAudioDestination>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const StreamAudioDestination>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void StreamAudioDestination::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createStreamAudioDestination() {
  return std::make_shared<StreamAudioDestination>();
}

static void cloneFields(const StreamAudioDestination &src,
                        StreamAudioDestination &dst, Remap &remap) {
  dst.X3DSoundDestinationNode::emitChannelCount(
      src.X3DSoundDestinationNode::getChannelCount());
  dst.X3DSoundDestinationNode::setChannelCountMode(
      src.X3DSoundDestinationNode::getChannelCountMode());
  dst.X3DSoundDestinationNode::setChannelInterpretation(
      src.X3DSoundDestinationNode::getChannelInterpretation());
  dst.setChildren(remap(src.getChildren()));
  dst.X3DSoundNode::setDescription(src.X3DSoundNode::getDescription());
  dst.X3DSoundNode::setEnabled(src.X3DSoundNode::getEnabled());
  dst.X3DSoundDestinationNode::setGain(src.X3DSoundDestinationNode::getGain());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSoundDestinationNode::emitIsActive(
      src.X3DSoundDestinationNode::getIsActive());
  dst.X3DSoundDestinationNode::setMediaDeviceID(
      src.X3DSoundDestinationNode::getMediaDeviceID());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setStreamIdentifier(src.getStreamIdentifier());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneStreamAudioDestination(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(StreamAudioDestination))
    return nullptr;
  auto dst = std::make_shared<StreamAudioDestination>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const StreamAudioDestination>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
