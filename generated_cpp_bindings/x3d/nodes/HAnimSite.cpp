#include "x3d/nodes/HAnimSite.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

HAnimSite::HAnimSite() noexcept
    : _center{getDefaultCenter()}, _coord{getDefaultCoord()}, _description{},
      _displacers{}, _meshVertexIndex{getDefaultMeshVertexIndex()}, _name{},
      _purpose{}, _rotation{getDefaultRotation()}, _scale{getDefaultScale()},
      _scaleOrientation{getDefaultScaleOrientation()},
      _translation{getDefaultTranslation()} {}

HAnimSite::~HAnimSite() {
  releaseNodeRefs(_coord);
  releaseNodeRefs(_displacers);
}

std::string HAnimSite::getContainerFieldType() {
  return "containerFieldChoicesHAnimSite";
}

SFVec3f HAnimSite::getDefaultCenter() { return SFVec3f{0, 0, 0}; }

SFNode HAnimSite::getDefaultCoord() { return nullptr; }

const std::vector<std::string> &HAnimSite::acceptableCoordNodeTypes() {
  static const std::vector<std::string> types = {"X3DCoordinateNode"};
  return types;
}

void HAnimSite::setCoord(const SFNode &value) { _coord = value; }

void HAnimSite::setCoord(SFNode &&value) { _coord = std::move(value); }

void HAnimSite::setDescription(const SFString &value) { _description = value; }

void HAnimSite::setDescription(SFString &&value) {
  _description = std::move(value);
}

const std::vector<std::string> &HAnimSite::acceptableDisplacersNodeTypes() {
  static const std::vector<std::string> types = {"HAnimDisplacer"};
  return types;
}

void HAnimSite::setDisplacers(const MFNode &value) { _displacers = value; }

void HAnimSite::setDisplacers(MFNode &&value) {
  _displacers = std::move(value);
}

SFInt32 HAnimSite::getDefaultMeshVertexIndex() { return -1; }

void HAnimSite::validateMeshVertexIndex(const SFInt32 &value) {
  if (value < -1)
    throw std::out_of_range("meshVertexIndex must be at least -1");
}

void HAnimSite::setMeshVertexIndex(const SFInt32 &value) {
  validateMeshVertexIndex(value);
  setMeshVertexIndexUnchecked(value);
}

void HAnimSite::setMeshVertexIndexUnchecked(const SFInt32 &value) {
  _meshVertexIndex = value;
}

void HAnimSite::setName(const SFString &value) { _name = value; }

void HAnimSite::setName(SFString &&value) { _name = std::move(value); }

void HAnimSite::setPurpose(const SFString &value) { _purpose = value; }

void HAnimSite::setPurpose(SFString &&value) { _purpose = std::move(value); }

SFRotation HAnimSite::getDefaultRotation() { return SFRotation{0, 0, 1, 0}; }

SFVec3f HAnimSite::getDefaultScale() { return SFVec3f{1, 1, 1}; }

void HAnimSite::validateScale(const SFVec3f &value) {
  if (value.x <= 0.0f)
    throw std::out_of_range("scale.x must be greater than 0");

  if (value.y <= 0.0f)
    throw std::out_of_range("scale.y must be greater than 0");

  if (value.z <= 0.0f)
    throw std::out_of_range("scale.z must be greater than 0");
}

void HAnimSite::setScale(const SFVec3f &value) {
  validateScale(value);
  setScaleUnchecked(value);
}

void HAnimSite::setScaleUnchecked(const SFVec3f &value) { _scale = value; }

void HAnimSite::setScale(SFVec3f &&value) {
  validateScale(value);
  _scale = std::move(value);
}

SFRotation HAnimSite::getDefaultScaleOrientation() {
  return SFRotation{0, 0, 1, 0};
}

SFVec3f HAnimSite::getDefaultTranslation() { return SFVec3f{0, 0, 0}; }

std::string HAnimSite::nodeTypeName() const { return "HAnimSite"; }

std::string HAnimSite::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion HAnimSite::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &HAnimSite::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(
        FieldInfo{"addChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "addChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<HAnimSite>(n).X3DGroupingNode::onAddChildren(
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
              nodeCast<const HAnimSite>(n).X3DGroupingNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DGroupingNode::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const HAnimSite>(n).X3DGroupingNode::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimSite>(n).X3DGroupingNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DGroupingNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const HAnimSite>(n).X3DGroupingNode::getBboxDisplay(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimSite>(n).X3DGroupingNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DGroupingNode::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).X3DGroupingNode::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setCenter(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getCenter(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimSite>(n).X3DGroupingNode::getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DGroupingNode::setChildren(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).X3DGroupingNode::getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "coord", X3DFieldType::SFNode, AccessType::InputOutput, "coord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setCoord(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getCoord(), &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setDescription(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "displacers", X3DFieldType::MFNode, AccessType::InputOutput,
        "displacers",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getDisplacers());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setDisplacers(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getDisplacers(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "meshVertexIndex", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getMeshVertexIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setMeshVertexIndexUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getMeshVertexIndex(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setName(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getName(), &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"removeChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "removeChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<HAnimSite>(n).X3DGroupingNode::onRemoveChildren(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "purpose", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getPurpose());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setPurpose(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getPurpose(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "rotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setRotation(std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scale", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setScaleUnchecked(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getScale(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scaleOrientation", X3DFieldType::SFRotation, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getScaleOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setScaleOrientation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getScaleOrientation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "translation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).getTranslation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).setTranslation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).getTranslation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimSite>(n).X3DGroupingNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DGroupingNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).X3DGroupingNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimSite>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimSite>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimSite>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void HAnimSite::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void HAnimSite::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesMeshVertexIndex(getMeshVertexIndex(), nodeTypeName(), getDEF(),
                             out);

  checkRangesScale(getScale(), nodeTypeName(), getDEF(), out);
}

void HAnimSite::checkRangesMeshVertexIndex(const SFInt32 &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < -1)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "meshVertexIndex",
                        x3d::core::rangeDetail("meshVertexIndex", value,
                                               "must be at least -1")});
}

void HAnimSite::checkRangesScale(const SFVec3f &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out) {
  if (value.x <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "scale",
        x3d::core::rangeDetail("scale.x", value.x, "must be greater than 0")});

  if (value.y <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "scale",
        x3d::core::rangeDetail("scale.y", value.y, "must be greater than 0")});

  if (value.z <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "scale",
        x3d::core::rangeDetail("scale.z", value.z, "must be greater than 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createHAnimSite() {
  return std::make_shared<HAnimSite>();
}

static void cloneFields(const HAnimSite &src, HAnimSite &dst, Remap &remap) {
  dst.X3DGroupingNode::setBboxCenterUnchecked(
      src.X3DGroupingNode::getBboxCenter());
  dst.X3DGroupingNode::setBboxDisplay(src.X3DGroupingNode::getBboxDisplay());
  dst.X3DGroupingNode::setBboxSizeUnchecked(src.X3DGroupingNode::getBboxSize());
  dst.setCenter(src.getCenter());
  dst.X3DGroupingNode::setChildren(remap(src.X3DGroupingNode::getChildren()));
  dst.setCoord(remap(src.getCoord()));
  dst.setDescription(src.getDescription());
  dst.setDisplacers(remap(src.getDisplacers()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMeshVertexIndexUnchecked(src.getMeshVertexIndex());
  dst.setName(src.getName());
  dst.setPurpose(src.getPurpose());
  dst.setRotation(src.getRotation());
  dst.setScaleUnchecked(src.getScale());
  dst.setScaleOrientation(src.getScaleOrientation());
  dst.setTranslation(src.getTranslation());
  dst.X3DGroupingNode::setVisible(src.X3DGroupingNode::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneHAnimSite(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(HAnimSite))
    return nullptr;
  auto dst = std::make_shared<HAnimSite>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const HAnimSite>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
