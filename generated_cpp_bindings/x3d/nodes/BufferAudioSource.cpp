#include "x3d/nodes/BufferAudioSource.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

BufferAudioSource::BufferAudioSource() noexcept
    : _buffer{}, _bufferDuration{getDefaultBufferDuration()}, _bufferlength{},
      _bufferLength{}, _channelCount{}, _detune{getDefaultDetune()}, _length{},
      _loop{getDefaultLoop()}, _loopEnd{getDefaultLoopEnd()},
      _loopStart{getDefaultLoopStart()},
      _numberOfChannels{getDefaultNumberOfChannels()},
      _playbackRate{getDefaultPlaybackRate()},
      _sampleRate{getDefaultSampleRate()} {}

BufferAudioSource::~BufferAudioSource() = default;

std::string BufferAudioSource::getContainerFieldType() {
  return "containerFieldChoicesSoundSource";
}

void BufferAudioSource::validateBuffer(const MFFloat &value) {
  for (const auto &v : value) {

    if (v < -1.0f)
      throw std::out_of_range("buffer must be at least -1");
    if (v > 1.0f)
      throw std::out_of_range("buffer must be at most 1");
  }
}

void BufferAudioSource::setBuffer(const MFFloat &value) {
  validateBuffer(value);
  setBufferUnchecked(value);
}

void BufferAudioSource::setBufferUnchecked(const MFFloat &value) {
  _buffer = value;
}

void BufferAudioSource::setBuffer(MFFloat &&value) {
  validateBuffer(value);
  _buffer = std::move(value);
}

SFTime BufferAudioSource::getDefaultBufferDuration() { return 0; }

void BufferAudioSource::validateBufferDuration(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("bufferDuration must be at least 0");
}

void BufferAudioSource::setBufferDuration(const SFTime &value) {
  validateBufferDuration(value);
  setBufferDurationUnchecked(value);
}

void BufferAudioSource::setBufferDurationUnchecked(const SFTime &value) {
  _bufferDuration = value;
}

void BufferAudioSource::setBufferDuration(SFTime &&value) {
  validateBufferDuration(value);
  _bufferDuration = std::move(value);
}

ChannelCountModeChoices BufferAudioSource::getDefaultChannelCountMode() {
  return ChannelCountModeChoices::MAX;
}

ChannelInterpretationChoices
BufferAudioSource::getDefaultChannelInterpretation() {
  return ChannelInterpretationChoices::SPEAKERS;
}

SFFloat BufferAudioSource::getDefaultDetune() { return 0; }

SFBool BufferAudioSource::getDefaultLoop() { return false; }

SFFloat BufferAudioSource::getDefaultLoopEnd() { return 0; }

void BufferAudioSource::validateLoopEnd(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("loopEnd must be at least 0");
}

void BufferAudioSource::setLoopEnd(const SFFloat &value) {
  validateLoopEnd(value);
  setLoopEndUnchecked(value);
}

void BufferAudioSource::setLoopEndUnchecked(const SFFloat &value) {
  _loopEnd = value;
}

SFFloat BufferAudioSource::getDefaultLoopStart() { return 0; }

void BufferAudioSource::validateLoopStart(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("loopStart must be at least 0");
}

void BufferAudioSource::setLoopStart(const SFFloat &value) {
  validateLoopStart(value);
  setLoopStartUnchecked(value);
}

void BufferAudioSource::setLoopStartUnchecked(const SFFloat &value) {
  _loopStart = value;
}

SFInt32 BufferAudioSource::getDefaultNumberOfChannels() { return 0; }

void BufferAudioSource::validateNumberOfChannels(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("numberOfChannels must be at least 0");
}

void BufferAudioSource::setNumberOfChannels(const SFInt32 &value) {
  validateNumberOfChannels(value);
  setNumberOfChannelsUnchecked(value);
}

void BufferAudioSource::setNumberOfChannelsUnchecked(const SFInt32 &value) {
  _numberOfChannels = value;
}

SFFloat BufferAudioSource::getDefaultPlaybackRate() { return 1; }

SFFloat BufferAudioSource::getDefaultSampleRate() { return 0; }

void BufferAudioSource::validateSampleRate(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("sampleRate must be at least 0");
}

void BufferAudioSource::setSampleRate(const SFFloat &value) {
  validateSampleRate(value);
  setSampleRateUnchecked(value);
}

void BufferAudioSource::setSampleRateUnchecked(const SFFloat &value) {
  _sampleRate = value;
}

std::string BufferAudioSource::nodeTypeName() const {
  return "BufferAudioSource";
}

std::string BufferAudioSource::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion BufferAudioSource::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &BufferAudioSource::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoRefresh", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DUrlObject::getAutoRefresh());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DUrlObject::setAutoRefreshUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DUrlObject::getAutoRefresh(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "autoRefreshTimeLimit", X3DFieldType::SFTime, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DUrlObject::getAutoRefreshTimeLimit());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n)
              .X3DUrlObject::setAutoRefreshTimeLimitUnchecked(
                  std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DUrlObject::getAutoRefreshTimeLimit(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "buffer", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n).getBuffer());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setBufferUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getBuffer(),
                  &typeid(MFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bufferDuration", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).getBufferDuration());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setBufferDurationUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getBufferDuration(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bufferlength", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).getBufferlength());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).emitBufferlength(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getBufferlength(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bufferLength", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).getBufferLength());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).emitBufferLength(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getBufferLength(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "channelCount", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).getChannelCount());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).emitChannelCount(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getChannelCount(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "channelCountMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).getChannelCountMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setChannelCountMode(
              std::any_cast<ChannelCountModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const BufferAudioSource>(n).getChannelCountMode());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelCountModeChoices ev;
          if (from_string(s, ev))
            nodeCast<BufferAudioSource>(n).setChannelCountMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getChannelCountMode(),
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
              nodeCast<const BufferAudioSource>(n).getChannelInterpretation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setChannelInterpretation(
              std::any_cast<ChannelInterpretationChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const BufferAudioSource>(n).getChannelInterpretation());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelInterpretationChoices ev;
          if (from_string(s, ev))
            nodeCast<BufferAudioSource>(n).setChannelInterpretation(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const BufferAudioSource>(n).getChannelInterpretation(),
              &typeid(ChannelInterpretationChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(
            EnumTokens<ChannelInterpretationChoices>::values)});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DUrlObject::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DUrlObject::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DUrlObject::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "detune", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n).getDetune());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setDetune(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getDetune(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "elapsedTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DTimeDependentNode::getElapsedTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DTimeDependentNode::emitElapsedTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DTimeDependentNode::getElapsedTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DSoundSourceNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DSoundSourceNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DSoundSourceNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(
        FieldInfo{"gain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const BufferAudioSource>(n)
                                        .X3DSoundSourceNode::getGain());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<BufferAudioSource>(n).X3DSoundSourceNode::setGain(
                        std::any_cast<SFFloat>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const BufferAudioSource>(n)
                                 .X3DSoundSourceNode::getGain(),
                            &typeid(SFFloat)};
                  },

                  X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DTimeDependentNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DTimeDependentNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DTimeDependentNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isPaused", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DTimeDependentNode::getIsPaused());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DTimeDependentNode::emitIsPaused(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DTimeDependentNode::getIsPaused(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "length", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n).getLength());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).emitLength(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getLength(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "load", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).X3DUrlObject::getLoad());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DUrlObject::setLoad(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).X3DUrlObject::getLoad(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "loop", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n).getLoop());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setLoop(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getLoop(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "loopEnd", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n).getLoopEnd());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setLoopEndUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getLoopEnd(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "loopStart", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n).getLoopStart());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setLoopStartUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getLoopStart(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "numberOfChannels", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).getNumberOfChannels());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setNumberOfChannelsUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getNumberOfChannels(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "pauseTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DTimeDependentNode::getPauseTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DTimeDependentNode::setPauseTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DTimeDependentNode::getPauseTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "playbackRate", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).getPlaybackRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setPlaybackRate(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getPlaybackRate(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "resumeTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DTimeDependentNode::getResumeTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DTimeDependentNode::setResumeTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DTimeDependentNode::getResumeTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "sampleRate", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n).getSampleRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).setSampleRateUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).getSampleRate(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "startTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DTimeDependentNode::getStartTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DTimeDependentNode::setStartTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DTimeDependentNode::getStartTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "stopTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BufferAudioSource>(n)
                              .X3DTimeDependentNode::getStopTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DTimeDependentNode::setStopTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n)
                       .X3DTimeDependentNode::getStopTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "url", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).X3DUrlObject::getUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DUrlObject::setUrl(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).X3DUrlObject::getUrl(),
                  &typeid(MFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BufferAudioSource>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BufferAudioSource>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BufferAudioSource>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void BufferAudioSource::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void BufferAudioSource::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  X3DUrlObject::checkRangesAutoRefresh(X3DUrlObject::getAutoRefresh(),
                                       nodeTypeName(), getDEF(), out);

  X3DUrlObject::checkRangesAutoRefreshTimeLimit(
      X3DUrlObject::getAutoRefreshTimeLimit(), nodeTypeName(), getDEF(), out);

  checkRangesBuffer(getBuffer(), nodeTypeName(), getDEF(), out);

  checkRangesBufferDuration(getBufferDuration(), nodeTypeName(), getDEF(), out);

  checkRangesLoopEnd(getLoopEnd(), nodeTypeName(), getDEF(), out);

  checkRangesLoopStart(getLoopStart(), nodeTypeName(), getDEF(), out);

  checkRangesNumberOfChannels(getNumberOfChannels(), nodeTypeName(), getDEF(),
                              out);

  checkRangesSampleRate(getSampleRate(), nodeTypeName(), getDEF(), out);
}

void BufferAudioSource::checkRangesBuffer(const MFFloat &value,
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

void BufferAudioSource::checkRangesBufferDuration(
    const SFTime &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "bufferDuration",
        x3d::core::rangeDetail("bufferDuration", value, "must be at least 0")});
}

void BufferAudioSource::checkRangesLoopEnd(const SFFloat &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "loopEnd",
        x3d::core::rangeDetail("loopEnd", value, "must be at least 0")});
}

void BufferAudioSource::checkRangesLoopStart(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "loopStart",
        x3d::core::rangeDetail("loopStart", value, "must be at least 0")});
}

void BufferAudioSource::checkRangesNumberOfChannels(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "numberOfChannels",
                        x3d::core::rangeDetail("numberOfChannels", value,
                                               "must be at least 0")});
}

void BufferAudioSource::checkRangesSampleRate(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "sampleRate",
        x3d::core::rangeDetail("sampleRate", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createBufferAudioSource() {
  return std::make_shared<BufferAudioSource>();
}

static void cloneFields(const BufferAudioSource &src, BufferAudioSource &dst,
                        Remap &remap) {
  dst.X3DUrlObject::setAutoRefreshUnchecked(src.X3DUrlObject::getAutoRefresh());
  dst.X3DUrlObject::setAutoRefreshTimeLimitUnchecked(
      src.X3DUrlObject::getAutoRefreshTimeLimit());
  dst.shareBuffer(src);
  dst.setBufferDurationUnchecked(src.getBufferDuration());
  dst.emitBufferlength(src.getBufferlength());
  dst.emitBufferLength(src.getBufferLength());
  dst.emitChannelCount(src.getChannelCount());
  dst.setChannelCountMode(src.getChannelCountMode());
  dst.setChannelInterpretation(src.getChannelInterpretation());
  dst.X3DUrlObject::setDescription(src.X3DUrlObject::getDescription());
  dst.setDetune(src.getDetune());
  dst.X3DTimeDependentNode::emitElapsedTime(
      src.X3DTimeDependentNode::getElapsedTime());
  dst.X3DSoundSourceNode::setEnabled(src.X3DSoundSourceNode::getEnabled());
  dst.X3DSoundSourceNode::setGain(src.X3DSoundSourceNode::getGain());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DTimeDependentNode::emitIsActive(
      src.X3DTimeDependentNode::getIsActive());
  dst.X3DTimeDependentNode::emitIsPaused(
      src.X3DTimeDependentNode::getIsPaused());
  dst.emitLength(src.getLength());
  dst.X3DUrlObject::setLoad(src.X3DUrlObject::getLoad());
  dst.setLoop(src.getLoop());
  dst.setLoopEndUnchecked(src.getLoopEnd());
  dst.setLoopStartUnchecked(src.getLoopStart());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setNumberOfChannelsUnchecked(src.getNumberOfChannels());
  dst.X3DTimeDependentNode::setPauseTime(
      src.X3DTimeDependentNode::getPauseTime());
  dst.setPlaybackRate(src.getPlaybackRate());
  dst.X3DTimeDependentNode::setResumeTime(
      src.X3DTimeDependentNode::getResumeTime());
  dst.setSampleRateUnchecked(src.getSampleRate());
  dst.X3DTimeDependentNode::setStartTime(
      src.X3DTimeDependentNode::getStartTime());
  dst.X3DTimeDependentNode::setStopTime(
      src.X3DTimeDependentNode::getStopTime());
  dst.X3DUrlObject::shareUrl(src);
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneBufferAudioSource(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(BufferAudioSource))
    return nullptr;
  auto dst = std::make_shared<BufferAudioSource>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const BufferAudioSource>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
