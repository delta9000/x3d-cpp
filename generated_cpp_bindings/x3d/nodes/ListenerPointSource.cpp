#include "x3d/nodes/ListenerPointSource.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>

namespace x3d::nodes {
using namespace x3d::core;

ListenerPointSource::ListenerPointSource() noexcept
    : _dopplerEnabled{getDefaultDopplerEnabled()},
      _interauralDistance{getDefaultInterauralDistance()},
      _orientation{getDefaultOrientation()}, _position{getDefaultPosition()},
      _trackCurrentView{getDefaultTrackCurrentView()} {}

ListenerPointSource::~ListenerPointSource() = default;

std::string ListenerPointSource::getContainerFieldType() {
  return "containerFieldChoicesSoundSource";
}

SFBool ListenerPointSource::getDefaultDopplerEnabled() { return false; }

SFFloat ListenerPointSource::getDefaultInterauralDistance() { return 0; }

void ListenerPointSource::validateInterauralDistance(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("interauralDistance must be at least 0");
}

void ListenerPointSource::setInterauralDistance(const SFFloat &value) {
  validateInterauralDistance(value);
  setInterauralDistanceUnchecked(value);
}

void ListenerPointSource::setInterauralDistanceUnchecked(const SFFloat &value) {
  _interauralDistance = value;
}

SFRotation ListenerPointSource::getDefaultOrientation() {
  return SFRotation{0, 0, 1, 0};
}

SFVec3f ListenerPointSource::getDefaultPosition() { return SFVec3f{0, 0, 0}; }

SFBool ListenerPointSource::getDefaultTrackCurrentView() { return false; }

std::string ListenerPointSource::nodeTypeName() const {
  return "ListenerPointSource";
}

std::string ListenerPointSource::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ListenerPointSource::introducedIn() const {
  return X3DVersion{4, 0};
}

const FieldTable &ListenerPointSource::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n)
                              .X3DTimeDependentNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DTimeDependentNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n)
                       .X3DTimeDependentNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "dopplerEnabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).getDopplerEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).setDopplerEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n).getDopplerEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "elapsedTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n)
                              .X3DTimeDependentNode::getElapsedTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n)
              .X3DTimeDependentNode::emitElapsedTime(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n)
                       .X3DTimeDependentNode::getElapsedTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n)
                              .X3DSoundSourceNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DSoundSourceNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n)
                       .X3DSoundSourceNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "gain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n)
                              .X3DSoundSourceNode::getGain());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DSoundSourceNode::setGain(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n)
                       .X3DSoundSourceNode::getGain(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "interauralDistance", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).getInterauralDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).setInterauralDistanceUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ListenerPointSource>(n).getInterauralDistance(),
              &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n)
                              .X3DTimeDependentNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DTimeDependentNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n)
                       .X3DTimeDependentNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "isPaused", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n)
                              .X3DTimeDependentNode::getIsPaused());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DTimeDependentNode::emitIsPaused(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n)
                       .X3DTimeDependentNode::getIsPaused(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ListenerPointSource>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "orientation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).getOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).setOrientation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n).getOrientation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "pauseTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n)
                              .X3DTimeDependentNode::getPauseTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DTimeDependentNode::setPauseTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n)
                       .X3DTimeDependentNode::getPauseTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "position", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n).getPosition());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).setPosition(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n).getPosition(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "resumeTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n)
                              .X3DTimeDependentNode::getResumeTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DTimeDependentNode::setResumeTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n)
                       .X3DTimeDependentNode::getResumeTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "startTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n)
                              .X3DTimeDependentNode::getStartTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DTimeDependentNode::setStartTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n)
                       .X3DTimeDependentNode::getStartTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "stopTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ListenerPointSource>(n)
                              .X3DTimeDependentNode::getStopTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DTimeDependentNode::setStopTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n)
                       .X3DTimeDependentNode::getStopTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "trackCurrentView", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).getTrackCurrentView());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).setTrackCurrentView(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n).getTrackCurrentView(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ListenerPointSource>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ListenerPointSource>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ListenerPointSource>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ListenerPointSource::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ListenerPointSource::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesInterauralDistance(getInterauralDistance(), nodeTypeName(),
                                getDEF(), out);
}

void ListenerPointSource::checkRangesInterauralDistance(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "interauralDistance",
                        x3d::core::rangeDetail("interauralDistance", value,
                                               "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createListenerPointSource() {
  return std::make_shared<ListenerPointSource>();
}

static void cloneFields(const ListenerPointSource &src,
                        ListenerPointSource &dst, Remap &remap) {
  dst.X3DTimeDependentNode::setDescription(
      src.X3DTimeDependentNode::getDescription());
  dst.setDopplerEnabled(src.getDopplerEnabled());
  dst.X3DTimeDependentNode::emitElapsedTime(
      src.X3DTimeDependentNode::getElapsedTime());
  dst.X3DSoundSourceNode::setEnabled(src.X3DSoundSourceNode::getEnabled());
  dst.X3DSoundSourceNode::setGain(src.X3DSoundSourceNode::getGain());
  dst.setInterauralDistanceUnchecked(src.getInterauralDistance());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DTimeDependentNode::emitIsActive(
      src.X3DTimeDependentNode::getIsActive());
  dst.X3DTimeDependentNode::emitIsPaused(
      src.X3DTimeDependentNode::getIsPaused());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setOrientation(src.getOrientation());
  dst.X3DTimeDependentNode::setPauseTime(
      src.X3DTimeDependentNode::getPauseTime());
  dst.setPosition(src.getPosition());
  dst.X3DTimeDependentNode::setResumeTime(
      src.X3DTimeDependentNode::getResumeTime());
  dst.X3DTimeDependentNode::setStartTime(
      src.X3DTimeDependentNode::getStartTime());
  dst.X3DTimeDependentNode::setStopTime(
      src.X3DTimeDependentNode::getStopTime());
  dst.setTrackCurrentView(src.getTrackCurrentView());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneListenerPointSource(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ListenerPointSource))
    return nullptr;
  auto dst = std::make_shared<ListenerPointSource>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ListenerPointSource>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
