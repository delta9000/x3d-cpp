#include "x3d/nodes/PeriodicWave.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

PeriodicWave::PeriodicWave() noexcept : _optionsImag{}, _optionsReal{} {}

PeriodicWave::~PeriodicWave() = default;

std::string PeriodicWave::getContainerFieldType() { return "xs:NMTOKEN"; }

void PeriodicWave::setOptionsImag(const MFFloat &value) {
  _optionsImag = value;
}

void PeriodicWave::setOptionsImag(MFFloat &&value) {
  _optionsImag = std::move(value);
}

void PeriodicWave::setOptionsReal(const MFFloat &value) {
  _optionsReal = value;
}

void PeriodicWave::setOptionsReal(MFFloat &&value) {
  _optionsReal = std::move(value);
}

PeriodicWaveTypeChoices PeriodicWave::getDefaultType() {
  return PeriodicWaveTypeChoices::SQUARE;
}

std::string PeriodicWave::nodeTypeName() const { return "PeriodicWave"; }

std::string PeriodicWave::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion PeriodicWave::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &PeriodicWave::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PeriodicWave>(n).X3DSoundNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).X3DSoundNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const PeriodicWave>(n).X3DSoundNode::getDescription(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PeriodicWave>(n).X3DSoundNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).X3DSoundNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PeriodicWave>(n).X3DSoundNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PeriodicWave>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PeriodicWave>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PeriodicWave>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PeriodicWave>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "optionsImag", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PeriodicWave>(n).getOptionsImag());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).setOptionsImag(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PeriodicWave>(n).getOptionsImag(),
                  &typeid(MFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "optionsReal", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PeriodicWave>(n).getOptionsReal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).setOptionsReal(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PeriodicWave>(n).getOptionsReal(),
                  &typeid(MFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(
        FieldInfo{"type", X3DFieldType::SFEnum, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const PeriodicWave>(n).getType());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<PeriodicWave>(n).setType(
                        std::any_cast<PeriodicWaveTypeChoices>(v));
                  },

                  [](const X3DNode &n) -> std::string {
                    return to_string(nodeCast<const PeriodicWave>(n).getType());
                  },

                  [](X3DNode &n, const std::string &s) {
                    PeriodicWaveTypeChoices ev;
                    if (from_string(s, ev))
                      nodeCast<PeriodicWave>(n).setType(ev);
                  }

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const PeriodicWave>(n).getType(),
                            &typeid(PeriodicWaveTypeChoices)};
                  },

                  X3DVersion{4, 0},
                  std::span<const char *const>(
                      EnumTokens<PeriodicWaveTypeChoices>::values)});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PeriodicWave>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PeriodicWave>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PeriodicWave>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PeriodicWave>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PeriodicWave>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PeriodicWave>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PeriodicWave>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PeriodicWave>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PeriodicWave>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PeriodicWave>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PeriodicWave>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void PeriodicWave::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createPeriodicWave() {
  return std::make_shared<PeriodicWave>();
}

static void cloneFields(const PeriodicWave &src, PeriodicWave &dst,
                        Remap &remap) {
  dst.X3DSoundNode::setDescription(src.X3DSoundNode::getDescription());
  dst.X3DSoundNode::setEnabled(src.X3DSoundNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setOptionsImag(src.getOptionsImag());
  dst.setOptionsReal(src.getOptionsReal());
  dst.setType(src.getType());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode clonePeriodicWave(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(PeriodicWave))
    return nullptr;
  auto dst = std::make_shared<PeriodicWave>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const PeriodicWave>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
