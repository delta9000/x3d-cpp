#include "x3d/nodes/HAnimPose.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

HAnimPose::HAnimPose() noexcept
    : _children{}, _description{}, _enabled{getDefaultEnabled()}, _isActive{},
      _loa{getDefaultLoa()}, _name{},
      _transitionDuration{getDefaultTransitionDuration()} {}

HAnimPose::~HAnimPose() { releaseNodeRefs(_children); }

std::string HAnimPose::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &HAnimPose::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"HAnimJoint"};
  return types;
}

void HAnimPose::setChildren(const MFNode &value) { _children = value; }

void HAnimPose::setChildren(MFNode &&value) { _children = std::move(value); }

void HAnimPose::onCommencePose(const SFBool &value) {
  if (_onCommencePoseHandler)
    _onCommencePoseHandler(value);
}

void HAnimPose::setOnCommencePoseHandler(
    std::function<void(const SFBool &)> handler) {
  _onCommencePoseHandler = std::move(handler);
}

void HAnimPose::setDescription(const SFString &value) { _description = value; }

void HAnimPose::setDescription(SFString &&value) {
  _description = std::move(value);
}

SFBool HAnimPose::getDefaultEnabled() { return true; }

SFInt32 HAnimPose::getDefaultLoa() { return -1; }

void HAnimPose::validateLoa(const SFInt32 &value) {
  if (value < -1)
    throw std::out_of_range("loa must be at least -1");
  if (value > 5)
    throw std::out_of_range("loa must be at most 5");
}

void HAnimPose::setLoa(const SFInt32 &value) {
  validateLoa(value);
  setLoaUnchecked(value);
}

void HAnimPose::setLoaUnchecked(const SFInt32 &value) { _loa = value; }

void HAnimPose::setName(const SFString &value) { _name = value; }

void HAnimPose::setName(SFString &&value) { _name = std::move(value); }

void HAnimPose::onResetAllJoints(const SFBool &value) {
  if (_onResetAllJointsHandler)
    _onResetAllJointsHandler(value);
}

void HAnimPose::setOnResetAllJointsHandler(
    std::function<void(const SFBool &)> handler) {
  _onResetAllJointsHandler = std::move(handler);
}

void HAnimPose::onSet_fraction(const SFFloat &value) {
  if (_onSet_fractionHandler)
    _onSet_fractionHandler(value);
}

void HAnimPose::setOnSet_fractionHandler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_fractionHandler = std::move(handler);
}

void HAnimPose::onSet_startTime(const SFTime &value) {
  if (_onSet_startTimeHandler)
    _onSet_startTimeHandler(value);
}

void HAnimPose::setOnSet_startTimeHandler(
    std::function<void(const SFTime &)> handler) {
  _onSet_startTimeHandler = std::move(handler);
}

SFTime HAnimPose::getDefaultTransitionDuration() { return 0.0; }

void HAnimPose::validateTransitionDuration(const SFTime &value) {
  if (value < 0.0)
    throw std::out_of_range("transitionDuration must be at least 0.0");
}

void HAnimPose::setTransitionDuration(const SFTime &value) {
  validateTransitionDuration(value);
  setTransitionDurationUnchecked(value);
}

void HAnimPose::setTransitionDurationUnchecked(const SFTime &value) {
  _transitionDuration = value;
}

void HAnimPose::setTransitionDuration(SFTime &&value) {
  validateTransitionDuration(value);
  _transitionDuration = std::move(value);
}

std::string HAnimPose::nodeTypeName() const { return "HAnimPose"; }

std::string HAnimPose::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion HAnimPose::introducedIn() const { return X3DVersion{4, 1}; }

const FieldTable &HAnimPose::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).getChildren(), &typeid(MFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "commencePose", X3DFieldType::SFBool, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).onCommencePose(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).setDescription(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).getEnabled(), &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).emitIsActive(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).getIsActive(), &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "loa", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).getLoa());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).setLoaUnchecked(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).getLoa(), &typeid(SFInt32)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).setName(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).getName(), &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "resetAllJoints", X3DFieldType::SFBool, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).onResetAllJoints(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "set_fraction", X3DFieldType::SFFloat, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).onSet_fraction(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "set_startTime", X3DFieldType::SFTime, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).onSet_startTime(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "transitionDuration", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).getTransitionDuration());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).setTransitionDurationUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).getTransitionDuration(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimPose>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimPose>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimPose>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    return t;
  }();
  return table;
}

void HAnimPose::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void HAnimPose::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesLoa(getLoa(), nodeTypeName(), getDEF(), out);

  checkRangesTransitionDuration(getTransitionDuration(), nodeTypeName(),
                                getDEF(), out);
}

void HAnimPose::checkRangesLoa(const SFInt32 &value,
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

void HAnimPose::checkRangesTransitionDuration(
    const SFTime &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "transitionDuration",
                        x3d::core::rangeDetail("transitionDuration", value,
                                               "must be at least 0.0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createHAnimPose() {
  return std::make_shared<HAnimPose>();
}

static void cloneFields(const HAnimPose &src, HAnimPose &dst, Remap &remap) {
  dst.setChildren(remap(src.getChildren()));
  dst.setDescription(src.getDescription());
  dst.setEnabled(src.getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.emitIsActive(src.getIsActive());
  dst.setLoaUnchecked(src.getLoa());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setName(src.getName());
  dst.setTransitionDurationUnchecked(src.getTransitionDuration());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneHAnimPose(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(HAnimPose))
    return nullptr;
  auto dst = std::make_shared<HAnimPose>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const HAnimPose>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
