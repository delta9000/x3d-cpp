#include "x3d/nodes/X3DComposedGeometryNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DComposedGeometryNode::X3DComposedGeometryNode() noexcept
    : _attrib{}, _ccw{getDefaultCcw()}, _color{getDefaultColor()},
      _colorPerVertex{getDefaultColorPerVertex()}, _coord{getDefaultCoord()},
      _fogCoord{getDefaultFogCoord()}, _normal{getDefaultNormal()},
      _normalPerVertex{getDefaultNormalPerVertex()}, _solid{getDefaultSolid()},
      _tangent{getDefaultTangent()}, _texCoord{getDefaultTexCoord()} {}

X3DComposedGeometryNode::~X3DComposedGeometryNode() {
  releaseNodeRefs(_attrib);
  releaseNodeRefs(_color);
  releaseNodeRefs(_coord);
  releaseNodeRefs(_fogCoord);
  releaseNodeRefs(_normal);
  releaseNodeRefs(_tangent);
  releaseNodeRefs(_texCoord);
}

const std::vector<std::string> &
X3DComposedGeometryNode::acceptableAttribNodeTypes() {
  static const std::vector<std::string> types = {"X3DVertexAttributeNode"};
  return types;
}

void X3DComposedGeometryNode::setAttrib(const MFNode &value) {
  _attrib = value;
}

void X3DComposedGeometryNode::setAttrib(MFNode &&value) {
  _attrib = std::move(value);
}

SFBool X3DComposedGeometryNode::getDefaultCcw() { return true; }

SFNode X3DComposedGeometryNode::getDefaultColor() { return nullptr; }

const std::vector<std::string> &
X3DComposedGeometryNode::acceptableColorNodeTypes() {
  static const std::vector<std::string> types = {"X3DColorNode"};
  return types;
}

void X3DComposedGeometryNode::setColor(const SFNode &value) { _color = value; }

void X3DComposedGeometryNode::setColor(SFNode &&value) {
  _color = std::move(value);
}

SFBool X3DComposedGeometryNode::getDefaultColorPerVertex() { return true; }

SFNode X3DComposedGeometryNode::getDefaultCoord() { return nullptr; }

const std::vector<std::string> &
X3DComposedGeometryNode::acceptableCoordNodeTypes() {
  static const std::vector<std::string> types = {"X3DCoordinateNode"};
  return types;
}

void X3DComposedGeometryNode::setCoord(const SFNode &value) { _coord = value; }

void X3DComposedGeometryNode::setCoord(SFNode &&value) {
  _coord = std::move(value);
}

SFNode X3DComposedGeometryNode::getDefaultFogCoord() { return nullptr; }

const std::vector<std::string> &
X3DComposedGeometryNode::acceptableFogCoordNodeTypes() {
  static const std::vector<std::string> types = {"FogCoordinate"};
  return types;
}

void X3DComposedGeometryNode::setFogCoord(const SFNode &value) {
  _fogCoord = value;
}

void X3DComposedGeometryNode::setFogCoord(SFNode &&value) {
  _fogCoord = std::move(value);
}

SFNode X3DComposedGeometryNode::getDefaultNormal() { return nullptr; }

const std::vector<std::string> &
X3DComposedGeometryNode::acceptableNormalNodeTypes() {
  static const std::vector<std::string> types = {"X3DNormalNode"};
  return types;
}

void X3DComposedGeometryNode::setNormal(const SFNode &value) {
  _normal = value;
}

void X3DComposedGeometryNode::setNormal(SFNode &&value) {
  _normal = std::move(value);
}

SFBool X3DComposedGeometryNode::getDefaultNormalPerVertex() { return true; }

SFBool X3DComposedGeometryNode::getDefaultSolid() { return true; }

SFNode X3DComposedGeometryNode::getDefaultTangent() { return nullptr; }

const std::vector<std::string> &
X3DComposedGeometryNode::acceptableTangentNodeTypes() {
  static const std::vector<std::string> types = {"X3DTangentNode"};
  return types;
}

void X3DComposedGeometryNode::setTangent(const SFNode &value) {
  _tangent = value;
}

void X3DComposedGeometryNode::setTangent(SFNode &&value) {
  _tangent = std::move(value);
}

SFNode X3DComposedGeometryNode::getDefaultTexCoord() { return nullptr; }

const std::vector<std::string> &
X3DComposedGeometryNode::acceptableTexCoordNodeTypes() {
  static const std::vector<std::string> types = {
      "X3DSingleTextureCoordinateNode", "MultiTextureCoordinate"};
  return types;
}

void X3DComposedGeometryNode::setTexCoord(const SFNode &value) {
  _texCoord = value;
}

void X3DComposedGeometryNode::setTexCoord(SFNode &&value) {
  _texCoord = std::move(value);
}

std::string X3DComposedGeometryNode::nodeTypeName() const {
  return "X3DComposedGeometryNode";
}

std::string X3DComposedGeometryNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DComposedGeometryNode::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &X3DComposedGeometryNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "attrib", X3DFieldType::MFNode, AccessType::InputOutput, "attrib",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).getAttrib());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setAttrib(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).getAttrib(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "ccw", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DComposedGeometryNode>(n).getCcw());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setCcwUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).getCcw(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFNode, AccessType::InputOutput, "color",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setColor(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).getColor(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "colorPerVertex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).getColorPerVertex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setColorPerVertexUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DComposedGeometryNode>(n).getColorPerVertex(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "coord", X3DFieldType::SFNode, AccessType::InputOutput, "coord",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).getCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setCoord(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).getCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fogCoord", X3DFieldType::SFNode, AccessType::InputOutput, "fogCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).getFogCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setFogCoord(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).getFogCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DComposedGeometryNode>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normal", X3DFieldType::SFNode, AccessType::InputOutput, "normal",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).getNormal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setNormal(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).getNormal(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normalPerVertex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).getNormalPerVertex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setNormalPerVertexUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DComposedGeometryNode>(n).getNormalPerVertex(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setSolidUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).getSolid(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "tangent", X3DFieldType::SFNode, AccessType::InputOutput, "tangent",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).getTangent());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setTangent(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).getTangent(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "texCoord", X3DFieldType::SFNode, AccessType::InputOutput, "texCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).getTexCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).setTexCoord(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).getTexCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DComposedGeometryNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DComposedGeometryNode>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DComposedGeometryNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

} // namespace x3d::nodes
