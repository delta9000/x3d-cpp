#include "x3d/nodes/NurbsTrimmedSurface.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

NurbsTrimmedSurface::NurbsTrimmedSurface() noexcept : _trimmingContour{} {}

NurbsTrimmedSurface::~NurbsTrimmedSurface() {
  releaseNodeRefs(_trimmingContour);
}

std::string NurbsTrimmedSurface::getContainerFieldType() {
  return "xs:NMTOKEN";
}

const std::vector<std::string> &
NurbsTrimmedSurface::acceptableAddTrimmingContourNodeTypes() {
  static const std::vector<std::string> types = {"Contour2D"};
  return types;
}

void NurbsTrimmedSurface::onAddTrimmingContour(const MFNode &value) {
  if (_onAddTrimmingContourHandler)
    _onAddTrimmingContourHandler(value);
}

void NurbsTrimmedSurface::setOnAddTrimmingContourHandler(
    std::function<void(const MFNode &)> handler) {
  _onAddTrimmingContourHandler = std::move(handler);
}

const std::vector<std::string> &
NurbsTrimmedSurface::acceptableRemoveTrimmingContourNodeTypes() {
  static const std::vector<std::string> types = {"Contour2D"};
  return types;
}

void NurbsTrimmedSurface::onRemoveTrimmingContour(const MFNode &value) {
  if (_onRemoveTrimmingContourHandler)
    _onRemoveTrimmingContourHandler(value);
}

void NurbsTrimmedSurface::setOnRemoveTrimmingContourHandler(
    std::function<void(const MFNode &)> handler) {
  _onRemoveTrimmingContourHandler = std::move(handler);
}

const std::vector<std::string> &
NurbsTrimmedSurface::acceptableTrimmingContourNodeTypes() {
  static const std::vector<std::string> types = {"Contour2D"};
  return types;
}

void NurbsTrimmedSurface::setTrimmingContour(const MFNode &value) {
  _trimmingContour = value;
}

void NurbsTrimmedSurface::setTrimmingContour(MFNode &&value) {
  _trimmingContour = std::move(value);
}

std::string NurbsTrimmedSurface::nodeTypeName() const {
  return "NurbsTrimmedSurface";
}

std::string NurbsTrimmedSurface::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion NurbsTrimmedSurface::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &NurbsTrimmedSurface::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(
        FieldInfo{"addTrimmingContour", X3DFieldType::MFNode,
                  AccessType::InputOnly, "addTrimmingContour",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<NurbsTrimmedSurface>(n).onAddTrimmingContour(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "controlPoint", X3DFieldType::SFNode, AccessType::InputOutput,
        "controlPoint",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getControlPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setControlPoint(
                  std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getControlPoint(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"removeTrimmingContour", X3DFieldType::MFNode,
                  AccessType::InputOnly, "removeTrimmingContour",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<NurbsTrimmedSurface>(n).onRemoveTrimmingContour(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setSolidUnchecked(
                  std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getSolid(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "texCoord", X3DFieldType::SFNode, AccessType::InputOutput, "texCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getTexCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setTexCoord(
                  std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getTexCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "trimmingContour", X3DFieldType::MFNode, AccessType::InputOutput,
        "trimmingContour",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTrimmedSurface>(n).getTrimmingContour());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n).setTrimmingContour(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n).getTrimmingContour(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uClosed", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getUClosed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setUClosedUnchecked(
                  std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getUClosed(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getUDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setUDimensionUnchecked(
                  std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getUDimension(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uKnot", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getUKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setUKnotUnchecked(
                  std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getUKnot(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uOrder", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getUOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setUOrderUnchecked(
                  std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getUOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uTessellation", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getUTessellation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setUTessellation(
                  std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getUTessellation(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vClosed", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getVClosed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setVClosedUnchecked(
                  std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getVClosed(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getVDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setVDimensionUnchecked(
                  std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getVDimension(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vKnot", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getVKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setVKnotUnchecked(
                  std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getVKnot(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vOrder", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getVOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setVOrderUnchecked(
                  std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getVOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vTessellation", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getVTessellation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setVTessellation(
                  std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getVTessellation(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "weight", X3DFieldType::MFDouble, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTrimmedSurface>(n)
                              .X3DNurbsSurfaceGeometryNode::getWeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n)
              .X3DNurbsSurfaceGeometryNode::setWeightUnchecked(
                  std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n)
                       .X3DNurbsSurfaceGeometryNode::getWeight(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTrimmedSurface>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTrimmedSurface>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void NurbsTrimmedSurface::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void NurbsTrimmedSurface::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  X3DNurbsSurfaceGeometryNode::checkRangesUDimension(
      X3DNurbsSurfaceGeometryNode::getUDimension(), nodeTypeName(), getDEF(),
      out);

  X3DNurbsSurfaceGeometryNode::checkRangesUOrder(
      X3DNurbsSurfaceGeometryNode::getUOrder(), nodeTypeName(), getDEF(), out);

  X3DNurbsSurfaceGeometryNode::checkRangesVDimension(
      X3DNurbsSurfaceGeometryNode::getVDimension(), nodeTypeName(), getDEF(),
      out);

  X3DNurbsSurfaceGeometryNode::checkRangesVOrder(
      X3DNurbsSurfaceGeometryNode::getVOrder(), nodeTypeName(), getDEF(), out);

  X3DNurbsSurfaceGeometryNode::checkRangesWeight(
      X3DNurbsSurfaceGeometryNode::getWeight(), nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createNurbsTrimmedSurface() {
  return std::make_shared<NurbsTrimmedSurface>();
}

static void cloneFields(const NurbsTrimmedSurface &src,
                        NurbsTrimmedSurface &dst, Remap &remap) {
  dst.X3DNurbsSurfaceGeometryNode::setControlPoint(
      remap(src.X3DNurbsSurfaceGeometryNode::getControlPoint()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DNurbsSurfaceGeometryNode::setSolidUnchecked(
      src.X3DNurbsSurfaceGeometryNode::getSolid());
  dst.X3DNurbsSurfaceGeometryNode::setTexCoord(
      remap(src.X3DNurbsSurfaceGeometryNode::getTexCoord()));
  dst.setTrimmingContour(remap(src.getTrimmingContour()));
  dst.X3DNurbsSurfaceGeometryNode::setUClosedUnchecked(
      src.X3DNurbsSurfaceGeometryNode::getUClosed());
  dst.X3DNurbsSurfaceGeometryNode::setUDimensionUnchecked(
      src.X3DNurbsSurfaceGeometryNode::getUDimension());
  dst.X3DNurbsSurfaceGeometryNode::setUKnotUnchecked(
      src.X3DNurbsSurfaceGeometryNode::getUKnot());
  dst.X3DNurbsSurfaceGeometryNode::setUOrderUnchecked(
      src.X3DNurbsSurfaceGeometryNode::getUOrder());
  dst.X3DNurbsSurfaceGeometryNode::setUTessellation(
      src.X3DNurbsSurfaceGeometryNode::getUTessellation());
  dst.X3DNurbsSurfaceGeometryNode::setVClosedUnchecked(
      src.X3DNurbsSurfaceGeometryNode::getVClosed());
  dst.X3DNurbsSurfaceGeometryNode::setVDimensionUnchecked(
      src.X3DNurbsSurfaceGeometryNode::getVDimension());
  dst.X3DNurbsSurfaceGeometryNode::setVKnotUnchecked(
      src.X3DNurbsSurfaceGeometryNode::getVKnot());
  dst.X3DNurbsSurfaceGeometryNode::setVOrderUnchecked(
      src.X3DNurbsSurfaceGeometryNode::getVOrder());
  dst.X3DNurbsSurfaceGeometryNode::setVTessellation(
      src.X3DNurbsSurfaceGeometryNode::getVTessellation());
  dst.X3DNurbsSurfaceGeometryNode::setWeightUnchecked(
      src.X3DNurbsSurfaceGeometryNode::getWeight());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneNurbsTrimmedSurface(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(NurbsTrimmedSurface))
    return nullptr;
  auto dst = std::make_shared<NurbsTrimmedSurface>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const NurbsTrimmedSurface>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
