#include "x3d/nodes/ArcClose2D.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

ArcClose2D::ArcClose2D() noexcept
    : _endAngle{getDefaultEndAngle()}, _radius{getDefaultRadius()},
      _solid{getDefaultSolid()}, _startAngle{getDefaultStartAngle()} {}

ArcClose2D::~ArcClose2D() = default;

std::string ArcClose2D::getContainerFieldType() { return "xs:NMTOKEN"; }

ClosureTypeChoices ArcClose2D::getDefaultClosureType() {
  return ClosureTypeChoices::PIE;
}

SFFloat ArcClose2D::getDefaultEndAngle() { return 1.570796f; }

SFFloat ArcClose2D::getDefaultRadius() { return 1; }

SFBool ArcClose2D::getDefaultSolid() { return false; }

SFFloat ArcClose2D::getDefaultStartAngle() { return 0; }

std::string ArcClose2D::nodeTypeName() const { return "ArcClose2D"; }

std::string ArcClose2D::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ArcClose2D::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &ArcClose2D::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "closureType", X3DFieldType::SFEnum, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).getClosureType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).setClosureTypeUnchecked(
              std::any_cast<ClosureTypeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const ArcClose2D>(n).getClosureType());
        },

        [](X3DNode &n, const std::string &s) {
          ClosureTypeChoices ev;
          if (from_string(s, ev))
            nodeCast<ArcClose2D>(n).setClosureTypeUnchecked(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).getClosureType(),
                  &typeid(ClosureTypeChoices)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<ClosureTypeChoices>::values)});

    t.push_back(FieldInfo{
        "endAngle", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).getEndAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).setEndAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).getEndAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radius", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).getRadius());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).setRadiusUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).getRadius(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).setSolidUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).getSolid(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "startAngle", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).getStartAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).setStartAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).getStartAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ArcClose2D>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ArcClose2D>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ArcClose2D>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ArcClose2D::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ArcClose2D::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesEndAngle(getEndAngle(), nodeTypeName(), getDEF(), out);

  checkRangesRadius(getRadius(), nodeTypeName(), getDEF(), out);

  checkRangesStartAngle(getStartAngle(), nodeTypeName(), getDEF(), out);
}

void ArcClose2D::checkRangesEndAngle(const SFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out) {
  if (value <= -6.2832f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "endAngle",
        x3d::core::rangeDetail("endAngle", value,
                               "must be greater than -6.2832")});
  if (value >= 6.2832f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "endAngle",
        x3d::core::rangeDetail("endAngle", value, "must be less than 6.2832")});
}

void ArcClose2D::checkRangesRadius(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out) {
  if (value <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "radius",
        x3d::core::rangeDetail("radius", value, "must be greater than 0")});
}

void ArcClose2D::checkRangesStartAngle(const SFFloat &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out) {
  if (value <= -6.2832f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "startAngle",
        x3d::core::rangeDetail("startAngle", value,
                               "must be greater than -6.2832")});
  if (value >= 6.2832f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "startAngle",
                        x3d::core::rangeDetail("startAngle", value,
                                               "must be less than 6.2832")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createArcClose2D() {
  return std::make_shared<ArcClose2D>();
}

static void cloneFields(const ArcClose2D &src, ArcClose2D &dst, Remap &remap) {
  dst.setClosureTypeUnchecked(src.getClosureType());
  dst.setEndAngleUnchecked(src.getEndAngle());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRadiusUnchecked(src.getRadius());
  dst.setSolidUnchecked(src.getSolid());
  dst.setStartAngleUnchecked(src.getStartAngle());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneArcClose2D(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ArcClose2D))
    return nullptr;
  auto dst = std::make_shared<ArcClose2D>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ArcClose2D>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
