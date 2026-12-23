#include "x3d/nodes/Viewpoint.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>

namespace x3d::nodes {
using namespace x3d::core;

Viewpoint::Viewpoint() noexcept
    : _centerOfRotation{getDefaultCenterOfRotation()},
      _fieldOfView{getDefaultFieldOfView()}, _position{getDefaultPosition()} {}

Viewpoint::~Viewpoint() = default;

std::string Viewpoint::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3f Viewpoint::getDefaultCenterOfRotation() { return SFVec3f{0, 0, 0}; }

SFFloat Viewpoint::getDefaultFieldOfView() { return 0.7854f; }

void Viewpoint::validateFieldOfView(const SFFloat &value) {
  if (value <= 0.0f)
    throw std::out_of_range("fieldOfView must be greater than 0");
  if (value >= 3.1416f)
    throw std::out_of_range("fieldOfView must be less than 3.1416");
}

void Viewpoint::setFieldOfView(const SFFloat &value) {
  validateFieldOfView(value);
  setFieldOfViewUnchecked(value);
}

void Viewpoint::setFieldOfViewUnchecked(const SFFloat &value) {
  _fieldOfView = value;
}

SFVec3f Viewpoint::getDefaultPosition() { return SFVec3f{0, 0, 10}; }

std::string Viewpoint::nodeTypeName() const { return "Viewpoint"; }

std::string Viewpoint::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Viewpoint::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Viewpoint::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bindTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Viewpoint>(n).X3DBindableNode::getBindTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DBindableNode::emitBindTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DBindableNode::getBindTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "centerOfRotation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n).getCenterOfRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).setCenterOfRotation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).getCenterOfRotation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Viewpoint>(n).X3DViewpointNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DViewpointNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Viewpoint>(n).X3DViewpointNode::getDescription(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "farDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Viewpoint>(n).X3DViewpointNode::getFarDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DViewpointNode::setFarDistance(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Viewpoint>(n).X3DViewpointNode::getFarDistance(),
              &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "fieldOfView", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n).getFieldOfView());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).setFieldOfViewUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).getFieldOfView(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isBound", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Viewpoint>(n).X3DBindableNode::getIsBound());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DBindableNode::emitIsBound(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DBindableNode::getIsBound(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "jump", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Viewpoint>(n).X3DViewpointNode::getJump());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DViewpointNode::setJump(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DViewpointNode::getJump(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"navigationInfo", X3DFieldType::SFNode,
                  AccessType::InputOutput, "navigationInfo",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const Viewpoint>(n)
                                        .X3DViewpointNode::getNavigationInfo());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<Viewpoint>(n).X3DViewpointNode::setNavigationInfo(
                        std::any_cast<SFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const Viewpoint>(n)
                                 .X3DViewpointNode::getNavigationInfo(),
                            &typeid(SFNode)};
                  },

                  X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "nearDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Viewpoint>(n).X3DViewpointNode::getNearDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DViewpointNode::setNearDistance(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Viewpoint>(n).X3DViewpointNode::getNearDistance(),
              &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "orientation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Viewpoint>(n).X3DViewpointNode::getOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DViewpointNode::setOrientation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Viewpoint>(n).X3DViewpointNode::getOrientation(),
              &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "position", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n).getPosition());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).setPosition(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).getPosition(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "retainUserOffsets", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n)
                              .X3DViewpointNode::getRetainUserOffsets());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DViewpointNode::setRetainUserOffsets(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n)
                       .X3DViewpointNode::getRetainUserOffsets(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{"set_bind", X3DFieldType::SFBool,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<Viewpoint>(n).X3DBindableNode::onSet_bind(
                                std::any_cast<SFBool>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "viewAll", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Viewpoint>(n).X3DViewpointNode::getViewAll());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DViewpointNode::setViewAll(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DViewpointNode::getViewAll(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Viewpoint>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Viewpoint>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Viewpoint>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Viewpoint::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Viewpoint::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesFieldOfView(getFieldOfView(), nodeTypeName(), getDEF(), out);
}

void Viewpoint::checkRangesFieldOfView(const SFFloat &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out) {
  if (value <= 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "fieldOfView",
                        x3d::core::rangeDetail("fieldOfView", value,
                                               "must be greater than 0")});
  if (value >= 3.1416f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "fieldOfView",
                        x3d::core::rangeDetail("fieldOfView", value,
                                               "must be less than 3.1416")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createViewpoint() {
  return std::make_shared<Viewpoint>();
}

static void cloneFields(const Viewpoint &src, Viewpoint &dst, Remap &remap) {
  dst.X3DBindableNode::emitBindTime(src.X3DBindableNode::getBindTime());
  dst.setCenterOfRotation(src.getCenterOfRotation());
  dst.X3DViewpointNode::setDescription(src.X3DViewpointNode::getDescription());
  dst.X3DViewpointNode::setFarDistance(src.X3DViewpointNode::getFarDistance());
  dst.setFieldOfViewUnchecked(src.getFieldOfView());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DBindableNode::emitIsBound(src.X3DBindableNode::getIsBound());
  dst.X3DViewpointNode::setJump(src.X3DViewpointNode::getJump());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DViewpointNode::setNavigationInfo(
      remap(src.X3DViewpointNode::getNavigationInfo()));
  dst.X3DViewpointNode::setNearDistance(
      src.X3DViewpointNode::getNearDistance());
  dst.X3DViewpointNode::setOrientation(src.X3DViewpointNode::getOrientation());
  dst.setPosition(src.getPosition());
  dst.X3DViewpointNode::setRetainUserOffsets(
      src.X3DViewpointNode::getRetainUserOffsets());
  dst.X3DViewpointNode::setViewAll(src.X3DViewpointNode::getViewAll());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneViewpoint(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Viewpoint))
    return nullptr;
  auto dst = std::make_shared<Viewpoint>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Viewpoint>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
