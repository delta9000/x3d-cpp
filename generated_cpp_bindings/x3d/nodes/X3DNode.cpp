#include "x3d/nodes/X3DNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <utility>

#include <cstdio>

namespace x3d::core {
std::string X3DVersion::str() const {
  return std::to_string(major) + "." + std::to_string(minor);
}

std::string RangeDiagnostic::message() const {
  std::string text = nodeType + "." + fieldName + ": " + detail;
  if (!defName.empty() || line != 0) {
    text += " (";
    if (!defName.empty())
      text += "DEF '" + defName + "'";
    if (!defName.empty() && line != 0)
      text += ", ";
    if (line != 0)
      text += "line " + std::to_string(line);
    text += ")";
  }
  return text;
}

std::string rangeDetail(const char *label, double value, const char *rule) {
  char text[32];
  std::snprintf(text, sizeof text, "%.7g", value);
  return std::string(label) + " is " + text + ", " + rule;
}

std::vector<std::string> parseEnumTokens(const std::string &s) {
  std::vector<std::string> out;
  std::size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' ||
                            s[i] == '\r' || s[i] == ','))
      ++i;
    std::size_t j = i;
    while (j < s.size() && s[j] != ' ' && s[j] != '\t' && s[j] != '\n' &&
           s[j] != '\r' && s[j] != ',')
      ++j;
    if (j > i)
      out.push_back(s.substr(i, j - i));
    i = j;
  }
  return out;
}

namespace {
// The outermost releaseNodeRefs call owns the queue; nested calls (from the
// destructors it runs) append to it, so destruction depth stays at one level.
thread_local std::vector<SFNode> *tReleaseQueue = nullptr;

void queueRelease(std::vector<SFNode> &queue, SFNode &node) noexcept {
  if (node.use_count() != 1) {
    node.reset(); // empty, or another owner keeps it alive
    return;
  }
  try {
    queue.push_back(std::move(node));
  } catch (...) {
    node.reset(); // out of memory: fall back to direct destruction
  }
}

template <class Fn> void withReleaseQueue(Fn &&enqueue) noexcept {
  if (tReleaseQueue != nullptr) {
    enqueue(*tReleaseQueue);
    return;
  }
  std::vector<SFNode> queue;
  tReleaseQueue = &queue;
  enqueue(queue);
  while (!queue.empty()) {
    SFNode last = std::move(queue.back());
    queue.pop_back();
    last.reset();
  }
  tReleaseQueue = nullptr;
}
} // namespace

void releaseNodeRefs(SFNode &node) noexcept {
  withReleaseQueue(
      [&](std::vector<SFNode> &queue) { queueRelease(queue, node); });
}

void releaseNodeRefs(MFNode &nodes) noexcept {
  withReleaseQueue([&](std::vector<SFNode> &queue) {
    for (SFNode &node : nodes) {
      queueRelease(queue, node);
    }
  });
  nodes.clear();
}
} // namespace x3d::core

namespace x3d::nodes {
using namespace x3d::core;

X3DNode::X3DNode() noexcept
    : _IS{getDefaultIS()}, _metadata{getDefaultMetadata()}, _DEF{}, _USE{},
      _class_{}, _id{}, _style{} {}

X3DNode::~X3DNode() {
  releaseNodeRefs(_IS);
  releaseNodeRefs(_metadata);
}

SFNode X3DNode::getDefaultIS() { return nullptr; }

const std::vector<std::string> &X3DNode::acceptableISNodeTypes() {
  static const std::vector<std::string> types = {"IS"};
  return types;
}

void X3DNode::setIS(const SFNode &value) { _IS = value; }

void X3DNode::setIS(SFNode &&value) { _IS = std::move(value); }

SFNode X3DNode::getDefaultMetadata() { return nullptr; }

const std::vector<std::string> &X3DNode::acceptableMetadataNodeTypes() {
  static const std::vector<std::string> types = {"X3DMetadataObject"};
  return types;
}

void X3DNode::setMetadata(const SFNode &value) { _metadata = value; }

void X3DNode::setMetadata(SFNode &&value) { _metadata = std::move(value); }

void X3DNode::setDEF(const SFString &value) { _DEF = value; }

void X3DNode::setDEF(SFString &&value) { _DEF = std::move(value); }

void X3DNode::setUSE(const SFString &value) { _USE = value; }

void X3DNode::setUSE(SFString &&value) { _USE = std::move(value); }

void X3DNode::setClass_(const SFString &value) { _class_ = value; }

void X3DNode::setClass_(SFString &&value) { _class_ = std::move(value); }

void X3DNode::setId(const SFString &value) { _id = value; }

void X3DNode::setId(SFString &&value) { _id = std::move(value); }

void X3DNode::setStyle(const SFString &value) { _style = value; }

void X3DNode::setStyle(SFString &&value) { _style = std::move(value); }

std::string X3DNode::nodeTypeName() const { return "X3DNode"; }

std::string X3DNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DNode::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &X3DNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNode>(n).getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNode>(n).setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNode>(n).getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNode>(n).getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNode>(n).setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNode>(n).getMetadata(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNode>(n).getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNode>(n).setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNode>(n).getDEF(), &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNode>(n).getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNode>(n).setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNode>(n).getUSE(), &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNode>(n).getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNode>(n).setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNode>(n).getClass_(), &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNode>(n).getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNode>(n).setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNode>(n).getId(), &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DNode>(n).getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNode>(n).setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNode>(n).getStyle(), &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DNode::validateRanges(std::vector<RangeDiagnostic> & /*out*/) const {}

} // namespace x3d::nodes
