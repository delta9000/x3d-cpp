#include "x3d/nodes/InlineGeometry.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

InlineGeometry::InlineGeometry() noexcept
    : _smooth{getDefaultSmooth()}, _solid{getDefaultSolid()} {}

InlineGeometry::~InlineGeometry() = default;

std::string InlineGeometry::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool InlineGeometry::getDefaultSmooth() { return true; }

SFBool InlineGeometry::getDefaultSolid() { return false; }

std::string InlineGeometry::nodeTypeName() const { return "InlineGeometry"; }

std::string InlineGeometry::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion InlineGeometry::introducedIn() const { return X3DVersion{4, 1}; }

const FieldTable &InlineGeometry::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoRefresh", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const InlineGeometry>(n).X3DUrlObject::getAutoRefresh());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DUrlObject::setAutoRefreshUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const InlineGeometry>(n).X3DUrlObject::getAutoRefresh(),
              &typeid(SFTime)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "autoRefreshTimeLimit", X3DFieldType::SFTime, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const InlineGeometry>(n)
                              .X3DUrlObject::getAutoRefreshTimeLimit());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n)
              .X3DUrlObject::setAutoRefreshTimeLimitUnchecked(
                  std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n)
                       .X3DUrlObject::getAutoRefreshTimeLimit(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const InlineGeometry>(n).X3DUrlObject::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DUrlObject::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const InlineGeometry>(n).X3DUrlObject::getDescription(),
              &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const InlineGeometry>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "load", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const InlineGeometry>(n).X3DUrlObject::getLoad());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DUrlObject::setLoad(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).X3DUrlObject::getLoad(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const InlineGeometry>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "smooth", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const InlineGeometry>(n).getSmooth());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).setSmooth(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).getSmooth(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const InlineGeometry>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).setSolid(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).getSolid(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "url", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const InlineGeometry>(n).X3DUrlObject::getUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DUrlObject::setUrl(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).X3DUrlObject::getUrl(),
                  &typeid(MFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const InlineGeometry>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const InlineGeometry>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const InlineGeometry>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const InlineGeometry>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const InlineGeometry>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<InlineGeometry>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const InlineGeometry>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    return t;
  }();
  return table;
}

void InlineGeometry::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void InlineGeometry::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DUrlObject::checkRangesAutoRefresh(X3DUrlObject::getAutoRefresh(),
                                       nodeTypeName(), getDEF(), out);

  X3DUrlObject::checkRangesAutoRefreshTimeLimit(
      X3DUrlObject::getAutoRefreshTimeLimit(), nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createInlineGeometry() {
  return std::make_shared<InlineGeometry>();
}

static void cloneFields(const InlineGeometry &src, InlineGeometry &dst,
                        Remap &remap) {
  dst.X3DUrlObject::setAutoRefreshUnchecked(src.X3DUrlObject::getAutoRefresh());
  dst.X3DUrlObject::setAutoRefreshTimeLimitUnchecked(
      src.X3DUrlObject::getAutoRefreshTimeLimit());
  dst.X3DUrlObject::setDescription(src.X3DUrlObject::getDescription());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DUrlObject::setLoad(src.X3DUrlObject::getLoad());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSmooth(src.getSmooth());
  dst.setSolid(src.getSolid());
  dst.X3DUrlObject::setUrl(src.X3DUrlObject::getUrl());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneInlineGeometry(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(InlineGeometry))
    return nullptr;
  auto dst = std::make_shared<InlineGeometry>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const InlineGeometry>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
