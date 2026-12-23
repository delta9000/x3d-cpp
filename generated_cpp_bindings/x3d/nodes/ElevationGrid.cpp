#include "x3d/nodes/ElevationGrid.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ElevationGrid::ElevationGrid() noexcept
    : _attrib{}, _ccw{getDefaultCcw()}, _color{getDefaultColor()},
      _colorPerVertex{getDefaultColorPerVertex()},
      _creaseAngle{getDefaultCreaseAngle()}, _fogCoord{getDefaultFogCoord()},
      _height{}, _normal{getDefaultNormal()},
      _normalPerVertex{getDefaultNormalPerVertex()}, _solid{getDefaultSolid()},
      _texCoord{getDefaultTexCoord()}, _xDimension{getDefaultXDimension()},
      _xSpacing{getDefaultXSpacing()}, _zDimension{getDefaultZDimension()},
      _zSpacing{getDefaultZSpacing()} {}

ElevationGrid::~ElevationGrid() {
  releaseNodeRefs(_attrib);
  releaseNodeRefs(_color);
  releaseNodeRefs(_fogCoord);
  releaseNodeRefs(_normal);
  releaseNodeRefs(_texCoord);
}

std::string ElevationGrid::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &ElevationGrid::acceptableAttribNodeTypes() {
  static const std::vector<std::string> types = {"X3DVertexAttributeNode"};
  return types;
}

void ElevationGrid::setAttrib(const MFNode &value) { _attrib = value; }

void ElevationGrid::setAttrib(MFNode &&value) { _attrib = std::move(value); }

SFBool ElevationGrid::getDefaultCcw() { return true; }

SFNode ElevationGrid::getDefaultColor() { return nullptr; }

const std::vector<std::string> &ElevationGrid::acceptableColorNodeTypes() {
  static const std::vector<std::string> types = {"X3DColorNode"};
  return types;
}

void ElevationGrid::setColor(const SFNode &value) { _color = value; }

void ElevationGrid::setColor(SFNode &&value) { _color = std::move(value); }

SFBool ElevationGrid::getDefaultColorPerVertex() { return true; }

SFFloat ElevationGrid::getDefaultCreaseAngle() { return 0; }

SFNode ElevationGrid::getDefaultFogCoord() { return nullptr; }

const std::vector<std::string> &ElevationGrid::acceptableFogCoordNodeTypes() {
  static const std::vector<std::string> types = {"FogCoordinate"};
  return types;
}

void ElevationGrid::setFogCoord(const SFNode &value) { _fogCoord = value; }

void ElevationGrid::setFogCoord(SFNode &&value) {
  _fogCoord = std::move(value);
}

void ElevationGrid::setHeightUnchecked(const MFFloat &value) {
  _height = value;
}

SFNode ElevationGrid::getDefaultNormal() { return nullptr; }

const std::vector<std::string> &ElevationGrid::acceptableNormalNodeTypes() {
  static const std::vector<std::string> types = {"X3DNormalNode"};
  return types;
}

void ElevationGrid::setNormal(const SFNode &value) { _normal = value; }

void ElevationGrid::setNormal(SFNode &&value) { _normal = std::move(value); }

SFBool ElevationGrid::getDefaultNormalPerVertex() { return true; }

void ElevationGrid::onSet_height(const MFFloat &value) {
  if (_onSet_heightHandler)
    _onSet_heightHandler(value);
}

void ElevationGrid::setOnSet_heightHandler(
    std::function<void(const MFFloat &)> handler) {
  _onSet_heightHandler = std::move(handler);
}

SFBool ElevationGrid::getDefaultSolid() { return true; }

SFNode ElevationGrid::getDefaultTexCoord() { return nullptr; }

const std::vector<std::string> &ElevationGrid::acceptableTexCoordNodeTypes() {
  static const std::vector<std::string> types = {
      "X3DSingleTextureCoordinateNode"};
  return types;
}

void ElevationGrid::setTexCoord(const SFNode &value) { _texCoord = value; }

void ElevationGrid::setTexCoord(SFNode &&value) {
  _texCoord = std::move(value);
}

SFInt32 ElevationGrid::getDefaultXDimension() { return 0; }

SFFloat ElevationGrid::getDefaultXSpacing() { return 1.0f; }

SFInt32 ElevationGrid::getDefaultZDimension() { return 0; }

SFFloat ElevationGrid::getDefaultZSpacing() { return 1.0f; }

std::string ElevationGrid::nodeTypeName() const { return "ElevationGrid"; }

std::string ElevationGrid::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ElevationGrid::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &ElevationGrid::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "attrib", X3DFieldType::MFNode, AccessType::InputOutput, "attrib",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getAttrib());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setAttrib(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getAttrib(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "ccw", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getCcw());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setCcwUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getCcw(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFNode, AccessType::InputOutput, "color",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setColor(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getColor(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "colorPerVertex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getColorPerVertex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setColorPerVertexUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getColorPerVertex(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "creaseAngle", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getCreaseAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setCreaseAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getCreaseAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fogCoord", X3DFieldType::SFNode, AccessType::InputOutput, "fogCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getFogCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setFogCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getFogCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "height", X3DFieldType::MFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getHeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setHeightUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getHeight(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ElevationGrid>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normal", X3DFieldType::SFNode, AccessType::InputOutput, "normal",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getNormal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setNormal(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getNormal(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normalPerVertex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ElevationGrid>(n).getNormalPerVertex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setNormalPerVertexUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getNormalPerVertex(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_height", X3DFieldType::MFFloat, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).onSet_height(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setSolidUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getSolid(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "texCoord", X3DFieldType::SFNode, AccessType::InputOutput, "texCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getTexCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setTexCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getTexCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "xDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getXDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setXDimensionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getXDimension(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "xSpacing", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getXSpacing());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setXSpacingUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getXSpacing(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "zDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getZDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setZDimensionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getZDimension(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "zSpacing", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).getZSpacing());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).setZSpacingUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).getZSpacing(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ElevationGrid>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ElevationGrid>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ElevationGrid>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ElevationGrid>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ElevationGrid::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ElevationGrid::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesCreaseAngle(getCreaseAngle(), nodeTypeName(), getDEF(), out);

  checkRangesXDimension(getXDimension(), nodeTypeName(), getDEF(), out);

  checkRangesXSpacing(getXSpacing(), nodeTypeName(), getDEF(), out);

  checkRangesZDimension(getZDimension(), nodeTypeName(), getDEF(), out);

  checkRangesZSpacing(getZSpacing(), nodeTypeName(), getDEF(), out);
}

void ElevationGrid::checkRangesCreaseAngle(const SFFloat &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "creaseAngle",
        x3d::core::rangeDetail("creaseAngle", value, "must be at least 0")});
}

void ElevationGrid::checkRangesXDimension(const SFInt32 &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "xDimension",
        x3d::core::rangeDetail("xDimension", value, "must be at least 0")});
}

void ElevationGrid::checkRangesXSpacing(const SFFloat &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "xSpacing",
        x3d::core::rangeDetail("xSpacing", value, "must be greater than 0")});
}

void ElevationGrid::checkRangesZDimension(const SFInt32 &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "zDimension",
        x3d::core::rangeDetail("zDimension", value, "must be at least 0")});
}

void ElevationGrid::checkRangesZSpacing(const SFFloat &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "zSpacing",
        x3d::core::rangeDetail("zSpacing", value, "must be greater than 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createElevationGrid() {
  return std::make_shared<ElevationGrid>();
}

static void cloneFields(const ElevationGrid &src, ElevationGrid &dst,
                        Remap &remap) {
  dst.setAttrib(remap(src.getAttrib()));
  dst.setCcwUnchecked(src.getCcw());
  dst.setColor(remap(src.getColor()));
  dst.setColorPerVertexUnchecked(src.getColorPerVertex());
  dst.setCreaseAngleUnchecked(src.getCreaseAngle());
  dst.setFogCoord(remap(src.getFogCoord()));
  dst.shareHeight(src);
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setNormal(remap(src.getNormal()));
  dst.setNormalPerVertexUnchecked(src.getNormalPerVertex());
  dst.setSolidUnchecked(src.getSolid());
  dst.setTexCoord(remap(src.getTexCoord()));
  dst.setXDimensionUnchecked(src.getXDimension());
  dst.setXSpacingUnchecked(src.getXSpacing());
  dst.setZDimensionUnchecked(src.getZDimension());
  dst.setZSpacingUnchecked(src.getZSpacing());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneElevationGrid(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ElevationGrid))
    return nullptr;
  auto dst = std::make_shared<ElevationGrid>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ElevationGrid>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
