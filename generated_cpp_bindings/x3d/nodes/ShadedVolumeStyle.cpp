#include "x3d/nodes/ShadedVolumeStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ShadedVolumeStyle::ShadedVolumeStyle()
    : _lighting{getDefaultLighting()}, _material{getDefaultMaterial()},
      _phaseFunction{getDefaultPhaseFunction()}, _shadows{getDefaultShadows()},
      _surfaceNormals{getDefaultSurfaceNormals()} {}

ShadedVolumeStyle::~ShadedVolumeStyle() {
  releaseNodeRefs(_material);
  releaseNodeRefs(_surfaceNormals);
}

std::string ShadedVolumeStyle::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool ShadedVolumeStyle::getDefaultLighting() { return false; }

SFNode ShadedVolumeStyle::getDefaultMaterial() { return nullptr; }

const std::vector<std::string> &
ShadedVolumeStyle::acceptableMaterialNodeTypes() {
  static const std::vector<std::string> types = {"X3DMaterialNode"};
  return types;
}

void ShadedVolumeStyle::setMaterial(const SFNode &value) { _material = value; }

void ShadedVolumeStyle::setMaterial(SFNode &&value) {
  _material = std::move(value);
}

SFString ShadedVolumeStyle::getDefaultPhaseFunction() {
  return "Henyey-Greenstein";
}

void ShadedVolumeStyle::setPhaseFunctionUnchecked(const SFString &value) {
  _phaseFunction = value;
}

SFBool ShadedVolumeStyle::getDefaultShadows() { return false; }

SFNode ShadedVolumeStyle::getDefaultSurfaceNormals() { return nullptr; }

const std::vector<std::string> &
ShadedVolumeStyle::acceptableSurfaceNormalsNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture3DNode"};
  return types;
}

void ShadedVolumeStyle::setSurfaceNormals(const SFNode &value) {
  _surfaceNormals = value;
}

void ShadedVolumeStyle::setSurfaceNormals(SFNode &&value) {
  _surfaceNormals = std::move(value);
}

std::string ShadedVolumeStyle::nodeTypeName() const {
  return "ShadedVolumeStyle";
}

std::string ShadedVolumeStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ShadedVolumeStyle::introducedIn() const { return X3DVersion{3, 3}; }

const FieldTable &ShadedVolumeStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ShadedVolumeStyle>(n)
                              .X3DVolumeRenderStyleNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).X3DVolumeRenderStyleNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n)
                       .X3DVolumeRenderStyleNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ShadedVolumeStyle>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "lighting", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ShadedVolumeStyle>(n).getLighting());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).setLighting(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).getLighting(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "material", X3DFieldType::SFNode, AccessType::InputOutput, "material",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ShadedVolumeStyle>(n).getMaterial());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).setMaterial(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).getMaterial(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ShadedVolumeStyle>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "phaseFunction", X3DFieldType::SFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ShadedVolumeStyle>(n).getPhaseFunction());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).setPhaseFunctionUnchecked(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).getPhaseFunction(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "shadows", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ShadedVolumeStyle>(n).getShadows());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).setShadows(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).getShadows(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "surfaceNormals", X3DFieldType::SFNode, AccessType::InputOutput,
        "surfaceNormals",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ShadedVolumeStyle>(n).getSurfaceNormals());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).setSurfaceNormals(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).getSurfaceNormals(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ShadedVolumeStyle>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ShadedVolumeStyle>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ShadedVolumeStyle>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ShadedVolumeStyle>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ShadedVolumeStyle>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ShadedVolumeStyle>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ShadedVolumeStyle>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ShadedVolumeStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createShadedVolumeStyle() {
  return std::make_shared<ShadedVolumeStyle>();
}

static void cloneFields(const ShadedVolumeStyle &src, ShadedVolumeStyle &dst,
                        Remap &remap) {
  dst.X3DVolumeRenderStyleNode::setEnabled(
      src.X3DVolumeRenderStyleNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLighting(src.getLighting());
  dst.setMaterial(remap(src.getMaterial()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setPhaseFunctionUnchecked(src.getPhaseFunction());
  dst.setShadows(src.getShadows());
  dst.setSurfaceNormals(remap(src.getSurfaceNormals()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneShadedVolumeStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ShadedVolumeStyle))
    return nullptr;
  auto dst = std::make_shared<ShadedVolumeStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ShadedVolumeStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
