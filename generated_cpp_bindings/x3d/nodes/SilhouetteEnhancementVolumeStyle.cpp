#include "x3d/nodes/SilhouetteEnhancementVolumeStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

SilhouetteEnhancementVolumeStyle::SilhouetteEnhancementVolumeStyle() noexcept
    : _silhouetteBoundaryOpacity{getDefaultSilhouetteBoundaryOpacity()},
      _silhouetteRetainedOpacity{getDefaultSilhouetteRetainedOpacity()},
      _silhouetteSharpness{getDefaultSilhouetteSharpness()},
      _surfaceNormals{getDefaultSurfaceNormals()} {}

SilhouetteEnhancementVolumeStyle::~SilhouetteEnhancementVolumeStyle() {
  releaseNodeRefs(_surfaceNormals);
}

std::string SilhouetteEnhancementVolumeStyle::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFFloat
SilhouetteEnhancementVolumeStyle::getDefaultSilhouetteBoundaryOpacity() {
  return 0;
}

void SilhouetteEnhancementVolumeStyle::validateSilhouetteBoundaryOpacity(
    const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("silhouetteBoundaryOpacity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("silhouetteBoundaryOpacity must be at most 1");
}

void SilhouetteEnhancementVolumeStyle::setSilhouetteBoundaryOpacity(
    const SFFloat &value) {
  validateSilhouetteBoundaryOpacity(value);
  setSilhouetteBoundaryOpacityUnchecked(value);
}

void SilhouetteEnhancementVolumeStyle::setSilhouetteBoundaryOpacityUnchecked(
    const SFFloat &value) {
  _silhouetteBoundaryOpacity = value;
}

SFFloat
SilhouetteEnhancementVolumeStyle::getDefaultSilhouetteRetainedOpacity() {
  return 1;
}

void SilhouetteEnhancementVolumeStyle::validateSilhouetteRetainedOpacity(
    const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("silhouetteRetainedOpacity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("silhouetteRetainedOpacity must be at most 1");
}

void SilhouetteEnhancementVolumeStyle::setSilhouetteRetainedOpacity(
    const SFFloat &value) {
  validateSilhouetteRetainedOpacity(value);
  setSilhouetteRetainedOpacityUnchecked(value);
}

void SilhouetteEnhancementVolumeStyle::setSilhouetteRetainedOpacityUnchecked(
    const SFFloat &value) {
  _silhouetteRetainedOpacity = value;
}

SFFloat SilhouetteEnhancementVolumeStyle::getDefaultSilhouetteSharpness() {
  return 0.5f;
}

void SilhouetteEnhancementVolumeStyle::validateSilhouetteSharpness(
    const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("silhouetteSharpness must be at least 0");
}

void SilhouetteEnhancementVolumeStyle::setSilhouetteSharpness(
    const SFFloat &value) {
  validateSilhouetteSharpness(value);
  setSilhouetteSharpnessUnchecked(value);
}

void SilhouetteEnhancementVolumeStyle::setSilhouetteSharpnessUnchecked(
    const SFFloat &value) {
  _silhouetteSharpness = value;
}

SFNode SilhouetteEnhancementVolumeStyle::getDefaultSurfaceNormals() {
  return nullptr;
}

const std::vector<std::string> &
SilhouetteEnhancementVolumeStyle::acceptableSurfaceNormalsNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture3DNode"};
  return types;
}

void SilhouetteEnhancementVolumeStyle::setSurfaceNormals(const SFNode &value) {
  _surfaceNormals = value;
}

void SilhouetteEnhancementVolumeStyle::setSurfaceNormals(SFNode &&value) {
  _surfaceNormals = std::move(value);
}

std::string SilhouetteEnhancementVolumeStyle::nodeTypeName() const {
  return "SilhouetteEnhancementVolumeStyle";
}

std::string SilhouetteEnhancementVolumeStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion SilhouetteEnhancementVolumeStyle::introducedIn() const {
  return X3DVersion{3, 3};
}

const FieldTable &SilhouetteEnhancementVolumeStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .X3DVolumeRenderStyleNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n)
              .X3DVolumeRenderStyleNode::setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .X3DVolumeRenderStyleNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "silhouetteBoundaryOpacity", X3DFieldType::SFFloat,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .getSilhouetteBoundaryOpacity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n)
              .setSilhouetteBoundaryOpacityUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .getSilhouetteBoundaryOpacity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "silhouetteRetainedOpacity", X3DFieldType::SFFloat,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .getSilhouetteRetainedOpacity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n)
              .setSilhouetteRetainedOpacityUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .getSilhouetteRetainedOpacity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "silhouetteSharpness", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .getSilhouetteSharpness());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n)
              .setSilhouetteSharpnessUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .getSilhouetteSharpness(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "surfaceNormals", X3DFieldType::SFNode, AccessType::InputOutput,
        "surfaceNormals",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .getSurfaceNormals());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n).setSurfaceNormals(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .getSurfaceNormals(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                              .X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SilhouetteEnhancementVolumeStyle>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SilhouetteEnhancementVolumeStyle>(n)
                       .X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void SilhouetteEnhancementVolumeStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void SilhouetteEnhancementVolumeStyle::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesSilhouetteBoundaryOpacity(getSilhouetteBoundaryOpacity(),
                                       nodeTypeName(), getDEF(), out);

  checkRangesSilhouetteRetainedOpacity(getSilhouetteRetainedOpacity(),
                                       nodeTypeName(), getDEF(), out);

  checkRangesSilhouetteSharpness(getSilhouetteSharpness(), nodeTypeName(),
                                 getDEF(), out);
}

void SilhouetteEnhancementVolumeStyle::checkRangesSilhouetteBoundaryOpacity(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "silhouetteBoundaryOpacity",
                        x3d::core::rangeDetail("silhouetteBoundaryOpacity",
                                               value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "silhouetteBoundaryOpacity",
                        x3d::core::rangeDetail("silhouetteBoundaryOpacity",
                                               value, "must be at most 1")});
}

void SilhouetteEnhancementVolumeStyle::checkRangesSilhouetteRetainedOpacity(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "silhouetteRetainedOpacity",
                        x3d::core::rangeDetail("silhouetteRetainedOpacity",
                                               value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "silhouetteRetainedOpacity",
                        x3d::core::rangeDetail("silhouetteRetainedOpacity",
                                               value, "must be at most 1")});
}

void SilhouetteEnhancementVolumeStyle::checkRangesSilhouetteSharpness(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "silhouetteSharpness",
                        x3d::core::rangeDetail("silhouetteSharpness", value,
                                               "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createSilhouetteEnhancementVolumeStyle() {
  return std::make_shared<SilhouetteEnhancementVolumeStyle>();
}

static void cloneFields(const SilhouetteEnhancementVolumeStyle &src,
                        SilhouetteEnhancementVolumeStyle &dst, Remap &remap) {
  dst.X3DVolumeRenderStyleNode::setEnabled(
      src.X3DVolumeRenderStyleNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSilhouetteBoundaryOpacityUnchecked(src.getSilhouetteBoundaryOpacity());
  dst.setSilhouetteRetainedOpacityUnchecked(src.getSilhouetteRetainedOpacity());
  dst.setSilhouetteSharpnessUnchecked(src.getSilhouetteSharpness());
  dst.setSurfaceNormals(remap(src.getSurfaceNormals()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneSilhouetteEnhancementVolumeStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(SilhouetteEnhancementVolumeStyle))
    return nullptr;
  auto dst = std::make_shared<SilhouetteEnhancementVolumeStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const SilhouetteEnhancementVolumeStyle>(src), *dst,
              remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
