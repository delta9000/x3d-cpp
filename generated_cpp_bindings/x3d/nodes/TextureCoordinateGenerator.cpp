#include "x3d/nodes/TextureCoordinateGenerator.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

TextureCoordinateGenerator::TextureCoordinateGenerator() noexcept
    : _parameter{} {}

TextureCoordinateGenerator::~TextureCoordinateGenerator() = default;

std::string TextureCoordinateGenerator::getContainerFieldType() {
  return "containerFieldChoicesTextureCoordinate";
}

TextureCoordinateGeneratorModeChoices
TextureCoordinateGenerator::getDefaultMode() {
  return TextureCoordinateGeneratorModeChoices::SPHERE;
}

void TextureCoordinateGenerator::setParameter(const MFFloat &value) {
  _parameter = value;
}

void TextureCoordinateGenerator::setParameter(MFFloat &&value) {
  _parameter = std::move(value);
}

std::string TextureCoordinateGenerator::nodeTypeName() const {
  return "TextureCoordinateGenerator";
}

std::string TextureCoordinateGenerator::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TextureCoordinateGenerator::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &TextureCoordinateGenerator::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinateGenerator>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinateGenerator>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureCoordinateGenerator>(n).X3DNode::getIS(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "mapping", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureCoordinateGenerator>(n)
                              .X3DSingleTextureCoordinateNode::getMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinateGenerator>(n)
              .X3DSingleTextureCoordinateNode::setMapping(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinateGenerator>(n)
                       .X3DSingleTextureCoordinateNode::getMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureCoordinateGenerator>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinateGenerator>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinateGenerator>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "mode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinateGenerator>(n).getMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinateGenerator>(n).setMode(
              std::any_cast<TextureCoordinateGeneratorModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const TextureCoordinateGenerator>(n).getMode());
        },

        [](X3DNode &n, const std::string &s) {
          TextureCoordinateGeneratorModeChoices ev;
          if (from_string(s, ev))
            nodeCast<TextureCoordinateGenerator>(n).setMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinateGenerator>(n).getMode(),
                  &typeid(TextureCoordinateGeneratorModeChoices)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(
            EnumTokens<TextureCoordinateGeneratorModeChoices>::values)});

    t.push_back(FieldInfo{
        "parameter", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinateGenerator>(n).getParameter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinateGenerator>(n).setParameter(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinateGenerator>(n).getParameter(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinateGenerator>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinateGenerator>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureCoordinateGenerator>(n).X3DNode::getDEF(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinateGenerator>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinateGenerator>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureCoordinateGenerator>(n).X3DNode::getUSE(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureCoordinateGenerator>(n)
                              .X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinateGenerator>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinateGenerator>(n)
                       .X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinateGenerator>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinateGenerator>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureCoordinateGenerator>(n).X3DNode::getId(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureCoordinateGenerator>(n)
                              .X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinateGenerator>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinateGenerator>(n)
                       .X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TextureCoordinateGenerator::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTextureCoordinateGenerator() {
  return std::make_shared<TextureCoordinateGenerator>();
}

static void cloneFields(const TextureCoordinateGenerator &src,
                        TextureCoordinateGenerator &dst, Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSingleTextureCoordinateNode::setMapping(
      src.X3DSingleTextureCoordinateNode::getMapping());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMode(src.getMode());
  dst.setParameter(src.getParameter());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneTextureCoordinateGenerator(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TextureCoordinateGenerator))
    return nullptr;
  auto dst = std::make_shared<TextureCoordinateGenerator>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TextureCoordinateGenerator>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
