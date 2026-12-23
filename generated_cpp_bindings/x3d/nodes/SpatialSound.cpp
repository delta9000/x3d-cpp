#include "x3d/nodes/SpatialSound.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

SpatialSound::SpatialSound() noexcept
    : _children{}, _coneInnerAngle{getDefaultConeInnerAngle()},
      _coneOuterAngle{getDefaultConeOuterAngle()},
      _coneOuterGain{getDefaultConeOuterGain()},
      _direction{getDefaultDirection()},
      _dopplerEnabled{getDefaultDopplerEnabled()},
      _enableHRTF{getDefaultEnableHRTF()}, _gain{getDefaultGain()},
      _intensity{getDefaultIntensity()}, _location{getDefaultLocation()},
      _maxDistance{getDefaultMaxDistance()}, _priority{getDefaultPriority()},
      _referenceDistance{getDefaultReferenceDistance()},
      _rolloffFactor{getDefaultRolloffFactor()},
      _spatialize{getDefaultSpatialize()} {}

SpatialSound::~SpatialSound() { releaseNodeRefs(_children); }

std::string SpatialSound::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &SpatialSound::acceptableChildrenNodeTypes() {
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

void SpatialSound::setChildren(const MFNode &value) { _children = value; }

void SpatialSound::setChildren(MFNode &&value) { _children = std::move(value); }

SFFloat SpatialSound::getDefaultConeInnerAngle() { return 6.2832f; }

void SpatialSound::validateConeInnerAngle(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("coneInnerAngle must be at least 0");
  if (value > 6.2832f)
    throw std::out_of_range("coneInnerAngle must be at most 6.2832");
}

void SpatialSound::setConeInnerAngle(const SFFloat &value) {
  validateConeInnerAngle(value);
  setConeInnerAngleUnchecked(value);
}

void SpatialSound::setConeInnerAngleUnchecked(const SFFloat &value) {
  _coneInnerAngle = value;
}

SFFloat SpatialSound::getDefaultConeOuterAngle() { return 6.2832f; }

void SpatialSound::validateConeOuterAngle(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("coneOuterAngle must be at least 0");
  if (value > 6.2832f)
    throw std::out_of_range("coneOuterAngle must be at most 6.2832");
}

void SpatialSound::setConeOuterAngle(const SFFloat &value) {
  validateConeOuterAngle(value);
  setConeOuterAngleUnchecked(value);
}

void SpatialSound::setConeOuterAngleUnchecked(const SFFloat &value) {
  _coneOuterAngle = value;
}

SFFloat SpatialSound::getDefaultConeOuterGain() { return 0; }

SFVec3f SpatialSound::getDefaultDirection() { return SFVec3f{0, 0, 1}; }

DistanceModelChoices SpatialSound::getDefaultDistanceModel() {
  return DistanceModelChoices::INVERSE;
}

SFBool SpatialSound::getDefaultDopplerEnabled() { return false; }

SFBool SpatialSound::getDefaultEnableHRTF() { return false; }

SFFloat SpatialSound::getDefaultGain() { return 1; }

SFFloat SpatialSound::getDefaultIntensity() { return 1; }

void SpatialSound::validateIntensity(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("intensity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("intensity must be at most 1");
}

void SpatialSound::setIntensity(const SFFloat &value) {
  validateIntensity(value);
  setIntensityUnchecked(value);
}

void SpatialSound::setIntensityUnchecked(const SFFloat &value) {
  _intensity = value;
}

SFVec3f SpatialSound::getDefaultLocation() { return SFVec3f{0, 0, 0}; }

SFFloat SpatialSound::getDefaultMaxDistance() { return 10000; }

void SpatialSound::validateMaxDistance(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("maxDistance must be at least 0");
}

void SpatialSound::setMaxDistance(const SFFloat &value) {
  validateMaxDistance(value);
  setMaxDistanceUnchecked(value);
}

void SpatialSound::setMaxDistanceUnchecked(const SFFloat &value) {
  _maxDistance = value;
}

SFFloat SpatialSound::getDefaultPriority() { return 0; }

void SpatialSound::validatePriority(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("priority must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("priority must be at most 1");
}

void SpatialSound::setPriority(const SFFloat &value) {
  validatePriority(value);
  setPriorityUnchecked(value);
}

void SpatialSound::setPriorityUnchecked(const SFFloat &value) {
  _priority = value;
}

SFFloat SpatialSound::getDefaultReferenceDistance() { return 1; }

void SpatialSound::validateReferenceDistance(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("referenceDistance must be at least 0");
}

void SpatialSound::setReferenceDistance(const SFFloat &value) {
  validateReferenceDistance(value);
  setReferenceDistanceUnchecked(value);
}

void SpatialSound::setReferenceDistanceUnchecked(const SFFloat &value) {
  _referenceDistance = value;
}

SFFloat SpatialSound::getDefaultRolloffFactor() { return 1; }

void SpatialSound::validateRolloffFactor(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("rolloffFactor must be at least 0");
}

void SpatialSound::setRolloffFactor(const SFFloat &value) {
  validateRolloffFactor(value);
  setRolloffFactorUnchecked(value);
}

void SpatialSound::setRolloffFactorUnchecked(const SFFloat &value) {
  _rolloffFactor = value;
}

SFBool SpatialSound::getDefaultSpatialize() { return true; }

std::string SpatialSound::nodeTypeName() const { return "SpatialSound"; }

std::string SpatialSound::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion SpatialSound::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &SpatialSound::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "coneInnerAngle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getConeInnerAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setConeInnerAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getConeInnerAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "coneOuterAngle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getConeOuterAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setConeOuterAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getConeOuterAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "coneOuterGain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getConeOuterGain());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setConeOuterGain(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getConeOuterGain(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SpatialSound>(n).X3DSoundNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).X3DSoundNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SpatialSound>(n).X3DSoundNode::getDescription(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "direction", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getDirection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setDirection(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getDirection(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "distanceModel", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getDistanceModel());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setDistanceModel(
              std::any_cast<DistanceModelChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const SpatialSound>(n).getDistanceModel());
        },

        [](X3DNode &n, const std::string &s) {
          DistanceModelChoices ev;
          if (from_string(s, ev))
            nodeCast<SpatialSound>(n).setDistanceModel(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getDistanceModel(),
                  &typeid(DistanceModelChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(
            EnumTokens<DistanceModelChoices>::values)});

    t.push_back(FieldInfo{
        "dopplerEnabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getDopplerEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setDopplerEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getDopplerEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SpatialSound>(n).X3DSoundNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).X3DSoundNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).X3DSoundNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enableHRTF", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getEnableHRTF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setEnableHRTF(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getEnableHRTF(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "gain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getGain());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setGain(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getGain(), &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "intensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "location", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getLocation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setLocation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getLocation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "maxDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getMaxDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setMaxDistanceUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getMaxDistance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SpatialSound>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "priority", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getPriority());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setPriorityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getPriority(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "referenceDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SpatialSound>(n).getReferenceDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setReferenceDistanceUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getReferenceDistance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "rolloffFactor", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getRolloffFactor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setRolloffFactorUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getRolloffFactor(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "spatialize", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).getSpatialize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).setSpatializeUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).getSpatialize(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpatialSound>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpatialSound>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpatialSound>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void SpatialSound::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void SpatialSound::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesConeInnerAngle(getConeInnerAngle(), nodeTypeName(), getDEF(), out);

  checkRangesConeOuterAngle(getConeOuterAngle(), nodeTypeName(), getDEF(), out);

  checkRangesIntensity(getIntensity(), nodeTypeName(), getDEF(), out);

  checkRangesMaxDistance(getMaxDistance(), nodeTypeName(), getDEF(), out);

  checkRangesPriority(getPriority(), nodeTypeName(), getDEF(), out);

  checkRangesReferenceDistance(getReferenceDistance(), nodeTypeName(), getDEF(),
                               out);

  checkRangesRolloffFactor(getRolloffFactor(), nodeTypeName(), getDEF(), out);
}

void SpatialSound::checkRangesConeInnerAngle(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "coneInnerAngle",
        x3d::core::rangeDetail("coneInnerAngle", value, "must be at least 0")});
  if (value > 6.2832f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "coneInnerAngle",
                        x3d::core::rangeDetail("coneInnerAngle", value,
                                               "must be at most 6.2832")});
}

void SpatialSound::checkRangesConeOuterAngle(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "coneOuterAngle",
        x3d::core::rangeDetail("coneOuterAngle", value, "must be at least 0")});
  if (value > 6.2832f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "coneOuterAngle",
                        x3d::core::rangeDetail("coneOuterAngle", value,
                                               "must be at most 6.2832")});
}

void SpatialSound::checkRangesIntensity(const SFFloat &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "intensity",
        x3d::core::rangeDetail("intensity", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "intensity",
        x3d::core::rangeDetail("intensity", value, "must be at most 1")});
}

void SpatialSound::checkRangesMaxDistance(const SFFloat &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "maxDistance",
        x3d::core::rangeDetail("maxDistance", value, "must be at least 0")});
}

void SpatialSound::checkRangesPriority(const SFFloat &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "priority",
        x3d::core::rangeDetail("priority", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "priority",
        x3d::core::rangeDetail("priority", value, "must be at most 1")});
}

void SpatialSound::checkRangesReferenceDistance(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "referenceDistance",
                        x3d::core::rangeDetail("referenceDistance", value,
                                               "must be at least 0")});
}

void SpatialSound::checkRangesRolloffFactor(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "rolloffFactor",
        x3d::core::rangeDetail("rolloffFactor", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createSpatialSound() {
  return std::make_shared<SpatialSound>();
}

static void cloneFields(const SpatialSound &src, SpatialSound &dst,
                        Remap &remap) {
  dst.setChildren(remap(src.getChildren()));
  dst.setConeInnerAngleUnchecked(src.getConeInnerAngle());
  dst.setConeOuterAngleUnchecked(src.getConeOuterAngle());
  dst.setConeOuterGain(src.getConeOuterGain());
  dst.X3DSoundNode::setDescription(src.X3DSoundNode::getDescription());
  dst.setDirection(src.getDirection());
  dst.setDistanceModel(src.getDistanceModel());
  dst.setDopplerEnabled(src.getDopplerEnabled());
  dst.X3DSoundNode::setEnabled(src.X3DSoundNode::getEnabled());
  dst.setEnableHRTF(src.getEnableHRTF());
  dst.setGain(src.getGain());
  dst.setIntensityUnchecked(src.getIntensity());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLocation(src.getLocation());
  dst.setMaxDistanceUnchecked(src.getMaxDistance());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setPriorityUnchecked(src.getPriority());
  dst.setReferenceDistanceUnchecked(src.getReferenceDistance());
  dst.setRolloffFactorUnchecked(src.getRolloffFactor());
  dst.setSpatializeUnchecked(src.getSpatialize());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneSpatialSound(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(SpatialSound))
    return nullptr;
  auto dst = std::make_shared<SpatialSound>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const SpatialSound>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
