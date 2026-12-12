#include "x3d/nodes/NurbsCurve.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

NurbsCurve::NurbsCurve() noexcept
    : _closed{getDefaultClosed()}, _controlPoint{getDefaultControlPoint()},
      _knot{}, _order{getDefaultOrder()},
      _tessellation{getDefaultTessellation()}, _weight{} {}

NurbsCurve::~NurbsCurve() { releaseNodeRefs(_controlPoint); }

std::string NurbsCurve::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool NurbsCurve::getDefaultClosed() { return false; }

SFNode NurbsCurve::getDefaultControlPoint() { return nullptr; }

const std::vector<std::string> &NurbsCurve::acceptableControlPointNodeTypes() {
  static const std::vector<std::string> types = {"Coordinate",
                                                 "CoordinateDouble"};
  return types;
}

void NurbsCurve::setControlPoint(const SFNode &value) { _controlPoint = value; }

void NurbsCurve::setControlPoint(SFNode &&value) {
  _controlPoint = std::move(value);
}

void NurbsCurve::setKnotUnchecked(const MFDouble &value) { _knot = value; }

SFInt32 NurbsCurve::getDefaultOrder() { return 3; }

SFInt32 NurbsCurve::getDefaultTessellation() { return 0; }

void NurbsCurve::validateWeight(const MFDouble &value) {
  for (const auto &v : value) {

    if (v <= 0)
      throw std::out_of_range("weight not above exclusive minimum of 0");
  }
}

void NurbsCurve::setWeight(const MFDouble &value) {
  validateWeight(value);
  setWeightUnchecked(value);
}

void NurbsCurve::setWeightUnchecked(const MFDouble &value) { _weight = value; }

void NurbsCurve::setWeight(MFDouble &&value) {
  validateWeight(value);
  _weight = std::move(value);
}

std::string NurbsCurve::nodeTypeName() const { return "NurbsCurve"; }

std::string NurbsCurve::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion NurbsCurve::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &NurbsCurve::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "closed", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).getClosed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).setClosedUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).getClosed(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "controlPoint", X3DFieldType::SFNode, AccessType::InputOutput,
        "controlPoint",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).getControlPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).setControlPoint(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).getControlPoint(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "knot", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).getKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).setKnotUnchecked(std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).getKnot(), &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "order", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).getOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).setOrderUnchecked(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).getOrder(), &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "tessellation", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).getTessellation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).setTessellation(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).getTessellation(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"weight", X3DFieldType::MFDouble, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const NurbsCurve>(n).getWeight());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<NurbsCurve>(n).setWeightUnchecked(
                        std::any_cast<MFDouble>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const NurbsCurve>(n).getWeight(),
                            &typeid(MFDouble)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsCurve>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsCurve>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsCurve>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void NurbsCurve::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void NurbsCurve::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesOrder(getOrder(), nodeTypeName(), getDEF(), out);

  checkRangesWeight(getWeight(), nodeTypeName(), getDEF(), out);
}

void NurbsCurve::checkRangesOrder(const SFInt32 &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out) {
  if (value < 2)
    out.push_back(RangeDiagnostic{nodeType, defName, "order",
                                  "order below minimum of 2"});
}

void NurbsCurve::checkRangesWeight(const MFDouble &value,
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
std::shared_ptr<X3DNode> createNurbsCurve() {
  return std::make_shared<NurbsCurve>();
}

static void cloneFields(const NurbsCurve &src, NurbsCurve &dst, Remap &remap) {
  dst.setClosedUnchecked(src.getClosed());
  dst.setControlPoint(remap(src.getControlPoint()));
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

SFNode cloneNurbsCurve(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(NurbsCurve))
    return nullptr;
  auto dst = std::make_shared<NurbsCurve>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const NurbsCurve>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
