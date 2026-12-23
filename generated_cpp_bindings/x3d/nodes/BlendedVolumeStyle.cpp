#include "x3d/nodes/BlendedVolumeStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

BlendedVolumeStyle::BlendedVolumeStyle()
    : _renderStyle{getDefaultRenderStyle()}, _voxels{getDefaultVoxels()},
      _weightConstant1{getDefaultWeightConstant1()},
      _weightConstant2{getDefaultWeightConstant2()},
      _weightFunction1{getDefaultWeightFunction1()},
      _weightFunction2{getDefaultWeightFunction2()},
      _weightTransferFunction1{getDefaultWeightTransferFunction1()},
      _weightTransferFunction2{getDefaultWeightTransferFunction2()} {}

BlendedVolumeStyle::~BlendedVolumeStyle() {
  releaseNodeRefs(_renderStyle);
  releaseNodeRefs(_voxels);
  releaseNodeRefs(_weightTransferFunction1);
  releaseNodeRefs(_weightTransferFunction2);
}

std::string BlendedVolumeStyle::getContainerFieldType() { return "xs:NMTOKEN"; }

SFNode BlendedVolumeStyle::getDefaultRenderStyle() { return nullptr; }

const std::vector<std::string> &
BlendedVolumeStyle::acceptableRenderStyleNodeTypes() {
  static const std::vector<std::string> types = {
      "X3DComposableVolumeRenderStyleNode"};
  return types;
}

void BlendedVolumeStyle::setRenderStyle(const SFNode &value) {
  _renderStyle = value;
}

void BlendedVolumeStyle::setRenderStyle(SFNode &&value) {
  _renderStyle = std::move(value);
}

SFNode BlendedVolumeStyle::getDefaultVoxels() { return nullptr; }

const std::vector<std::string> &
BlendedVolumeStyle::acceptableVoxelsNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture3DNode"};
  return types;
}

void BlendedVolumeStyle::setVoxels(const SFNode &value) { _voxels = value; }

void BlendedVolumeStyle::setVoxels(SFNode &&value) {
  _voxels = std::move(value);
}

SFFloat BlendedVolumeStyle::getDefaultWeightConstant1() { return 0.5f; }

void BlendedVolumeStyle::validateWeightConstant1(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("weightConstant1 must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("weightConstant1 must be at most 1");
}

void BlendedVolumeStyle::setWeightConstant1(const SFFloat &value) {
  validateWeightConstant1(value);
  setWeightConstant1Unchecked(value);
}

void BlendedVolumeStyle::setWeightConstant1Unchecked(const SFFloat &value) {
  _weightConstant1 = value;
}

SFFloat BlendedVolumeStyle::getDefaultWeightConstant2() { return 0.5f; }

void BlendedVolumeStyle::validateWeightConstant2(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("weightConstant2 must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("weightConstant2 must be at most 1");
}

void BlendedVolumeStyle::setWeightConstant2(const SFFloat &value) {
  validateWeightConstant2(value);
  setWeightConstant2Unchecked(value);
}

void BlendedVolumeStyle::setWeightConstant2Unchecked(const SFFloat &value) {
  _weightConstant2 = value;
}

SFString BlendedVolumeStyle::getDefaultWeightFunction1() { return "CONSTANT"; }

void BlendedVolumeStyle::setWeightFunction1(const SFString &value) {
  _weightFunction1 = value;
}

void BlendedVolumeStyle::setWeightFunction1(SFString &&value) {
  _weightFunction1 = std::move(value);
}

SFString BlendedVolumeStyle::getDefaultWeightFunction2() { return "CONSTANT"; }

void BlendedVolumeStyle::setWeightFunction2(const SFString &value) {
  _weightFunction2 = value;
}

void BlendedVolumeStyle::setWeightFunction2(SFString &&value) {
  _weightFunction2 = std::move(value);
}

SFNode BlendedVolumeStyle::getDefaultWeightTransferFunction1() {
  return nullptr;
}

const std::vector<std::string> &
BlendedVolumeStyle::acceptableWeightTransferFunction1NodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode"};
  return types;
}

void BlendedVolumeStyle::setWeightTransferFunction1(const SFNode &value) {
  _weightTransferFunction1 = value;
}

void BlendedVolumeStyle::setWeightTransferFunction1(SFNode &&value) {
  _weightTransferFunction1 = std::move(value);
}

SFNode BlendedVolumeStyle::getDefaultWeightTransferFunction2() {
  return nullptr;
}

const std::vector<std::string> &
BlendedVolumeStyle::acceptableWeightTransferFunction2NodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode"};
  return types;
}

void BlendedVolumeStyle::setWeightTransferFunction2(const SFNode &value) {
  _weightTransferFunction2 = value;
}

void BlendedVolumeStyle::setWeightTransferFunction2(SFNode &&value) {
  _weightTransferFunction2 = std::move(value);
}

std::string BlendedVolumeStyle::nodeTypeName() const {
  return "BlendedVolumeStyle";
}

std::string BlendedVolumeStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion BlendedVolumeStyle::introducedIn() const { return X3DVersion{3, 3}; }

const FieldTable &BlendedVolumeStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BlendedVolumeStyle>(n)
                              .X3DVolumeRenderStyleNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).X3DVolumeRenderStyleNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n)
                       .X3DVolumeRenderStyleNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "renderStyle", X3DFieldType::SFNode, AccessType::InputOutput,
        "renderStyle",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).getRenderStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).setRenderStyle(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).getRenderStyle(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "voxels", X3DFieldType::SFNode, AccessType::InputOutput, "voxels",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const BlendedVolumeStyle>(n).getVoxels());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).setVoxels(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).getVoxels(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "weightConstant1", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).getWeightConstant1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).setWeightConstant1Unchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).getWeightConstant1(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "weightConstant2", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).getWeightConstant2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).setWeightConstant2Unchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).getWeightConstant2(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "weightFunction1", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).getWeightFunction1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).setWeightFunction1(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).getWeightFunction1(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "weightFunction2", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).getWeightFunction2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).setWeightFunction2(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).getWeightFunction2(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(
        FieldInfo{"weightTransferFunction1", X3DFieldType::SFNode,
                  AccessType::InputOutput, "weightTransferFunction1",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const BlendedVolumeStyle>(n)
                                        .getWeightTransferFunction1());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<BlendedVolumeStyle>(n).setWeightTransferFunction1(
                        std::any_cast<SFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const BlendedVolumeStyle>(n)
                                 .getWeightTransferFunction1(),
                            &typeid(SFNode)};
                  },

                  X3DVersion{3, 3}});

    t.push_back(
        FieldInfo{"weightTransferFunction2", X3DFieldType::SFNode,
                  AccessType::InputOutput, "weightTransferFunction2",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const BlendedVolumeStyle>(n)
                                        .getWeightTransferFunction2());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<BlendedVolumeStyle>(n).setWeightTransferFunction2(
                        std::any_cast<SFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const BlendedVolumeStyle>(n)
                                 .getWeightTransferFunction2(),
                            &typeid(SFNode)};
                  },

                  X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const BlendedVolumeStyle>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<BlendedVolumeStyle>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const BlendedVolumeStyle>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void BlendedVolumeStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void BlendedVolumeStyle::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesWeightConstant1(getWeightConstant1(), nodeTypeName(), getDEF(),
                             out);

  checkRangesWeightConstant2(getWeightConstant2(), nodeTypeName(), getDEF(),
                             out);
}

void BlendedVolumeStyle::checkRangesWeightConstant1(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "weightConstant1",
                        x3d::core::rangeDetail("weightConstant1", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "weightConstant1",
        x3d::core::rangeDetail("weightConstant1", value, "must be at most 1")});
}

void BlendedVolumeStyle::checkRangesWeightConstant2(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "weightConstant2",
                        x3d::core::rangeDetail("weightConstant2", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "weightConstant2",
        x3d::core::rangeDetail("weightConstant2", value, "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createBlendedVolumeStyle() {
  return std::make_shared<BlendedVolumeStyle>();
}

static void cloneFields(const BlendedVolumeStyle &src, BlendedVolumeStyle &dst,
                        Remap &remap) {
  dst.X3DVolumeRenderStyleNode::setEnabled(
      src.X3DVolumeRenderStyleNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRenderStyle(remap(src.getRenderStyle()));
  dst.setVoxels(remap(src.getVoxels()));
  dst.setWeightConstant1Unchecked(src.getWeightConstant1());
  dst.setWeightConstant2Unchecked(src.getWeightConstant2());
  dst.setWeightFunction1(src.getWeightFunction1());
  dst.setWeightFunction2(src.getWeightFunction2());
  dst.setWeightTransferFunction1(remap(src.getWeightTransferFunction1()));
  dst.setWeightTransferFunction2(remap(src.getWeightTransferFunction2()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneBlendedVolumeStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(BlendedVolumeStyle))
    return nullptr;
  auto dst = std::make_shared<BlendedVolumeStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const BlendedVolumeStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
