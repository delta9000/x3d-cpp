#include "x3d/nodes/Normal.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Normal::Normal() noexcept : _vector{} {}

Normal::~Normal() = default;

std::string Normal::getContainerFieldType() {
  return "containerFieldChoicesX3DNormalNode";
}

void Normal::validateVector(const MFVec3f &value) {
  for (const auto &v : value) {

    if (v.x < -1.0f)
      throw std::out_of_range("vector.x must be at least -1");
    if (v.x > 1.0f)
      throw std::out_of_range("vector.x must be at most 1");

    if (v.y < -1.0f)
      throw std::out_of_range("vector.y must be at least -1");
    if (v.y > 1.0f)
      throw std::out_of_range("vector.y must be at most 1");

    if (v.z < -1.0f)
      throw std::out_of_range("vector.z must be at least -1");
    if (v.z > 1.0f)
      throw std::out_of_range("vector.z must be at most 1");
  }
}

void Normal::setVector(const MFVec3f &value) {
  validateVector(value);
  setVectorUnchecked(value);
}

void Normal::setVectorUnchecked(const MFVec3f &value) { _vector = value; }

void Normal::setVector(MFVec3f &&value) {
  validateVector(value);
  _vector = std::move(value);
}

std::string Normal::nodeTypeName() const { return "Normal"; }

std::string Normal::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Normal::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Normal::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Normal>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Normal>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Normal>(n).X3DNode::getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Normal>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Normal>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Normal>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "vector", X3DFieldType::MFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Normal>(n).getVector());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Normal>(n).setVectorUnchecked(std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Normal>(n).getVector(), &typeid(MFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Normal>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Normal>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Normal>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Normal>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Normal>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Normal>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Normal>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Normal>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Normal>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Normal>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Normal>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Normal>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Normal>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Normal>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Normal>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Normal::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Normal::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesVector(getVector(), nodeTypeName(), getDEF(), out);
}

void Normal::checkRangesVector(const MFVec3f &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v.x < -1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "vector",
          x3d::core::rangeDetail("vector.x", v.x, "must be at least -1")});
    if (v.x > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "vector",
          x3d::core::rangeDetail("vector.x", v.x, "must be at most 1")});

    if (v.y < -1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "vector",
          x3d::core::rangeDetail("vector.y", v.y, "must be at least -1")});
    if (v.y > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "vector",
          x3d::core::rangeDetail("vector.y", v.y, "must be at most 1")});

    if (v.z < -1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "vector",
          x3d::core::rangeDetail("vector.z", v.z, "must be at least -1")});
    if (v.z > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "vector",
          x3d::core::rangeDetail("vector.z", v.z, "must be at most 1")});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createNormal() { return std::make_shared<Normal>(); }

static void cloneFields(const Normal &src, Normal &dst, Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.shareVector(src);
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneNormal(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Normal))
    return nullptr;
  auto dst = std::make_shared<Normal>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Normal>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
