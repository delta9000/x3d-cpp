#include "x3d/nodes/NurbsSurfaceInterpolator.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

NurbsSurfaceInterpolator::NurbsSurfaceInterpolator() noexcept
    : _controlPoint{getDefaultControlPoint()}, _normal_changed{},
      _position_changed{}, _uDimension{getDefaultUDimension()}, _uKnot{},
      _uOrder{getDefaultUOrder()}, _vDimension{getDefaultVDimension()},
      _vKnot{}, _vOrder{getDefaultVOrder()}, _weight{} {}

NurbsSurfaceInterpolator::~NurbsSurfaceInterpolator() {
  releaseNodeRefs(_controlPoint);
}

std::string NurbsSurfaceInterpolator::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFNode NurbsSurfaceInterpolator::getDefaultControlPoint() { return nullptr; }

const std::vector<std::string> &
NurbsSurfaceInterpolator::acceptableControlPointNodeTypes() {
  static const std::vector<std::string> types = {"Coordinate",
                                                 "CoordinateDouble"};
  return types;
}

void NurbsSurfaceInterpolator::setControlPoint(const SFNode &value) {
  _controlPoint = value;
}

void NurbsSurfaceInterpolator::setControlPoint(SFNode &&value) {
  _controlPoint = std::move(value);
}

void NurbsSurfaceInterpolator::onSet_fraction(const SFVec2f &value) {
  if (_onSet_fractionHandler)
    _onSet_fractionHandler(value);
}

void NurbsSurfaceInterpolator::setOnSet_fractionHandler(
    std::function<void(const SFVec2f &)> handler) {
  _onSet_fractionHandler = std::move(handler);
}

SFInt32 NurbsSurfaceInterpolator::getDefaultUDimension() { return 0; }

void NurbsSurfaceInterpolator::setUKnotUnchecked(const MFDouble &value) {
  _uKnot = value;
}

SFInt32 NurbsSurfaceInterpolator::getDefaultUOrder() { return 3; }

SFInt32 NurbsSurfaceInterpolator::getDefaultVDimension() { return 0; }

void NurbsSurfaceInterpolator::setVKnotUnchecked(const MFDouble &value) {
  _vKnot = value;
}

SFInt32 NurbsSurfaceInterpolator::getDefaultVOrder() { return 3; }

void NurbsSurfaceInterpolator::setWeight(const MFDouble &value) {
  _weight = value;
}

void NurbsSurfaceInterpolator::setWeight(MFDouble &&value) {
  _weight = std::move(value);
}

std::string NurbsSurfaceInterpolator::nodeTypeName() const {
  return "NurbsSurfaceInterpolator";
}

std::string NurbsSurfaceInterpolator::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion NurbsSurfaceInterpolator::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &NurbsSurfaceInterpolator::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "controlPoint", X3DFieldType::SFNode, AccessType::InputOutput,
        "controlPoint",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).getControlPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).setControlPoint(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsSurfaceInterpolator>(n).getControlPoint(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSurfaceInterpolator>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "normal_changed", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).getNormal_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).emitNormal_changed(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsSurfaceInterpolator>(n).getNormal_changed(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "position_changed", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSurfaceInterpolator>(n)
                              .getPosition_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).emitPosition_changed(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n)
                       .getPosition_changed(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_fraction", X3DFieldType::SFVec2f, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).onSet_fraction(
              std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).getUDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).setUDimensionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n).getUDimension(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uKnot", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).getUKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).setUKnotUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n).getUKnot(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uOrder", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).getUOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).setUOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n).getUOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).getVDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).setVDimensionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n).getVDimension(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vKnot", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).getVKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).setVKnotUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n).getVKnot(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vOrder", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).getVOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).setVOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n).getVOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "weight", X3DFieldType::MFDouble, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).getWeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).setWeight(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n).getWeight(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getDEF(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getUSE(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSurfaceInterpolator>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsSurfaceInterpolator>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void NurbsSurfaceInterpolator::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void NurbsSurfaceInterpolator::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesUDimension(getUDimension(), nodeTypeName(), getDEF(), out);

  checkRangesUOrder(getUOrder(), nodeTypeName(), getDEF(), out);

  checkRangesVDimension(getVDimension(), nodeTypeName(), getDEF(), out);

  checkRangesVOrder(getVOrder(), nodeTypeName(), getDEF(), out);
}

void NurbsSurfaceInterpolator::checkRangesUDimension(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "uDimension",
        x3d::core::rangeDetail("uDimension", value, "must be at least 0")});
}

void NurbsSurfaceInterpolator::checkRangesUOrder(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 2)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "uOrder",
        x3d::core::rangeDetail("uOrder", value, "must be at least 2")});
}

void NurbsSurfaceInterpolator::checkRangesVDimension(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "vDimension",
        x3d::core::rangeDetail("vDimension", value, "must be at least 0")});
}

void NurbsSurfaceInterpolator::checkRangesVOrder(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 2)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "vOrder",
        x3d::core::rangeDetail("vOrder", value, "must be at least 2")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createNurbsSurfaceInterpolator() {
  return std::make_shared<NurbsSurfaceInterpolator>();
}

static void cloneFields(const NurbsSurfaceInterpolator &src,
                        NurbsSurfaceInterpolator &dst, Remap &remap) {
  dst.setControlPoint(remap(src.getControlPoint()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitNormal_changed(src.getNormal_changed());
  dst.emitPosition_changed(src.getPosition_changed());
  dst.setUDimensionUnchecked(src.getUDimension());
  dst.shareUKnot(src);
  dst.setUOrderUnchecked(src.getUOrder());
  dst.setVDimensionUnchecked(src.getVDimension());
  dst.shareVKnot(src);
  dst.setVOrderUnchecked(src.getVOrder());
  dst.shareWeight(src);
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneNurbsSurfaceInterpolator(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(NurbsSurfaceInterpolator))
    return nullptr;
  auto dst = std::make_shared<NurbsSurfaceInterpolator>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const NurbsSurfaceInterpolator>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
