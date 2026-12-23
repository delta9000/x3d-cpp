#include "x3d/nodes/FogCoordinate.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

FogCoordinate::FogCoordinate() noexcept : _depth{} {}

FogCoordinate::~FogCoordinate() = default;

std::string FogCoordinate::getContainerFieldType() { return "xs:NMTOKEN"; }

void FogCoordinate::validateDepth(const MFFloat &value) {
  for (const auto &v : value) {

    if (v < 0.0f)
      throw std::out_of_range("depth must be at least 0");
    if (v > 1.0f)
      throw std::out_of_range("depth must be at most 1");
  }
}

void FogCoordinate::setDepth(const MFFloat &value) {
  validateDepth(value);
  setDepthUnchecked(value);
}

void FogCoordinate::setDepthUnchecked(const MFFloat &value) { _depth = value; }

void FogCoordinate::setDepth(MFFloat &&value) {
  validateDepth(value);
  _depth = std::move(value);
}

std::string FogCoordinate::nodeTypeName() const { return "FogCoordinate"; }

std::string FogCoordinate::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion FogCoordinate::introducedIn() const { return X3DVersion{3, 1}; }

const FieldTable &FogCoordinate::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "depth", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FogCoordinate>(n).getDepth());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FogCoordinate>(n).setDepthUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FogCoordinate>(n).getDepth(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FogCoordinate>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FogCoordinate>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FogCoordinate>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FogCoordinate>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FogCoordinate>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FogCoordinate>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FogCoordinate>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FogCoordinate>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FogCoordinate>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FogCoordinate>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FogCoordinate>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FogCoordinate>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FogCoordinate>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FogCoordinate>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FogCoordinate>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FogCoordinate>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FogCoordinate>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FogCoordinate>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FogCoordinate>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FogCoordinate>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FogCoordinate>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void FogCoordinate::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void FogCoordinate::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesDepth(getDepth(), nodeTypeName(), getDEF(), out);
}

void FogCoordinate::checkRangesDepth(const MFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "depth",
          x3d::core::rangeDetail("depth", v, "must be at least 0")});
    if (v > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "depth",
          x3d::core::rangeDetail("depth", v, "must be at most 1")});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createFogCoordinate() {
  return std::make_shared<FogCoordinate>();
}

static void cloneFields(const FogCoordinate &src, FogCoordinate &dst,
                        Remap &remap) {
  dst.shareDepth(src);
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneFogCoordinate(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(FogCoordinate))
    return nullptr;
  auto dst = std::make_shared<FogCoordinate>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const FogCoordinate>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
