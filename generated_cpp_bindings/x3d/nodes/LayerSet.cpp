#include "x3d/nodes/LayerSet.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

LayerSet::LayerSet()
    : _activeLayer{getDefaultActiveLayer()}, _layers{},
      _order{getDefaultOrder()} {}

LayerSet::~LayerSet() { releaseNodeRefs(_layers); }

std::string LayerSet::getContainerFieldType() { return "xs:NMTOKEN"; }

SFInt32 LayerSet::getDefaultActiveLayer() { return 0; }

void LayerSet::validateActiveLayer(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("activeLayer must be at least 0");
}

void LayerSet::setActiveLayer(const SFInt32 &value) {
  validateActiveLayer(value);
  setActiveLayerUnchecked(value);
}

void LayerSet::setActiveLayerUnchecked(const SFInt32 &value) {
  _activeLayer = value;
}

const std::vector<std::string> &LayerSet::acceptableLayersNodeTypes() {
  static const std::vector<std::string> types = {"X3DLayerNode"};
  return types;
}

void LayerSet::setLayers(const MFNode &value) { _layers = value; }

void LayerSet::setLayers(MFNode &&value) { _layers = std::move(value); }

MFInt32 LayerSet::getDefaultOrder() { return std::vector<int>{0}; }

void LayerSet::validateOrder(const MFInt32 &value) {
  for (const auto &v : value) {

    if (v < 0)
      throw std::out_of_range("order must be at least 0");
  }
}

void LayerSet::setOrder(const MFInt32 &value) {
  validateOrder(value);
  setOrderUnchecked(value);
}

void LayerSet::setOrderUnchecked(const MFInt32 &value) { _order = value; }

void LayerSet::setOrder(MFInt32 &&value) {
  validateOrder(value);
  _order = std::move(value);
}

std::string LayerSet::nodeTypeName() const { return "LayerSet"; }

std::string LayerSet::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion LayerSet::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &LayerSet::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "activeLayer", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayerSet>(n).getActiveLayer());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayerSet>(n).setActiveLayerUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayerSet>(n).getActiveLayer(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayerSet>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayerSet>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayerSet>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "layers", X3DFieldType::MFNode, AccessType::InputOutput, "layers",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayerSet>(n).getLayers());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayerSet>(n).setLayers(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayerSet>(n).getLayers(), &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayerSet>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayerSet>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayerSet>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "order", X3DFieldType::MFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayerSet>(n).getOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayerSet>(n).setOrderUnchecked(std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayerSet>(n).getOrder(), &typeid(MFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayerSet>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayerSet>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayerSet>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayerSet>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayerSet>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayerSet>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayerSet>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayerSet>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayerSet>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayerSet>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayerSet>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayerSet>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayerSet>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayerSet>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayerSet>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void LayerSet::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void LayerSet::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesActiveLayer(getActiveLayer(), nodeTypeName(), getDEF(), out);

  checkRangesOrder(getOrder(), nodeTypeName(), getDEF(), out);
}

void LayerSet::checkRangesActiveLayer(const SFInt32 &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "activeLayer",
        x3d::core::rangeDetail("activeLayer", value, "must be at least 0")});
}

void LayerSet::checkRangesOrder(const MFInt32 &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "order",
          x3d::core::rangeDetail("order", v, "must be at least 0")});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createLayerSet() {
  return std::make_shared<LayerSet>();
}

static void cloneFields(const LayerSet &src, LayerSet &dst, Remap &remap) {
  dst.setActiveLayerUnchecked(src.getActiveLayer());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLayers(remap(src.getLayers()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.shareOrder(src);
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneLayerSet(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(LayerSet))
    return nullptr;
  auto dst = std::make_shared<LayerSet>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const LayerSet>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
