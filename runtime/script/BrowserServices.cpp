#include "BrowserServices.hpp"

#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <cctype>
#include <stdexcept>
#include <string>

namespace x3d::runtime::browser {
namespace {

using T = X3DFieldType;

template <class V> V &arg(std::vector<std::any> &args, std::size_t i) {
  return std::any_cast<V &>(args.at(i));
}

const BrowserHooks &hooks(SaiContext &sai) { return sai.browserHooks(); }

Scene &sceneOf(SaiContext &sai, const char *op) {
  Scene *scene = hooks(sai).scene ? hooks(sai).scene() : nullptr;
  if (!scene)
    throw std::logic_error(std::string(op) + ": this host provides no currentScene");
  return *scene;
}

void requireSceneWrite(SaiContext &sai, const char *op) {
  if (!sai.script().getDirectOutput())
    throw std::logic_error(std::string(op) +
                           ": Script directOutput=FALSE forbids changing the scene");
}

// A node type name is an X3D identifier; anything else never names a node.
bool isTypeName(const std::string &name) {
  if (name.empty() || name.size() > 64) return false;
  if (!std::isalpha(static_cast<unsigned char>(name[0]))) return false;
  for (const char c : name)
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return false;
  return true;
}

std::any currentSpeed(SaiContext &sai, std::vector<std::any> &) {
  return SFFloat(hooks(sai).currentSpeed ? hooks(sai).currentSpeed() : 0.0);
}

std::any worldUrl(SaiContext &sai, std::vector<std::any> &) {
  return SFString(hooks(sai).worldUrl ? hooks(sai).worldUrl() : std::string());
}

std::any rootNodes(SaiContext &sai, std::vector<std::any> &) {
  MFNode roots;
  for (const auto &node : sceneOf(sai, "rootNodes").rootNodes)
    if (node) roots.push_back(node);
  return roots;
}

std::any namedNode(SaiContext &sai, std::vector<std::any> &args) {
  const auto &name = arg<SFString>(args, 0);
  Scene &scene = sceneOf(sai, "getNamedNode");
  const auto it = scene.defs.find(name);
  if (it == scene.defs.end() || !it->second)
    throw std::invalid_argument("getNamedNode: INVALID_NAME '" + name + "'");
  return SFNode(it->second);
}

std::any createNode(SaiContext &sai, std::vector<std::any> &args) {
  const auto &type = arg<SFString>(args, 0);
  SFNode node = isTypeName(type) ? x3d::nodes::createX3DNode(type) : nullptr;
  if (!node) throw std::invalid_argument("createNode: unknown node type '" + type + "'");
  sai.retainCreated({node});
  return node;
}

std::any addRootNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "addRootNode");
  auto &node = arg<SFNode>(args, 0);
  if (!node) throw std::invalid_argument("addRootNode: INVALID_NODE (null or disposed node)");
  sai.context().addRootNode(sceneOf(sai, "addRootNode"), node);
  return {};
}

std::any removeRootNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "removeRootNode");
  auto &node = arg<SFNode>(args, 0);
  if (!node)
    throw std::invalid_argument("removeRootNode: INVALID_NODE (null or disposed node)");
  sai.context().removeRootNode(sceneOf(sai, "removeRootNode"), node.get());
  return {};
}

std::any createFromUrl(SaiContext &sai, std::vector<std::any> &args) {
  auto &url = arg<MFString>(args, 0);
  auto &node = arg<SFNode>(args, 1);
  const auto &field = arg<SFString>(args, 2);
  if (!hooks(sai).createFromUrl)
    throw std::logic_error("createX3DFromURL: this host fetches no urls");
  if (!node) throw std::invalid_argument("createX3DFromURL: INVALID_NODE (null or disposed node)");
  const auto info = sai.fieldInfo(*node, field);
  if (!info || info->type != T::MFNode ||
      (info->access != AccessType::InputOnly && info->access != AccessType::InputOutput))
    throw std::invalid_argument("createX3DFromURL: '" + field + "' is not an MFNode input of " +
                                node->nodeTypeName());
  if (!sai.mayWrite(node.get()))
    throw std::logic_error("createX3DFromURL: Script directOutput=FALSE forbids sending to "
                           "another node");
  hooks(sai).createFromUrl(std::move(url), node, info->x3dName);
  return {};
}

void request(SaiContext &sai, BrowserRequest r, const char *op) {
  if (!hooks(sai).request)
    throw std::logic_error(std::string(op) + ": this host takes no world requests");
  r.script = &sai.script();
  hooks(sai).request(std::move(r));
}

std::any loadUrl(SaiContext &sai, std::vector<std::any> &args) {
  BrowserRequest r;
  r.kind = BrowserRequest::Kind::LoadUrl;
  r.url = std::move(arg<MFString>(args, 0));
  r.parameter = std::move(arg<MFString>(args, 1));
  request(sai, std::move(r), "loadURL");
  return {};
}

std::any replaceWorld(SaiContext &sai, std::vector<std::any> &args) {
  BrowserRequest r;
  r.kind = BrowserRequest::Kind::ReplaceWorld;
  for (auto &node : arg<MFNode>(args, 0))
    if (node) r.nodes.push_back(std::move(node));
  if (Scene *scene = hooks(sai).scene ? hooks(sai).scene() : nullptr)
    r.authorFields = scene->authorFields;
  request(sai, std::move(r), "replaceWorld");
  return {};
}

const std::vector<Op> &ops() {
  static const std::vector<Op> table = {
      {"currentSpeed", {}, T::SFFloat, currentSpeed},
      {"worldURL", {}, T::SFString, worldUrl},
      {"rootNodes", {}, T::MFNode, rootNodes},
      {"getNamedNode", {T::SFString}, T::SFNode, namedNode},
      {"createNode", {T::SFString}, T::SFNode, createNode},
      {"addRootNode", {T::SFNode}, std::nullopt, addRootNode},
      {"removeRootNode", {T::SFNode}, std::nullopt, removeRootNode},
      {"createX3DFromURL", {T::MFString, T::SFNode, T::SFString}, std::nullopt, createFromUrl},
      {"loadURL", {T::MFString, T::MFString}, std::nullopt, loadUrl},
      {"replaceWorld", {T::MFNode}, std::nullopt, replaceWorld},
  };
  return table;
}

} // namespace

const Op *findOp(std::string_view name) {
  for (const auto &op : ops())
    if (name == op.name) return &op;
  return nullptr;
}

// ES5.1, run once per script with Browser[kNativeName] installed. A string
// argument where the services take MFString is wrapped in a one-entry list.
const char *const kBrowserPrelude = R"JS((function (B) {
  var call = B.__x3dBrowserCall;
  delete B.__x3dBrowserCall;
  function list(v) { return typeof v === 'string' ? new MFString(v) : v; }
  function nodes(v) { return v && v.rootNodes && v.rootNodes !== v ? v.rootNodes : v; }
  function getter(o, name, fn) {
    Object.defineProperty(o, name, { get: fn, enumerable: true, configurable: true });
  }
  getter(B, 'name', function () { return B.getName(); });
  getter(B, 'version', function () { return B.getVersion(); });
  getter(B, 'currentSpeed', function () { return call('currentSpeed'); });
  B.getCurrentSpeed = function () { return call('currentSpeed'); };
  B.getCurrentFrameRate = function () { return B.currentFrameRate; };
  B.getWorldURL = function () { return call('worldURL'); };
  B.createX3DFromURL = function (url, node, event) {
    call('createX3DFromURL', list(url), node, String(event));
  };
  B.createVrmlFromURL = B.createX3DFromURL;
  B.loadURL = function (url, parameter) {
    call('loadURL', list(url), list(parameter === undefined ? new MFString() : parameter));
  };
  B.replaceWorld = function (n) { call('replaceWorld', nodes(n)); };
  var scene = {};
  getter(scene, 'rootNodes', function () { return call('rootNodes'); });
  getter(scene, 'worldURL', function () { return call('worldURL'); });
  scene.getNamedNode = function (name) { return call('getNamedNode', String(name)); };
  scene.createNode = function (type) { return call('createNode', String(type)); };
  scene.addRootNode = function (node) { call('addRootNode', node); };
  scene.removeRootNode = function (node) { call('removeRootNode', node); };
  scene.addRoute = function (a, b, c, d) { return B.addRoute(a, b, c, d); };
  scene.deleteRoute = function (a, b, c, d) { return B.deleteRoute(a, b, c, d); };
  getter(B, 'currentScene', function () { return scene; });
})(Browser);
)JS";

} // namespace x3d::runtime::browser
