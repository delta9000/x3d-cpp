#include "x3d/nodes/OscillatorSource.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

OscillatorSource::OscillatorSource() noexcept
    : _detune{getDefaultDetune()}, _frequency{getDefaultFrequency()},
      _periodicWave{getDefaultPeriodicWave()} {}

OscillatorSource::~OscillatorSource() { releaseNodeRefs(_periodicWave); }

std::string OscillatorSource::getContainerFieldType() {
  return "containerFieldChoicesSoundSource";
}

SFFloat OscillatorSource::getDefaultDetune() { return 0; }

SFFloat OscillatorSource::getDefaultFrequency() { return 440; }

void OscillatorSource::validateFrequency(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("frequency must be at least 0");
}

void OscillatorSource::setFrequency(const SFFloat &value) {
  validateFrequency(value);
  setFrequencyUnchecked(value);
}

void OscillatorSource::setFrequencyUnchecked(const SFFloat &value) {
  _frequency = value;
}

SFNode OscillatorSource::getDefaultPeriodicWave() { return nullptr; }

const std::vector<std::string> &
OscillatorSource::acceptablePeriodicWaveNodeTypes() {
  static const std::vector<std::string> types = {"PeriodicWave"};
  return types;
}

void OscillatorSource::setPeriodicWave(const SFNode &value) {
  _periodicWave = value;
}

void OscillatorSource::setPeriodicWave(SFNode &&value) {
  _periodicWave = std::move(value);
}

std::string OscillatorSource::nodeTypeName() const {
  return "OscillatorSource";
}

std::string OscillatorSource::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion OscillatorSource::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &OscillatorSource::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n)
                              .X3DTimeDependentNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DTimeDependentNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n)
                       .X3DTimeDependentNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "detune", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n).getDetune());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).setDetune(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n).getDetune(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "elapsedTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n)
                              .X3DTimeDependentNode::getElapsedTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DTimeDependentNode::emitElapsedTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n)
                       .X3DTimeDependentNode::getElapsedTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n)
                              .X3DSoundSourceNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DSoundSourceNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n)
                       .X3DSoundSourceNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "frequency", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n).getFrequency());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).setFrequencyUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n).getFrequency(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(
        FieldInfo{"gain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const OscillatorSource>(n)
                                        .X3DSoundSourceNode::getGain());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<OscillatorSource>(n).X3DSoundSourceNode::setGain(
                        std::any_cast<SFFloat>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const OscillatorSource>(n)
                                 .X3DSoundSourceNode::getGain(),
                            &typeid(SFFloat)};
                  },

                  X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n)
                              .X3DTimeDependentNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DTimeDependentNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n)
                       .X3DTimeDependentNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isPaused", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n)
                              .X3DTimeDependentNode::getIsPaused());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DTimeDependentNode::emitIsPaused(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n)
                       .X3DTimeDependentNode::getIsPaused(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OscillatorSource>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "pauseTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n)
                              .X3DTimeDependentNode::getPauseTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DTimeDependentNode::setPauseTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n)
                       .X3DTimeDependentNode::getPauseTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "periodicWave", X3DFieldType::SFNode, AccessType::InputOutput,
        "periodicWave",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OscillatorSource>(n).getPeriodicWave());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).setPeriodicWave(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n).getPeriodicWave(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "resumeTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n)
                              .X3DTimeDependentNode::getResumeTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DTimeDependentNode::setResumeTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n)
                       .X3DTimeDependentNode::getResumeTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "startTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n)
                              .X3DTimeDependentNode::getStartTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DTimeDependentNode::setStartTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n)
                       .X3DTimeDependentNode::getStartTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "stopTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n)
                              .X3DTimeDependentNode::getStopTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DTimeDependentNode::setStopTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n)
                       .X3DTimeDependentNode::getStopTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OscillatorSource>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OscillatorSource>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OscillatorSource>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OscillatorSource>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OscillatorSource>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OscillatorSource>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OscillatorSource>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void OscillatorSource::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void OscillatorSource::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesFrequency(getFrequency(), nodeTypeName(), getDEF(), out);
}

void OscillatorSource::checkRangesFrequency(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "frequency",
        x3d::core::rangeDetail("frequency", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createOscillatorSource() {
  return std::make_shared<OscillatorSource>();
}

static void cloneFields(const OscillatorSource &src, OscillatorSource &dst,
                        Remap &remap) {
  dst.X3DTimeDependentNode::setDescription(
      src.X3DTimeDependentNode::getDescription());
  dst.setDetune(src.getDetune());
  dst.X3DTimeDependentNode::emitElapsedTime(
      src.X3DTimeDependentNode::getElapsedTime());
  dst.X3DSoundSourceNode::setEnabled(src.X3DSoundSourceNode::getEnabled());
  dst.setFrequencyUnchecked(src.getFrequency());
  dst.X3DSoundSourceNode::setGain(src.X3DSoundSourceNode::getGain());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DTimeDependentNode::emitIsActive(
      src.X3DTimeDependentNode::getIsActive());
  dst.X3DTimeDependentNode::emitIsPaused(
      src.X3DTimeDependentNode::getIsPaused());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DTimeDependentNode::setPauseTime(
      src.X3DTimeDependentNode::getPauseTime());
  dst.setPeriodicWave(remap(src.getPeriodicWave()));
  dst.X3DTimeDependentNode::setResumeTime(
      src.X3DTimeDependentNode::getResumeTime());
  dst.X3DTimeDependentNode::setStartTime(
      src.X3DTimeDependentNode::getStartTime());
  dst.X3DTimeDependentNode::setStopTime(
      src.X3DTimeDependentNode::getStopTime());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneOscillatorSource(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(OscillatorSource))
    return nullptr;
  auto dst = std::make_shared<OscillatorSource>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const OscillatorSource>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
