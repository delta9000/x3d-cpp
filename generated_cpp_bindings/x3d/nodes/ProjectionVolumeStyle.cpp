#include "x3d/nodes/ProjectionVolumeStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>

namespace x3d::nodes {
using namespace x3d::core;

ProjectionVolumeStyle::ProjectionVolumeStyle() noexcept
    : _intensityThreshold{getDefaultIntensityThreshold()} {}

ProjectionVolumeStyle::~ProjectionVolumeStyle() = default;

std::string ProjectionVolumeStyle::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFFloat ProjectionVolumeStyle::getDefaultIntensityThreshold() { return 0; }

void ProjectionVolumeStyle::validateIntensityThreshold(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("intensityThreshold must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("intensityThreshold must be at most 1");
}

void ProjectionVolumeStyle::setIntensityThreshold(const SFFloat &value) {
  validateIntensityThreshold(value);
  setIntensityThresholdUnchecked(value);
}

void ProjectionVolumeStyle::setIntensityThresholdUnchecked(
    const SFFloat &value) {
  _intensityThreshold = value;
}

ProjectionVolumeStyleTypeChoices ProjectionVolumeStyle::getDefaultType() {
  return ProjectionVolumeStyleTypeChoices::MAX;
}

std::string ProjectionVolumeStyle::nodeTypeName() const {
  return "ProjectionVolumeStyle";
}

std::string ProjectionVolumeStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ProjectionVolumeStyle::introducedIn() const {
  return X3DVersion{3, 3};
}

const FieldTable &ProjectionVolumeStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ProjectionVolumeStyle>(n)
                              .X3DVolumeRenderStyleNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProjectionVolumeStyle>(n)
              .X3DVolumeRenderStyleNode::setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProjectionVolumeStyle>(n)
                       .X3DVolumeRenderStyleNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "intensityThreshold", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ProjectionVolumeStyle>(n).getIntensityThreshold());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProjectionVolumeStyle>(n).setIntensityThresholdUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ProjectionVolumeStyle>(n).getIntensityThreshold(),
              &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProjectionVolumeStyle>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProjectionVolumeStyle>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "type", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ProjectionVolumeStyle>(n).getType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProjectionVolumeStyle>(n).setType(
              std::any_cast<ProjectionVolumeStyleTypeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const ProjectionVolumeStyle>(n).getType());
        },

        [](X3DNode &n, const std::string &s) {
          ProjectionVolumeStyleTypeChoices ev;
          if (from_string(s, ev))
            nodeCast<ProjectionVolumeStyle>(n).setType(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProjectionVolumeStyle>(n).getType(),
                  &typeid(ProjectionVolumeStyleTypeChoices)};
        },

        X3DVersion{3, 3},
        std::span<const char *const>(
            EnumTokens<ProjectionVolumeStyleTypeChoices>::values)});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProjectionVolumeStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProjectionVolumeStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProjectionVolumeStyle>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProjectionVolumeStyle>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ProjectionVolumeStyle>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ProjectionVolumeStyle>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ProjectionVolumeStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ProjectionVolumeStyle::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesIntensityThreshold(getIntensityThreshold(), nodeTypeName(),
                                getDEF(), out);
}

void ProjectionVolumeStyle::checkRangesIntensityThreshold(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "intensityThreshold",
                        x3d::core::rangeDetail("intensityThreshold", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "intensityThreshold",
                        x3d::core::rangeDetail("intensityThreshold", value,
                                               "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createProjectionVolumeStyle() {
  return std::make_shared<ProjectionVolumeStyle>();
}

static void cloneFields(const ProjectionVolumeStyle &src,
                        ProjectionVolumeStyle &dst, Remap &remap) {
  dst.X3DVolumeRenderStyleNode::setEnabled(
      src.X3DVolumeRenderStyleNode::getEnabled());
  dst.setIntensityThresholdUnchecked(src.getIntensityThreshold());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setType(src.getType());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneProjectionVolumeStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ProjectionVolumeStyle))
    return nullptr;
  auto dst = std::make_shared<ProjectionVolumeStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ProjectionVolumeStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
