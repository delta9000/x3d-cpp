#include "x3d/nodes/GeneratedCubeMapTexture.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

GeneratedCubeMapTexture::GeneratedCubeMapTexture() noexcept
    : _size{getDefaultSize()},
      _textureProperties{getDefaultTextureProperties()} {}

GeneratedCubeMapTexture::~GeneratedCubeMapTexture() {
  releaseNodeRefs(_textureProperties);
}

std::string GeneratedCubeMapTexture::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFInt32 GeneratedCubeMapTexture::getDefaultSize() { return 128; }

SFNode GeneratedCubeMapTexture::getDefaultTextureProperties() {
  return nullptr;
}

const std::vector<std::string> &
GeneratedCubeMapTexture::acceptableTexturePropertiesNodeTypes() {
  static const std::vector<std::string> types = {"TextureProperties"};
  return types;
}

void GeneratedCubeMapTexture::setTexturePropertiesUnchecked(
    const SFNode &value) {
  _textureProperties = value;
}

GeneratedCubeMapTextureUpdateChoices
GeneratedCubeMapTexture::getDefaultUpdate() {
  return GeneratedCubeMapTextureUpdateChoices::NONE;
}

std::string GeneratedCubeMapTexture::nodeTypeName() const {
  return "GeneratedCubeMapTexture";
}

std::string GeneratedCubeMapTexture::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion GeneratedCubeMapTexture::introducedIn() const {
  return X3DVersion{3, 1};
}

const FieldTable &GeneratedCubeMapTexture::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeneratedCubeMapTexture>(n)
                              .X3DTextureNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).X3DTextureNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeneratedCubeMapTexture>(n)
                       .X3DTextureNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeneratedCubeMapTexture>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeneratedCubeMapTexture>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "size", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeneratedCubeMapTexture>(n).getSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).setSizeUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeneratedCubeMapTexture>(n).getSize(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "textureProperties", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "textureProperties",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeneratedCubeMapTexture>(n)
                              .getTextureProperties());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).setTexturePropertiesUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeneratedCubeMapTexture>(n)
                       .getTextureProperties(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "update", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeneratedCubeMapTexture>(n).getUpdate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).setUpdate(
              std::any_cast<GeneratedCubeMapTextureUpdateChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const GeneratedCubeMapTexture>(n).getUpdate());
        },

        [](X3DNode &n, const std::string &s) {
          GeneratedCubeMapTextureUpdateChoices ev;
          if (from_string(s, ev))
            nodeCast<GeneratedCubeMapTexture>(n).setUpdate(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeneratedCubeMapTexture>(n).getUpdate(),
                  &typeid(GeneratedCubeMapTextureUpdateChoices)};
        },

        X3DVersion{3, 1},
        std::span<const char *const>(
            EnumTokens<GeneratedCubeMapTextureUpdateChoices>::values)});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeneratedCubeMapTexture>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const GeneratedCubeMapTexture>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void GeneratedCubeMapTexture::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void GeneratedCubeMapTexture::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesSize(getSize(), nodeTypeName(), getDEF(), out);
}

void GeneratedCubeMapTexture::checkRangesSize(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value <= 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "size",
        x3d::core::rangeDetail("size", value, "must be greater than 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createGeneratedCubeMapTexture() {
  return std::make_shared<GeneratedCubeMapTexture>();
}

static void cloneFields(const GeneratedCubeMapTexture &src,
                        GeneratedCubeMapTexture &dst, Remap &remap) {
  dst.X3DTextureNode::setDescription(src.X3DTextureNode::getDescription());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSizeUnchecked(src.getSize());
  dst.setTexturePropertiesUnchecked(remap(src.getTextureProperties()));
  dst.setUpdate(src.getUpdate());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneGeneratedCubeMapTexture(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(GeneratedCubeMapTexture))
    return nullptr;
  auto dst = std::make_shared<GeneratedCubeMapTexture>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const GeneratedCubeMapTexture>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
