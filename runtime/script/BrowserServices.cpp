#include "BrowserServices.hpp"

#include "SceneNames.hpp"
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

[[noreturn]] std::any invalidName(const char *op, const std::string &name) {
  throw std::invalid_argument(std::string(op) + ": INVALID_NAME '" + name + "'");
}

std::any updateNamedNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "updateNamedNode");
  const auto &name = arg<SFString>(args, 0);
  auto &node = arg<SFNode>(args, 1);
  if (!node) throw std::invalid_argument("updateNamedNode: INVALID_NODE (null or disposed node)");
  if (name.empty()) return invalidName("updateNamedNode", name);
  scene_names::updateNamed(sceneOf(sai, "updateNamedNode"), name, node);
  return {};
}

std::any removeNamedNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "removeNamedNode");
  const auto &name = arg<SFString>(args, 0);
  if (scene_names::removeNamed(sceneOf(sai, "removeNamedNode"), name) != scene_names::Status::Ok)
    return invalidName("removeNamedNode", name);
  return {};
}

std::any importedNode(SaiContext &sai, std::vector<std::any> &args) {
  const auto &name = arg<SFString>(args, 0);
  SFNode node = scene_names::importedNode(sceneOf(sai, "getImportedNode"), name);
  if (!node) return invalidName("getImportedNode", name);
  return node;
}

std::any updateImportedNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "updateImportedNode");
  auto &inl = arg<SFNode>(args, 0);
  const auto &exported = arg<SFString>(args, 1);
  const auto &alias = arg<SFString>(args, 2);
  if (alias.empty()) return invalidName("updateImportedNode", alias);
  switch (scene_names::updateImported(sceneOf(sai, "updateImportedNode"), inl.get(), exported,
                                      alias)) {
  case scene_names::Status::Ok: return {};
  case scene_names::Status::NotExported: return invalidName("updateImportedNode", exported);
  default:
    throw std::invalid_argument(
        "updateImportedNode: INVALID_NODE (not a loaded Inline with a DEF name)");
  }
}

std::any removeImportedNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "removeImportedNode");
  const auto &name = arg<SFString>(args, 0);
  if (scene_names::removeImported(sceneOf(sai, "removeImportedNode"), name) !=
      scene_names::Status::Ok)
    return invalidName("removeImportedNode", name);
  return {};
}

std::any exportedNode(SaiContext &sai, std::vector<std::any> &args) {
  const auto &name = arg<SFString>(args, 0);
  SFNode node = scene_names::exportedNode(sceneOf(sai, "getExportedNode"), name);
  if (!node) return invalidName("getExportedNode", name);
  return node;
}

std::any updateExportedNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "updateExportedNode");
  const auto &name = arg<SFString>(args, 0);
  auto &node = arg<SFNode>(args, 1);
  Scene &scene = sceneOf(sai, "updateExportedNode");
  const std::string def = scene_names::defNameOf(scene, node.get());
  if (def.empty())
    throw std::invalid_argument("updateExportedNode: INVALID_NODE (the node has no DEF name)");
  if (name.empty()) return invalidName("updateExportedNode", name);
  scene_names::updateExported(scene, def, name);
  return {};
}

std::any removeExportedNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "removeExportedNode");
  const auto &name = arg<SFString>(args, 0);
  if (scene_names::removeExported(sceneOf(sai, "removeExportedNode"), name) !=
      scene_names::Status::Ok)
    return invalidName("removeExportedNode", name);
  return {};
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

// Ops are named by the native call, not the script-visible method: the
// DEF/IMPORT/EXPORT edits take ECMAScript's argument order (ISO/IEC 19777-1),
// which differs from the X3DRC Java host's own ops of the same method names.
const std::vector<Op> &ops() {
  static const std::vector<Op> table = {
      {"currentSpeed", {}, T::SFFloat, currentSpeed},
      {"worldURL", {}, T::SFString, worldUrl},
      {"rootNodes", {}, T::MFNode, rootNodes},
      {"getNamedNode", {T::SFString}, T::SFNode, namedNode},
      {"defs.update", {T::SFString, T::SFNode}, std::nullopt, updateNamedNode},
      {"defs.remove", {T::SFString}, std::nullopt, removeNamedNode},
      {"imports.get", {T::SFString}, T::SFNode, importedNode},
      {"imports.update", {T::SFNode, T::SFString, T::SFString}, std::nullopt,
       updateImportedNode},
      {"imports.remove", {T::SFString}, std::nullopt, removeImportedNode},
      {"exports.get", {T::SFString}, T::SFNode, exportedNode},
      {"exports.update", {T::SFString, T::SFNode}, std::nullopt, updateExportedNode},
      {"exports.remove", {T::SFString}, std::nullopt, removeExportedNode},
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
  scene.updateNamedNode = function (name, node) { call('defs.update', String(name), node); };
  scene.removeNamedNode = function (name) { call('defs.remove', String(name)); };
  scene.getImportedNode = function (name) { return call('imports.get', String(name)); };
  scene.updateImportedNode = function (inline, exported, imported) {
    call('imports.update', inline, String(exported),
         String(imported === undefined ? exported : imported));
  };
  scene.removeImportedNode = function (name) { call('imports.remove', String(name)); };
  scene.getExportedNode = function (name) { return call('exports.get', String(name)); };
  scene.updateExportedNode = function (name, node) { call('exports.update', String(name), node); };
  scene.removeExportedNode = function (name) { call('exports.remove', String(name)); };
  scene.createNode = function (type) { return call('createNode', String(type)); };
  scene.addRootNode = function (node) { call('addRootNode', node); };
  scene.removeRootNode = function (node) { call('removeRootNode', node); };
  scene.addRoute = function (a, b, c, d) { return B.addRoute(a, b, c, d); };
  scene.deleteRoute = function (a, b, c, d) { return B.deleteRoute(a, b, c, d); };
  getter(B, 'currentScene', function () { return scene; });
})(Browser);
)JS";

} // namespace x3d::runtime::browser
