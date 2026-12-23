#include "x3d/nodes/Sound.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Sound::Sound() noexcept
    : _children{}, _direction{getDefaultDirection()},
      _intensity{getDefaultIntensity()}, _location{getDefaultLocation()},
      _maxBack{getDefaultMaxBack()}, _maxFront{getDefaultMaxFront()},
      _minBack{getDefaultMinBack()}, _minFront{getDefaultMinFront()},
      _priority{getDefaultPriority()}, _source{getDefaultSource()},
      _spatialize{getDefaultSpatialize()} {}

Sound::~Sound() {
  releaseNodeRefs(_children);
  releaseNodeRefs(_source);
}

std::string Sound::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &Sound::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {
      "X3DSoundChannelNode", "X3DSoundProcessingNode", "X3DSoundSourceNode"};
  return types;
}

void Sound::setChildren(const MFNode &value) { _children = value; }

void Sound::setChildren(MFNode &&value) { _children = std::move(value); }

SFVec3f Sound::getDefaultDirection() { return SFVec3f{0, 0, 1}; }

SFFloat Sound::getDefaultIntensity() { return 1; }

void Sound::validateIntensity(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("intensity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("intensity must be at most 1");
}

void Sound::setIntensity(const SFFloat &value) {
  validateIntensity(value);
  setIntensityUnchecked(value);
}

void Sound::setIntensityUnchecked(const SFFloat &value) { _intensity = value; }

SFVec3f Sound::getDefaultLocation() { return SFVec3f{0, 0, 0}; }

SFFloat Sound::getDefaultMaxBack() { return 10; }

void Sound::validateMaxBack(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("maxBack must be at least 0");
}

void Sound::setMaxBack(const SFFloat &value) {
  validateMaxBack(value);
  setMaxBackUnchecked(value);
}

void Sound::setMaxBackUnchecked(const SFFloat &value) { _maxBack = value; }

SFFloat Sound::getDefaultMaxFront() { return 10; }

void Sound::validateMaxFront(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("maxFront must be at least 0");
}

void Sound::setMaxFront(const SFFloat &value) {
  validateMaxFront(value);
  setMaxFrontUnchecked(value);
}

void Sound::setMaxFrontUnchecked(const SFFloat &value) { _maxFront = value; }

SFFloat Sound::getDefaultMinBack() { return 1; }

void Sound::validateMinBack(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("minBack must be at least 0");
}

void Sound::setMinBack(const SFFloat &value) {
  validateMinBack(value);
  setMinBackUnchecked(value);
}

void Sound::setMinBackUnchecked(const SFFloat &value) { _minBack = value; }

SFFloat Sound::getDefaultMinFront() { return 1; }

void Sound::validateMinFront(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("minFront must be at least 0");
}

void Sound::setMinFront(const SFFloat &value) {
  validateMinFront(value);
  setMinFrontUnchecked(value);
}

void Sound::setMinFrontUnchecked(const SFFloat &value) { _minFront = value; }

SFFloat Sound::getDefaultPriority() { return 0; }

void Sound::validatePriority(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("priority must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("priority must be at most 1");
}

void Sound::setPriority(const SFFloat &value) {
  validatePriority(value);
  setPriorityUnchecked(value);
}

void Sound::setPriorityUnchecked(const SFFloat &value) { _priority = value; }

SFNode Sound::getDefaultSource() { return nullptr; }

const std::vector<std::string> &Sound::acceptableSourceNodeTypes() {
  static const std::vector<std::string> types = {"X3DSoundSourceNode"};
  return types;
}

void Sound::setSource(const SFNode &value) { _source = value; }

void Sound::setSource(SFNode &&value) { _source = std::move(value); }

SFBool Sound::getDefaultSpatialize() { return true; }

std::string Sound::nodeTypeName() const { return "Sound"; }

std::string Sound::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Sound::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Sound::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Sound>(n).X3DSoundNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).X3DSoundNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).X3DSoundNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getChildren(), &typeid(MFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "direction", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getDirection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setDirection(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getDirection(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).X3DSoundNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).X3DSoundNode::setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).X3DSoundNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "intensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setIntensityUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getIntensity(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).X3DNode::getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "location", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getLocation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setLocation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getLocation(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "maxBack", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getMaxBack());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setMaxBackUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getMaxBack(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "maxFront", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getMaxFront());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setMaxFrontUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getMaxFront(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "minBack", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getMinBack());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setMinBackUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getMinBack(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "minFront", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getMinFront());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setMinFrontUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getMinFront(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "priority", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getPriority());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setPriorityUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getPriority(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "source", X3DFieldType::SFNode, AccessType::InputOutput, "source",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getSource());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setSource(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getSource(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "spatialize", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).getSpatialize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).setSpatializeUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).getSpatialize(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Sound>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Sound>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Sound>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Sound::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Sound::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesIntensity(getIntensity(), nodeTypeName(), getDEF(), out);

  checkRangesMaxBack(getMaxBack(), nodeTypeName(), getDEF(), out);

  checkRangesMaxFront(getMaxFront(), nodeTypeName(), getDEF(), out);

  checkRangesMinBack(getMinBack(), nodeTypeName(), getDEF(), out);

  checkRangesMinFront(getMinFront(), nodeTypeName(), getDEF(), out);

  checkRangesPriority(getPriority(), nodeTypeName(), getDEF(), out);
}

void Sound::checkRangesIntensity(const SFFloat &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "intensity",
        x3d::core::rangeDetail("intensity", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "intensity",
        x3d::core::rangeDetail("intensity", value, "must be at most 1")});
}

void Sound::checkRangesMaxBack(const SFFloat &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "maxBack",
        x3d::core::rangeDetail("maxBack", value, "must be at least 0")});
}

void Sound::checkRangesMaxFront(const SFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "maxFront",
        x3d::core::rangeDetail("maxFront", value, "must be at least 0")});
}

void Sound::checkRangesMinBack(const SFFloat &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "minBack",
        x3d::core::rangeDetail("minBack", value, "must be at least 0")});
}

void Sound::checkRangesMinFront(const SFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "minFront",
        x3d::core::rangeDetail("minFront", value, "must be at least 0")});
}

void Sound::checkRangesPriority(const SFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "priority",
        x3d::core::rangeDetail("priority", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "priority",
        x3d::core::rangeDetail("priority", value, "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createSound() { return std::make_shared<Sound>(); }

static void cloneFields(const Sound &src, Sound &dst, Remap &remap) {
  dst.X3DSoundNode::setDescription(src.X3DSoundNode::getDescription());
  dst.setChildren(remap(src.getChildren()));
  dst.setDirection(src.getDirection());
  dst.X3DSoundNode::setEnabled(src.X3DSoundNode::getEnabled());
  dst.setIntensityUnchecked(src.getIntensity());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLocation(src.getLocation());
  dst.setMaxBackUnchecked(src.getMaxBack());
  dst.setMaxFrontUnchecked(src.getMaxFront());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMinBackUnchecked(src.getMinBack());
  dst.setMinFrontUnchecked(src.getMinFront());
  dst.setPriorityUnchecked(src.getPriority());
  dst.setSource(remap(src.getSource()));
  dst.setSpatializeUnchecked(src.getSpatialize());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneSound(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Sound))
    return nullptr;
  auto dst = std::make_shared<Sound>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Sound>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
