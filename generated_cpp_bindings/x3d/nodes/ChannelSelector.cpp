#include "x3d/nodes/ChannelSelector.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ChannelSelector::ChannelSelector() noexcept
    : _channelSelection{getDefaultChannelSelection()}, _children{} {}

ChannelSelector::~ChannelSelector() { releaseNodeRefs(_children); }

std::string ChannelSelector::getContainerFieldType() {
  return "containerFieldChoicesAudioGraph";
}

SFInt32 ChannelSelector::getDefaultChannelSelection() { return 0; }

void ChannelSelector::validateChannelSelection(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("channelSelection must be at least 0");
}

void ChannelSelector::setChannelSelection(const SFInt32 &value) {
  validateChannelSelection(value);
  setChannelSelectionUnchecked(value);
}

void ChannelSelector::setChannelSelectionUnchecked(const SFInt32 &value) {
  _channelSelection = value;
}

const std::vector<std::string> &ChannelSelector::acceptableChildrenNodeTypes() {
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

void ChannelSelector::setChildren(const MFNode &value) { _children = value; }

void ChannelSelector::setChildren(MFNode &&value) {
  _children = std::move(value);
}

std::string ChannelSelector::nodeTypeName() const { return "ChannelSelector"; }

std::string ChannelSelector::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ChannelSelector::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &ChannelSelector::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "channelCount", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ChannelSelector>(n)
                              .X3DSoundChannelNode::getChannelCount());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DSoundChannelNode::emitChannelCount(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n)
                       .X3DSoundChannelNode::getChannelCount(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "channelCountMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ChannelSelector>(n)
                              .X3DSoundChannelNode::getChannelCountMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DSoundChannelNode::setChannelCountMode(
              std::any_cast<ChannelCountModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const ChannelSelector>(n)
                               .X3DSoundChannelNode::getChannelCountMode());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelCountModeChoices ev;
          if (from_string(s, ev))
            nodeCast<ChannelSelector>(n)
                .X3DSoundChannelNode::setChannelCountMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n)
                       .X3DSoundChannelNode::getChannelCountMode(),
                  &typeid(ChannelCountModeChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(
            EnumTokens<ChannelCountModeChoices>::values)});

    t.push_back(FieldInfo{
        "channelInterpretation", X3DFieldType::SFEnum, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ChannelSelector>(n)
                              .X3DSoundChannelNode::getChannelInterpretation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n)
              .X3DSoundChannelNode::setChannelInterpretation(
                  std::any_cast<ChannelInterpretationChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const ChannelSelector>(n)
                  .X3DSoundChannelNode::getChannelInterpretation());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelInterpretationChoices ev;
          if (from_string(s, ev))
            nodeCast<ChannelSelector>(n)
                .X3DSoundChannelNode::setChannelInterpretation(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n)
                       .X3DSoundChannelNode::getChannelInterpretation(),
                  &typeid(ChannelInterpretationChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(
            EnumTokens<ChannelInterpretationChoices>::values)});

    t.push_back(FieldInfo{
        "channelSelection", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ChannelSelector>(n).getChannelSelection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).setChannelSelectionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n).getChannelSelection(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ChannelSelector>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ChannelSelector>(n)
                              .X3DSoundNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DSoundNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n)
                       .X3DSoundNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ChannelSelector>(n).X3DSoundNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DSoundNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ChannelSelector>(n).X3DSoundNode::getEnabled(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(
        FieldInfo{"gain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const ChannelSelector>(n)
                                        .X3DSoundChannelNode::getGain());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<ChannelSelector>(n).X3DSoundChannelNode::setGain(
                        std::any_cast<SFFloat>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const ChannelSelector>(n)
                                 .X3DSoundChannelNode::getGain(),
                            &typeid(SFFloat)};
                  },

                  X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ChannelSelector>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ChannelSelector>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ChannelSelector>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ChannelSelector>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ChannelSelector>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ChannelSelector>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ChannelSelector>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ChannelSelector>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ChannelSelector>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ChannelSelector::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ChannelSelector::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesChannelSelection(getChannelSelection(), nodeTypeName(), getDEF(),
                              out);
}

void ChannelSelector::checkRangesChannelSelection(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "channelSelection",
                        x3d::core::rangeDetail("channelSelection", value,
                                               "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createChannelSelector() {
  return std::make_shared<ChannelSelector>();
}

static void cloneFields(const ChannelSelector &src, ChannelSelector &dst,
                        Remap &remap) {
  dst.X3DSoundChannelNode::emitChannelCount(
      src.X3DSoundChannelNode::getChannelCount());
  dst.X3DSoundChannelNode::setChannelCountMode(
      src.X3DSoundChannelNode::getChannelCountMode());
  dst.X3DSoundChannelNode::setChannelInterpretation(
      src.X3DSoundChannelNode::getChannelInterpretation());
  dst.setChannelSelectionUnchecked(src.getChannelSelection());
  dst.setChildren(remap(src.getChildren()));
  dst.X3DSoundNode::setDescription(src.X3DSoundNode::getDescription());
  dst.X3DSoundNode::setEnabled(src.X3DSoundNode::getEnabled());
  dst.X3DSoundChannelNode::setGain(src.X3DSoundChannelNode::getGain());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneChannelSelector(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ChannelSelector))
    return nullptr;
  auto dst = std::make_shared<ChannelSelector>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ChannelSelector>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
