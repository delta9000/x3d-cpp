#include "x3d/nodes/LineSet.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

LineSet::LineSet() noexcept
    : _attrib{}, _color{getDefaultColor()}, _coord{getDefaultCoord()},
      _fogCoord{getDefaultFogCoord()}, _normal{getDefaultNormal()},
      _vertexCount{} {}

LineSet::~LineSet() {
  releaseNodeRefs(_attrib);
  releaseNodeRefs(_color);
  releaseNodeRefs(_coord);
  releaseNodeRefs(_fogCoord);
  releaseNodeRefs(_normal);
}

std::string LineSet::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &LineSet::acceptableAttribNodeTypes() {
  static const std::vector<std::string> types = {"X3DVertexAttributeNode"};
  return types;
}

void LineSet::setAttrib(const MFNode &value) { _attrib = value; }

void LineSet::setAttrib(MFNode &&value) { _attrib = std::move(value); }

SFNode LineSet::getDefaultColor() { return nullptr; }

const std::vector<std::string> &LineSet::acceptableColorNodeTypes() {
  static const std::vector<std::string> types = {"X3DColorNode"};
  return types;
}

void LineSet::setColor(const SFNode &value) { _color = value; }

void LineSet::setColor(SFNode &&value) { _color = std::move(value); }

SFNode LineSet::getDefaultCoord() { return nullptr; }

const std::vector<std::string> &LineSet::acceptableCoordNodeTypes() {
  static const std::vector<std::string> types = {"X3DCoordinateNode"};
  return types;
}

void LineSet::setCoord(const SFNode &value) { _coord = value; }

void LineSet::setCoord(SFNode &&value) { _coord = std::move(value); }

SFNode LineSet::getDefaultFogCoord() { return nullptr; }

const std::vector<std::string> &LineSet::acceptableFogCoordNodeTypes() {
  static const std::vector<std::string> types = {"FogCoordinate"};
  return types;
}

void LineSet::setFogCoord(const SFNode &value) { _fogCoord = value; }

void LineSet::setFogCoord(SFNode &&value) { _fogCoord = std::move(value); }

SFNode LineSet::getDefaultNormal() { return nullptr; }

const std::vector<std::string> &LineSet::acceptableNormalNodeTypes() {
  static const std::vector<std::string> types = {"X3DNormalNode"};
  return types;
}

void LineSet::setNormal(const SFNode &value) { _normal = value; }

void LineSet::setNormal(SFNode &&value) { _normal = std::move(value); }

void LineSet::validateVertexCount(const MFInt32 &value) {
  for (const auto &v : value) {

    if (v < 2)
      throw std::out_of_range("vertexCount below minimum of 2");
  }
}

void LineSet::setVertexCount(const MFInt32 &value) {
  validateVertexCount(value);
  setVertexCountUnchecked(value);
}

void LineSet::setVertexCountUnchecked(const MFInt32 &value) {
  _vertexCount = value;
}

void LineSet::setVertexCount(MFInt32 &&value) {
  validateVertexCount(value);
  _vertexCount = std::move(value);
}

std::string LineSet::nodeTypeName() const { return "LineSet"; }

std::string LineSet::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion LineSet::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &LineSet::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "attrib", X3DFieldType::MFNode, AccessType::InputOutput, "attrib",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).getAttrib());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).setAttrib(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).getAttrib(), &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFNode, AccessType::InputOutput, "color",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).setColor(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).getColor(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "coord", X3DFieldType::SFNode, AccessType::InputOutput, "coord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).getCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).setCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).getCoord(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fogCoord", X3DFieldType::SFNode, AccessType::InputOutput, "fogCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).getFogCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).setFogCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).getFogCoord(), &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normal", X3DFieldType::SFNode, AccessType::InputOutput, "normal",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).getNormal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).setNormal(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).getNormal(), &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "vertexCount", X3DFieldType::MFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).getVertexCount());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).setVertexCountUnchecked(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).getVertexCount(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineSet>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineSet>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineSet>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void LineSet::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void LineSet::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesVertexCount(getVertexCount(), nodeTypeName(), getDEF(), out);
}

void LineSet::checkRangesVertexCount(const MFInt32 &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 2)
      out.push_back(RangeDiagnostic{nodeType, defName, "vertexCount",
                                    "vertexCount below minimum of 2"});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createLineSet() { return std::make_shared<LineSet>(); }

static void cloneFields(const LineSet &src, LineSet &dst, Remap &remap) {
  dst.setAttrib(remap(src.getAttrib()));
  dst.setColor(remap(src.getColor()));
  dst.setCoord(remap(src.getCoord()));
  dst.setFogCoord(remap(src.getFogCoord()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setNormal(remap(src.getNormal()));
  dst.setVertexCountUnchecked(src.getVertexCount());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneLineSet(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(LineSet))
    return nullptr;
  auto dst = std::make_shared<LineSet>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const LineSet>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
