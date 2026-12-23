#include "x3d/nodes/X3DNurbsSurfaceGeometryNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DNurbsSurfaceGeometryNode::X3DNurbsSurfaceGeometryNode() noexcept
    : _controlPoint{getDefaultControlPoint()}, _solid{getDefaultSolid()},
      _texCoord{getDefaultTexCoord()}, _uClosed{getDefaultUClosed()},
      _uDimension{getDefaultUDimension()}, _uKnot{},
      _uOrder{getDefaultUOrder()}, _uTessellation{getDefaultUTessellation()},
      _vClosed{getDefaultVClosed()}, _vDimension{getDefaultVDimension()},
      _vKnot{}, _vOrder{getDefaultVOrder()},
      _vTessellation{getDefaultVTessellation()}, _weight{} {}

X3DNurbsSurfaceGeometryNode::~X3DNurbsSurfaceGeometryNode() {
  releaseNodeRefs(_controlPoint);
  releaseNodeRefs(_texCoord);
}

SFNode X3DNurbsSurfaceGeometryNode::getDefaultControlPoint() { return nullptr; }

const std::vector<std::string> &
X3DNurbsSurfaceGeometryNode::acceptableControlPointNodeTypes() {
  static const std::vector<std::string> types = {"Coordinate",
                                                 "CoordinateDouble"};
  return types;
}

void X3DNurbsSurfaceGeometryNode::setControlPoint(const SFNode &value) {
  _controlPoint = value;
}

void X3DNurbsSurfaceGeometryNode::setControlPoint(SFNode &&value) {
  _controlPoint = std::move(value);
}

SFBool X3DNurbsSurfaceGeometryNode::getDefaultSolid() { return true; }

SFNode X3DNurbsSurfaceGeometryNode::getDefaultTexCoord() { return nullptr; }

const std::vector<std::string> &
X3DNurbsSurfaceGeometryNode::acceptableTexCoordNodeTypes() {
  static const std::vector<std::string> types = {
      "X3DSingleTextureCoordinateNode", "NurbsTextureCoordinate"};
  return types;
}

void X3DNurbsSurfaceGeometryNode::setTexCoord(const SFNode &value) {
  _texCoord = value;
}

void X3DNurbsSurfaceGeometryNode::setTexCoord(SFNode &&value) {
  _texCoord = std::move(value);
}

SFBool X3DNurbsSurfaceGeometryNode::getDefaultUClosed() { return false; }

SFInt32 X3DNurbsSurfaceGeometryNode::getDefaultUDimension() { return 0; }

void X3DNurbsSurfaceGeometryNode::setUKnotUnchecked(const MFDouble &value) {
  _uKnot = value;
}

SFInt32 X3DNurbsSurfaceGeometryNode::getDefaultUOrder() { return 3; }

SFInt32 X3DNurbsSurfaceGeometryNode::getDefaultUTessellation() { return 0; }

SFBool X3DNurbsSurfaceGeometryNode::getDefaultVClosed() { return false; }

SFInt32 X3DNurbsSurfaceGeometryNode::getDefaultVDimension() { return 0; }

void X3DNurbsSurfaceGeometryNode::setVKnotUnchecked(const MFDouble &value) {
  _vKnot = value;
}

SFInt32 X3DNurbsSurfaceGeometryNode::getDefaultVOrder() { return 3; }

SFInt32 X3DNurbsSurfaceGeometryNode::getDefaultVTessellation() { return 0; }

void X3DNurbsSurfaceGeometryNode::validateWeight(const MFDouble &value) {
  for (const auto &v : value) {

    if (v <= 0)
      throw std::out_of_range("weight must be greater than 0");
  }
}

void X3DNurbsSurfaceGeometryNode::setWeight(const MFDouble &value) {
  validateWeight(value);
  setWeightUnchecked(value);
}

void X3DNurbsSurfaceGeometryNode::setWeightUnchecked(const MFDouble &value) {
  _weight = value;
}

void X3DNurbsSurfaceGeometryNode::setWeight(MFDouble &&value) {
  validateWeight(value);
  _weight = std::move(value);
}

std::string X3DNurbsSurfaceGeometryNode::nodeTypeName() const {
  return "X3DNurbsSurfaceGeometryNode";
}

std::string X3DNurbsSurfaceGeometryNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DNurbsSurfaceGeometryNode::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &X3DNurbsSurfaceGeometryNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "controlPoint", X3DFieldType::SFNode, AccessType::InputOutput,
        "controlPoint",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getControlPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setControlPoint(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getControlPoint(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DNurbsSurfaceGeometryNode>(n).X3DNode::getIS(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNurbsSurfaceGeometryNode>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setSolidUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getSolid(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "texCoord", X3DFieldType::SFNode, AccessType::InputOutput, "texCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getTexCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setTexCoord(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getTexCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uClosed", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getUClosed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setUClosedUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getUClosed(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getUDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setUDimensionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getUDimension(),
              &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uKnot", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getUKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setUKnotUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getUKnot(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uOrder", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getUOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setUOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getUOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uTessellation", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNurbsSurfaceGeometryNode>(n)
                              .getUTessellation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setUTessellation(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n)
                       .getUTessellation(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vClosed", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getVClosed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setVClosedUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getVClosed(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getVDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setVDimensionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getVDimension(),
              &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vKnot", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getVKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setVKnotUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getVKnot(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vOrder", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getVOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setVOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getVOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vTessellation", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNurbsSurfaceGeometryNode>(n)
                              .getVTessellation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setVTessellation(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n)
                       .getVTessellation(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "weight", X3DFieldType::MFDouble, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getWeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).setWeightUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n).getWeight(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DNurbsSurfaceGeometryNode>(n).X3DNode::getDEF(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DNurbsSurfaceGeometryNode>(n).X3DNode::getUSE(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNurbsSurfaceGeometryNode>(n)
                              .X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n)
                       .X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNurbsSurfaceGeometryNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DNurbsSurfaceGeometryNode>(n).X3DNode::getId(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNurbsSurfaceGeometryNode>(n)
                              .X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNurbsSurfaceGeometryNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNurbsSurfaceGeometryNode>(n)
                       .X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DNurbsSurfaceGeometryNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DNurbsSurfaceGeometryNode::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesUDimension(getUDimension(), nodeTypeName(), getDEF(), out);

  checkRangesUOrder(getUOrder(), nodeTypeName(), getDEF(), out);

  checkRangesVDimension(getVDimension(), nodeTypeName(), getDEF(), out);

  checkRangesVOrder(getVOrder(), nodeTypeName(), getDEF(), out);

  checkRangesWeight(getWeight(), nodeTypeName(), getDEF(), out);
}

void X3DNurbsSurfaceGeometryNode::checkRangesUDimension(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "uDimension",
        x3d::core::rangeDetail("uDimension", value, "must be at least 0")});
}

void X3DNurbsSurfaceGeometryNode::checkRangesUOrder(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 2)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "uOrder",
        x3d::core::rangeDetail("uOrder", value, "must be at least 2")});
}

void X3DNurbsSurfaceGeometryNode::checkRangesVDimension(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "vDimension",
        x3d::core::rangeDetail("vDimension", value, "must be at least 0")});
}

void X3DNurbsSurfaceGeometryNode::checkRangesVOrder(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 2)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "vOrder",
        x3d::core::rangeDetail("vOrder", value, "must be at least 2")});
}

void X3DNurbsSurfaceGeometryNode::checkRangesWeight(
    const MFDouble &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v <= 0)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "weight",
          x3d::core::rangeDetail("weight", v, "must be greater than 0")});
  }
}

} // namespace x3d::nodes
