#include "x3d/nodes/NavigationInfo.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

NavigationInfo::NavigationInfo()
    : _avatarSize{getDefaultAvatarSize()}, _headlight{getDefaultHeadlight()},
      _speed{getDefaultSpeed()}, _transitionComplete{},
      _transitionTime{getDefaultTransitionTime()},
      _transitionType{getDefaultTransitionType()}, _type{getDefaultType()},
      _visibilityLimit{getDefaultVisibilityLimit()} {}

NavigationInfo::~NavigationInfo() = default;

std::string NavigationInfo::getContainerFieldType() {
  return "containerFieldChoicesNavigationInfo";
}

MFFloat NavigationInfo::getDefaultAvatarSize() {
  return std::vector<float>{0.25f, 1.6f, 0.75f};
}

void NavigationInfo::validateAvatarSize(const MFFloat &value) {
  for (const auto &v : value) {

    if (v < 0.0f)
      throw std::out_of_range("avatarSize must be at least 0");
  }
}

void NavigationInfo::setAvatarSize(const MFFloat &value) {
  validateAvatarSize(value);
  setAvatarSizeUnchecked(value);
}

void NavigationInfo::setAvatarSizeUnchecked(const MFFloat &value) {
  _avatarSize = value;
}

void NavigationInfo::setAvatarSize(MFFloat &&value) {
  validateAvatarSize(value);
  _avatarSize = std::move(value);
}

SFBool NavigationInfo::getDefaultHeadlight() { return true; }

SFFloat NavigationInfo::getDefaultSpeed() { return 1; }

void NavigationInfo::validateSpeed(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("speed must be at least 0");
}

void NavigationInfo::setSpeed(const SFFloat &value) {
  validateSpeed(value);
  setSpeedUnchecked(value);
}

void NavigationInfo::setSpeedUnchecked(const SFFloat &value) { _speed = value; }

SFTime NavigationInfo::getDefaultTransitionTime() { return 1.0; }

void NavigationInfo::validateTransitionTime(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("transitionTime must be at least 0");
}

void NavigationInfo::setTransitionTime(const SFTime &value) {
  validateTransitionTime(value);
  setTransitionTimeUnchecked(value);
}

void NavigationInfo::setTransitionTimeUnchecked(const SFTime &value) {
  _transitionTime = value;
}

void NavigationInfo::setTransitionTime(SFTime &&value) {
  validateTransitionTime(value);
  _transitionTime = std::move(value);
}

MFString NavigationInfo::getDefaultTransitionType() {
  return std::vector<std::string>{"LINEAR"};
}

void NavigationInfo::setTransitionType(const MFString &value) {
  _transitionType = value;
}

void NavigationInfo::setTransitionType(MFString &&value) {
  _transitionType = std::move(value);
}

MFString NavigationInfo::getDefaultType() {
  return std::vector<std::string>{"EXAMINE", "ANY"};
}

void NavigationInfo::setType(const MFString &value) { _type = value; }

void NavigationInfo::setType(MFString &&value) { _type = std::move(value); }

SFFloat NavigationInfo::getDefaultVisibilityLimit() { return 0; }

void NavigationInfo::validateVisibilityLimit(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("visibilityLimit must be at least 0");
}

void NavigationInfo::setVisibilityLimit(const SFFloat &value) {
  validateVisibilityLimit(value);
  setVisibilityLimitUnchecked(value);
}

void NavigationInfo::setVisibilityLimitUnchecked(const SFFloat &value) {
  _visibilityLimit = value;
}

std::string NavigationInfo::nodeTypeName() const { return "NavigationInfo"; }

std::string NavigationInfo::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion NavigationInfo::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &NavigationInfo::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "avatarSize", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NavigationInfo>(n).getAvatarSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).setAvatarSizeUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).getAvatarSize(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bindTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NavigationInfo>(n).X3DBindableNode::getBindTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).X3DBindableNode::emitBindTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NavigationInfo>(n).X3DBindableNode::getBindTime(),
              &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "headlight", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NavigationInfo>(n).getHeadlight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).setHeadlight(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).getHeadlight(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NavigationInfo>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isBound", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NavigationInfo>(n).X3DBindableNode::getIsBound());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).X3DBindableNode::emitIsBound(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NavigationInfo>(n).X3DBindableNode::getIsBound(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NavigationInfo>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"set_bind", X3DFieldType::SFBool, AccessType::InputOnly, "",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<NavigationInfo>(n).X3DBindableNode::onSet_bind(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "speed", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NavigationInfo>(n).getSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).setSpeedUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).getSpeed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transitionComplete", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NavigationInfo>(n).getTransitionComplete());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).emitTransitionComplete(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).getTransitionComplete(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transitionTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NavigationInfo>(n).getTransitionTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).setTransitionTimeUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).getTransitionTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transitionType", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NavigationInfo>(n).getTransitionType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).setTransitionType(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).getTransitionType(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "type", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NavigationInfo>(n).getType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).setType(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).getType(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visibilityLimit", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NavigationInfo>(n).getVisibilityLimit());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).setVisibilityLimitUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).getVisibilityLimit(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NavigationInfo>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NavigationInfo>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NavigationInfo>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NavigationInfo>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NavigationInfo>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NavigationInfo>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NavigationInfo>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void NavigationInfo::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void NavigationInfo::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesAvatarSize(getAvatarSize(), nodeTypeName(), getDEF(), out);

  checkRangesSpeed(getSpeed(), nodeTypeName(), getDEF(), out);

  checkRangesTransitionTime(getTransitionTime(), nodeTypeName(), getDEF(), out);

  checkRangesVisibilityLimit(getVisibilityLimit(), nodeTypeName(), getDEF(),
                             out);
}

void NavigationInfo::checkRangesAvatarSize(const MFFloat &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "avatarSize",
          x3d::core::rangeDetail("avatarSize", v, "must be at least 0")});
  }
}

void NavigationInfo::checkRangesSpeed(const SFFloat &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "speed",
        x3d::core::rangeDetail("speed", value, "must be at least 0")});
}

void NavigationInfo::checkRangesTransitionTime(
    const SFTime &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "transitionTime",
        x3d::core::rangeDetail("transitionTime", value, "must be at least 0")});
}

void NavigationInfo::checkRangesVisibilityLimit(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "visibilityLimit",
                        x3d::core::rangeDetail("visibilityLimit", value,
                                               "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createNavigationInfo() {
  return std::make_shared<NavigationInfo>();
}

static void cloneFields(const NavigationInfo &src, NavigationInfo &dst,
                        Remap &remap) {
  dst.shareAvatarSize(src);
  dst.X3DBindableNode::emitBindTime(src.X3DBindableNode::getBindTime());
  dst.setHeadlight(src.getHeadlight());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DBindableNode::emitIsBound(src.X3DBindableNode::getIsBound());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSpeedUnchecked(src.getSpeed());
  dst.emitTransitionComplete(src.getTransitionComplete());
  dst.setTransitionTimeUnchecked(src.getTransitionTime());
  dst.shareTransitionType(src);
  dst.shareType(src);
  dst.setVisibilityLimitUnchecked(src.getVisibilityLimit());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneNavigationInfo(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(NavigationInfo))
    return nullptr;
  auto dst = std::make_shared<NavigationInfo>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const NavigationInfo>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
