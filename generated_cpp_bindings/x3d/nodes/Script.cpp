#include "x3d/nodes/Script.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Script::Script() noexcept
    : _directOutput{getDefaultDirectOutput()}, _field{},
      _mustEvaluate{getDefaultMustEvaluate()}, _sourceCode{} {}

Script::~Script() { releaseNodeRefs(_field); }

std::string Script::getContainerFieldType() {
  return "containerFieldChoicesX3DUrlObject";
}

SFBool Script::getDefaultDirectOutput() { return false; }

const std::vector<std::string> &Script::acceptableFieldNodeTypes() {
  static const std::vector<std::string> types = {"field"};
  return types;
}

void Script::setField(const MFNode &value) { _field = value; }

void Script::setField(MFNode &&value) { _field = std::move(value); }

SFBool Script::getDefaultMustEvaluate() { return false; }

void Script::setSourceCode(const SFString &value) { _sourceCode = value; }

void Script::setSourceCode(SFString &&value) { _sourceCode = std::move(value); }

std::string Script::nodeTypeName() const { return "Script"; }

std::string Script::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Script::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Script::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoRefresh", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Script>(n).X3DScriptNode::getAutoRefresh());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DScriptNode::setAutoRefreshUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DScriptNode::getAutoRefresh(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "autoRefreshTimeLimit", X3DFieldType::SFTime, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n)
                              .X3DScriptNode::getAutoRefreshTimeLimit());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DScriptNode::setAutoRefreshTimeLimitUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n)
                       .X3DScriptNode::getAutoRefreshTimeLimit(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Script>(n).X3DScriptNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DScriptNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DScriptNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "directOutput", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).getDirectOutput());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).setDirectOutputUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).getDirectOutput(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "field", X3DFieldType::MFNode, AccessType::InputOutput, "field",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).getField());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).setField(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).getField(), &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).X3DScriptNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DScriptNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DScriptNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "load", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).X3DScriptNode::getLoad());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DScriptNode::setLoad(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DScriptNode::getLoad(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Script>(n).X3DScriptNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DScriptNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DScriptNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "mustEvaluate", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).getMustEvaluate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).setMustEvaluateUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).getMustEvaluate(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "sourceCode", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).getSourceCode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).setSourceCode(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).getSourceCode(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "url", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).X3DScriptNode::getUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DScriptNode::setUrl(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DScriptNode::getUrl(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Script>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Script>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Script>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Script::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Script::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DScriptNode::checkRangesAutoRefresh(X3DScriptNode::getAutoRefresh(),
                                        nodeTypeName(), getDEF(), out);

  X3DScriptNode::checkRangesAutoRefreshTimeLimit(
      X3DScriptNode::getAutoRefreshTimeLimit(), nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createScript() { return std::make_shared<Script>(); }

static void cloneFields(const Script &src, Script &dst, Remap &remap) {
  dst.X3DScriptNode::setAutoRefreshUnchecked(
      src.X3DScriptNode::getAutoRefresh());
  dst.X3DScriptNode::setAutoRefreshTimeLimitUnchecked(
      src.X3DScriptNode::getAutoRefreshTimeLimit());
  dst.X3DScriptNode::setDescription(src.X3DScriptNode::getDescription());
  dst.setDirectOutputUnchecked(src.getDirectOutput());
  dst.setField(remap(src.getField()));
  dst.X3DScriptNode::setIS(remap(src.X3DScriptNode::getIS()));
  dst.X3DScriptNode::setLoad(src.X3DScriptNode::getLoad());
  dst.X3DScriptNode::setMetadata(remap(src.X3DScriptNode::getMetadata()));
  dst.setMustEvaluateUnchecked(src.getMustEvaluate());
  dst.setSourceCode(src.getSourceCode());
  dst.X3DScriptNode::setUrl(src.X3DScriptNode::getUrl());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneScript(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Script))
    return nullptr;
  auto dst = std::make_shared<Script>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Script>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
