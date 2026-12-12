#include "x3d/nodes/DISEntityManager.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

DISEntityManager::DISEntityManager()
    : _addedEntities{}, _address{getDefaultAddress()},
      _applicationID{getDefaultApplicationID()}, _children{},
      _port{getDefaultPort()}, _removedEntities{}, _siteID{getDefaultSiteID()} {
}

DISEntityManager::~DISEntityManager() {
  releaseNodeRefs(_addedEntities);
  releaseNodeRefs(_children);
  releaseNodeRefs(_removedEntities);
}

std::string DISEntityManager::getContainerFieldType() {
  return "containerFieldChoicesDISEntityTypeMapping";
}

const std::vector<std::string> &
DISEntityManager::acceptableAddedEntitiesNodeTypes() {
  static const std::vector<std::string> types = {"EspduTransform"};
  return types;
}

void DISEntityManager::emitAddedEntities(const MFNode &value) {
  _addedEntities = value;
}

SFString DISEntityManager::getDefaultAddress() { return "localhost"; }

void DISEntityManager::setAddress(const SFString &value) { _address = value; }

void DISEntityManager::setAddress(SFString &&value) {
  _address = std::move(value);
}

SFInt32 DISEntityManager::getDefaultApplicationID() { return 0; }

const std::vector<std::string> &
DISEntityManager::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"DISEntityTypeMapping"};
  return types;
}

void DISEntityManager::setChildren(const MFNode &value) { _children = value; }

void DISEntityManager::setChildren(MFNode &&value) {
  _children = std::move(value);
}

SFInt32 DISEntityManager::getDefaultPort() { return 0; }

const std::vector<std::string> &
DISEntityManager::acceptableRemovedEntitiesNodeTypes() {
  static const std::vector<std::string> types = {"EspduTransform"};
  return types;
}

void DISEntityManager::emitRemovedEntities(const MFNode &value) {
  _removedEntities = value;
}

SFInt32 DISEntityManager::getDefaultSiteID() { return 0; }

std::string DISEntityManager::nodeTypeName() const {
  return "DISEntityManager";
}

std::string DISEntityManager::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion DISEntityManager::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &DISEntityManager::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "addedEntities", X3DFieldType::MFNode, AccessType::OutputOnly,
        "addedEntities",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityManager>(n).getAddedEntities());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).emitAddedEntities(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).getAddedEntities(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "address", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityManager>(n).getAddress());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).setAddress(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).getAddress(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "applicationID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityManager>(n).getApplicationID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).setApplicationID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).getApplicationID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityManager>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityManager>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityManager>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "port", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityManager>(n).getPort());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).setPort(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).getPort(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "removedEntities", X3DFieldType::MFNode, AccessType::OutputOnly,
        "removedEntities",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityManager>(n).getRemovedEntities());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).emitRemovedEntities(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).getRemovedEntities(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "siteID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityManager>(n).getSiteID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).setSiteID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).getSiteID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityManager>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityManager>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityManager>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityManager>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityManager>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityManager>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityManager>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void DISEntityManager::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createDISEntityManager() {
  return std::make_shared<DISEntityManager>();
}

static void cloneFields(const DISEntityManager &src, DISEntityManager &dst,
                        Remap &remap) {
  dst.emitAddedEntities(remap(src.getAddedEntities()));
  dst.setAddress(src.getAddress());
  dst.setApplicationID(src.getApplicationID());
  dst.setChildren(remap(src.getChildren()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setPort(src.getPort());
  dst.emitRemovedEntities(remap(src.getRemovedEntities()));
  dst.setSiteID(src.getSiteID());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneDISEntityManager(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(DISEntityManager))
    return nullptr;
  auto dst = std::make_shared<DISEntityManager>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const DISEntityManager>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
