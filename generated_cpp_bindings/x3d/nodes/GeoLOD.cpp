#include "x3d/nodes/GeoLOD.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

GeoLOD::GeoLOD()
    : _center{getDefaultCenter()}, _child1Url{}, _child2Url{}, _child3Url{},
      _child4Url{}, _children{}, _geoOrigin{getDefaultGeoOrigin()},
      _geoSystem{getDefaultGeoSystem()}, _level_changed{},
      _range{getDefaultRange()}, _rootNode{}, _rootUrl{} {}

GeoLOD::~GeoLOD() {
  releaseNodeRefs(_children);
  releaseNodeRefs(_geoOrigin);
  releaseNodeRefs(_rootNode);
}

std::string GeoLOD::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3d GeoLOD::getDefaultCenter() { return SFVec3d{0, 0, 0}; }

void GeoLOD::setChild1UrlUnchecked(const MFString &value) {
  _child1Url = value;
}

void GeoLOD::setChild2UrlUnchecked(const MFString &value) {
  _child2Url = value;
}

void GeoLOD::setChild3UrlUnchecked(const MFString &value) {
  _child3Url = value;
}

void GeoLOD::setChild4UrlUnchecked(const MFString &value) {
  _child4Url = value;
}

const std::vector<std::string> &GeoLOD::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void GeoLOD::emitChildren(const MFNode &value) { _children = value; }

SFNode GeoLOD::getDefaultGeoOrigin() { return nullptr; }

const std::vector<std::string> &GeoLOD::acceptableGeoOriginNodeTypes() {
  static const std::vector<std::string> types = {"GeoOrigin"};
  return types;
}

void GeoLOD::setGeoOriginUnchecked(const SFNode &value) { _geoOrigin = value; }

MFString GeoLOD::getDefaultGeoSystem() {
  return std::vector<std::string>{"GD", "WE"};
}

void GeoLOD::setGeoSystemUnchecked(const MFString &value) {
  _geoSystem = value;
}

SFFloat GeoLOD::getDefaultRange() { return 10; }

const std::vector<std::string> &GeoLOD::acceptableRootNodeNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void GeoLOD::setRootNodeUnchecked(const MFNode &value) { _rootNode = value; }

void GeoLOD::setRootUrlUnchecked(const MFString &value) { _rootUrl = value; }

std::string GeoLOD::nodeTypeName() const { return "GeoLOD"; }

std::string GeoLOD::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion GeoLOD::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &GeoLOD::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoLOD>(n).X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DBoundedObject::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DBoundedObject::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoLOD>(n).X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DBoundedObject::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoLOD>(n).X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DBoundedObject::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DBoundedObject::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3d, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).setCenterUnchecked(std::any_cast<SFVec3d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getCenter(), &typeid(SFVec3d)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "child1Url", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getChild1Url());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).setChild1UrlUnchecked(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getChild1Url(), &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "child2Url", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getChild2Url());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).setChild2UrlUnchecked(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getChild2Url(), &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "child3Url", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getChild3Url());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).setChild3UrlUnchecked(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getChild3Url(), &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "child4Url", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getChild4Url());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).setChild4UrlUnchecked(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getChild4Url(), &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::OutputOnly, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).emitChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getChildren(), &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoOrigin", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "geoOrigin",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getGeoOrigin());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).setGeoOriginUnchecked(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getGeoOrigin(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoSystem", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getGeoSystem());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).setGeoSystemUnchecked(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getGeoSystem(), &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DNode::getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "level_changed", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getLevel_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).emitLevel_changed(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getLevel_changed(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "range", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getRange());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).setRangeUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getRange(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rootNode", X3DFieldType::MFNode, AccessType::InitializeOnly,
        "rootNode",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getRootNode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).setRootNodeUnchecked(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getRootNode(), &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rootUrl", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).getRootUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).setRootUrlUnchecked(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).getRootUrl(), &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoLOD>(n).X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DBoundedObject::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoLOD>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoLOD>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoLOD>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void GeoLOD::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void GeoLOD::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesRange(getRange(), nodeTypeName(), getDEF(), out);
}

void GeoLOD::checkRangesRange(const SFFloat &value, const std::string &nodeType,
                              const std::string &defName,
                              std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "range",
                                  "range below minimum of 0"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createGeoLOD() { return std::make_shared<GeoLOD>(); }

static void cloneFields(const GeoLOD &src, GeoLOD &dst, Remap &remap) {
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.setCenterUnchecked(src.getCenter());
  dst.setChild1UrlUnchecked(src.getChild1Url());
  dst.setChild2UrlUnchecked(src.getChild2Url());
  dst.setChild3UrlUnchecked(src.getChild3Url());
  dst.setChild4UrlUnchecked(src.getChild4Url());
  dst.emitChildren(remap(src.getChildren()));
  dst.setGeoOriginUnchecked(remap(src.getGeoOrigin()));
  dst.setGeoSystemUnchecked(src.getGeoSystem());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.emitLevel_changed(src.getLevel_changed());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRangeUnchecked(src.getRange());
  dst.setRootNodeUnchecked(remap(src.getRootNode()));
  dst.setRootUrlUnchecked(src.getRootUrl());
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneGeoLOD(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(GeoLOD))
    return nullptr;
  auto dst = std::make_shared<GeoLOD>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const GeoLOD>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
