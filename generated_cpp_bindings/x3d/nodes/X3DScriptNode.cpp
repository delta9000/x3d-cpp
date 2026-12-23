#include "x3d/nodes/X3DScriptNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DScriptNode::X3DScriptNode() noexcept
    : _autoRefresh{getDefaultAutoRefresh()},
      _autoRefreshTimeLimit{getDefaultAutoRefreshTimeLimit()}, _description{},
      _IS{getDefaultIS()}, _load{getDefaultLoad()},
      _metadata{getDefaultMetadata()}, _url{} {}

X3DScriptNode::~X3DScriptNode() {
  releaseNodeRefs(_IS);
  releaseNodeRefs(_metadata);
}

SFTime X3DScriptNode::getDefaultAutoRefresh() { return 0; }

void X3DScriptNode::validateAutoRefresh(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("autoRefresh must be at least 0");
}

void X3DScriptNode::setAutoRefresh(const SFTime &value) {
  validateAutoRefresh(value);
  setAutoRefreshUnchecked(value);
}

void X3DScriptNode::setAutoRefreshUnchecked(const SFTime &value) {
  _autoRefresh = value;
}

void X3DScriptNode::setAutoRefresh(SFTime &&value) {
  validateAutoRefresh(value);
  _autoRefresh = std::move(value);
}

SFTime X3DScriptNode::getDefaultAutoRefreshTimeLimit() { return 3600; }

void X3DScriptNode::validateAutoRefreshTimeLimit(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("autoRefreshTimeLimit must be at least 0");
}

void X3DScriptNode::setAutoRefreshTimeLimit(const SFTime &value) {
  validateAutoRefreshTimeLimit(value);
  setAutoRefreshTimeLimitUnchecked(value);
}

void X3DScriptNode::setAutoRefreshTimeLimitUnchecked(const SFTime &value) {
  _autoRefreshTimeLimit = value;
}

void X3DScriptNode::setAutoRefreshTimeLimit(SFTime &&value) {
  validateAutoRefreshTimeLimit(value);
  _autoRefreshTimeLimit = std::move(value);
}

void X3DScriptNode::setDescription(const SFString &value) {
  _description = value;
}

void X3DScriptNode::setDescription(SFString &&value) {
  _description = std::move(value);
}

SFNode X3DScriptNode::getDefaultIS() { return nullptr; }

const std::vector<std::string> &X3DScriptNode::acceptableISNodeTypes() {
  static const std::vector<std::string> types = {"IS"};
  return types;
}

void X3DScriptNode::setIS(const SFNode &value) { _IS = value; }

void X3DScriptNode::setIS(SFNode &&value) { _IS = std::move(value); }

SFBool X3DScriptNode::getDefaultLoad() { return true; }

SFNode X3DScriptNode::getDefaultMetadata() { return nullptr; }

const std::vector<std::string> &X3DScriptNode::acceptableMetadataNodeTypes() {
  static const std::vector<std::string> types = {"X3DMetadataObject"};
  return types;
}

void X3DScriptNode::setMetadata(const SFNode &value) { _metadata = value; }

void X3DScriptNode::setMetadata(SFNode &&value) {
  _metadata = std::move(value);
}

void X3DScriptNode::setUrl(const MFString &value) { _url = value; }

void X3DScriptNode::setUrl(MFString &&value) { _url = std::move(value); }

std::string X3DScriptNode::nodeTypeName() const { return "X3DScriptNode"; }

std::string X3DScriptNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DScriptNode::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &X3DScriptNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoRefresh", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DScriptNode>(n).getAutoRefresh());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).setAutoRefreshUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).getAutoRefresh(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "autoRefreshTimeLimit", X3DFieldType::SFTime, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DScriptNode>(n).getAutoRefreshTimeLimit());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).setAutoRefreshTimeLimitUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).getAutoRefreshTimeLimit(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DScriptNode>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).setDescription(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DScriptNode>(n).getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "load", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DScriptNode>(n).getLoad());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).setLoad(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).getLoad(), &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DScriptNode>(n).getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "url", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DScriptNode>(n).getUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).setUrl(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).getUrl(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DScriptNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DScriptNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DScriptNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DScriptNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DScriptNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DScriptNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DScriptNode>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DScriptNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DScriptNode::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesAutoRefresh(getAutoRefresh(), nodeTypeName(), getDEF(), out);

  checkRangesAutoRefreshTimeLimit(getAutoRefreshTimeLimit(), nodeTypeName(),
                                  getDEF(), out);
}

void X3DScriptNode::checkRangesAutoRefresh(const SFTime &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "autoRefresh",
        x3d::core::rangeDetail("autoRefresh", value, "must be at least 0")});
}

void X3DScriptNode::checkRangesAutoRefreshTimeLimit(
    const SFTime &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "autoRefreshTimeLimit",
                        x3d::core::rangeDetail("autoRefreshTimeLimit", value,
                                               "must be at least 0")});
}

} // namespace x3d::nodes
