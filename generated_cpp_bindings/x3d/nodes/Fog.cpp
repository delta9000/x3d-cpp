#include "x3d/nodes/Fog.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

Fog::Fog() noexcept = default;

Fog::~Fog() = default;

std::string Fog::getContainerFieldType() { return "xs:NMTOKEN"; }

std::string Fog::nodeTypeName() const { return "Fog"; }

std::string Fog::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Fog::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Fog::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bindTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Fog>(n).X3DBindableNode::getBindTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DBindableNode::emitBindTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DBindableNode::getBindTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Fog>(n).X3DFogObject::getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DFogObject::setColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DFogObject::getColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fogType", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Fog>(n).X3DFogObject::getFogType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DFogObject::setFogType(
              std::any_cast<FogTypeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const Fog>(n).X3DFogObject::getFogType());
        },

        [](X3DNode &n, const std::string &s) {
          FogTypeChoices ev;
          if (from_string(s, ev))
            nodeCast<Fog>(n).X3DFogObject::setFogType(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DFogObject::getFogType(),
                  &typeid(FogTypeChoices)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<FogTypeChoices>::values)});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Fog>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DNode::getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isBound", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Fog>(n).X3DBindableNode::getIsBound());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DBindableNode::emitIsBound(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DBindableNode::getIsBound(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Fog>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{"set_bind", X3DFieldType::SFBool,
                          AccessType::InputOnly, "",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<Fog>(n).X3DBindableNode::onSet_bind(
                                std::any_cast<SFBool>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visibilityRange", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Fog>(n).X3DFogObject::getVisibilityRange());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DFogObject::setVisibilityRangeUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DFogObject::getVisibilityRange(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Fog>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DNode::getDEF(), &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Fog>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DNode::getUSE(), &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Fog>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Fog>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DNode::getId(), &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Fog>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Fog>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Fog>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Fog::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Fog::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DFogObject::checkRangesColor(X3DFogObject::getColor(), nodeTypeName(),
                                 getDEF(), out);

  X3DFogObject::checkRangesVisibilityRange(X3DFogObject::getVisibilityRange(),
                                           nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createFog() { return std::make_shared<Fog>(); }

static void cloneFields(const Fog &src, Fog &dst, Remap &remap) {
  dst.X3DBindableNode::emitBindTime(src.X3DBindableNode::getBindTime());
  dst.X3DFogObject::setColorUnchecked(src.X3DFogObject::getColor());
  dst.X3DFogObject::setFogType(src.X3DFogObject::getFogType());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DBindableNode::emitIsBound(src.X3DBindableNode::getIsBound());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DFogObject::setVisibilityRangeUnchecked(
      src.X3DFogObject::getVisibilityRange());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneFog(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Fog))
    return nullptr;
  auto dst = std::make_shared<Fog>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Fog>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
