#include "x3d/nodes/NurbsCurve2D.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

NurbsCurve2D::NurbsCurve2D() noexcept
    : _closed{getDefaultClosed()}, _knot{}, _order{getDefaultOrder()},
      _tessellation{getDefaultTessellation()}, _weight{} {}

NurbsCurve2D::~NurbsCurve2D() = default;

std::string NurbsCurve2D::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool NurbsCurve2D::getDefaultClosed() { return false; }

void NurbsCurve2D::setKnotUnchecked(const MFDouble &value) { _knot = value; }

SFInt32 NurbsCurve2D::getDefaultOrder() { return 3; }

SFInt32 NurbsCurve2D::getDefaultTessellation() { return 0; }

void NurbsCurve2D::validateWeight(const MFDouble &value) {
  for (const auto &v : value) {

    if (v <= 0)
      throw std::out_of_range("weight not above exclusive minimum of 0");
  }
}

void NurbsCurve2D::setWeight(const MFDouble &value) {
  validateWeight(value);
  setWeightUnchecked(value);
}

void NurbsCurve2D::setWeightUnchecked(const MFDouble &value) {
  _weight = value;
}

void NurbsCurve2D::setWeight(MFDouble &&value) {
  validateWeight(value);
  _weight = std::move(value);
}

std::string NurbsCurve2D::nodeTypeName() const { return "NurbsCurve2D"; }

std::string NurbsCurve2D::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion NurbsCurve2D::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &NurbsCurve2D::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "closed", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).getClosed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).setClosedUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).getClosed(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "controlPoint", X3DFieldType::MFVec2d, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n)
                              .X3DNurbsControlCurveNode::getControlPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).X3DNurbsControlCurveNode::setControlPoint(
              std::any_cast<MFVec2d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n)
                       .X3DNurbsControlCurveNode::getControlPoint(),
                  &typeid(MFVec2d)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "knot", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).getKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).setKnotUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).getKnot(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsCurve2D>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "order", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).getOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).setOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).getOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "tessellation", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).getTessellation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).setTessellation(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).getTessellation(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "weight", X3DFieldType::MFDouble, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).getWeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).setWeightUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).getWeight(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve2D>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve2D>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve2D>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void NurbsCurve2D::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void NurbsCurve2D::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesOrder(getOrder(), nodeTypeName(), getDEF(), out);

  checkRangesWeight(getWeight(), nodeTypeName(), getDEF(), out);
}

void NurbsCurve2D::checkRangesOrder(const SFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out) {
  if (value < 2)
    out.push_back(RangeDiagnostic{nodeType, defName, "order",
                                  "order below minimum of 2"});
}

void NurbsCurve2D::checkRangesWeight(const MFDouble &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v <= 0)
      out.push_back(RangeDiagnostic{nodeType, defName, "weight",
                                    "weight not above exclusive minimum of 0"});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createNurbsCurve2D() {
  return std::make_shared<NurbsCurve2D>();
}

static void cloneFields(const NurbsCurve2D &src, NurbsCurve2D &dst,
                        Remap &remap) {
  dst.setClosedUnchecked(src.getClosed());
  dst.X3DNurbsControlCurveNode::setControlPoint(
      src.X3DNurbsControlCurveNode::getControlPoint());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setKnotUnchecked(src.getKnot());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setOrderUnchecked(src.getOrder());
  dst.setTessellation(src.getTessellation());
  dst.setWeightUnchecked(src.getWeight());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneNurbsCurve2D(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(NurbsCurve2D))
    return nullptr;
  auto dst = std::make_shared<NurbsCurve2D>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const NurbsCurve2D>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
