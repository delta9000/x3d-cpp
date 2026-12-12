#include "x3d/nodes/BoundedPhysicsModel.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

BoundedPhysicsModel::BoundedPhysicsModel() noexcept
    : _geometry{getDefaultGeometry()} {}

BoundedPhysicsModel::~BoundedPhysicsModel() { releaseNodeRefs(_geometry); }

std::string BoundedPhysicsModel::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFNode BoundedPhysicsModel::getDefaultGeometry() { return nullptr; }

const std::vector<std::string> &
BoundedPhysicsModel::acceptableGeometryNodeTypes() {
  static const std::vector<std::string> types = {"X3DGeometryNode"};
  return types;
}

void BoundedPhysicsModel::setGeometry(const SFNode &value) {
  _geometry = value;
}

void BoundedPhysicsModel::setGeometry(SFNode &&value) {
  _geometry = std::move(value);
}

std::string BoundedPhysicsModel::nodeTypeName() const {
  return "BoundedPhysicsModel";
}

std::string BoundedPhysicsModel::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion BoundedPhysicsModel::introducedIn() const {
  return X3DVersion{3, 2};
}

const FieldTable &BoundedPhysicsModel::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundedPhysicsModel>(n)
                              .X3DParticlePhysicsModelNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundedPhysicsModel>(n)
              .X3DParticlePhysicsModelNode::setEnabled(
                  std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundedPhysicsModel>(n)
                       .X3DParticlePhysicsModelNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "geometry", X3DFieldType::SFNode, AccessType::InputOutput, "geometry",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BoundedPhysicsModel>(n).getGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundedPhysicsModel>(n).setGeometry(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundedPhysicsModel>(n).getGeometry(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BoundedPhysicsModel>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundedPhysicsModel>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundedPhysicsModel>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BoundedPhysicsModel>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundedPhysicsModel>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const BoundedPhysicsModel>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BoundedPhysicsModel>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundedPhysicsModel>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundedPhysicsModel>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BoundedPhysicsModel>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundedPhysicsModel>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundedPhysicsModel>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BoundedPhysicsModel>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundedPhysicsModel>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundedPhysicsModel>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BoundedPhysicsModel>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundedPhysicsModel>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundedPhysicsModel>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BoundedPhysicsModel>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BoundedPhysicsModel>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BoundedPhysicsModel>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void BoundedPhysicsModel::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createBoundedPhysicsModel() {
  return std::make_shared<BoundedPhysicsModel>();
}

static void cloneFields(const BoundedPhysicsModel &src,
                        BoundedPhysicsModel &dst, Remap &remap) {
  dst.X3DParticlePhysicsModelNode::setEnabled(
      src.X3DParticlePhysicsModelNode::getEnabled());
  dst.setGeometry(remap(src.getGeometry()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneBoundedPhysicsModel(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(BoundedPhysicsModel))
    return nullptr;
  auto dst = std::make_shared<BoundedPhysicsModel>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const BoundedPhysicsModel>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
