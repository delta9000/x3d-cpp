#include "x3d/nodes/Background.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Background::Background()
    : _backUrl{}, _bottomUrl{}, _frontUrl{}, _leftUrl{}, _rightUrl{},
      _topUrl{} {}

Background::~Background() = default;

std::string Background::getContainerFieldType() { return "xs:NMTOKEN"; }

void Background::setBackUrl(const MFString &value) { _backUrl = value; }

void Background::setBackUrl(MFString &&value) { _backUrl = std::move(value); }

void Background::setBottomUrl(const MFString &value) { _bottomUrl = value; }

void Background::setBottomUrl(MFString &&value) {
  _bottomUrl = std::move(value);
}

void Background::setFrontUrl(const MFString &value) { _frontUrl = value; }

void Background::setFrontUrl(MFString &&value) { _frontUrl = std::move(value); }

void Background::setLeftUrl(const MFString &value) { _leftUrl = value; }

void Background::setLeftUrl(MFString &&value) { _leftUrl = std::move(value); }

void Background::setRightUrl(const MFString &value) { _rightUrl = value; }

void Background::setRightUrl(MFString &&value) { _rightUrl = std::move(value); }

void Background::setTopUrl(const MFString &value) { _topUrl = value; }

void Background::setTopUrl(MFString &&value) { _topUrl = std::move(value); }

std::string Background::nodeTypeName() const { return "Background"; }

std::string Background::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Background::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Background::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "backUrl", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).getBackUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).setBackUrl(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).getBackUrl(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bindTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Background>(n).X3DBindableNode::getBindTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DBindableNode::emitBindTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).X3DBindableNode::getBindTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bottomUrl", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).getBottomUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).setBottomUrl(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).getBottomUrl(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "frontUrl", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).getFrontUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).setFrontUrl(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).getFrontUrl(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "groundAngle", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n)
                              .X3DBackgroundNode::getGroundAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DBackgroundNode::setGroundAngleUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n)
                       .X3DBackgroundNode::getGroundAngle(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "groundColor", X3DFieldType::MFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n)
                              .X3DBackgroundNode::getGroundColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DBackgroundNode::setGroundColorUnchecked(
              std::any_cast<MFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n)
                       .X3DBackgroundNode::getGroundColor(),
                  &typeid(MFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isBound", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Background>(n).X3DBindableNode::getIsBound());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DBindableNode::emitIsBound(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).X3DBindableNode::getIsBound(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "leftUrl", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).getLeftUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).setLeftUrl(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).getLeftUrl(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rightUrl", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).getRightUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).setRightUrl(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).getRightUrl(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{"set_bind", X3DFieldType::SFBool,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<Background>(n).X3DBindableNode::onSet_bind(
                                std::any_cast<SFBool>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skyAngle", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Background>(n).X3DBackgroundNode::getSkyAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DBackgroundNode::setSkyAngleUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Background>(n).X3DBackgroundNode::getSkyAngle(),
              &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skyColor", X3DFieldType::MFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Background>(n).X3DBackgroundNode::getSkyColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DBackgroundNode::setSkyColorUnchecked(
              std::any_cast<MFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Background>(n).X3DBackgroundNode::getSkyColor(),
              &typeid(MFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "topUrl", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).getTopUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).setTopUrl(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).getTopUrl(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transparency", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n)
                              .X3DBackgroundNode::getTransparency());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DBackgroundNode::setTransparencyUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n)
                       .X3DBackgroundNode::getTransparency(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Background>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Background>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Background>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Background::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Background::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DBackgroundNode::checkRangesGroundAngle(X3DBackgroundNode::getGroundAngle(),
                                            nodeTypeName(), getDEF(), out);

  X3DBackgroundNode::checkRangesGroundColor(X3DBackgroundNode::getGroundColor(),
                                            nodeTypeName(), getDEF(), out);

  X3DBackgroundNode::checkRangesSkyAngle(X3DBackgroundNode::getSkyAngle(),
                                         nodeTypeName(), getDEF(), out);

  X3DBackgroundNode::checkRangesSkyColor(X3DBackgroundNode::getSkyColor(),
                                         nodeTypeName(), getDEF(), out);

  X3DBackgroundNode::checkRangesTransparency(
      X3DBackgroundNode::getTransparency(), nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createBackground() {
  return std::make_shared<Background>();
}

static void cloneFields(const Background &src, Background &dst, Remap &remap) {
  dst.setBackUrl(src.getBackUrl());
  dst.X3DBindableNode::emitBindTime(src.X3DBindableNode::getBindTime());
  dst.setBottomUrl(src.getBottomUrl());
  dst.setFrontUrl(src.getFrontUrl());
  dst.X3DBackgroundNode::setGroundAngleUnchecked(
      src.X3DBackgroundNode::getGroundAngle());
  dst.X3DBackgroundNode::setGroundColorUnchecked(
      src.X3DBackgroundNode::getGroundColor());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DBindableNode::emitIsBound(src.X3DBindableNode::getIsBound());
  dst.setLeftUrl(src.getLeftUrl());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRightUrl(src.getRightUrl());
  dst.X3DBackgroundNode::setSkyAngleUnchecked(
      src.X3DBackgroundNode::getSkyAngle());
  dst.X3DBackgroundNode::setSkyColorUnchecked(
      src.X3DBackgroundNode::getSkyColor());
  dst.setTopUrl(src.getTopUrl());
  dst.X3DBackgroundNode::setTransparencyUnchecked(
      src.X3DBackgroundNode::getTransparency());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneBackground(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Background))
    return nullptr;
  auto dst = std::make_shared<Background>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Background>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
