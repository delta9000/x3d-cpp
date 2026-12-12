#include "x3d/nodes/NurbsTextureCoordinate.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

NurbsTextureCoordinate::NurbsTextureCoordinate() noexcept
    : _controlPoint{}, _uDimension{getDefaultUDimension()}, _uKnot{},
      _uOrder{getDefaultUOrder()}, _vDimension{getDefaultVDimension()},
      _vKnot{}, _vOrder{getDefaultVOrder()}, _weight{} {}

NurbsTextureCoordinate::~NurbsTextureCoordinate() = default;

std::string NurbsTextureCoordinate::getContainerFieldType() {
  return "xs:NMTOKEN";
}

void NurbsTextureCoordinate::setControlPoint(const MFVec2f &value) {
  _controlPoint = value;
}

void NurbsTextureCoordinate::setControlPoint(MFVec2f &&value) {
  _controlPoint = std::move(value);
}

SFInt32 NurbsTextureCoordinate::getDefaultUDimension() { return 0; }

void NurbsTextureCoordinate::setUKnotUnchecked(const MFDouble &value) {
  _uKnot = value;
}

SFInt32 NurbsTextureCoordinate::getDefaultUOrder() { return 3; }

SFInt32 NurbsTextureCoordinate::getDefaultVDimension() { return 0; }

void NurbsTextureCoordinate::setVKnotUnchecked(const MFDouble &value) {
  _vKnot = value;
}

SFInt32 NurbsTextureCoordinate::getDefaultVOrder() { return 3; }

void NurbsTextureCoordinate::validateWeight(const MFDouble &value) {
  for (const auto &v : value) {

    if (v <= 0)
      throw std::out_of_range("weight not above exclusive minimum of 0");
  }
}

void NurbsTextureCoordinate::setWeight(const MFDouble &value) {
  validateWeight(value);
  setWeightUnchecked(value);
}

void NurbsTextureCoordinate::setWeightUnchecked(const MFDouble &value) {
  _weight = value;
}

void NurbsTextureCoordinate::setWeight(MFDouble &&value) {
  validateWeight(value);
  _weight = std::move(value);
}

std::string NurbsTextureCoordinate::nodeTypeName() const {
  return "NurbsTextureCoordinate";
}

std::string NurbsTextureCoordinate::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion NurbsTextureCoordinate::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &NurbsTextureCoordinate::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "controlPoint", X3DFieldType::MFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).getControlPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).setControlPoint(
              std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).getControlPoint(),
                  &typeid(MFVec2f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).getUDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).setUDimensionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).getUDimension(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uKnot", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTextureCoordinate>(n).getUKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).setUKnotUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).getUKnot(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "uOrder", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).getUOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).setUOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).getUOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vDimension", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).getVDimension());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).setVDimensionUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).getVDimension(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vKnot", X3DFieldType::MFDouble, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsTextureCoordinate>(n).getVKnot());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).setVKnotUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).getVKnot(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vOrder", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).getVOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).setVOrderUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).getVOrder(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "weight", X3DFieldType::MFDouble, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).getWeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).setWeightUnchecked(
              std::any_cast<MFDouble>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).getWeight(),
                  &typeid(MFDouble)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsTextureCoordinate>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsTextureCoordinate>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void NurbsTextureCoordinate::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void NurbsTextureCoordinate::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesUDimension(getUDimension(), nodeTypeName(), getDEF(), out);

  checkRangesUOrder(getUOrder(), nodeTypeName(), getDEF(), out);

  checkRangesVDimension(getVDimension(), nodeTypeName(), getDEF(), out);

  checkRangesVOrder(getVOrder(), nodeTypeName(), getDEF(), out);

  checkRangesWeight(getWeight(), nodeTypeName(), getDEF(), out);
}

void NurbsTextureCoordinate::checkRangesUDimension(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{nodeType, defName, "uDimension",
                                  "uDimension below minimum of 0"});
}

void NurbsTextureCoordinate::checkRangesUOrder(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 2)
    out.push_back(RangeDiagnostic{nodeType, defName, "uOrder",
                                  "uOrder below minimum of 2"});
}

void NurbsTextureCoordinate::checkRangesVDimension(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{nodeType, defName, "vDimension",
                                  "vDimension below minimum of 0"});
}

void NurbsTextureCoordinate::checkRangesVOrder(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 2)
    out.push_back(RangeDiagnostic{nodeType, defName, "vOrder",
                                  "vOrder below minimum of 2"});
}

void NurbsTextureCoordinate::checkRangesWeight(
    const MFDouble &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v <= 0)
      out.push_back(RangeDiagnostic{nodeType, defName, "weight",
                                    "weight not above exclusive minimum of 0"});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createNurbsTextureCoordinate() {
  return std::make_shared<NurbsTextureCoordinate>();
}

static void cloneFields(const NurbsTextureCoordinate &src,
                        NurbsTextureCoordinate &dst, Remap &remap) {
  dst.setControlPoint(src.getControlPoint());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setUDimensionUnchecked(src.getUDimension());
  dst.setUKnotUnchecked(src.getUKnot());
  dst.setUOrderUnchecked(src.getUOrder());
  dst.setVDimensionUnchecked(src.getVDimension());
  dst.setVKnotUnchecked(src.getVKnot());
  dst.setVOrderUnchecked(src.getVOrder());
  dst.setWeightUnchecked(src.getWeight());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneNurbsTextureCoordinate(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(NurbsTextureCoordinate))
    return nullptr;
  auto dst = std::make_shared<NurbsTextureCoordinate>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const NurbsTextureCoordinate>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
