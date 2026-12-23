#include "x3d/nodes/Cone.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

Cone::Cone() noexcept
    : _bottom{getDefaultBottom()}, _bottomRadius{getDefaultBottomRadius()},
      _height{getDefaultHeight()}, _side{getDefaultSide()},
      _solid{getDefaultSolid()} {}

Cone::~Cone() = default;

std::string Cone::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool Cone::getDefaultBottom() { return true; }

SFFloat Cone::getDefaultBottomRadius() { return 1; }

SFFloat Cone::getDefaultHeight() { return 2; }

SFBool Cone::getDefaultSide() { return true; }

SFBool Cone::getDefaultSolid() { return true; }

std::string Cone::nodeTypeName() const { return "Cone"; }

std::string Cone::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Cone::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Cone::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bottom", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).getBottom());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).setBottom(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).getBottom(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bottomRadius", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).getBottomRadius());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).setBottomRadiusUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).getBottomRadius(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "height", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).getHeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).setHeightUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).getHeight(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).X3DNode::getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "side", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).getSide());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).setSide(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).getSide(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).setSolidUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).getSolid(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).X3DNode::getId(), &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Cone>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Cone>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Cone>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Cone::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Cone::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesBottomRadius(getBottomRadius(), nodeTypeName(), getDEF(), out);

  checkRangesHeight(getHeight(), nodeTypeName(), getDEF(), out);
}

void Cone::checkRangesBottomRadius(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out) {
  if (value <= 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "bottomRadius",
                        x3d::core::rangeDetail("bottomRadius", value,
                                               "must be greater than 0")});
}

void Cone::checkRangesHeight(const SFFloat &value, const std::string &nodeType,
                             const std::string &defName,
                             std::vector<RangeDiagnostic> &out) {
  if (value <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "height",
        x3d::core::rangeDetail("height", value, "must be greater than 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createCone() { return std::make_shared<Cone>(); }

static void cloneFields(const Cone &src, Cone &dst, Remap &remap) {
  dst.setBottom(src.getBottom());
  dst.setBottomRadiusUnchecked(src.getBottomRadius());
  dst.setHeightUnchecked(src.getHeight());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSide(src.getSide());
  dst.setSolidUnchecked(src.getSolid());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneCone(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Cone))
    return nullptr;
  auto dst = std::make_shared<Cone>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Cone>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
