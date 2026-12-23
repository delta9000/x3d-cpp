#include "x3d/nodes/ClipPlane.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ClipPlane::ClipPlane() noexcept
    : _enabled{getDefaultEnabled()}, _plane{getDefaultPlane()} {}

ClipPlane::~ClipPlane() = default;

std::string ClipPlane::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool ClipPlane::getDefaultEnabled() { return true; }

SFVec4f ClipPlane::getDefaultPlane() { return SFVec4f{0, 1, 0, 0}; }

void ClipPlane::validatePlane(const SFVec4f &value) {
  if (value.x < -1.0f)
    throw std::out_of_range("plane.x must be at least -1");
  if (value.x > 1.0f)
    throw std::out_of_range("plane.x must be at most 1");

  if (value.y < -1.0f)
    throw std::out_of_range("plane.y must be at least -1");
  if (value.y > 1.0f)
    throw std::out_of_range("plane.y must be at most 1");

  if (value.z < -1.0f)
    throw std::out_of_range("plane.z must be at least -1");
  if (value.z > 1.0f)
    throw std::out_of_range("plane.z must be at most 1");

  if (value.w < -1.0f)
    throw std::out_of_range("plane.w must be at least -1");
  if (value.w > 1.0f)
    throw std::out_of_range("plane.w must be at most 1");
}

void ClipPlane::setPlane(const SFVec4f &value) {
  validatePlane(value);
  setPlaneUnchecked(value);
}

void ClipPlane::setPlaneUnchecked(const SFVec4f &value) { _plane = value; }

void ClipPlane::setPlane(SFVec4f &&value) {
  validatePlane(value);
  _plane = std::move(value);
}

std::string ClipPlane::nodeTypeName() const { return "ClipPlane"; }

std::string ClipPlane::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ClipPlane::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &ClipPlane::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ClipPlane>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ClipPlane>(n).setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ClipPlane>(n).getEnabled(), &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ClipPlane>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ClipPlane>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ClipPlane>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ClipPlane>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ClipPlane>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ClipPlane>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "plane", X3DFieldType::SFVec4f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ClipPlane>(n).getPlane());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ClipPlane>(n).setPlaneUnchecked(std::any_cast<SFVec4f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ClipPlane>(n).getPlane(), &typeid(SFVec4f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ClipPlane>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ClipPlane>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ClipPlane>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ClipPlane>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ClipPlane>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ClipPlane>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ClipPlane>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ClipPlane>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ClipPlane>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ClipPlane>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ClipPlane>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ClipPlane>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ClipPlane>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ClipPlane>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ClipPlane>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ClipPlane::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ClipPlane::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesPlane(getPlane(), nodeTypeName(), getDEF(), out);
}

void ClipPlane::checkRangesPlane(const SFVec4f &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out) {
  if (value.x < -1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "plane",
        x3d::core::rangeDetail("plane.x", value.x, "must be at least -1")});
  if (value.x > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "plane",
        x3d::core::rangeDetail("plane.x", value.x, "must be at most 1")});

  if (value.y < -1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "plane",
        x3d::core::rangeDetail("plane.y", value.y, "must be at least -1")});
  if (value.y > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "plane",
        x3d::core::rangeDetail("plane.y", value.y, "must be at most 1")});

  if (value.z < -1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "plane",
        x3d::core::rangeDetail("plane.z", value.z, "must be at least -1")});
  if (value.z > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "plane",
        x3d::core::rangeDetail("plane.z", value.z, "must be at most 1")});

  if (value.w < -1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "plane",
        x3d::core::rangeDetail("plane.w", value.w, "must be at least -1")});
  if (value.w > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "plane",
        x3d::core::rangeDetail("plane.w", value.w, "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createClipPlane() {
  return std::make_shared<ClipPlane>();
}

static void cloneFields(const ClipPlane &src, ClipPlane &dst, Remap &remap) {
  dst.setEnabled(src.getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setPlaneUnchecked(src.getPlane());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneClipPlane(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ClipPlane))
    return nullptr;
  auto dst = std::make_shared<ClipPlane>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ClipPlane>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
