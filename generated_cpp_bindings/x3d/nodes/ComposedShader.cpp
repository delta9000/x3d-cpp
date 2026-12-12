#include "x3d/nodes/ComposedShader.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ComposedShader::ComposedShader() noexcept
    : _field{}, _IS{getDefaultIS()}, _metadata{getDefaultMetadata()}, _parts{} {
}

ComposedShader::~ComposedShader() {
  releaseNodeRefs(_field);
  releaseNodeRefs(_IS);
  releaseNodeRefs(_metadata);
  releaseNodeRefs(_parts);
}

std::string ComposedShader::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &ComposedShader::acceptableFieldNodeTypes() {
  static const std::vector<std::string> types = {"field"};
  return types;
}

void ComposedShader::setField(const MFNode &value) { _field = value; }

void ComposedShader::setField(MFNode &&value) { _field = std::move(value); }

SFNode ComposedShader::getDefaultIS() { return nullptr; }

const std::vector<std::string> &ComposedShader::acceptableISNodeTypes() {
  static const std::vector<std::string> types = {"IS"};
  return types;
}

void ComposedShader::setIS(const SFNode &value) { _IS = value; }

void ComposedShader::setIS(SFNode &&value) { _IS = std::move(value); }

SFNode ComposedShader::getDefaultMetadata() { return nullptr; }

const std::vector<std::string> &ComposedShader::acceptableMetadataNodeTypes() {
  static const std::vector<std::string> types = {"X3DMetadataObject"};
  return types;
}

void ComposedShader::setMetadata(const SFNode &value) { _metadata = value; }

void ComposedShader::setMetadata(SFNode &&value) {
  _metadata = std::move(value);
}

const std::vector<std::string> &ComposedShader::acceptablePartsNodeTypes() {
  static const std::vector<std::string> types = {"ShaderPart"};
  return types;
}

void ComposedShader::setParts(const MFNode &value) { _parts = value; }

void ComposedShader::setParts(MFNode &&value) { _parts = std::move(value); }

std::string ComposedShader::nodeTypeName() const { return "ComposedShader"; }

std::string ComposedShader::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ComposedShader::introducedIn() const { return X3DVersion{3, 1}; }

const FieldTable &ComposedShader::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(
        FieldInfo{"activate", X3DFieldType::SFBool, AccessType::InputOnly, "",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<ComposedShader>(n).X3DShaderNode::onActivate(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "field", X3DFieldType::MFNode, AccessType::InputOutput, "field",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedShader>(n).getField());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).setField(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedShader>(n).getField(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedShader>(n).getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedShader>(n).getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "isSelected", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedShader>(n).X3DShaderNode::getIsSelected());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).X3DShaderNode::emitIsSelected(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ComposedShader>(n).X3DShaderNode::getIsSelected(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "isValid", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedShader>(n).X3DShaderNode::getIsValid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).X3DShaderNode::emitIsValid(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ComposedShader>(n).X3DShaderNode::getIsValid(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "language", X3DFieldType::SFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedShader>(n).X3DShaderNode::getLanguage());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).X3DShaderNode::setLanguageUnchecked(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ComposedShader>(n).X3DShaderNode::getLanguage(),
              &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedShader>(n).getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedShader>(n).getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "parts", X3DFieldType::MFNode, AccessType::InputOutput, "parts",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedShader>(n).getParts());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).setParts(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedShader>(n).getParts(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedShader>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedShader>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedShader>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedShader>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedShader>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedShader>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedShader>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedShader>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedShader>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedShader>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedShader>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ComposedShader::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createComposedShader() {
  return std::make_shared<ComposedShader>();
}

static void cloneFields(const ComposedShader &src, ComposedShader &dst,
                        Remap &remap) {
  dst.setField(remap(src.getField()));
  dst.setIS(remap(src.getIS()));
  dst.X3DShaderNode::emitIsSelected(src.X3DShaderNode::getIsSelected());
  dst.X3DShaderNode::emitIsValid(src.X3DShaderNode::getIsValid());
  dst.X3DShaderNode::setLanguageUnchecked(src.X3DShaderNode::getLanguage());
  dst.setMetadata(remap(src.getMetadata()));
  dst.setParts(remap(src.getParts()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneComposedShader(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ComposedShader))
    return nullptr;
  auto dst = std::make_shared<ComposedShader>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ComposedShader>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
