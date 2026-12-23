#include "x3d/nodes/DynamicsCompressor.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

DynamicsCompressor::DynamicsCompressor() noexcept
    : _attack{getDefaultAttack()}, _children{}, _knee{getDefaultKnee()},
      _ratio{getDefaultRatio()}, _reduction{}, _release{getDefaultRelease()},
      _threshold{getDefaultThreshold()} {}

DynamicsCompressor::~DynamicsCompressor() { releaseNodeRefs(_children); }

std::string DynamicsCompressor::getContainerFieldType() {
  return "containerFieldChoicesAudioGraph";
}

SFTime DynamicsCompressor::getDefaultAttack() { return 0.003; }

void DynamicsCompressor::validateAttack(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("attack must be at least 0");
}

void DynamicsCompressor::setAttack(const SFTime &value) {
  validateAttack(value);
  setAttackUnchecked(value);
}

void DynamicsCompressor::setAttackUnchecked(const SFTime &value) {
  _attack = value;
}

void DynamicsCompressor::setAttack(SFTime &&value) {
  validateAttack(value);
  _attack = std::move(value);
}

const std::vector<std::string> &
DynamicsCompressor::acceptableChildrenNodeTypes() {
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

void DynamicsCompressor::setChildren(const MFNode &value) { _children = value; }

void DynamicsCompressor::setChildren(MFNode &&value) {
  _children = std::move(value);
}

SFFloat DynamicsCompressor::getDefaultKnee() { return 30; }

void DynamicsCompressor::validateKnee(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("knee must be at least 0");
}

void DynamicsCompressor::setKnee(const SFFloat &value) {
  validateKnee(value);
  setKneeUnchecked(value);
}

void DynamicsCompressor::setKneeUnchecked(const SFFloat &value) {
  _knee = value;
}

SFFloat DynamicsCompressor::getDefaultRatio() { return 12; }

void DynamicsCompressor::validateRatio(const SFFloat &value) {
  if (value < 1.0f)
    throw std::out_of_range("ratio must be at least 1");
  if (value > 20.0f)
    throw std::out_of_range("ratio must be at most 20");
}

void DynamicsCompressor::setRatio(const SFFloat &value) {
  validateRatio(value);
  setRatioUnchecked(value);
}

void DynamicsCompressor::setRatioUnchecked(const SFFloat &value) {
  _ratio = value;
}

SFTime DynamicsCompressor::getDefaultRelease() { return 0.25; }

void DynamicsCompressor::validateRelease(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("release must be at least 0");
}

void DynamicsCompressor::setRelease(const SFTime &value) {
  validateRelease(value);
  setReleaseUnchecked(value);
}

void DynamicsCompressor::setReleaseUnchecked(const SFTime &value) {
  _release = value;
}

void DynamicsCompressor::setRelease(SFTime &&value) {
  validateRelease(value);
  _release = std::move(value);
}

SFFloat DynamicsCompressor::getDefaultThreshold() { return -24; }

void DynamicsCompressor::validateThreshold(const SFFloat &value) {
  if (value < -100.0f)
    throw std::out_of_range("threshold must be at least -100");
  if (value > 0.0f)
    throw std::out_of_range("threshold must be at most 0");
}

void DynamicsCompressor::setThreshold(const SFFloat &value) {
  validateThreshold(value);
  setThresholdUnchecked(value);
}

void DynamicsCompressor::setThresholdUnchecked(const SFFloat &value) {
  _threshold = value;
}

std::string DynamicsCompressor::nodeTypeName() const {
  return "DynamicsCompressor";
}

std::string DynamicsCompressor::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion DynamicsCompressor::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &DynamicsCompressor::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "attack", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n).getAttack());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).setAttackUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).getAttack(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "channelCount", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DSoundProcessingNode::getChannelCount());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n)
              .X3DSoundProcessingNode::emitChannelCount(
                  std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DSoundProcessingNode::getChannelCount(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "channelCountMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DSoundProcessingNode::getChannelCountMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n)
              .X3DSoundProcessingNode::setChannelCountMode(
                  std::any_cast<ChannelCountModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const DynamicsCompressor>(n)
                               .X3DSoundProcessingNode::getChannelCountMode());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelCountModeChoices ev;
          if (from_string(s, ev))
            nodeCast<DynamicsCompressor>(n)
                .X3DSoundProcessingNode::setChannelCountMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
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
              nodeCast<const DynamicsCompressor>(n)
                  .X3DSoundProcessingNode::getChannelInterpretation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n)
              .X3DSoundProcessingNode::setChannelInterpretation(
                  std::any_cast<ChannelInterpretationChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const DynamicsCompressor>(n)
                  .X3DSoundProcessingNode::getChannelInterpretation());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelInterpretationChoices ev;
          if (from_string(s, ev))
            nodeCast<DynamicsCompressor>(n)
                .X3DSoundProcessingNode::setChannelInterpretation(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DSoundProcessingNode::getChannelInterpretation(),
                  &typeid(ChannelInterpretationChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(
            EnumTokens<ChannelInterpretationChoices>::values)});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DTimeDependentNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DTimeDependentNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DTimeDependentNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "elapsedTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DTimeDependentNode::getElapsedTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DTimeDependentNode::emitElapsedTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DTimeDependentNode::getElapsedTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DSoundProcessingNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DSoundProcessingNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DSoundProcessingNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "gain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DSoundProcessingNode::getGain());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DSoundProcessingNode::setGain(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DSoundProcessingNode::getGain(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DynamicsCompressor>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DTimeDependentNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DTimeDependentNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DTimeDependentNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isPaused", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DTimeDependentNode::getIsPaused());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DTimeDependentNode::emitIsPaused(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DTimeDependentNode::getIsPaused(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "knee", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n).getKnee());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).setKneeUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).getKnee(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DynamicsCompressor>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "pauseTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DTimeDependentNode::getPauseTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DTimeDependentNode::setPauseTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DTimeDependentNode::getPauseTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "ratio", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n).getRatio());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).setRatioUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).getRatio(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "reduction", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n).getReduction());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).emitReduction(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).getReduction(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "release", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n).getRelease());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).setReleaseUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).getRelease(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "resumeTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DTimeDependentNode::getResumeTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DTimeDependentNode::setResumeTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DTimeDependentNode::getResumeTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "startTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DTimeDependentNode::getStartTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DTimeDependentNode::setStartTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DTimeDependentNode::getStartTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "stopTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n)
                              .X3DTimeDependentNode::getStopTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DTimeDependentNode::setStopTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n)
                       .X3DTimeDependentNode::getStopTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(
        FieldInfo{"tailTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const DynamicsCompressor>(n)
                                        .X3DSoundProcessingNode::getTailTime());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<DynamicsCompressor>(n)
                        .X3DSoundProcessingNode::setTailTimeUnchecked(
                            std::any_cast<SFTime>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const DynamicsCompressor>(n)
                                 .X3DSoundProcessingNode::getTailTime(),
                            &typeid(SFTime)};
                  },

                  X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "threshold", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DynamicsCompressor>(n).getThreshold());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).setThresholdUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).getThreshold(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DynamicsCompressor>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DynamicsCompressor>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DynamicsCompressor>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DynamicsCompressor>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DynamicsCompressor>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DynamicsCompressor>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DynamicsCompressor>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void DynamicsCompressor::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void DynamicsCompressor::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesAttack(getAttack(), nodeTypeName(), getDEF(), out);

  checkRangesKnee(getKnee(), nodeTypeName(), getDEF(), out);

  checkRangesRatio(getRatio(), nodeTypeName(), getDEF(), out);

  checkRangesRelease(getRelease(), nodeTypeName(), getDEF(), out);

  X3DSoundProcessingNode::checkRangesTailTime(
      X3DSoundProcessingNode::getTailTime(), nodeTypeName(), getDEF(), out);

  checkRangesThreshold(getThreshold(), nodeTypeName(), getDEF(), out);
}

void DynamicsCompressor::checkRangesAttack(const SFTime &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "attack",
        x3d::core::rangeDetail("attack", value, "must be at least 0")});
}

void DynamicsCompressor::checkRangesKnee(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "knee",
        x3d::core::rangeDetail("knee", value, "must be at least 0")});
}

void DynamicsCompressor::checkRangesRatio(const SFFloat &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out) {
  if (value < 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "ratio",
        x3d::core::rangeDetail("ratio", value, "must be at least 1")});
  if (value > 20.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "ratio",
        x3d::core::rangeDetail("ratio", value, "must be at most 20")});
}

void DynamicsCompressor::checkRangesRelease(const SFTime &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "release",
        x3d::core::rangeDetail("release", value, "must be at least 0")});
}

void DynamicsCompressor::checkRangesThreshold(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < -100.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "threshold",
        x3d::core::rangeDetail("threshold", value, "must be at least -100")});
  if (value > 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "threshold",
        x3d::core::rangeDetail("threshold", value, "must be at most 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createDynamicsCompressor() {
  return std::make_shared<DynamicsCompressor>();
}

static void cloneFields(const DynamicsCompressor &src, DynamicsCompressor &dst,
                        Remap &remap) {
  dst.setAttackUnchecked(src.getAttack());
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
  dst.setKneeUnchecked(src.getKnee());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DTimeDependentNode::setPauseTime(
      src.X3DTimeDependentNode::getPauseTime());
  dst.setRatioUnchecked(src.getRatio());
  dst.emitReduction(src.getReduction());
  dst.setReleaseUnchecked(src.getRelease());
  dst.X3DTimeDependentNode::setResumeTime(
      src.X3DTimeDependentNode::getResumeTime());
  dst.X3DTimeDependentNode::setStartTime(
      src.X3DTimeDependentNode::getStartTime());
  dst.X3DTimeDependentNode::setStopTime(
      src.X3DTimeDependentNode::getStopTime());
  dst.X3DSoundProcessingNode::setTailTimeUnchecked(
      src.X3DSoundProcessingNode::getTailTime());
  dst.setThresholdUnchecked(src.getThreshold());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneDynamicsCompressor(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(DynamicsCompressor))
    return nullptr;
  auto dst = std::make_shared<DynamicsCompressor>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const DynamicsCompressor>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
