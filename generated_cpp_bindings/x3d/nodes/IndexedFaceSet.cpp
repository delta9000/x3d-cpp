#include "x3d/nodes/IndexedFaceSet.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

IndexedFaceSet::IndexedFaceSet() noexcept
    : _colorIndex{}, _convex{getDefaultConvex()}, _coordIndex{},
      _creaseAngle{getDefaultCreaseAngle()}, _normalIndex{}, _texCoordIndex{} {}

IndexedFaceSet::~IndexedFaceSet() = default;

std::string IndexedFaceSet::getContainerFieldType() { return "xs:NMTOKEN"; }

void IndexedFaceSet::setColorIndexUnchecked(const MFInt32 &value) {
  _colorIndex = value;
}

SFBool IndexedFaceSet::getDefaultConvex() { return true; }

void IndexedFaceSet::setCoordIndexUnchecked(const MFInt32 &value) {
  _coordIndex = value;
}

SFFloat IndexedFaceSet::getDefaultCreaseAngle() { return 0; }

void IndexedFaceSet::setNormalIndexUnchecked(const MFInt32 &value) {
  _normalIndex = value;
}

void IndexedFaceSet::onSet_colorIndex(const MFInt32 &value) {
  if (_onSet_colorIndexHandler)
    _onSet_colorIndexHandler(value);
}

void IndexedFaceSet::setOnSet_colorIndexHandler(
    std::function<void(const MFInt32 &)> handler) {
  _onSet_colorIndexHandler = std::move(handler);
}

void IndexedFaceSet::onSet_coordIndex(const MFInt32 &value) {
  if (_onSet_coordIndexHandler)
    _onSet_coordIndexHandler(value);
}

void IndexedFaceSet::setOnSet_coordIndexHandler(
    std::function<void(const MFInt32 &)> handler) {
  _onSet_coordIndexHandler = std::move(handler);
}

void IndexedFaceSet::onSet_normalIndex(const MFInt32 &value) {
  if (_onSet_normalIndexHandler)
    _onSet_normalIndexHandler(value);
}

void IndexedFaceSet::setOnSet_normalIndexHandler(
    std::function<void(const MFInt32 &)> handler) {
  _onSet_normalIndexHandler = std::move(handler);
}

void IndexedFaceSet::onSet_texCoordIndex(const MFInt32 &value) {
  if (_onSet_texCoordIndexHandler)
    _onSet_texCoordIndexHandler(value);
}

void IndexedFaceSet::setOnSet_texCoordIndexHandler(
    std::function<void(const MFInt32 &)> handler) {
  _onSet_texCoordIndexHandler = std::move(handler);
}

void IndexedFaceSet::setTexCoordIndexUnchecked(const MFInt32 &value) {
  _texCoordIndex = value;
}

std::string IndexedFaceSet::nodeTypeName() const { return "IndexedFaceSet"; }

std::string IndexedFaceSet::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion IndexedFaceSet::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &IndexedFaceSet::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "attrib", X3DFieldType::MFNode, AccessType::InputOutput, "attrib",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n)
                              .X3DComposedGeometryNode::getAttrib());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DComposedGeometryNode::setAttrib(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n)
                       .X3DComposedGeometryNode::getAttrib(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "ccw", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n)
                              .X3DComposedGeometryNode::getCcw());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DComposedGeometryNode::setCcwUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n)
                       .X3DComposedGeometryNode::getCcw(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFNode, AccessType::InputOutput, "color",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n)
                              .X3DComposedGeometryNode::getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DComposedGeometryNode::setColor(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n)
                       .X3DComposedGeometryNode::getColor(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "colorIndex", X3DFieldType::MFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n).getColorIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).setColorIndexUnchecked(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).getColorIndex(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "colorPerVertex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n)
                              .X3DComposedGeometryNode::getColorPerVertex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n)
              .X3DComposedGeometryNode::setColorPerVertexUnchecked(
                  std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n)
                       .X3DComposedGeometryNode::getColorPerVertex(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "convex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n).getConvex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).setConvexUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).getConvex(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "coord", X3DFieldType::SFNode, AccessType::InputOutput, "coord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n)
                              .X3DComposedGeometryNode::getCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DComposedGeometryNode::setCoord(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n)
                       .X3DComposedGeometryNode::getCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "coordIndex", X3DFieldType::MFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n).getCoordIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).setCoordIndexUnchecked(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).getCoordIndex(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "creaseAngle", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n).getCreaseAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).setCreaseAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).getCreaseAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fogCoord", X3DFieldType::SFNode, AccessType::InputOutput, "fogCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n)
                              .X3DComposedGeometryNode::getFogCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DComposedGeometryNode::setFogCoord(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n)
                       .X3DComposedGeometryNode::getFogCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IndexedFaceSet>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normal", X3DFieldType::SFNode, AccessType::InputOutput, "normal",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n)
                              .X3DComposedGeometryNode::getNormal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DComposedGeometryNode::setNormal(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n)
                       .X3DComposedGeometryNode::getNormal(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normalIndex", X3DFieldType::MFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n).getNormalIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).setNormalIndexUnchecked(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).getNormalIndex(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normalPerVertex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n)
                              .X3DComposedGeometryNode::getNormalPerVertex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n)
              .X3DComposedGeometryNode::setNormalPerVertexUnchecked(
                  std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n)
                       .X3DComposedGeometryNode::getNormalPerVertex(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{"set_colorIndex", X3DFieldType::MFInt32,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<IndexedFaceSet>(n).onSet_colorIndex(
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
                            nodeCast<IndexedFaceSet>(n).onSet_coordIndex(
                                std::any_cast<MFInt32>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{"set_normalIndex", X3DFieldType::MFInt32,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<IndexedFaceSet>(n).onSet_normalIndex(
                                std::any_cast<MFInt32>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{"set_texCoordIndex", X3DFieldType::MFInt32,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<IndexedFaceSet>(n).onSet_texCoordIndex(
                                std::any_cast<MFInt32>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const IndexedFaceSet>(n)
                                        .X3DComposedGeometryNode::getSolid());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<IndexedFaceSet>(n)
                        .X3DComposedGeometryNode::setSolidUnchecked(
                            std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const IndexedFaceSet>(n)
                                 .X3DComposedGeometryNode::getSolid(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "tangent", X3DFieldType::SFNode, AccessType::InputOutput, "tangent",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n)
                              .X3DComposedGeometryNode::getTangent());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DComposedGeometryNode::setTangent(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n)
                       .X3DComposedGeometryNode::getTangent(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "texCoord", X3DFieldType::SFNode, AccessType::InputOutput, "texCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n)
                              .X3DComposedGeometryNode::getTexCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DComposedGeometryNode::setTexCoord(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n)
                       .X3DComposedGeometryNode::getTexCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "texCoordIndex", X3DFieldType::MFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n).getTexCoordIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).setTexCoordIndexUnchecked(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).getTexCoordIndex(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IndexedFaceSet>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IndexedFaceSet>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IndexedFaceSet>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IndexedFaceSet>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IndexedFaceSet>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void IndexedFaceSet::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void IndexedFaceSet::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesColorIndex(getColorIndex(), nodeTypeName(), getDEF(), out);

  checkRangesCoordIndex(getCoordIndex(), nodeTypeName(), getDEF(), out);

  checkRangesCreaseAngle(getCreaseAngle(), nodeTypeName(), getDEF(), out);

  checkRangesNormalIndex(getNormalIndex(), nodeTypeName(), getDEF(), out);

  checkRangesTexCoordIndex(getTexCoordIndex(), nodeTypeName(), getDEF(), out);
}

void IndexedFaceSet::checkRangesColorIndex(const MFInt32 &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < -1)
      out.push_back(RangeDiagnostic{nodeType, defName, "colorIndex",
                                    "colorIndex below minimum of -1"});
  }
}

void IndexedFaceSet::checkRangesCoordIndex(const MFInt32 &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < -1)
      out.push_back(RangeDiagnostic{nodeType, defName, "coordIndex",
                                    "coordIndex below minimum of -1"});
  }
}

void IndexedFaceSet::checkRangesCreaseAngle(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "creaseAngle",
                                  "creaseAngle below minimum of 0"});
}

void IndexedFaceSet::checkRangesNormalIndex(const MFInt32 &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < -1)
      out.push_back(RangeDiagnostic{nodeType, defName, "normalIndex",
                                    "normalIndex below minimum of -1"});
  }
}

void IndexedFaceSet::checkRangesTexCoordIndex(
    const MFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < -1)
      out.push_back(RangeDiagnostic{nodeType, defName, "texCoordIndex",
                                    "texCoordIndex below minimum of -1"});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createIndexedFaceSet() {
  return std::make_shared<IndexedFaceSet>();
}

static void cloneFields(const IndexedFaceSet &src, IndexedFaceSet &dst,
                        Remap &remap) {
  dst.X3DComposedGeometryNode::setAttrib(
      remap(src.X3DComposedGeometryNode::getAttrib()));
  dst.X3DComposedGeometryNode::setCcwUnchecked(
      src.X3DComposedGeometryNode::getCcw());
  dst.X3DComposedGeometryNode::setColor(
      remap(src.X3DComposedGeometryNode::getColor()));
  dst.setColorIndexUnchecked(src.getColorIndex());
  dst.X3DComposedGeometryNode::setColorPerVertexUnchecked(
      src.X3DComposedGeometryNode::getColorPerVertex());
  dst.setConvexUnchecked(src.getConvex());
  dst.X3DComposedGeometryNode::setCoord(
      remap(src.X3DComposedGeometryNode::getCoord()));
  dst.setCoordIndexUnchecked(src.getCoordIndex());
  dst.setCreaseAngleUnchecked(src.getCreaseAngle());
  dst.X3DComposedGeometryNode::setFogCoord(
      remap(src.X3DComposedGeometryNode::getFogCoord()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DComposedGeometryNode::setNormal(
      remap(src.X3DComposedGeometryNode::getNormal()));
  dst.setNormalIndexUnchecked(src.getNormalIndex());
  dst.X3DComposedGeometryNode::setNormalPerVertexUnchecked(
      src.X3DComposedGeometryNode::getNormalPerVertex());
  dst.X3DComposedGeometryNode::setSolidUnchecked(
      src.X3DComposedGeometryNode::getSolid());
  dst.X3DComposedGeometryNode::setTangent(
      remap(src.X3DComposedGeometryNode::getTangent()));
  dst.X3DComposedGeometryNode::setTexCoord(
      remap(src.X3DComposedGeometryNode::getTexCoord()));
  dst.setTexCoordIndexUnchecked(src.getTexCoordIndex());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneIndexedFaceSet(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(IndexedFaceSet))
    return nullptr;
  auto dst = std::make_shared<IndexedFaceSet>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const IndexedFaceSet>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
