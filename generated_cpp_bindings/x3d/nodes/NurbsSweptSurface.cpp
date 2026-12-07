#include "x3d/nodes/NurbsSweptSurface.hpp"

namespace x3d::nodes {
using namespace x3d::core;

NurbsSweptSurface::~NurbsSweptSurface() {
  releaseNodeRefs(_crossSectionCurve);
  releaseNodeRefs(_trajectoryCurve);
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
          return std::any(dynamic_cast<const NurbsSweptSurface &>(n).getCcw());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<NurbsSweptSurface &>(n).setCcwUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const NurbsSweptSurface &>(n).getCcw(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"crossSectionCurve", X3DFieldType::SFNode,
                  AccessType::InputOutput, "crossSectionCurve",

                  [](const X3DNode &n) -> std::any {
                    return std::any(dynamic_cast<const NurbsSweptSurface &>(n)
                                        .getCrossSectionCurve());
                  },

                  [](X3DNode &n, const std::any &v) {
                    dynamic_cast<NurbsSweptSurface &>(n).setCrossSectionCurve(
                        std::any_cast<SFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&dynamic_cast<const NurbsSweptSurface &>(n)
                                 .getCrossSectionCurve(),
                            &typeid(SFNode)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<NurbsSweptSurface &>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const NurbsSweptSurface &>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<NurbsSweptSurface &>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const NurbsSweptSurface &>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const NurbsSweptSurface &>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<NurbsSweptSurface &>(n).setSolidUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const NurbsSweptSurface &>(n).getSolid(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "trajectoryCurve", X3DFieldType::SFNode, AccessType::InputOutput,
        "trajectoryCurve",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const NurbsSweptSurface &>(n).getTrajectoryCurve());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<NurbsSweptSurface &>(n).setTrajectoryCurve(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const NurbsSweptSurface &>(n).getTrajectoryCurve(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<NurbsSweptSurface &>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<NurbsSweptSurface &>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<NurbsSweptSurface &>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<NurbsSweptSurface &>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<NurbsSweptSurface &>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const NurbsSweptSurface &>(n).X3DNode::getStyle(),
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
} // namespace factory_detail

} // namespace x3d::nodes
