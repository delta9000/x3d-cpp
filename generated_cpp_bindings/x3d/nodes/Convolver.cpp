#include "x3d/nodes/Convolver.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Convolver::Convolver() noexcept
    : _buffer{}, _children{}, _normalize{getDefaultNormalize()} {}

Convolver::~Convolver() { releaseNodeRefs(_children); }

std::string Convolver::getContainerFieldType() {
  return "containerFieldChoicesAudioGraph";
}

void Convolver::recordBufferWrite() noexcept {
  ++_bufferRevision;
  _bufferNormalization = _normalize;
}

void Convolver::commitBuffer() noexcept {
  if (_bufferCommitted)
    return;
  _bufferNormalization = _normalize;
  _bufferCommitted = true;
}

void Convolver::shareBuffer(const Convolver &source) {
  _buffer = source._buffer;
  recordBufferWrite();
}

void Convolver::validateBuffer(const MFFloat &value) {
  for (const auto &v : value) {

    if (v < -1.0f)
      throw std::out_of_range("buffer must be at least -1");
    if (v > 1.0f)
      throw std::out_of_range("buffer must be at most 1");
  }
}

void Convolver::setBuffer(const MFFloat &value) {
  validateBuffer(value);
  setBufferUnchecked(value);
}

void Convolver::setBufferUnchecked(const MFFloat &value) {
  _buffer = value;
  recordBufferWrite();
}

void Convolver::setBuffer(MFFloat &&value) {
  validateBuffer(value);
  _buffer = std::move(value);
  recordBufferWrite();
}

const std::vector<std::string> &Convolver::acceptableChildrenNodeTypes() {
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

void Convolver::setChildren(const MFNode &value) { _children = value; }

void Convolver::setChildren(MFNode &&value) { _children = std::move(value); }

SFBool Convolver::getDefaultNormalize() { return false; }

std::string Convolver::nodeTypeName() const { return "Convolver"; }

std::string Convolver::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Convolver::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &Convolver::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "buffer", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n).getBuffer());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).setBufferUnchecked(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n).getBuffer(), &typeid(MFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "channelCount", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n)
                              .X3DSoundProcessingNode::getChannelCount());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DSoundProcessingNode::emitChannelCount(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n)
                       .X3DSoundProcessingNode::getChannelCount(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "channelCountMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n)
                              .X3DSoundProcessingNode::getChannelCountMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DSoundProcessingNode::setChannelCountMode(
              std::any_cast<ChannelCountModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const Convolver>(n)
                               .X3DSoundProcessingNode::getChannelCountMode());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelCountModeChoices ev;
          if (from_string(s, ev))
            nodeCast<Convolver>(n).X3DSoundProcessingNode::setChannelCountMode(
                ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n)
                       .X3DSoundProcessingNode::getChannelCountMode(),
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
              nodeCast<const Convolver>(n)
                  .X3DSoundProcessingNode::getChannelInterpretation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n)
              .X3DSoundProcessingNode::setChannelInterpretation(
                  std::any_cast<ChannelInterpretationChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const Convolver>(n)
                  .X3DSoundProcessingNode::getChannelInterpretation());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelInterpretationChoices ev;
          if (from_string(s, ev))
            nodeCast<Convolver>(n)
                .X3DSoundProcessingNode::setChannelInterpretation(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n)
                       .X3DSoundProcessingNode::getChannelInterpretation(),
                  &typeid(ChannelInterpretationChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(
            EnumTokens<ChannelInterpretationChoices>::values)});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n).getChildren(), &typeid(MFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n)
                              .X3DTimeDependentNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DTimeDependentNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n)
                       .X3DTimeDependentNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "elapsedTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n)
                              .X3DTimeDependentNode::getElapsedTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DTimeDependentNode::emitElapsedTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n)
                       .X3DTimeDependentNode::getElapsedTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(
        FieldInfo{"enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const Convolver>(n)
                                        .X3DSoundProcessingNode::getEnabled());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<Convolver>(n).X3DSoundProcessingNode::setEnabled(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const Convolver>(n)
                                 .X3DSoundProcessingNode::getEnabled(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "gain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Convolver>(n).X3DSoundProcessingNode::getGain());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DSoundProcessingNode::setGain(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Convolver>(n).X3DSoundProcessingNode::getGain(),
              &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Convolver>(n).X3DTimeDependentNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DTimeDependentNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Convolver>(n).X3DTimeDependentNode::getIsActive(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isPaused", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Convolver>(n).X3DTimeDependentNode::getIsPaused());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DTimeDependentNode::emitIsPaused(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Convolver>(n).X3DTimeDependentNode::getIsPaused(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalize", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n).getNormalize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).setNormalize(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n).getNormalize(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "pauseTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n)
                              .X3DTimeDependentNode::getPauseTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DTimeDependentNode::setPauseTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n)
                       .X3DTimeDependentNode::getPauseTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "resumeTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n)
                              .X3DTimeDependentNode::getResumeTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DTimeDependentNode::setResumeTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n)
                       .X3DTimeDependentNode::getResumeTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "startTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n)
                              .X3DTimeDependentNode::getStartTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DTimeDependentNode::setStartTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n)
                       .X3DTimeDependentNode::getStartTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "stopTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Convolver>(n).X3DTimeDependentNode::getStopTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DTimeDependentNode::setStopTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Convolver>(n).X3DTimeDependentNode::getStopTime(),
              &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "tailTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n)
                              .X3DSoundProcessingNode::getTailTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DSoundProcessingNode::setTailTimeUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n)
                       .X3DSoundProcessingNode::getTailTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Convolver>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Convolver>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Convolver>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Convolver::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Convolver::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesBuffer(getBuffer(), nodeTypeName(), getDEF(), out);

  X3DSoundProcessingNode::checkRangesTailTime(
      X3DSoundProcessingNode::getTailTime(), nodeTypeName(), getDEF(), out);
}

void Convolver::checkRangesBuffer(const MFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < -1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "buffer",
          x3d::core::rangeDetail("buffer", v, "must be at least -1")});
    if (v > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "buffer",
          x3d::core::rangeDetail("buffer", v, "must be at most 1")});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createConvolver() {
  return std::make_shared<Convolver>();
}

static void cloneFields(const Convolver &src, Convolver &dst, Remap &remap) {
  dst.shareBuffer(src);
  dst.X3DSoundProcessingNode::emitChannelCount(
      src.X3DSoundProcessingNode::getChannelCount());
  dst.X3DSoundProcessingNode::setChannelCountMode(
      src.X3DSoundProcessingNode::getChannelCountMode());
  dst.X3DSoundProcessingNode::setChannelInterpretation(
      src.X3DSoundProcessingNode::getChannelInterpretation());
  dst.setChildren(remap(src.getChildren()));
  dst.X3DTimeDependentNode::setDescription(
      src.X3DTimeDependentNode::getDescription());
  dst.X3DTimeDependentNode::emitElapsedTime(
      src.X3DTimeDependentNode::getElapsedTime());
  dst.X3DSoundProcessingNode::setEnabled(
      src.X3DSoundProcessingNode::getEnabled());
  dst.X3DSoundProcessingNode::setGain(src.X3DSoundProcessingNode::getGain());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DTimeDependentNode::emitIsActive(
      src.X3DTimeDependentNode::getIsActive());
  dst.X3DTimeDependentNode::emitIsPaused(
      src.X3DTimeDependentNode::getIsPaused());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setNormalize(src.getNormalize());
  dst.X3DTimeDependentNode::setPauseTime(
      src.X3DTimeDependentNode::getPauseTime());
  dst.X3DTimeDependentNode::setResumeTime(
      src.X3DTimeDependentNode::getResumeTime());
  dst.X3DTimeDependentNode::setStartTime(
      src.X3DTimeDependentNode::getStartTime());
  dst.X3DTimeDependentNode::setStopTime(
      src.X3DTimeDependentNode::getStopTime());
  dst.X3DSoundProcessingNode::setTailTimeUnchecked(
      src.X3DSoundProcessingNode::getTailTime());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneConvolver(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Convolver))
    return nullptr;
  auto dst = std::make_shared<Convolver>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Convolver>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
