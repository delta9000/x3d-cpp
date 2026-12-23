#include "x3d/nodes/GeoElevationGrid.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

GeoElevationGrid::GeoElevationGrid()
    : _ccw{getDefaultCcw()}, _color{getDefaultColor()},
      _colorPerVertex{getDefaultColorPerVertex()},
      _creaseAngle{getDefaultCreaseAngle()},
      _geoGridOrigin{getDefaultGeoGridOrigin()},
      _geoOrigin{getDefaultGeoOrigin()}, _geoSystem{getDefaultGeoSystem()},
      _height{getDefaultHeight()}, _normal{getDefaultNormal()},
      _normalPerVertex{getDefaultNormalPerVertex()}, _solid{getDefaultSolid()},
      _texCoord{getDefaultTexCoord()}, _xDimension{getDefaultXDimension()},
      _xSpacing{getDefaultXSpacing()}, _yScale{getDefaultYScale()},
      _zDimension{getDefaultZDimension()}, _zSpacing{getDefaultZSpacing()} {}

GeoElevationGrid::~GeoElevationGrid() {
  releaseNodeRefs(_color);
  releaseNodeRefs(_geoOrigin);
  releaseNodeRefs(_normal);
  releaseNodeRefs(_texCoord);
}

std::string GeoElevationGrid::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool GeoElevationGrid::getDefaultCcw() { return true; }

SFNode GeoElevationGrid::getDefaultColor() { return nullptr; }

const std::vector<std::string> &GeoElevationGrid::acceptableColorNodeTypes() {
  static const std::vector<std::string> types = {"X3DColorNode"};
  return types;
}

void GeoElevationGrid::setColor(const SFNode &value) { _color = value; }

void GeoElevationGrid::setColor(SFNode &&value) { _color = std::move(value); }

SFBool GeoElevationGrid::getDefaultColorPerVertex() { return true; }

SFDouble GeoElevationGrid::getDefaultCreaseAngle() { return 0; }

SFVec3d GeoElevationGrid::getDefaultGeoGridOrigin() { return SFVec3d{0, 0, 0}; }

SFNode GeoElevationGrid::getDefaultGeoOrigin() { return nullptr; }

const std::vector<std::string> &
GeoElevationGrid::acceptableGeoOriginNodeTypes() {
  static const std::vector<std::string> types = {"GeoOrigin"};
  return types;
}

void GeoElevationGrid::setGeoOriginUnchecked(const SFNode &value) {
  _geoOrigin = value;
}

MFString GeoElevationGrid::getDefaultGeoSystem() {
  return std::vector<std::string>{"GD", "WE"};
}

void GeoElevationGrid::setGeoSystemUnchecked(const MFString &value) {
  _geoSystem = value;
}

MFDouble GeoElevationGrid::getDefaultHeight() {
  return std::vector<double>{0, 0};
}

void GeoElevationGrid::setHeightUnchecked(const MFDouble &value) {
  _height = value;
}

SFNode GeoElevationGrid::getDefaultNormal() { return nullptr; }

const std::vector<std::string> &GeoElevationGrid::acceptableNormalNodeTypes() {
  static const std::vector<std::string> types = {"X3DNormalNode"};
  return types;
}

void GeoElevationGrid::setNormal(const SFNode &value) { _normal = value; }

void GeoElevationGrid::setNormal(SFNode &&value) { _normal = std::move(value); }

SFBool GeoElevationGrid::getDefaultNormalPerVertex() { return true; }

void GeoElevationGrid::onSet_height(const MFDouble &value) {
  if (_onSet_heightHandler)
    _onSet_heightHandler(value);
}

void GeoElevationGrid::setOnSet_heightHandler(
    std::function<void(const MFDouble &)> handler) {
  _onSet_heightHandler = std::move(handler);
}

SFBool GeoElevationGrid::getDefaultSolid() { return true; }

SFNode GeoElevationGrid::getDefaultTexCoord() { return nullptr; }

const std::vector<std::string> &
GeoElevationGrid::acceptableTexCoordNodeTypes() {
  static const std::vector<std::string> types = {
      "X3DSingleTextureCoordinateNode"};
  return types;
}

void GeoElevationGrid::setTexCoord(const SFNode &value) { _texCoord = value; }

void GeoElevationGrid::setTexCoord(SFNode &&value) {
  _texCoord = std::move(value);
}

SFInt32 GeoElevationGrid::getDefaultXDimension() { return 0; }

SFDouble GeoElevationGrid::getDefaultXSpacing() { return 1.0; }

SFFloat GeoElevationGrid::getDefaultYScale() { return 1; }

void GeoElevationGrid::validateYScale(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("yScale must be at least 0");
}

void GeoElevationGrid::setYScale(const SFFloat &value) {
  validateYScale(value);
  setYScaleUnchecked(value);
}

void GeoElevationGrid::setYScaleUnchecked(const SFFloat &value) {
  _yScale = value;
}

SFInt32 GeoElevationGrid::getDefaultZDimension() { return 0; }

SFDouble GeoElevationGrid::getDefaultZSpacing() { return 1.0; }

std::string GeoElevationGrid::nodeTypeName() const {
  return "GeoElevationGrid";
}

std::string GeoElevationGrid::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion GeoElevationGrid::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &GeoElevationGrid::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ccw", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getCcw());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setCcwUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getCcw(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFNode, AccessType::InputOutput, "color",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setColor(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getColor(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "colorPerVertex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoElevationGrid>(n).getColorPerVertex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setColorPerVertexUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getColorPerVertex(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "creaseAngle", X3DFieldType::SFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getCreaseAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setCreaseAngleUnchecked(
              std::any_cast<SFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getCreaseAngle(),
                  &typeid(SFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoGridOrigin", X3DFieldType::SFVec3d, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoElevationGrid>(n).getGeoGridOrigin());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setGeoGridOriginUnchecked(
              std::any_cast<SFVec3d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getGeoGridOrigin(),
                  &typeid(SFVec3d)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoOrigin", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "geoOrigin",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getGeoOrigin());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setGeoOriginUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getGeoOrigin(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoSystem", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getGeoSystem());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setGeoSystemUnchecked(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getGeoSystem(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "height", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getHeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setHeightUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getHeight(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoElevationGrid>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normal", X3DFieldType::SFNode, AccessType::InputOutput, "normal",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getNormal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setNormal(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getNormal(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normalPerVertex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoElevationGrid>(n).getNormalPerVertex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setNormalPerVertexUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getNormalPerVertex(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{"set_height", X3DFieldType::MFDouble,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<GeoElevationGrid>(n).onSet_height(
                                std::any_cast<MFDouble>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setSolidUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getSolid(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "texCoord", X3DFieldType::SFNode, AccessType::InputOutput, "texCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getTexCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setTexCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getTexCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "xDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getXDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setXDimensionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getXDimension(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "xSpacing", X3DFieldType::SFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getXSpacing());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setXSpacingUnchecked(
              std::any_cast<SFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getXSpacing(),
                  &typeid(SFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "yScale", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getYScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setYScaleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getYScale(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "zDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getZDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setZDimensionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getZDimension(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "zSpacing", X3DFieldType::SFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).getZSpacing());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).setZSpacingUnchecked(
              std::any_cast<SFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).getZSpacing(),
                  &typeid(SFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoElevationGrid>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoElevationGrid>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoElevationGrid>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoElevationGrid>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoElevationGrid>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoElevationGrid>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoElevationGrid>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void GeoElevationGrid::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void GeoElevationGrid::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesCreaseAngle(getCreaseAngle(), nodeTypeName(), getDEF(), out);

  checkRangesXDimension(getXDimension(), nodeTypeName(), getDEF(), out);

  checkRangesXSpacing(getXSpacing(), nodeTypeName(), getDEF(), out);

  checkRangesYScale(getYScale(), nodeTypeName(), getDEF(), out);

  checkRangesZDimension(getZDimension(), nodeTypeName(), getDEF(), out);

  checkRangesZSpacing(getZSpacing(), nodeTypeName(), getDEF(), out);
}

void GeoElevationGrid::checkRangesCreaseAngle(
    const SFDouble &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "creaseAngle",
        x3d::core::rangeDetail("creaseAngle", value, "must be at least 0")});
}

void GeoElevationGrid::checkRangesXDimension(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "xDimension",
        x3d::core::rangeDetail("xDimension", value, "must be at least 0")});
}

void GeoElevationGrid::checkRangesXSpacing(const SFDouble &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value <= 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "xSpacing",
        x3d::core::rangeDetail("xSpacing", value, "must be greater than 0")});
}

void GeoElevationGrid::checkRangesYScale(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "yScale",
        x3d::core::rangeDetail("yScale", value, "must be at least 0")});
}

void GeoElevationGrid::checkRangesZDimension(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "zDimension",
        x3d::core::rangeDetail("zDimension", value, "must be at least 0")});
}

void GeoElevationGrid::checkRangesZSpacing(const SFDouble &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value <= 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "zSpacing",
        x3d::core::rangeDetail("zSpacing", value, "must be greater than 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createGeoElevationGrid() {
  return std::make_shared<GeoElevationGrid>();
}

static void cloneFields(const GeoElevationGrid &src, GeoElevationGrid &dst,
                        Remap &remap) {
  dst.setCcwUnchecked(src.getCcw());
  dst.setColor(remap(src.getColor()));
  dst.setColorPerVertexUnchecked(src.getColorPerVertex());
  dst.setCreaseAngleUnchecked(src.getCreaseAngle());
  dst.setGeoGridOriginUnchecked(src.getGeoGridOrigin());
  dst.setGeoOriginUnchecked(remap(src.getGeoOrigin()));
  dst.shareGeoSystem(src);
  dst.shareHeight(src);
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setNormal(remap(src.getNormal()));
  dst.setNormalPerVertexUnchecked(src.getNormalPerVertex());
  dst.setSolidUnchecked(src.getSolid());
  dst.setTexCoord(remap(src.getTexCoord()));
  dst.setXDimensionUnchecked(src.getXDimension());
  dst.setXSpacingUnchecked(src.getXSpacing());
  dst.setYScaleUnchecked(src.getYScale());
  dst.setZDimensionUnchecked(src.getZDimension());
  dst.setZSpacingUnchecked(src.getZSpacing());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneGeoElevationGrid(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(GeoElevationGrid))
    return nullptr;
  auto dst = std::make_shared<GeoElevationGrid>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const GeoElevationGrid>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
