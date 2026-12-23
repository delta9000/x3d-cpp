#include "x3d/nodes/X3DBackgroundNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DBackgroundNode::X3DBackgroundNode()
    : _groundAngle{}, _groundColor{}, _skyAngle{},
      _skyColor{getDefaultSkyColor()}, _transparency{getDefaultTransparency()} {
}

X3DBackgroundNode::~X3DBackgroundNode() = default;

void X3DBackgroundNode::validateGroundAngle(const MFFloat &value) {
  for (const auto &v : value) {

    if (v < 0.0f)
      throw std::out_of_range("groundAngle must be at least 0");
    if (v > 1.5708f)
      throw std::out_of_range("groundAngle must be at most 1.5708");
  }
}

void X3DBackgroundNode::setGroundAngle(const MFFloat &value) {
  validateGroundAngle(value);
  setGroundAngleUnchecked(value);
}

void X3DBackgroundNode::setGroundAngleUnchecked(const MFFloat &value) {
  _groundAngle = value;
}

void X3DBackgroundNode::setGroundAngle(MFFloat &&value) {
  validateGroundAngle(value);
  _groundAngle = std::move(value);
}

void X3DBackgroundNode::validateGroundColor(const MFColor &value) {
  for (const auto &v : value) {

    if (v.r < 0.0f)
      throw std::out_of_range("groundColor.r must be at least 0");
    if (v.r > 1.0f)
      throw std::out_of_range("groundColor.r must be at most 1");

    if (v.g < 0.0f)
      throw std::out_of_range("groundColor.g must be at least 0");
    if (v.g > 1.0f)
      throw std::out_of_range("groundColor.g must be at most 1");

    if (v.b < 0.0f)
      throw std::out_of_range("groundColor.b must be at least 0");
    if (v.b > 1.0f)
      throw std::out_of_range("groundColor.b must be at most 1");
  }
}

void X3DBackgroundNode::setGroundColor(const MFColor &value) {
  validateGroundColor(value);
  setGroundColorUnchecked(value);
}

void X3DBackgroundNode::setGroundColorUnchecked(const MFColor &value) {
  _groundColor = value;
}

void X3DBackgroundNode::setGroundColor(MFColor &&value) {
  validateGroundColor(value);
  _groundColor = std::move(value);
}

void X3DBackgroundNode::validateSkyAngle(const MFFloat &value) {
  for (const auto &v : value) {

    if (v < 0.0f)
      throw std::out_of_range("skyAngle must be at least 0");
    if (v > 3.1416f)
      throw std::out_of_range("skyAngle must be at most 3.1416");
  }
}

void X3DBackgroundNode::setSkyAngle(const MFFloat &value) {
  validateSkyAngle(value);
  setSkyAngleUnchecked(value);
}

void X3DBackgroundNode::setSkyAngleUnchecked(const MFFloat &value) {
  _skyAngle = value;
}

void X3DBackgroundNode::setSkyAngle(MFFloat &&value) {
  validateSkyAngle(value);
  _skyAngle = std::move(value);
}

MFColor X3DBackgroundNode::getDefaultSkyColor() {
  return std::vector<SFColor>{SFColor{0, 0, 0}};
}

void X3DBackgroundNode::validateSkyColor(const MFColor &value) {
  for (const auto &v : value) {

    if (v.r < 0.0f)
      throw std::out_of_range("skyColor.r must be at least 0");
    if (v.r > 1.0f)
      throw std::out_of_range("skyColor.r must be at most 1");

    if (v.g < 0.0f)
      throw std::out_of_range("skyColor.g must be at least 0");
    if (v.g > 1.0f)
      throw std::out_of_range("skyColor.g must be at most 1");

    if (v.b < 0.0f)
      throw std::out_of_range("skyColor.b must be at least 0");
    if (v.b > 1.0f)
      throw std::out_of_range("skyColor.b must be at most 1");
  }
}

void X3DBackgroundNode::setSkyColor(const MFColor &value) {
  validateSkyColor(value);
  setSkyColorUnchecked(value);
}

void X3DBackgroundNode::setSkyColorUnchecked(const MFColor &value) {
  _skyColor = value;
}

void X3DBackgroundNode::setSkyColor(MFColor &&value) {
  validateSkyColor(value);
  _skyColor = std::move(value);
}

SFFloat X3DBackgroundNode::getDefaultTransparency() { return 0; }

void X3DBackgroundNode::validateTransparency(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("transparency must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("transparency must be at most 1");
}

void X3DBackgroundNode::setTransparency(const SFFloat &value) {
  validateTransparency(value);
  setTransparencyUnchecked(value);
}

void X3DBackgroundNode::setTransparencyUnchecked(const SFFloat &value) {
  _transparency = value;
}

std::string X3DBackgroundNode::nodeTypeName() const {
  return "X3DBackgroundNode";
}

std::string X3DBackgroundNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DBackgroundNode::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &X3DBackgroundNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bindTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DBackgroundNode>(n)
                              .X3DBindableNode::getBindTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).X3DBindableNode::emitBindTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n)
                       .X3DBindableNode::getBindTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "groundAngle", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DBackgroundNode>(n).getGroundAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).setGroundAngleUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).getGroundAngle(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "groundColor", X3DFieldType::MFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DBackgroundNode>(n).getGroundColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).setGroundColorUnchecked(
              std::any_cast<MFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).getGroundColor(),
                  &typeid(MFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DBackgroundNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"isBound", X3DFieldType::SFBool, AccessType::OutputOnly, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const X3DBackgroundNode>(n)
                                        .X3DBindableNode::getIsBound());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<X3DBackgroundNode>(n).X3DBindableNode::emitIsBound(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const X3DBackgroundNode>(n)
                                 .X3DBindableNode::getIsBound(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DBackgroundNode>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"set_bind", X3DFieldType::SFBool, AccessType::InputOnly, "",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<X3DBackgroundNode>(n).X3DBindableNode::onSet_bind(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skyAngle", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DBackgroundNode>(n).getSkyAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).setSkyAngleUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).getSkyAngle(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skyColor", X3DFieldType::MFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DBackgroundNode>(n).getSkyColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).setSkyColorUnchecked(
              std::any_cast<MFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).getSkyColor(),
                  &typeid(MFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transparency", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DBackgroundNode>(n).getTransparency());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).setTransparencyUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).getTransparency(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DBackgroundNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DBackgroundNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DBackgroundNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DBackgroundNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DBackgroundNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DBackgroundNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DBackgroundNode>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DBackgroundNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DBackgroundNode::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesGroundAngle(getGroundAngle(), nodeTypeName(), getDEF(), out);

  checkRangesGroundColor(getGroundColor(), nodeTypeName(), getDEF(), out);

  checkRangesSkyAngle(getSkyAngle(), nodeTypeName(), getDEF(), out);

  checkRangesSkyColor(getSkyColor(), nodeTypeName(), getDEF(), out);

  checkRangesTransparency(getTransparency(), nodeTypeName(), getDEF(), out);
}

void X3DBackgroundNode::checkRangesGroundAngle(
    const MFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "groundAngle",
          x3d::core::rangeDetail("groundAngle", v, "must be at least 0")});
    if (v > 1.5708f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "groundAngle",
          x3d::core::rangeDetail("groundAngle", v, "must be at most 1.5708")});
  }
}

void X3DBackgroundNode::checkRangesGroundColor(
    const MFColor &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v.r < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "groundColor",
          x3d::core::rangeDetail("groundColor.r", v.r, "must be at least 0")});
    if (v.r > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "groundColor",
          x3d::core::rangeDetail("groundColor.r", v.r, "must be at most 1")});

    if (v.g < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "groundColor",
          x3d::core::rangeDetail("groundColor.g", v.g, "must be at least 0")});
    if (v.g > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "groundColor",
          x3d::core::rangeDetail("groundColor.g", v.g, "must be at most 1")});

    if (v.b < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "groundColor",
          x3d::core::rangeDetail("groundColor.b", v.b, "must be at least 0")});
    if (v.b > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "groundColor",
          x3d::core::rangeDetail("groundColor.b", v.b, "must be at most 1")});
  }
}

void X3DBackgroundNode::checkRangesSkyAngle(const MFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "skyAngle",
          x3d::core::rangeDetail("skyAngle", v, "must be at least 0")});
    if (v > 3.1416f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "skyAngle",
          x3d::core::rangeDetail("skyAngle", v, "must be at most 3.1416")});
  }
}

void X3DBackgroundNode::checkRangesSkyColor(const MFColor &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v.r < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "skyColor",
          x3d::core::rangeDetail("skyColor.r", v.r, "must be at least 0")});
    if (v.r > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "skyColor",
          x3d::core::rangeDetail("skyColor.r", v.r, "must be at most 1")});

    if (v.g < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "skyColor",
          x3d::core::rangeDetail("skyColor.g", v.g, "must be at least 0")});
    if (v.g > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "skyColor",
          x3d::core::rangeDetail("skyColor.g", v.g, "must be at most 1")});

    if (v.b < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "skyColor",
          x3d::core::rangeDetail("skyColor.b", v.b, "must be at least 0")});
    if (v.b > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "skyColor",
          x3d::core::rangeDetail("skyColor.b", v.b, "must be at most 1")});
  }
}

void X3DBackgroundNode::checkRangesTransparency(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "transparency",
        x3d::core::rangeDetail("transparency", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "transparency",
        x3d::core::rangeDetail("transparency", value, "must be at most 1")});
}

} // namespace x3d::nodes
