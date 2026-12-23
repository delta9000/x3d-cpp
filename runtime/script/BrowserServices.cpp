#include "BrowserServices.hpp"

#include "BrowserHooks.hpp"
#include "SaiContext.hpp"
#include "SceneInfo.hpp"
#include "SceneNames.hpp"
#include "X3DDocument.hpp"
#include "ProfileFit.hpp"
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
    if (node && !sai.context().isStaticDescendant(node.get())) roots.push_back(node);
  return roots;
}

std::any setRootNodes(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "rootNodes");
  Scene &scene = sceneOf(sai, "rootNodes");
  MFNode roots;
  // The nodes a Script cannot see (rootNodes above) stay.
  for (const auto &node : scene.rootNodes)
    if (node && sai.context().isStaticDescendant(node.get())) roots.push_back(node);
  for (const auto &node : arg<MFNode>(args, 0)) {
    if (!node) throw std::invalid_argument("rootNodes: INVALID_NODE (null or disposed node)");
    roots.push_back(node);
  }
  sai.context().setRootNodes(scene, roots);
  return {};
}

// The DEF names of the scene createX3DFromString just made, then their nodes.
std::any createdNames(SaiContext &sai, std::vector<std::any> &) {
  MFString names;
  for (const auto &entry : sai.createdNames()) names.push_back(entry.first);
  return names;
}

std::any createdNodes(SaiContext &sai, std::vector<std::any> &) {
  MFNode nodes;
  for (const auto &entry : sai.createdNames()) nodes.push_back(entry.second);
  sai.clearCreatedNames();
  return nodes;
}

std::any namedNode(SaiContext &sai, std::vector<std::any> &args) {
  const auto &name = arg<SFString>(args, 0);
  Scene &scene = sceneOf(sai, "getNamedNode");
  const auto it = scene.defs.find(name);
  if (it == scene.defs.end() || !it->second || sai.context().isStaticDescendant(it->second.get()))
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
  if (!node || sai.context().isStaticDescendant(node.get()))
    throw std::invalid_argument("updateNamedNode: INVALID_NODE");
  auto &scene = sceneOf(sai, "updateNamedNode");
  if (name.empty() || sai.context().isStaticDescendant(scene.resolve(name).get()))
    return invalidName("updateNamedNode", name);
  if (scene_names::updateNamed(scene, name, node) != scene_names::Status::Ok)
    return invalidName("updateNamedNode", name);
  return {};
}

std::any removeNamedNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "removeNamedNode");
  const auto &name = arg<SFString>(args, 0);
  auto &scene = sceneOf(sai, "removeNamedNode");
  if (sai.context().isStaticDescendant(scene.resolve(name).get()) ||
      scene_names::removeNamed(scene, name) != scene_names::Status::Ok)
    return invalidName("removeNamedNode", name);
  return {};
}

std::any importedNode(SaiContext &sai, std::vector<std::any> &args) {
  const auto &name = arg<SFString>(args, 0);
  SFNode node = scene_names::importedNode(sceneOf(sai, "getImportedNode"), name);
  if (!node || sai.context().isStaticDescendant(node.get())) return invalidName("getImportedNode", name);
  return node;
}

std::any updateImportedNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "updateImportedNode");
  auto &inl = arg<SFNode>(args, 0);
  const auto &exported = arg<SFString>(args, 1);
  const auto &alias = arg<SFString>(args, 2);
  if (alias.empty()) return invalidName("updateImportedNode", alias);
  auto &scene = sceneOf(sai, "updateImportedNode");
  if (sai.context().isStaticDescendant(inl.get()))
    throw std::invalid_argument("updateImportedNode: INVALID_NODE");
  if (const auto child = scene.expandedInlineScenes.find(inl.get());
      child != scene.expandedInlineScenes.end() && child->second &&
      sai.context().isStaticDescendant(scene_names::exportedNode(*child->second, exported).get()))
    return invalidName("updateImportedNode", exported);
  switch (scene_names::updateImported(scene, inl.get(), exported, alias)) {
  case scene_names::Status::Ok: return {};
  case scene_names::Status::NotExported: return invalidName("updateImportedNode", exported);
  case scene_names::Status::NameConflict: return invalidName("updateImportedNode", alias);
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
  if (!node || sai.context().isStaticDescendant(node.get())) return invalidName("getExportedNode", name);
  return node;
}

std::any updateExportedNode(SaiContext &sai, std::vector<std::any> &args) {
  requireSceneWrite(sai, "updateExportedNode");
  const auto &name = arg<SFString>(args, 0);
  auto &node = arg<SFNode>(args, 1);
  Scene &scene = sceneOf(sai, "updateExportedNode");
  const std::string def = scene_names::defNameOf(scene, node.get());
  if (def.empty() || sai.context().isStaticDescendant(node.get()))
    throw std::invalid_argument("updateExportedNode: INVALID_NODE");
  if (name.empty()) return invalidName("updateExportedNode", name);
  const auto status = scene_names::updateExported(scene, def, name);
  if (status == scene_names::Status::NameConflict) return invalidName("updateExportedNode", name);
  if (status != scene_names::Status::Ok)
    throw std::invalid_argument("updateExportedNode: INVALID_NODE (the node is imported)");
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

// Info and metadata. Lists travel as MFString for the prelude to unpack:
// components as "name:level", metadata as name, content pairs.
MFString componentList(const std::vector<Component> &components) {
  MFString out;
  for (const auto &c : components) out.push_back(c.name + ":" + std::to_string(c.level));
  return out;
}

X3DDocument *documentOf(SaiContext &sai) {
  return hooks(sai).document ? hooks(sai).document() : nullptr;
}

// [specificationVersion, encoding, profile, component...]
std::any documentHead(SaiContext &sai, std::vector<std::any> &) {
  const X3DDocument *doc = documentOf(sai);
  MFString out{doc ? doc->version : std::string(),
               scene_info::encodingOf(hooks(sai).worldUrl ? hooks(sai).worldUrl() : std::string()),
               doc ? doc->profileName() : std::string()};
  if (doc)
    for (auto &c : componentList(doc->head.components)) out.push_back(std::move(c));
  return out;
}

std::any documentMeta(SaiContext &sai, std::vector<std::any> &) {
  MFString out;
  if (const X3DDocument *doc = documentOf(sai))
    for (const auto &m : doc->head.meta) {
      out.push_back(m.name);
      out.push_back(m.content);
    }
  return out;
}

X3DDocument &editableDocument(SaiContext &sai, const char *op) {
  requireSceneWrite(sai, op);
  X3DDocument *doc = documentOf(sai);
  if (!doc) throw std::logic_error(std::string(op) + ": this host provides no document");
  return *doc;
}

std::any setMetaData(SaiContext &sai, std::vector<std::any> &args) {
  scene_info::setMeta(editableDocument(sai, "setMetaData"), arg<SFString>(args, 0),
                      arg<SFString>(args, 1));
  return {};
}

std::any removeMetaData(SaiContext &sai, std::vector<std::any> &args) {
  scene_info::removeMeta(editableDocument(sai, "removeMetaData"), arg<SFString>(args, 0));
  return {};
}

// The ROUTEs as two parallel lists: [from, to] nodes and [fromField, toField].
std::any routeNodes(SaiContext &sai, std::vector<std::any> &) {
  MFNode out;
  for (const auto &[from, to] : scene_info::routes(sai.context())) {
    out.push_back(sai.context().sceneNodeRef(from.node));
    out.push_back(sai.context().sceneNodeRef(to.node));
  }
  return out;
}

std::any routeFields(SaiContext &sai, std::vector<std::any> &) {
  MFString out;
  for (const auto &[from, to] : scene_info::routes(sai.context())) {
    out.push_back(from.field);
    out.push_back(to.field);
  }
  return out;
}

std::any profileNames(SaiContext &, std::vector<std::any> &) {
  MFString out;
  for (const Profile p : scene_info::supportedProfiles()) out.push_back(toString(p));
  return out;
}

std::any profileComponentList(SaiContext &, std::vector<std::any> &args) {
  const auto &name = arg<SFString>(args, 0);
  if (!isKnownProfileToken(name))
    throw std::invalid_argument("getProfile: NOT_SUPPORTED profile '" + name + "'");
  return componentList(profileComponents(profileFromString(name)));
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
  const auto &urls = arg<MFString>(args, 0);
  bool triedFragment = false;
  for (const std::string &url : urls) {
    if (url.empty()) continue;
    if (url.size() < 2 || url.front() != '#') {
      triedFragment = false; // The remaining candidates require a host.
      break;
    }
    if (sai.context().bindViewpointFragment(&sai.script(), url)) return {};
    triedFragment = true;
  }
  if (triedFragment) return {};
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

// Ops are named by the native call, not the script-visible method. The X3DRC
// Java host looks an op up here before its own ops, so an op that has no Java
// counterpart with the same arguments takes a dotted name ("imports.update")
// that none of the host's ops uses.
const std::vector<Op> &ops() {
  static const std::vector<Op> table = {
      {"currentSpeed", {}, T::SFFloat, currentSpeed},
      {"worldURL", {}, T::SFString, worldUrl},
      {"rootNodes", {}, T::MFNode, rootNodes},
      {"roots.set", {T::MFNode}, std::nullopt, setRootNodes},
      {"created.names", {}, T::MFString, createdNames},
      {"created.nodes", {}, T::MFNode, createdNodes},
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
      {"document.head", {}, T::MFString, documentHead},
      {"document.meta", {}, T::MFString, documentMeta},
      {"meta.set", {T::SFString, T::SFString}, std::nullopt, setMetaData},
      {"meta.remove", {T::SFString}, std::nullopt, removeMetaData},
      {"routes.nodes", {}, T::MFNode, routeNodes},
      {"routes.fields", {}, T::MFString, routeFields},
      {"profiles.names", {}, T::MFString, profileNames},
      {"profile.components", {T::SFString}, T::MFString, profileComponentList},
      {"addRootNode", {T::SFNode}, std::nullopt, addRootNode},
      {"removeRootNode", {T::SFNode}, std::nullopt, removeRootNode},
      {"createX3DFromURL", {T::MFString, T::SFNode, T::SFString}, std::nullopt, createFromUrl},
      {"loadURL", {T::MFString, T::MFString}, std::nullopt, loadUrl},
      {"replaceWorld", {T::MFNode}, std::nullopt, replaceWorld},
  };
  return table;
}

} // namespace

const std::vector<Op> &allOps() { return ops(); }

const Op *findOp(std::string_view name) {
  for (const auto &op : ops())
    if (name == op.name) return &op;
  return nullptr;
}

// ES5.1, run once per script with Browser[kNativeName] installed. A string
// argument where the services take MFString is wrapped in a one-entry list.
// ISO/IEC 19777-1 6.4: X3DException holds one integer constant per SAI error
// (numbered in clause order from 1), and each error is thrown as the named
// exception object, an Error with `code` set to that constant. A service error
// raised by the native layer names its SAI error in its message
// (`getNamedNode: INVALID_NAME 'x'`); translate() maps that token to the object
// with the table saiErrorFor() also holds.
const char *const kBrowserPrelude = R"JS((function (G, B) {
  var names = ['SAI_BROWSER_UNAVAILABLE', 'SAI_CONNECTION_ERROR', 'SAI_DISPOSED',
    'SAI_IMPORTED_NODE', 'SAI_INSUFFICIENT_CAPABILITY', 'SAI_INVALID_ACCESS_TYPE',
    'SAI_INVALID_BROWSER', 'SAI_INVALID_DOCUMENT', 'SAI_INVALID_EXECUTION_CONTEXT',
    'SAI_INVALID_NAME', 'SAI_INVALID_NODE', 'SAI_INVALID_FIELD',
    'SAI_INVALID_OPERATION_TIMING', 'SAI_INVALID_URL', 'SAI_INVALID_X3D',
    'SAI_NODE_NOT_AVAILABLE', 'SAI_NODE_IN_USE', 'SAI_NOT_SHARED', 'SAI_URL_UNAVAILABLE'];
  var X = {};
  for (var i = 0; i < names.length; i++)
    Object.defineProperty(X, names[i], { value: i + 1, enumerable: true });
  Object.freeze(X);
  Object.defineProperty(G, 'X3DException', { value: X, configurable: false });
  function define(name, code, base) {
    var C = function (message, c) {
      if (!(this instanceof C)) return new C(message, c);
      this.message = message === undefined ? '' : String(message);
      this.code = c === undefined ? code : c;
    };
    C.prototype = Object.create(base.prototype);
    C.prototype.constructor = C;
    C.prototype.name = name;
    Object.defineProperty(G, name, { value: C, configurable: false });
    return C;
  }
  var E = {};
  E.NoSuchBrowser = define('NoSuchBrowserException', X.SAI_BROWSER_UNAVAILABLE, Error);
  E.Connection = define('ConnectionException', X.SAI_CONNECTION_ERROR, Error);
  E.Browser = define('InvalidBrowserException', X.SAI_INVALID_BROWSER, Error);
  E.Node = define('InvalidNodeException', X.SAI_INVALID_NODE, Error);
  E.Imported = define('InvalidImportedNodeException', X.SAI_IMPORTED_NODE, Error);
  E.Capability = define('InvalidInsufficientCapabilityException',
                        X.SAI_INSUFFICIENT_CAPABILITY, Error);
  E.Field = define('InvalidFieldException', X.SAI_INVALID_FIELD, Error);
  E.EventIn = define('InvalidEventInException', X.SAI_INVALID_ACCESS_TYPE, E.Field);
  E.EventOut = define('InvalidEventOutException', X.SAI_INVALID_ACCESS_TYPE, E.Field);
  E.Document = define('InvalidDocumentException', X.SAI_INVALID_DOCUMENT, Error);
  E.Context = define('InvalidExecutionContextException', X.SAI_INVALID_EXECUTION_CONTEXT, Error);
  E.Timing = define('InvalidOperationTimingException', X.SAI_INVALID_OPERATION_TIMING, Error);
  E.Url = define('InvalidURLException', X.SAI_INVALID_URL, Error);
  E.X3D = define('InvalidX3DException', X.SAI_INVALID_X3D, Error);
  E.Unavailable = define('NodeUnavailableException', X.SAI_NODE_NOT_AVAILABLE, Error);
  E.InUse = define('NodeInUseException', X.SAI_NODE_IN_USE, Error);
  E.NotShared = define('BrowserNotSharedException', X.SAI_NOT_SHARED, Error);
  E.UrlUnavailable = define('URLUnavailableException', X.SAI_URL_UNAVAILABLE, Error);
  // Message token -> [object, code]. NOT_SUPPORTED (a profile, component or
  // service this browser lacks) is SAI_INSUFFICIENT_CAPABILITY.
  var tokens = [['DISPOSED', E.Node, X.SAI_DISPOSED],
    ['INVALID_NAME', E.Node, X.SAI_INVALID_NAME], ['INVALID_NODE', E.Node, X.SAI_INVALID_NODE],
    ['INVALID_FIELD', E.Field, X.SAI_INVALID_FIELD],
    ['INVALID_ACCESS_TYPE', E.Field, X.SAI_INVALID_ACCESS_TYPE],
    ['INVALID_URL', E.Url, X.SAI_INVALID_URL], ['INVALID_X3D', E.X3D, X.SAI_INVALID_X3D],
    ['INVALID_OPERATION_TIMING', E.Timing, X.SAI_INVALID_OPERATION_TIMING],
    ['IMPORTED_NODE', E.Imported, X.SAI_IMPORTED_NODE],
    ['NODE_IN_USE', E.InUse, X.SAI_NODE_IN_USE],
    ['NOT_SUPPORTED', E.Capability, X.SAI_INSUFFICIENT_CAPABILITY]];
  function translate(e) {
    if (!e || typeof e.code === 'number') return e;
    var m = String(e.message === undefined ? e : e.message);
    for (var i = 0; i < tokens.length; i++)
      if (m.indexOf(tokens[i][0]) >= 0) return new tokens[i][1](m, tokens[i][2]);
    return e;
  }
  function guarded(f) {
    return function () {
      try { return f.apply(this, arguments); } catch (e) { throw translate(e); }
    };
  }
  B.__x3dGuard = function (o) {
    var keys = Object.getOwnPropertyNames(o);
    for (var i = 0; i < keys.length; i++) {
      var d = Object.getOwnPropertyDescriptor(o, keys[i]);
      if (d && typeof d.value === 'function' && d.writable)
        o[keys[i]] = guarded(d.value);
    }
  };
  B.__x3dCapability = function (m) { return new E.Capability(m); };
  B.__x3dGuarded = guarded;
})((function () { return this; })(), Browser);
(function (B) {
  var guarded = B.__x3dGuarded, call = guarded(B.__x3dBrowserCall), guard = B.__x3dGuard;
  var capability = B.__x3dCapability;
  delete B.__x3dBrowserCall;
  delete B.__x3dGuard;
  delete B.__x3dCapability;
  delete B.__x3dGuarded;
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
  // A scene made from text (19777-1 7.4): its root nodes, and its DEF names in
  // a table of its own. The members are not enumerable, like rootNodes.
  var fromString = B.createX3DFromString;
  B.createX3DFromString = B.createVrmlFromString = function (text) {
    var made = fromString(text), names = {}, keys = call('created.names');
    var found = call('created.nodes');
    for (var i = 0; i < keys.length; i++) names['$' + keys[i]] = found[i];
    function member(name, f) { Object.defineProperty(made, name, { value: guarded(f) }); }
    member('getNamedNode', function (name) {
      if (!names['$' + name]) throw new Error("getNamedNode: INVALID_NAME '" + name + "'");
      return names['$' + name];
    });
    member('updateNamedNode', function (name, node) {
      if (!String(name)) throw new Error("updateNamedNode: INVALID_NAME ''");
      if (!node) throw new Error('updateNamedNode: INVALID_NODE');
      names['$' + name] = node;
    });
    member('removeNamedNode', function (name) {
      if (!names['$' + name]) throw new Error("removeNamedNode: INVALID_NAME '" + name + "'");
      delete names['$' + name];
    });
    return made;
  };
  var scene = {};
  Object.defineProperty(scene, 'rootNodes', {
    get: function () { return call('rootNodes'); },
    set: guarded(function (v) { call('roots.set', v); }), enumerable: true, configurable: true });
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
  // An X3DRoute (19777-1 7.4): what addRoute returns and deleteRoute accepts.
  function route(from, fromField, to, toField) {
    return { sourceNode: from, sourceField: fromField,
             destinationNode: to, destinationField: toField };
  }
  var addRoute = B.addRoute, deleteRoute = B.deleteRoute;
  B.addRoute = function (from, fromField, to, toField) {
    addRoute(from, fromField, to, toField);
    return route(from, String(fromField), to, String(toField));
  };
  B.deleteRoute = function (from, fromField, to, toField) {
    if (arguments.length === 1 && from && from.sourceField !== undefined)
      deleteRoute(from.sourceNode, from.sourceField, from.destinationNode, from.destinationField);
    else
      deleteRoute(from, fromField, to, toField);
  };
  scene.addRoute = B.addRoute;
  scene.deleteRoute = B.deleteRoute;
  function component(text) {
    var at = text.lastIndexOf(':');
    return { name: text.substring(0, at), level: Number(text.substring(at + 1)),
             title: '', providerURL: '' };
  }
  function components(list, from) {
    var out = [];
    for (var i = from; i < list.length; i++) out.push(component(list[i]));
    return out;
  }
  function profile(name) {
    return { name: name, title: '', providerURL: '',
             components: components(call('profile.components', name), 0) };
  }
  B.getProfile = function (name) { return profile(String(name)); };
  B.getSupportedProfiles = function () {
    var names = call('profiles.names'), out = [];
    for (var i = 0; i < names.length; i++) out.push(profile(names[i]));
    return out;
  };
  B.getSupportedComponents = function () { return B.getProfile('Full').components; };
  B.getComponent = function (name, level) {
    var all = B.getSupportedComponents();
    for (var i = 0; i < all.length; i++)
      if (all[i].name === String(name)) {
        if (level !== undefined && Number(level) > all[i].level)
          throw capability('getComponent: NOT_SUPPORTED ' + name + ' level ' + level);
        return level === undefined ? all[i] : component(all[i].name + ':' + Number(level));
      }
    throw capability('getComponent: NOT_SUPPORTED component ' + name);
  };
  getter(B, 'supportedProfiles', function () { return B.getSupportedProfiles(); });
  getter(B, 'supportedComponents', function () { return B.getSupportedComponents(); });
  getter(scene, 'specificationVersion', function () { return call('document.head')[0]; });
  getter(scene, 'encoding', function () { return call('document.head')[1]; });
  getter(scene, 'profile', function () {
    var name = call('document.head')[2];
    return name ? profile(name) : null;
  });
  getter(scene, 'components', function () { return components(call('document.head'), 3); });
  getter(scene, 'routes', function () {
    var n = call('routes.nodes'), f = call('routes.fields'), out = [];
    for (var i = 0; i + 1 < n.length; i += 2)
      out.push(route(n[i], f[i], n[i + 1], f[i + 1]));
    return out;
  });
  scene.getMetaData = function (name) {
    var m = call('document.meta');
    if (name === undefined) {
      var all = {};
      for (var i = 0; i + 1 < m.length; i += 2) all[m[i]] = m[i + 1];
      return all;
    }
    for (var j = 0; j + 1 < m.length; j += 2) if (m[j] === String(name)) return m[j + 1];
    return undefined;
  };
  scene.setMetaData = function (name, value) { call('meta.set', String(name), String(value)); };
  scene.addMetaData = scene.setMetaData;
  scene.removeMetaData = function (name) { call('meta.remove', String(name)); };
  getter(B, 'currentScene', function () { return scene; });
  guard(B);
  guard(scene);
})(Browser);
)JS";

} // namespace x3d::runtime::browser
