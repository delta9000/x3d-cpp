#include "x3d/nodes/NurbsSweptSurface.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

NurbsSweptSurface::NurbsSweptSurface() noexcept
    : _ccw{getDefaultCcw()}, _crossSectionCurve{getDefaultCrossSectionCurve()},
      _solid{getDefaultSolid()}, _trajectoryCurve{getDefaultTrajectoryCurve()} {
}

NurbsSweptSurface::~NurbsSweptSurface() {
  releaseNodeRefs(_crossSectionCurve);
  releaseNodeRefs(_trajectoryCurve);
}

std::string NurbsSweptSurface::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool NurbsSweptSurface::getDefaultCcw() { return true; }

SFNode NurbsSweptSurface::getDefaultCrossSectionCurve() { return nullptr; }

const std::vector<std::string> &
NurbsSweptSurface::acceptableCrossSectionCurveNodeTypes() {
  static const std::vector<std::string> types = {"X3DNurbsControlCurveNode"};
  return types;
}

void NurbsSweptSurface::setCrossSectionCurve(const SFNode &value) {
  _crossSectionCurve = value;
}

void NurbsSweptSurface::setCrossSectionCurve(SFNode &&value) {
  _crossSectionCurve = std::move(value);
}

SFBool NurbsSweptSurface::getDefaultSolid() { return true; }

SFNode NurbsSweptSurface::getDefaultTrajectoryCurve() { return nullptr; }

const std::vector<std::string> &
NurbsSweptSurface::acceptableTrajectoryCurveNodeTypes() {
  static const std::vector<std::string> types = {"NurbsCurve"};
  return types;
}

void NurbsSweptSurface::setTrajectoryCurve(const SFNode &value) {
  _trajectoryCurve = value;
}

void NurbsSweptSurface::setTrajectoryCurve(SFNode &&value) {
  _trajectoryCurve = std::move(value);
}

std::string NurbsSweptSurface::nodeTypeName() const {
  return "NurbsSweptSurface";
}

std::string NurbsSweptSurface::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion NurbsSweptSurface::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &NurbsSweptSurface::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ccw", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSweptSurface>(n).getCcw());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).setCcwUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).getCcw(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "crossSectionCurve", X3DFieldType::SFNode, AccessType::InputOutput,
        "crossSectionCurve",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSweptSurface>(n).getCrossSectionCurve());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).setCrossSectionCurve(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).getCrossSectionCurve(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSweptSurface>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSweptSurface>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSweptSurface>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).setSolidUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).getSolid(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "trajectoryCurve", X3DFieldType::SFNode, AccessType::InputOutput,
        "trajectoryCurve",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSweptSurface>(n).getTrajectoryCurve());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).setTrajectoryCurve(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).getTrajectoryCurve(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSweptSurface>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSweptSurface>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSweptSurface>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSweptSurface>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSweptSurface>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSweptSurface>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSweptSurface>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void NurbsSweptSurface::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createNurbsSweptSurface() {
  return std::make_shared<NurbsSweptSurface>();
}

static void cloneFields(const NurbsSweptSurface &src, NurbsSweptSurface &dst,
                        Remap &remap) {
  dst.setCcwUnchecked(src.getCcw());
  dst.setCrossSectionCurve(remap(src.getCrossSectionCurve()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSolidUnchecked(src.getSolid());
  dst.setTrajectoryCurve(remap(src.getTrajectoryCurve()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneNurbsSweptSurface(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(NurbsSweptSurface))
    return nullptr;
  auto dst = std::make_shared<NurbsSweptSurface>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const NurbsSweptSurface>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
