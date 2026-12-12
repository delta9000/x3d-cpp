#include "x3d/nodes/NurbsSwungSurface.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

NurbsSwungSurface::NurbsSwungSurface() noexcept
    : _ccw{getDefaultCcw()}, _profileCurve{getDefaultProfileCurve()},
      _solid{getDefaultSolid()}, _trajectoryCurve{getDefaultTrajectoryCurve()} {
}

NurbsSwungSurface::~NurbsSwungSurface() {
  releaseNodeRefs(_profileCurve);
  releaseNodeRefs(_trajectoryCurve);
}

std::string NurbsSwungSurface::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool NurbsSwungSurface::getDefaultCcw() { return true; }

SFNode NurbsSwungSurface::getDefaultProfileCurve() { return nullptr; }

const std::vector<std::string> &
NurbsSwungSurface::acceptableProfileCurveNodeTypes() {
  static const std::vector<std::string> types = {"X3DNurbsControlCurveNode"};
  return types;
}

void NurbsSwungSurface::setProfileCurve(const SFNode &value) {
  _profileCurve = value;
}

void NurbsSwungSurface::setProfileCurve(SFNode &&value) {
  _profileCurve = std::move(value);
}

SFBool NurbsSwungSurface::getDefaultSolid() { return true; }

SFNode NurbsSwungSurface::getDefaultTrajectoryCurve() { return nullptr; }

const std::vector<std::string> &
NurbsSwungSurface::acceptableTrajectoryCurveNodeTypes() {
  static const std::vector<std::string> types = {"X3DNurbsControlCurveNode"};
  return types;
}

void NurbsSwungSurface::setTrajectoryCurve(const SFNode &value) {
  _trajectoryCurve = value;
}

void NurbsSwungSurface::setTrajectoryCurve(SFNode &&value) {
  _trajectoryCurve = std::move(value);
}

std::string NurbsSwungSurface::nodeTypeName() const {
  return "NurbsSwungSurface";
}

std::string NurbsSwungSurface::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion NurbsSwungSurface::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &NurbsSwungSurface::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ccw", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSwungSurface>(n).getCcw());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).setCcwUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).getCcw(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSwungSurface>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSwungSurface>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "profileCurve", X3DFieldType::SFNode, AccessType::InputOutput,
        "profileCurve",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSwungSurface>(n).getProfileCurve());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).setProfileCurve(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).getProfileCurve(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSwungSurface>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).setSolidUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).getSolid(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "trajectoryCurve", X3DFieldType::SFNode, AccessType::InputOutput,
        "trajectoryCurve",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSwungSurface>(n).getTrajectoryCurve());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).setTrajectoryCurve(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).getTrajectoryCurve(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSwungSurface>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSwungSurface>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSwungSurface>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSwungSurface>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSwungSurface>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSwungSurface>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSwungSurface>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void NurbsSwungSurface::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createNurbsSwungSurface() {
  return std::make_shared<NurbsSwungSurface>();
}

static void cloneFields(const NurbsSwungSurface &src, NurbsSwungSurface &dst,
                        Remap &remap) {
  dst.setCcwUnchecked(src.getCcw());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setProfileCurve(remap(src.getProfileCurve()));
  dst.setSolidUnchecked(src.getSolid());
  dst.setTrajectoryCurve(remap(src.getTrajectoryCurve()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneNurbsSwungSurface(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(NurbsSwungSurface))
    return nullptr;
  auto dst = std::make_shared<NurbsSwungSurface>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const NurbsSwungSurface>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
