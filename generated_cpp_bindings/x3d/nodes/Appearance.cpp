#include "x3d/nodes/Appearance.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

Appearance::~Appearance() {
  releaseNodeRefs(_acousticProperties);
  releaseNodeRefs(_backMaterial);
  releaseNodeRefs(_fillProperties);
  releaseNodeRefs(_lineProperties);
  releaseNodeRefs(_material);
  releaseNodeRefs(_pointProperties);
  releaseNodeRefs(_shaders);
  releaseNodeRefs(_texture);
  releaseNodeRefs(_textureTransform);
}

std::string Appearance::nodeTypeName() const { return "Appearance"; }

std::string Appearance::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Appearance::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Appearance::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "acousticProperties", X3DFieldType::SFNode, AccessType::InputOutput,
        "acousticProperties",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Appearance>(n).getAcousticProperties());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setAcousticProperties(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getAcousticProperties(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "alphaCutoff", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).getAlphaCutoff());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setAlphaCutoffUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getAlphaCutoff(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "alphaMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).getAlphaMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setAlphaMode(
              std::any_cast<AlphaModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const Appearance>(n).getAlphaMode());
        },

        [](X3DNode &n, const std::string &s) {
          AlphaModeChoices ev;
          if (from_string(s, ev))
            nodeCast<Appearance>(n).setAlphaMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getAlphaMode(),
                  &typeid(AlphaModeChoices)};
        },

        X3DVersion{4, 0},
        std::span<const char *const>(EnumTokens<AlphaModeChoices>::values)});

    t.push_back(FieldInfo{
        "backMaterial", X3DFieldType::SFNode, AccessType::InputOutput,
        "backMaterial",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).getBackMaterial());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setBackMaterial(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getBackMaterial(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "fillProperties", X3DFieldType::SFNode, AccessType::InputOutput,
        "fillProperties",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).getFillProperties());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setFillProperties(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getFillProperties(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "lineProperties", X3DFieldType::SFNode, AccessType::InputOutput,
        "lineProperties",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).getLineProperties());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setLineProperties(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getLineProperties(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "material", X3DFieldType::SFNode, AccessType::InputOutput, "material",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).getMaterial());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setMaterial(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getMaterial(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "pointProperties", X3DFieldType::SFNode, AccessType::InputOutput,
        "pointProperties",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).getPointProperties());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setPointProperties(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getPointProperties(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shaders", X3DFieldType::MFNode, AccessType::InputOutput, "shaders",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).getShaders());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setShaders(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getShaders(), &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "texture", X3DFieldType::SFNode, AccessType::InputOutput, "texture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).getTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setTexture(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getTexture(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "textureTransform", X3DFieldType::SFNode, AccessType::InputOutput,
        "textureTransform",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).getTextureTransform());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).setTextureTransform(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).getTextureTransform(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Appearance>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Appearance>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Appearance>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Appearance::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Appearance::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesAlphaCutoff(getAlphaCutoff(), nodeTypeName(), getDEF(), out);
}

void Appearance::checkRangesAlphaCutoff(const SFFloat &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "alphaCutoff",
                                  "alphaCutoff below minimum of 0"});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "alphaCutoff",
                                  "alphaCutoff above maximum of 1"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createAppearance() {
  return std::make_shared<Appearance>();
}

static void cloneFields(const Appearance &src, Appearance &dst, Remap &remap) {
  dst.setAcousticProperties(remap(src.getAcousticProperties()));
  dst.setAlphaCutoffUnchecked(src.getAlphaCutoff());
  dst.setAlphaMode(src.getAlphaMode());
  dst.setBackMaterial(remap(src.getBackMaterial()));
  dst.setFillProperties(remap(src.getFillProperties()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLineProperties(remap(src.getLineProperties()));
  dst.setMaterial(remap(src.getMaterial()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setPointProperties(remap(src.getPointProperties()));
  dst.setShaders(remap(src.getShaders()));
  dst.setTexture(remap(src.getTexture()));
  dst.setTextureTransform(remap(src.getTextureTransform()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneAppearance(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Appearance))
    return nullptr;
  auto dst = std::make_shared<Appearance>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Appearance>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
