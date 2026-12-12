#include "x3d/nodes/Extrusion.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Extrusion::Extrusion()
    : _beginCap{getDefaultBeginCap()}, _ccw{getDefaultCcw()},
      _convex{getDefaultConvex()}, _creaseAngle{getDefaultCreaseAngle()},
      _crossSection{getDefaultCrossSection()}, _endCap{getDefaultEndCap()},
      _orientation{getDefaultOrientation()}, _scale{getDefaultScale()},
      _solid{getDefaultSolid()}, _spine{getDefaultSpine()} {}

Extrusion::~Extrusion() = default;

std::string Extrusion::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool Extrusion::getDefaultBeginCap() { return true; }

SFBool Extrusion::getDefaultCcw() { return true; }

SFBool Extrusion::getDefaultConvex() { return true; }

SFFloat Extrusion::getDefaultCreaseAngle() { return 0; }

MFVec2f Extrusion::getDefaultCrossSection() {
  return std::vector<SFVec2f>{SFVec2f{1, 1}, SFVec2f{1, -1}, SFVec2f{-1, -1},
                              SFVec2f{-1, 1}, SFVec2f{1, 1}};
}

void Extrusion::setCrossSectionUnchecked(const MFVec2f &value) {
  _crossSection = value;
}

SFBool Extrusion::getDefaultEndCap() { return true; }

MFRotation Extrusion::getDefaultOrientation() {
  return std::vector<SFRotation>{SFRotation{0, 0, 1, 0}};
}

void Extrusion::setOrientationUnchecked(const MFRotation &value) {
  _orientation = value;
}

MFVec2f Extrusion::getDefaultScale() {
  return std::vector<SFVec2f>{SFVec2f{1, 1}};
}

void Extrusion::setScaleUnchecked(const MFVec2f &value) { _scale = value; }

void Extrusion::onSet_crossSection(const MFVec2f &value) {
  if (_onSet_crossSectionHandler)
    _onSet_crossSectionHandler(value);
}

void Extrusion::setOnSet_crossSectionHandler(
    std::function<void(const MFVec2f &)> handler) {
  _onSet_crossSectionHandler = std::move(handler);
}

void Extrusion::onSet_orientation(const MFRotation &value) {
  if (_onSet_orientationHandler)
    _onSet_orientationHandler(value);
}

void Extrusion::setOnSet_orientationHandler(
    std::function<void(const MFRotation &)> handler) {
  _onSet_orientationHandler = std::move(handler);
}

void Extrusion::onSet_scale(const MFVec2f &value) {
  if (_onSet_scaleHandler)
    _onSet_scaleHandler(value);
}

void Extrusion::setOnSet_scaleHandler(
    std::function<void(const MFVec2f &)> handler) {
  _onSet_scaleHandler = std::move(handler);
}

void Extrusion::onSet_spine(const MFVec3f &value) {
  if (_onSet_spineHandler)
    _onSet_spineHandler(value);
}

void Extrusion::setOnSet_spineHandler(
    std::function<void(const MFVec3f &)> handler) {
  _onSet_spineHandler = std::move(handler);
}

SFBool Extrusion::getDefaultSolid() { return true; }

MFVec3f Extrusion::getDefaultSpine() {
  return std::vector<SFVec3f>{SFVec3f{0, 0, 0}, SFVec3f{0, 1, 0}};
}

void Extrusion::setSpineUnchecked(const MFVec3f &value) { _spine = value; }

std::string Extrusion::nodeTypeName() const { return "Extrusion"; }

std::string Extrusion::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Extrusion::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Extrusion::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "beginCap", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).getBeginCap());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).setBeginCapUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).getBeginCap(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "ccw", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).getCcw());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).setCcwUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).getCcw(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "convex", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).getConvex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).setConvexUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).getConvex(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "creaseAngle", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).getCreaseAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).setCreaseAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).getCreaseAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "crossSection", X3DFieldType::MFVec2f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).getCrossSection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).setCrossSectionUnchecked(
              std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).getCrossSection(),
                  &typeid(MFVec2f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "endCap", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).getEndCap());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).setEndCapUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).getEndCap(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "orientation", X3DFieldType::MFRotation, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).getOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).setOrientationUnchecked(
              std::any_cast<MFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).getOrientation(),
                  &typeid(MFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scale", X3DFieldType::MFVec2f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).getScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).setScaleUnchecked(std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).getScale(), &typeid(MFVec2f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_crossSection", X3DFieldType::MFVec2f, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).onSet_crossSection(std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{"set_orientation", X3DFieldType::MFRotation,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<Extrusion>(n).onSet_orientation(
                                std::any_cast<MFRotation>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_scale", X3DFieldType::MFVec2f, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).onSet_scale(std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_spine", X3DFieldType::MFVec3f, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).onSet_spine(std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).setSolidUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).getSolid(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "spine", X3DFieldType::MFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).getSpine());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).setSpineUnchecked(std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).getSpine(), &typeid(MFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Extrusion>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Extrusion>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Extrusion>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Extrusion::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Extrusion::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesCreaseAngle(getCreaseAngle(), nodeTypeName(), getDEF(), out);
}

void Extrusion::checkRangesCreaseAngle(const SFFloat &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "creaseAngle",
                                  "creaseAngle below minimum of 0"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createExtrusion() {
  return std::make_shared<Extrusion>();
}

static void cloneFields(const Extrusion &src, Extrusion &dst, Remap &remap) {
  dst.setBeginCapUnchecked(src.getBeginCap());
  dst.setCcwUnchecked(src.getCcw());
  dst.setConvexUnchecked(src.getConvex());
  dst.setCreaseAngleUnchecked(src.getCreaseAngle());
  dst.setCrossSectionUnchecked(src.getCrossSection());
  dst.setEndCapUnchecked(src.getEndCap());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setOrientationUnchecked(src.getOrientation());
  dst.setScaleUnchecked(src.getScale());
  dst.setSolidUnchecked(src.getSolid());
  dst.setSpineUnchecked(src.getSpine());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneExtrusion(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Extrusion))
    return nullptr;
  auto dst = std::make_shared<Extrusion>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Extrusion>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
