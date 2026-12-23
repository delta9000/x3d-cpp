#include "x3d/nodes/HAnimMotion.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

HAnimMotion::HAnimMotion() noexcept
    : _channels{}, _channelsEnabled{}, _cycleTime{-1.0}, _description{},
      _elapsedTime{-1.0}, _enabled{getDefaultEnabled()},
      _endFrame{getDefaultEndFrame()}, _frameCount{},
      _frameDuration{getDefaultFrameDuration()},
      _frameIncrement{getDefaultFrameIncrement()},
      _frameIndex{getDefaultFrameIndex()}, _joints{}, _loa{getDefaultLoa()},
      _loop{getDefaultLoop()}, _name{}, _startFrame{getDefaultStartFrame()},
      _values{} {}

HAnimMotion::~HAnimMotion() = default;

std::string HAnimMotion::getContainerFieldType() {
  return "containerFieldChoicesHAnimMotion";
}

void HAnimMotion::setChannels(const SFString &value) { _channels = value; }

void HAnimMotion::setChannels(SFString &&value) {
  _channels = std::move(value);
}

void HAnimMotion::setChannelsEnabled(const MFBool &value) {
  _channelsEnabled = value;
}

void HAnimMotion::setChannelsEnabled(MFBool &&value) {
  _channelsEnabled = std::move(value);
}

void HAnimMotion::setDescription(const SFString &value) {
  _description = value;
}

void HAnimMotion::setDescription(SFString &&value) {
  _description = std::move(value);
}

SFBool HAnimMotion::getDefaultEnabled() { return true; }

SFInt32 HAnimMotion::getDefaultEndFrame() { return 0; }

void HAnimMotion::validateEndFrame(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("endFrame must be at least 0");
}

void HAnimMotion::setEndFrame(const SFInt32 &value) {
  validateEndFrame(value);
  setEndFrameUnchecked(value);
}

void HAnimMotion::setEndFrameUnchecked(const SFInt32 &value) {
  _endFrame = value;
  _hasExplicitEndFrame = true;
}

void HAnimMotion::emitFrameCount(const SFInt32 &value) {
  _frameCount = value;
  if (!_hasExplicitEndFrame)
    _endFrame = value > 0 ? value - 1 : 0;
}

SFTime HAnimMotion::getDefaultFrameDuration() { return 0.1; }

void HAnimMotion::validateFrameDuration(const SFTime &value) {
  if (value <= 0)
    throw std::out_of_range("frameDuration must be greater than 0");
}

void HAnimMotion::setFrameDuration(const SFTime &value) {
  validateFrameDuration(value);
  setFrameDurationUnchecked(value);
}

void HAnimMotion::setFrameDurationUnchecked(const SFTime &value) {
  _frameDuration = value;
}

void HAnimMotion::setFrameDuration(SFTime &&value) {
  validateFrameDuration(value);
  _frameDuration = std::move(value);
}

SFInt32 HAnimMotion::getDefaultFrameIncrement() { return 1; }

SFInt32 HAnimMotion::getDefaultFrameIndex() { return 0; }

void HAnimMotion::validateFrameIndex(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("frameIndex must be at least 0");
}

void HAnimMotion::setFrameIndex(const SFInt32 &value) {
  validateFrameIndex(value);
  setFrameIndexUnchecked(value);
}

void HAnimMotion::setFrameIndexUnchecked(const SFInt32 &value) {
  _frameIndex = value;
  _hasExplicitFrameIndex = true;
}

void HAnimMotion::setJoints(const SFString &value) { _joints = value; }

void HAnimMotion::setJoints(SFString &&value) { _joints = std::move(value); }

SFInt32 HAnimMotion::getDefaultLoa() { return -1; }

void HAnimMotion::validateLoa(const SFInt32 &value) {
  if (value < -1)
    throw std::out_of_range("loa must be at least -1");
  if (value > 5)
    throw std::out_of_range("loa must be at most 5");
}

void HAnimMotion::setLoa(const SFInt32 &value) {
  validateLoa(value);
  setLoaUnchecked(value);
}

void HAnimMotion::setLoaUnchecked(const SFInt32 &value) { _loa = value; }

SFBool HAnimMotion::getDefaultLoop() { return false; }

void HAnimMotion::setName(const SFString &value) { _name = value; }

void HAnimMotion::setName(SFString &&value) { _name = std::move(value); }

void HAnimMotion::onNext(const SFBool &value) {
  if (_onNextHandler)
    _onNextHandler(value);
}

void HAnimMotion::setOnNextHandler(
    std::function<void(const SFBool &)> handler) {
  _onNextHandler = std::move(handler);
}

void HAnimMotion::onPrevious(const SFBool &value) {
  if (_onPreviousHandler)
    _onPreviousHandler(value);
}

void HAnimMotion::setOnPreviousHandler(
    std::function<void(const SFBool &)> handler) {
  _onPreviousHandler = std::move(handler);
}

SFInt32 HAnimMotion::getDefaultStartFrame() { return 0; }

void HAnimMotion::validateStartFrame(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("startFrame must be at least 0");
}

void HAnimMotion::setStartFrame(const SFInt32 &value) {
  validateStartFrame(value);
  setStartFrameUnchecked(value);
}

void HAnimMotion::setStartFrameUnchecked(const SFInt32 &value) {
  _startFrame = value;
}

void HAnimMotion::setValues(const MFFloat &value) { _values = value; }

void HAnimMotion::setValues(MFFloat &&value) { _values = std::move(value); }

std::string HAnimMotion::nodeTypeName() const { return "HAnimMotion"; }

std::string HAnimMotion::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion HAnimMotion::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &HAnimMotion::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "channels", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getChannels());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setChannels(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getChannels(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "channelsEnabled", X3DFieldType::MFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getChannelsEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setChannelsEnabled(std::any_cast<MFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getChannelsEnabled(),
                  &typeid(MFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "cycleTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getCycleTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).emitCycleTime(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getCycleTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setDescription(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "elapsedTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getElapsedTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).emitElapsedTime(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getElapsedTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "endFrame", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getEndFrame());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setEndFrameUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getEndFrame(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "frameCount", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getFrameCount());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).emitFrameCount(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getFrameCount(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "frameDuration", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getFrameDuration());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setFrameDurationUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getFrameDuration(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "frameIncrement", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getFrameIncrement());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setFrameIncrement(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getFrameIncrement(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "frameIndex", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getFrameIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setFrameIndexUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getFrameIndex(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "joints", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getJoints());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setJoints(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getJoints(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "loa", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getLoa());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setLoaUnchecked(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getLoa(), &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "loop", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getLoop());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setLoop(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getLoop(), &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimMotion>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setName(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getName(), &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(
        FieldInfo{"next", X3DFieldType::SFBool, AccessType::InputOnly, "",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<HAnimMotion>(n).onNext(std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "previous", X3DFieldType::SFBool, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).onPrevious(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "startFrame", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getStartFrame());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setStartFrameUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getStartFrame(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "values", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).getValues());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).setValues(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).getValues(),
                  &typeid(MFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimMotion>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimMotion>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimMotion>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void HAnimMotion::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void HAnimMotion::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesEndFrame(getEndFrame(), nodeTypeName(), getDEF(), out);

  checkRangesFrameDuration(getFrameDuration(), nodeTypeName(), getDEF(), out);

  checkRangesFrameIndex(getFrameIndex(), nodeTypeName(), getDEF(), out);

  checkRangesLoa(getLoa(), nodeTypeName(), getDEF(), out);

  checkRangesStartFrame(getStartFrame(), nodeTypeName(), getDEF(), out);
}

void HAnimMotion::checkRangesEndFrame(const SFInt32 &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "endFrame",
        x3d::core::rangeDetail("endFrame", value, "must be at least 0")});
}

void HAnimMotion::checkRangesFrameDuration(const SFTime &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value <= 0)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "frameDuration",
                        x3d::core::rangeDetail("frameDuration", value,
                                               "must be greater than 0")});
}

void HAnimMotion::checkRangesFrameIndex(const SFInt32 &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "frameIndex",
        x3d::core::rangeDetail("frameIndex", value, "must be at least 0")});
}

void HAnimMotion::checkRangesLoa(const SFInt32 &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out) {
  if (value < -1)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "loa",
        x3d::core::rangeDetail("loa", value, "must be at least -1")});
  if (value > 5)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "loa",
        x3d::core::rangeDetail("loa", value, "must be at most 5")});
}

void HAnimMotion::checkRangesStartFrame(const SFInt32 &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "startFrame",
        x3d::core::rangeDetail("startFrame", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createHAnimMotion() {
  return std::make_shared<HAnimMotion>();
}

static void cloneFields(const HAnimMotion &src, HAnimMotion &dst,
                        Remap &remap) {
  dst.setChannels(src.getChannels());
  dst.shareChannelsEnabled(src);
  dst.emitCycleTime(src.getCycleTime());
  dst.setDescription(src.getDescription());
  dst.emitElapsedTime(src.getElapsedTime());
  dst.setEnabled(src.getEnabled());
  if (src.hasExplicitEndFrame())
    dst.setEndFrameUnchecked(src.getEndFrame());
  dst.emitFrameCount(src.getFrameCount());
  dst.setFrameDurationUnchecked(src.getFrameDuration());
  dst.setFrameIncrement(src.getFrameIncrement());
  if (src.hasExplicitFrameIndex())
    dst.setFrameIndexUnchecked(src.getFrameIndex());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setJoints(src.getJoints());
  dst.setLoaUnchecked(src.getLoa());
  dst.setLoop(src.getLoop());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setName(src.getName());
  dst.setStartFrameUnchecked(src.getStartFrame());
  dst.shareValues(src);
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneHAnimMotion(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(HAnimMotion))
    return nullptr;
  auto dst = std::make_shared<HAnimMotion>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const HAnimMotion>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
