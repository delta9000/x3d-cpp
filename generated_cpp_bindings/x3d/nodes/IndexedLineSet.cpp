#include "x3d/nodes/IndexedLineSet.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

IndexedLineSet::IndexedLineSet() noexcept
    : _attrib{}, _color{getDefaultColor()}, _colorIndex{},
      _colorPerVertex{getDefaultColorPerVertex()}, _coord{getDefaultCoord()},
      _coordIndex{}, _fogCoord{getDefaultFogCoord()},
      _normal{getDefaultNormal()} {}

IndexedLineSet::~IndexedLineSet() {
  releaseNodeRefs(_attrib);
  releaseNodeRefs(_color);
  releaseNodeRefs(_coord);
  releaseNodeRefs(_fogCoord);
  releaseNodeRefs(_normal);
}

std::string IndexedLineSet::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &IndexedLineSet::acceptableAttribNodeTypes() {
  static const std::vector<std::string> types = {"X3DVertexAttributeNode"};
  return types;
}

void IndexedLineSet::setAttrib(const MFNode &value) { _attrib = value; }

void IndexedLineSet::setAttrib(MFNode &&value) { _attrib = std::move(value); }

SFNode IndexedLineSet::getDefaultColor() { return nullptr; }

const std::vector<std::string> &IndexedLineSet::acceptableColorNodeTypes() {
  static const std::vector<std::string> types = {"X3DColorNode"};
  return types;
}

void IndexedLineSet::setColor(const SFNode &value) { _color = value; }

void IndexedLineSet::setColor(SFNode &&value) { _color = std::move(value); }

void IndexedLineSet::setColorIndexUnchecked(const MFInt32 &value) {
  _colorIndex = value;
}

SFBool IndexedLineSet::getDefaultColorPerVertex() { return true; }

SFNode IndexedLineSet::getDefaultCoord() { return nullptr; }

const std::vector<std::string> &IndexedLineSet::acceptableCoordNodeTypes() {
  static const std::vector<std::string> types = {"X3DCoordinateNode"};
  return types;
}

void IndexedLineSet::setCoord(const SFNode &value) { _coord = value; }

void IndexedLineSet::setCoord(SFNode &&value) { _coord = std::move(value); }

void IndexedLineSet::setCoordIndexUnchecked(const MFInt32 &value) {
  _coordIndex = value;
}

SFNode IndexedLineSet::getDefaultFogCoord() { return nullptr; }

const std::vector<std::string> &IndexedLineSet::acceptableFogCoordNodeTypes() {
  static const std::vector<std::string> types = {"FogCoordinate"};
  return types;
}

void IndexedLineSet::setFogCoord(const SFNode &value) { _fogCoord = value; }

void IndexedLineSet::setFogCoord(SFNode &&value) {
  _fogCoord = std::move(value);
}

SFNode IndexedLineSet::getDefaultNormal() { return nullptr; }

const std::vector<std::string> &IndexedLineSet::acceptableNormalNodeTypes() {
  static const std::vector<std::string> types = {"X3DNormalNode"};
  return types;
}

void IndexedLineSet::setNormal(const SFNode &value) { _normal = value; }

void IndexedLineSet::setNormal(SFNode &&value) { _normal = std::move(value); }

void IndexedLineSet::onSet_colorIndex(const MFInt32 &value) {
  if (_onSet_colorIndexHandler)
    _onSet_colorIndexHandler(value);
}

void IndexedLineSet::setOnSet_colorIndexHandler(
    std::function<void(const MFInt32 &)> handler) {
  _onSet_colorIndexHandler = std::move(handler);
}

void IndexedLineSet::onSet_coordIndex(const MFInt32 &value) {
  if (_onSet_coordIndexHandler)
    _onSet_coordIndexHandler(value);
}

void IndexedLineSet::setOnSet_coordIndexHandler(
    std::function<void(const MFInt32 &)> handler) {
  _onSet_coordIndexHandler = std::move(handler);
}

std::string IndexedLineSet::nodeTypeName() const { return "IndexedLineSet"; }

std::string IndexedLineSet::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion IndexedLineSet::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &IndexedLineSet::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "attrib", X3DFieldType::MFNode, AccessType::InputOutput, "attrib",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).getAttrib());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).setAttrib(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).getAttrib(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFNode, AccessType::InputOutput, "color",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).setColor(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).getColor(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "colorIndex", X3DFieldType::MFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).getColorIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).setColorIndexUnchecked(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).getColorIndex(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "colorPerVertex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IndexedLineSet>(n).getColorPerVertex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).setColorPerVertexUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).getColorPerVertex(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "coord", X3DFieldType::SFNode, AccessType::InputOutput, "coord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).getCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).setCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).getCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "coordIndex", X3DFieldType::MFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).getCoordIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).setCoordIndexUnchecked(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).getCoordIndex(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fogCoord", X3DFieldType::SFNode, AccessType::InputOutput, "fogCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).getFogCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).setFogCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).getFogCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IndexedLineSet>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normal", X3DFieldType::SFNode, AccessType::InputOutput, "normal",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).getNormal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).setNormal(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).getNormal(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{"set_colorIndex", X3DFieldType::MFInt32,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<IndexedLineSet>(n).onSet_colorIndex(
                                std::any_cast<MFInt32>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{"set_coordIndex", X3DFieldType::MFInt32,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<IndexedLineSet>(n).onSet_coordIndex(
                                std::any_cast<MFInt32>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IndexedLineSet>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedLineSet>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IndexedLineSet>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedLineSet>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedLineSet>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void IndexedLineSet::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void IndexedLineSet::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesColorIndex(getColorIndex(), nodeTypeName(), getDEF(), out);

  checkRangesCoordIndex(getCoordIndex(), nodeTypeName(), getDEF(), out);
}

void IndexedLineSet::checkRangesColorIndex(const MFInt32 &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < -1)
      out.push_back(RangeDiagnostic{nodeType, defName, "colorIndex",
                                    "colorIndex below minimum of -1"});
  }
}

void IndexedLineSet::checkRangesCoordIndex(const MFInt32 &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < -1)
      out.push_back(RangeDiagnostic{nodeType, defName, "coordIndex",
                                    "coordIndex below minimum of -1"});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createIndexedLineSet() {
  return std::make_shared<IndexedLineSet>();
}

static void cloneFields(const IndexedLineSet &src, IndexedLineSet &dst,
                        Remap &remap) {
  dst.setAttrib(remap(src.getAttrib()));
  dst.setColor(remap(src.getColor()));
  dst.setColorIndexUnchecked(src.getColorIndex());
  dst.setColorPerVertexUnchecked(src.getColorPerVertex());
  dst.setCoord(remap(src.getCoord()));
  dst.setCoordIndexUnchecked(src.getCoordIndex());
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

SFNode cloneIndexedLineSet(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(IndexedLineSet))
    return nullptr;
  auto dst = std::make_shared<IndexedLineSet>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const IndexedLineSet>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
