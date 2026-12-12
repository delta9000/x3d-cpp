#include "x3d/nodes/HAnimDisplacer.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

HAnimDisplacer::HAnimDisplacer() noexcept
    : _coordIndex{}, _description{}, _displacements{}, _name{},
      _weight{getDefaultWeight()} {}

HAnimDisplacer::~HAnimDisplacer() = default;

std::string HAnimDisplacer::getContainerFieldType() { return "xs:NMTOKEN"; }

void HAnimDisplacer::setCoordIndex(const MFInt32 &value) {
  _coordIndex = value;
}

void HAnimDisplacer::setCoordIndex(MFInt32 &&value) {
  _coordIndex = std::move(value);
}

void HAnimDisplacer::setDescription(const SFString &value) {
  _description = value;
}

void HAnimDisplacer::setDescription(SFString &&value) {
  _description = std::move(value);
}

void HAnimDisplacer::setDisplacements(const MFVec3f &value) {
  _displacements = value;
}

void HAnimDisplacer::setDisplacements(MFVec3f &&value) {
  _displacements = std::move(value);
}

void HAnimDisplacer::setName(const SFString &value) { _name = value; }

void HAnimDisplacer::setName(SFString &&value) { _name = std::move(value); }

SFFloat HAnimDisplacer::getDefaultWeight() { return 0.0f; }

std::string HAnimDisplacer::nodeTypeName() const { return "HAnimDisplacer"; }

std::string HAnimDisplacer::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion HAnimDisplacer::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &HAnimDisplacer::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "coordIndex", X3DFieldType::MFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimDisplacer>(n).getCoordIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).setCoordIndex(std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).getCoordIndex(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimDisplacer>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "displacements", X3DFieldType::MFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimDisplacer>(n).getDisplacements());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).setDisplacements(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).getDisplacements(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimDisplacer>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimDisplacer>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimDisplacer>(n).getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).setName(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).getName(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "weight", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimDisplacer>(n).getWeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).setWeight(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).getWeight(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimDisplacer>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimDisplacer>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimDisplacer>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const HAnimDisplacer>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const HAnimDisplacer>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<HAnimDisplacer>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const HAnimDisplacer>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void HAnimDisplacer::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createHAnimDisplacer() {
  return std::make_shared<HAnimDisplacer>();
}

static void cloneFields(const HAnimDisplacer &src, HAnimDisplacer &dst,
                        Remap &remap) {
  dst.setCoordIndex(src.getCoordIndex());
  dst.setDescription(src.getDescription());
  dst.setDisplacements(src.getDisplacements());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setName(src.getName());
  dst.setWeight(src.getWeight());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneHAnimDisplacer(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(HAnimDisplacer))
    return nullptr;
  auto dst = std::make_shared<HAnimDisplacer>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const HAnimDisplacer>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
