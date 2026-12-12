#include "x3d/nodes/PointSet.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

PointSet::PointSet() noexcept
    : _attrib{}, _color{getDefaultColor()}, _coord{getDefaultCoord()},
      _fogCoord{getDefaultFogCoord()}, _normal{getDefaultNormal()} {}

PointSet::~PointSet() {
  releaseNodeRefs(_attrib);
  releaseNodeRefs(_color);
  releaseNodeRefs(_coord);
  releaseNodeRefs(_fogCoord);
  releaseNodeRefs(_normal);
}

std::string PointSet::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &PointSet::acceptableAttribNodeTypes() {
  static const std::vector<std::string> types = {"X3DVertexAttributeNode"};
  return types;
}

void PointSet::setAttrib(const MFNode &value) { _attrib = value; }

void PointSet::setAttrib(MFNode &&value) { _attrib = std::move(value); }

SFNode PointSet::getDefaultColor() { return nullptr; }

const std::vector<std::string> &PointSet::acceptableColorNodeTypes() {
  static const std::vector<std::string> types = {"X3DColorNode"};
  return types;
}

void PointSet::setColor(const SFNode &value) { _color = value; }

void PointSet::setColor(SFNode &&value) { _color = std::move(value); }

SFNode PointSet::getDefaultCoord() { return nullptr; }

const std::vector<std::string> &PointSet::acceptableCoordNodeTypes() {
  static const std::vector<std::string> types = {"X3DCoordinateNode"};
  return types;
}

void PointSet::setCoord(const SFNode &value) { _coord = value; }

void PointSet::setCoord(SFNode &&value) { _coord = std::move(value); }

SFNode PointSet::getDefaultFogCoord() { return nullptr; }

const std::vector<std::string> &PointSet::acceptableFogCoordNodeTypes() {
  static const std::vector<std::string> types = {"FogCoordinate"};
  return types;
}

void PointSet::setFogCoord(const SFNode &value) { _fogCoord = value; }

void PointSet::setFogCoord(SFNode &&value) { _fogCoord = std::move(value); }

SFNode PointSet::getDefaultNormal() { return nullptr; }

const std::vector<std::string> &PointSet::acceptableNormalNodeTypes() {
  static const std::vector<std::string> types = {"X3DNormalNode"};
  return types;
}

void PointSet::setNormal(const SFNode &value) { _normal = value; }

void PointSet::setNormal(SFNode &&value) { _normal = std::move(value); }

std::string PointSet::nodeTypeName() const { return "PointSet"; }

std::string PointSet::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion PointSet::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &PointSet::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "attrib", X3DFieldType::MFNode, AccessType::InputOutput, "attrib",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).getAttrib());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).setAttrib(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).getAttrib(), &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFNode, AccessType::InputOutput, "color",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).setColor(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).getColor(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "coord", X3DFieldType::SFNode, AccessType::InputOutput, "coord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).getCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).setCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).getCoord(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fogCoord", X3DFieldType::SFNode, AccessType::InputOutput, "fogCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).getFogCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).setFogCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).getFogCoord(), &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normal", X3DFieldType::SFNode, AccessType::InputOutput, "normal",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).getNormal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).setNormal(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).getNormal(), &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointSet>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointSet>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointSet>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void PointSet::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createPointSet() {
  return std::make_shared<PointSet>();
}

static void cloneFields(const PointSet &src, PointSet &dst, Remap &remap) {
  dst.setAttrib(remap(src.getAttrib()));
  dst.setColor(remap(src.getColor()));
  dst.setCoord(remap(src.getCoord()));
  dst.setFogCoord(remap(src.getFogCoord()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setNormal(remap(src.getNormal()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode clonePointSet(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(PointSet))
    return nullptr;
  auto dst = std::make_shared<PointSet>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const PointSet>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
