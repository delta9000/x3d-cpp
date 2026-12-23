#include "x3d/nodes/LoadSensor.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

LoadSensor::LoadSensor() noexcept
    : _children{}, _isLoaded{}, _loadTime{-1.0}, _progress{},
      _timeOut{getDefaultTimeOut()} {}

LoadSensor::~LoadSensor() { releaseNodeRefs(_children); }

std::string LoadSensor::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &LoadSensor::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DUrlObject"};
  return types;
}

void LoadSensor::setChildren(const MFNode &value) { _children = value; }

void LoadSensor::setChildren(MFNode &&value) { _children = std::move(value); }

SFTime LoadSensor::getDefaultTimeOut() { return 0; }

void LoadSensor::validateTimeOut(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("timeOut must be at least 0");
}

void LoadSensor::setTimeOut(const SFTime &value) {
  validateTimeOut(value);
  setTimeOutUnchecked(value);
}

void LoadSensor::setTimeOutUnchecked(const SFTime &value) { _timeOut = value; }

void LoadSensor::setTimeOut(SFTime &&value) {
  validateTimeOut(value);
  _timeOut = std::move(value);
}

std::string LoadSensor::nodeTypeName() const { return "LoadSensor"; }

std::string LoadSensor::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion LoadSensor::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &LoadSensor::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LoadSensor>(n).X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const LoadSensor>(n).X3DSensorNode::getDescription(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LoadSensor>(n).X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).X3DSensorNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LoadSensor>(n).X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).X3DSensorNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isLoaded", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).getIsLoaded());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).emitIsLoaded(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).getIsLoaded(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "loadTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).getLoadTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).emitLoadTime(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).getLoadTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "progress", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).getProgress());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).emitProgress(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).getProgress(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "timeOut", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).getTimeOut());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).setTimeOutUnchecked(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).getTimeOut(), &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LoadSensor>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LoadSensor>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LoadSensor>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void LoadSensor::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void LoadSensor::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesTimeOut(getTimeOut(), nodeTypeName(), getDEF(), out);
}

void LoadSensor::checkRangesTimeOut(const SFTime &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "timeOut",
        x3d::core::rangeDetail("timeOut", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createLoadSensor() {
  return std::make_shared<LoadSensor>();
}

static void cloneFields(const LoadSensor &src, LoadSensor &dst, Remap &remap) {
  dst.setChildren(remap(src.getChildren()));
  dst.X3DSensorNode::setDescription(src.X3DSensorNode::getDescription());
  dst.X3DSensorNode::setEnabled(src.X3DSensorNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSensorNode::emitIsActive(src.X3DSensorNode::getIsActive());
  dst.emitIsLoaded(src.getIsLoaded());
  dst.emitLoadTime(src.getLoadTime());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitProgress(src.getProgress());
  dst.setTimeOutUnchecked(src.getTimeOut());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneLoadSensor(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(LoadSensor))
    return nullptr;
  auto dst = std::make_shared<LoadSensor>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const LoadSensor>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
