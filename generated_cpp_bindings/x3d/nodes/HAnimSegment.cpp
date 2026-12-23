#include "x3d/nodes/HAnimSegment.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

HAnimSegment::HAnimSegment()
    : _centerOfMass{getDefaultCenterOfMass()}, _coord{getDefaultCoord()},
      _description{}, _displacers{}, _mass{getDefaultMass()},
      _momentsOfInertia{getDefaultMomentsOfInertia()}, _name{} {}

HAnimSegment::~HAnimSegment() {
  releaseNodeRefs(_coord);
  releaseNodeRefs(_displacers);
}

std::string HAnimSegment::getContainerFieldType() {
  return "containerFieldChoicesHAnimSegment";
}

SFVec3f HAnimSegment::getDefaultCenterOfMass() { return SFVec3f{0, 0, 0}; }

SFNode HAnimSegment::getDefaultCoord() { return nullptr; }

const std::vector<std::string> &HAnimSegment::acceptableCoordNodeTypes() {
  static const std::vector<std::string> types = {"Coordinate",
                                                 "CoordinateDouble"};
  return types;
}

void HAnimSegment::setCoord(const SFNode &value) { _coord = value; }

void HAnimSegment::setCoord(SFNode &&value) { _coord = std::move(value); }

void HAnimSegment::setDescription(const SFString &value) {
  _description = value;
}

void HAnimSegment::setDescription(SFString &&value) {
  _description = std::move(value);
}

const std::vector<std::string> &HAnimSegment::acceptableDisplacersNodeTypes() {
  static const std::vector<std::string> types = {"HAnimDisplacer"};
  return types;
}

void HAnimSegment::setDisplacers(const MFNode &value) { _displacers = value; }

void HAnimSegment::setDisplacers(MFNode &&value) {
  _displacers = std::move(value);
}

SFFloat HAnimSegment::getDefaultMass() { return 0; }

void HAnimSegment::validateMass(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("mass must be at least 0");
}

void HAnimSegment::setMass(const SFFloat &value) {
  validateMass(value);
  setMassUnchecked(value);
}

void HAnimSegment::setMassUnchecked(const SFFloat &value) { _mass = value; }

MFFloat HAnimSegment::getDefaultMomentsOfInertia() {
  return std::vector<float>{0, 0, 0, 0, 0, 0, 0, 0, 0};
}

void HAnimSegment::validateMomentsOfInertia(const MFFloat &value) {
  for (const auto &v : value) {

    if (v < 0.0f)
      throw std::out_of_range("momentsOfInertia must be at least 0");
  }
}

void HAnimSegment::setMomentsOfInertia(const MFFloat &value) {
  validateMomentsOfInertia(value);
  setMomentsOfInertiaUnchecked(value);
}

void HAnimSegment::setMomentsOfInertiaUnchecked(const MFFloat &value) {
  _momentsOfInertia = value;
}

void HAnimSegment::setMomentsOfInertia(MFFloat &&value) {
  validateMomentsOfInertia(value);
  _momentsOfInertia = std::move(value);
}

void HAnimSegment::setName(const SFString &value) { _name = value; }

void HAnimSegment::setName(SFString &&value) { _name = std::move(value); }

std::string HAnimSegment::nodeTypeName() const { return "HAnimSegment"; }

std::string HAnimSegment::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion HAnimSegment::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &HAnimSegment::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(
        FieldInfo{"addChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "addChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<HAnimSegment>(n).X3DGroupingNode::onAddChildren(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimSegment>(n).X3DGroupingNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DGroupingNode::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const HAnimSegment>(n).X3DGroupingNode::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n)
                              .X3DGroupingNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DGroupingNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n)
                       .X3DGroupingNode::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimSegment>(n).X3DGroupingNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DGroupingNode::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const HAnimSegment>(n).X3DGroupingNode::getBboxSize(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "centerOfMass", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).getCenterOfMass());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).setCenterOfMass(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).getCenterOfMass(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimSegment>(n).X3DGroupingNode::getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DGroupingNode::setChildren(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const HAnimSegment>(n).X3DGroupingNode::getChildren(),
              &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "coord", X3DFieldType::SFNode, AccessType::InputOutput, "coord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).getCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).setCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).getCoord(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).setDescription(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "displacers", X3DFieldType::MFNode, AccessType::InputOutput,
        "displacers",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).getDisplacers());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).setDisplacers(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).getDisplacers(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "mass", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).getMass());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).setMassUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).getMass(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimSegment>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "momentsOfInertia", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimSegment>(n).getMomentsOfInertia());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).setMomentsOfInertiaUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).getMomentsOfInertia(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).setName(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).getName(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"removeChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "removeChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<HAnimSegment>(n).X3DGroupingNode::onRemoveChildren(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimSegment>(n).X3DGroupingNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DGroupingNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const HAnimSegment>(n).X3DGroupingNode::getVisible(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSegment>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSegment>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSegment>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void HAnimSegment::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void HAnimSegment::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesMass(getMass(), nodeTypeName(), getDEF(), out);

  checkRangesMomentsOfInertia(getMomentsOfInertia(), nodeTypeName(), getDEF(),
                              out);
}

void HAnimSegment::checkRangesMass(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "mass",
        x3d::core::rangeDetail("mass", value, "must be at least 0")});
}

void HAnimSegment::checkRangesMomentsOfInertia(
    const MFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "momentsOfInertia",
          x3d::core::rangeDetail("momentsOfInertia", v, "must be at least 0")});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createHAnimSegment() {
  return std::make_shared<HAnimSegment>();
}

static void cloneFields(const HAnimSegment &src, HAnimSegment &dst,
                        Remap &remap) {
  dst.X3DGroupingNode::setBboxCenterUnchecked(
      src.X3DGroupingNode::getBboxCenter());
  dst.X3DGroupingNode::setBboxDisplay(src.X3DGroupingNode::getBboxDisplay());
  dst.X3DGroupingNode::setBboxSizeUnchecked(src.X3DGroupingNode::getBboxSize());
  dst.setCenterOfMass(src.getCenterOfMass());
  dst.X3DGroupingNode::setChildren(remap(src.X3DGroupingNode::getChildren()));
  dst.setCoord(remap(src.getCoord()));
  dst.setDescription(src.getDescription());
  dst.setDisplacers(remap(src.getDisplacers()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setMassUnchecked(src.getMass());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.shareMomentsOfInertia(src);
  dst.setName(src.getName());
  dst.X3DGroupingNode::setVisible(src.X3DGroupingNode::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneHAnimSegment(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(HAnimSegment))
    return nullptr;
  auto dst = std::make_shared<HAnimSegment>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const HAnimSegment>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
