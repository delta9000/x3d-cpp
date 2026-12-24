#include "BrowserServices.hpp"

#include "BrowserHooks.hpp"
#include "BrowserState.hpp"
#include "FieldValueIO.hpp"
#include "NodeTypes.hpp"
#include "ProtoDeclarations.hpp"
#include "ProtoNameMaps.hpp"
#include "SaiContext.hpp"
#include "SceneInfo.hpp"
#include "SceneNames.hpp"
#include "X3DDocument.hpp"
#include "ProfileFit.hpp"
#include "X3DScene.hpp"
#include "VrmlWriter.hpp"
#include "XmlWriter.hpp"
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

std::any createdExports(SaiContext &sai, std::vector<std::any> &) { return sai.createdExports(); }

std::any createdImports(SaiContext &sai, std::vector<std::any> &) { return sai.createdImports(); }

// The node a loaded Inline exports. A created scene looks its imports up here,
// since they are not names of the running scene.
std::any importedFrom(SaiContext &sai, std::vector<std::any> &args) {
  const auto &name = arg<SFString>(args, 1);
  SFNode node = scene_names::exportedByInline(sceneOf(sai, "getImportedNode"), arg<SFNode>(args, 0).get(), name);
  if (!node || sai.context().isStaticDescendant(node.get()))
    throw std::invalid_argument("getImportedNode: INVALID_NAME '" + name + "'");
  return node;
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
  sai.nativeMemory().chargeEntry("DEF " + name, NativeMemory::nameBytes(name));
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
  sai.nativeMemory().releaseEntry("DEF " + name);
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
  sai.nativeMemory().chargeEntry("IMPORT " + alias, NativeMemory::nameBytes(alias));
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
  sai.nativeMemory().releaseEntry("IMPORT " + name);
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
  sai.nativeMemory().chargeEntry("EXPORT " + name, NativeMemory::nameBytes(name));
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
  sai.nativeMemory().releaseEntry("EXPORT " + name);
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
  const auto &name = arg<SFString>(args, 0);
  const auto &content = arg<SFString>(args, 1);
  X3DDocument &document = editableDocument(sai, "setMetaData");
  sai.nativeMemory().chargeEntry("META " + name, NativeMemory::nameBytes(name) + content.size());
  scene_info::setMeta(document, name, content);
  return {};
}

std::any removeMetaData(SaiContext &sai, std::vector<std::any> &args) {
  const auto &name = arg<SFString>(args, 0);
  scene_info::removeMeta(editableDocument(sai, "removeMetaData"), name);
  sai.nativeMemory().releaseEntry("META " + name);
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

// What an SFNode says about itself (19777-1 7.6.5.4).
X3DNode &describedNode(std::vector<std::any> &args) {
  auto &node = arg<SFNode>(args, 0);
  if (!node) throw std::invalid_argument("DISPOSED node");
  return *node;
}

const Scene *sceneIfAny(SaiContext &sai) { return hooks(sai).scene ? hooks(sai).scene() : nullptr; }

std::any sameNode(SaiContext &, std::vector<std::any> &args) {
  const auto &node = arg<SFNode>(args, 0);
  return SFBool(node && node == arg<SFNode>(args, 1));
}

std::any nodeName(SaiContext &sai, std::vector<std::any> &args) {
  return SFString(node_types::typeName(sceneIfAny(sai), describedNode(args)));
}

std::any nodeTypes(SaiContext &sai, std::vector<std::any> &args) {
  return MFString(node_types::typesOf(sceneIfAny(sai), describedNode(args)));
}

// Field definitions travel as name, accessType, dataType triples.
std::any nodeFields(SaiContext &sai, std::vector<std::any> &args) {
  MFString out;
  for (const auto &field : scene_info::fields(sai.context(), sceneIfAny(sai), describedNode(args))) {
    out.push_back(field.x3dName);
    out.emplace_back(codec::accessTypeName(field.access));
    out.emplace_back(codec::fieldTypeName(field.type));
  }
  return out;
}

// The node as text, or `fallback` when a writer cannot express it.
template <class Write> SFString nodeText(Write &&write, const SFString &fallback) {
  try {
    if (SFString text = write(); !text.empty()) return text;
  } catch (const std::bad_alloc &) {
    throw;
  } catch (const std::exception &) {
  }
  return fallback;
}

// Scripts change instances after they load, so a node's text takes the values
// the interface fields have now and leaves out those still at their default.
codec::LiveInstances liveInstances(SaiContext &sai) {
  return [&sai](const X3DNode &node) -> std::shared_ptr<const ProtoInstance> {
    const auto *source = node_types::protoInstanceOf(sceneIfAny(sai), node);
    if (!source) return nullptr;
    auto instance = std::make_shared<ProtoInstance>(*source);
    const auto *fields = instance->externDeclaration ? &instance->externDeclaration->interface
        : instance->declaration ? &instance->declaration->interface : nullptr;
    if (!fields) return instance;
    for (const auto &field : *fields) {
      if (field.access != AccessType::InitializeOnly && field.access != AccessType::InputOutput) continue;
      const auto mapped = sai.context().protoInterfaceField(&node, field.name);
      if (!mapped) continue;
      const auto &target = mapped->targets.front();
      const auto stored = findEffectiveField(*target.node, sai.context().authorFields(), target.field);
      if (!stored || !stored->get) continue;
      std::any now = stored->get(*target.node);
      if (stored->getEnumString) now = SFString(stored->getEnumString(*target.node));

      std::erase_if(instance->fieldValues, [&](const auto &value) { return value.name == field.name; });
      ProtoFieldValue value;
      value.name = field.name;
      if (const auto *one = std::any_cast<SFNode>(&now)) {
        if (*one) value.nodeValue = {*one};
      } else if (const auto *many = std::any_cast<MFNode>(&now)) {
        value.nodeValue = *many;
      } else {
        const auto text = codec::formatValue(field.type, now);
        if (field.value.has_value() && codec::formatValue(field.type, field.value) == text) continue;
        value.value = std::move(now);
      }
      if (value.nodeValue.empty() && !value.value.has_value() && field.nodeDefault.empty()) continue;
      instance->fieldValues.push_back(std::move(value));
    }
    return instance;
  };
}

std::any nodeXml(SaiContext &sai, std::vector<std::any> &args) {
  const std::string name = describedNode(args).nodeTypeName();
  return nodeText([&] {
    return codec::XmlWriter{}.writeNode(arg<SFNode>(args, 0), &sai.context().authorFields(), liveInstances(sai));
  }, "<" + name + "/><!-- not reproducible -->");
}

std::any nodeVrml(SaiContext &sai, std::vector<std::any> &args) {
  const std::string name = describedNode(args).nodeTypeName();
  return nodeText([&] {
    return codec::VrmlWriter{}.writeNode(arg<SFNode>(args, 0), &sai.context().authorFields(), liveInstances(sai));
  }, name + " { } # not reproducible");
}

std::any constantNames(SaiContext &, std::vector<std::any> &) {
  return MFString(node_types::constantNames());
}

// Declarations travel by the numbers SaiContext holds them under.
std::any held(SaiContext &sai, const std::vector<proto_declarations::Declaration> &declarations) {
  MFInt32 ids;
  for (const auto &declaration : declarations) ids.push_back(sai.holdDeclaration(declaration));
  return ids;
}

const proto_declarations::Declaration &declarationArg(SaiContext &sai, std::vector<std::any> &args, std::size_t i) {
  return sai.heldDeclaration(arg<SFInt32>(args, i)).declaration;
}

std::any sceneProtos(SaiContext &sai, std::vector<std::any> &args) {
  return held(sai, proto_declarations::of(sceneOf(sai, "protos"), arg<SFBool>(args, 0)));
}

std::any createdProtos(SaiContext &sai, std::vector<std::any> &) {
  return held(sai, sai.createdDeclarations());
}

// A declaration takes a name no built-in node type has (ADR-0033).
void requireProtoName(const std::string &op, const std::string &name) {
  if (name.empty() || nodes::createX3DNode(name))
    throw std::invalid_argument(op + ": INVALID_NAME '" + name + "'");
}

std::any setProtos(SaiContext &sai, std::vector<std::any> &args) {
  Scene &scene = sceneOf(sai, "protos");
  requireSceneWrite(sai, "protos");
  const bool external = arg<SFBool>(args, 0);
  std::vector<proto_declarations::Declaration> declarations;
  for (const auto id : arg<MFInt32>(args, 1)) {
    const auto &declaration = sai.heldDeclaration(id).declaration;
    if (bool(declaration.external) != external)
      throw std::invalid_argument("protos: INVALID_NODE: '" + declaration.name() + "' is the other kind of declaration");
    declarations.push_back(declaration);
  }
  proto_declarations::set(scene, external, declarations);
  return {};
}

std::any updateProto(SaiContext &sai, std::vector<std::any> &args) {
  Scene &scene = sceneOf(sai, "updateProtoDeclaration");
  requireSceneWrite(sai, "updateProtoDeclaration");
  const auto &name = arg<SFString>(args, 0);
  requireProtoName("updateProtoDeclaration", name);
  proto_declarations::update(scene, name, declarationArg(sai, args, 1));
  return {};
}

std::any removeProto(SaiContext &sai, std::vector<std::any> &args) {
  Scene &scene = sceneOf(sai, "removeProtoDeclaration");
  requireSceneWrite(sai, "removeProtoDeclaration");
  const auto &name = arg<SFString>(args, 0);
  if (!proto_declarations::remove(scene, arg<SFBool>(args, 1), name))
    throw std::invalid_argument("removeProtoDeclaration: INVALID_NAME '" + name + "'");
  return {};
}

std::any protoName(SaiContext &sai, std::vector<std::any> &args) {
  return SFString(declarationArg(sai, args, 0).name());
}

std::any protoExternal(SaiContext &sai, std::vector<std::any> &args) {
  return SFBool(declarationArg(sai, args, 0).external != nullptr);
}

std::any protoFields(SaiContext &sai, std::vector<std::any> &args) {
  MFString out;
  for (const auto &field : declarationArg(sai, args, 0).fields()) {
    out.push_back(field.name);
    out.emplace_back(codec::accessTypeName(field.access));
    out.emplace_back(codec::fieldTypeName(field.type));
  }
  return out;
}

std::any protoUrls(SaiContext &sai, std::vector<std::any> &args) {
  const auto &declaration = declarationArg(sai, args, 0);
  return declaration.external ? MFString(declaration.external->url) : MFString();
}

std::any protoState(SaiContext &sai, std::vector<std::any> &args) {
  using proto_declarations::LoadState;
  switch (sai.declarationState(arg<SFInt32>(args, 0))) {
  case LoadState::NotStarted: return SFString("NOT_STARTED_STATE");
  case LoadState::InProgress: return SFString("IN_PROGRESS_STATE");
  case LoadState::Complete: return SFString("COMPLETE_STATE");
  case LoadState::Failed: break;
  }
  return SFString("FAILED_STATE");
}

std::any loadProto(SaiContext &sai, std::vector<std::any> &args) {
  sai.loadDeclaration(arg<SFInt32>(args, 0));
  return {};
}

std::any createProtoInstance(SaiContext &sai, std::vector<std::any> &args) {
  return sai.createInstance(arg<SFInt32>(args, 0));
}

std::any createNode(SaiContext &sai, std::vector<std::any> &args) {
  const auto &type = arg<SFString>(args, 0);
  SFNode node = isTypeName(type) ? x3d::nodes::createX3DNode(type) : nullptr;
  if (!node) throw std::invalid_argument("createNode: INVALID_NAME '" + type + "'");
  sai.retainCreated({node}, 1);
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

// createX3DFromURL without a callback: the scene, if the host has it now.
std::any fetchScene(SaiContext &sai, std::vector<std::any> &args) {
  if (!hooks(sai).fetchScene)
    throw std::logic_error("createX3DFromURL: this host fetches no urls");
  return hooks(sai).fetchScene(arg<MFString>(args, 0));
}

// createX3DFromURL with a callback: the id that kSceneLoadedName is called
// with once the url list has loaded or failed.
std::any loadScene(SaiContext &sai, std::vector<std::any> &args) {
  if (!hooks(sai).loadScene)
    throw std::logic_error("createX3DFromURL: this host fetches no urls");
  return SFInt32(hooks(sai).loadScene(std::move(arg<MFString>(args, 0))));
}

std::any sceneLoaded(SaiContext &sai, std::vector<std::any> &) {
  return SFBool(sai.loadedScene().has_value());
}

std::any loadedRoots(SaiContext &sai, std::vector<std::any> &) {
  return sai.loadedScene().value_or(MFNode{});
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

std::any description(SaiContext &sai, std::vector<std::any> &) {
  return SFString(sai.context().browser().description());
}

std::any setDescription(SaiContext &sai, std::vector<std::any> &args) {
  auto &text = arg<SFString>(args, 0);
  sai.nativeMemory().chargeEntry("Browser.description", text.size());
  sai.context().browser().setDescription(std::move(text));
  return {};
}

// The layer -1 is the one the viewer navigates in.
std::any changeViewpoint(SaiContext &sai, std::vector<std::any> &args) {
  using Step = X3DExecutionContext::ViewpointStep;
  const auto layer = arg<SFInt32>(args, 0);
  const auto &name = arg<SFString>(args, 1);
  const auto step = name == "first" ? Step::First
      : name == "last" ? Step::Last
      : name == "next" ? Step::Next
      : name == "previous" ? Step::Previous
      : throw std::invalid_argument("changeViewpoint: NOT_SUPPORTED action '" + name + "'");
  if (!sai.context().stepViewpoint(step, layer == -1 ? std::nullopt : std::optional<int>(layer)))
    throw std::invalid_argument("changeViewpoint: INVALID_OPERATION_TIMING: no layer " + std::to_string(layer));
  return {};
}

// Properties travel as name, value type, value triples.
std::any propertyList(const std::vector<BrowserProperty> &properties) {
  static constexpr const char *kTypes[] = {"String", "Boolean", "Integer", "Float"};
  MFString out;
  for (const auto &p : properties) {
    out.push_back(p.name);
    out.emplace_back(kTypes[static_cast<std::size_t>(p.type)]);
    out.push_back(p.value);
  }
  return out;
}

std::any renderingPropertyList(SaiContext &sai, std::vector<std::any> &) {
  return propertyList(sai.context().browser().renderingProperties());
}

std::any browserPropertyList(SaiContext &, std::vector<std::any> &) { return propertyList(browserProperties()); }

// The option's value, or an empty list for one nobody honours.
std::any browserOption(SaiContext &sai, std::vector<std::any> &args) {
  MFString out;
  if (auto value = sai.context().browser().option(arg<SFString>(args, 0))) out.push_back(std::move(*value));
  return out;
}

std::any setBrowserOption(SaiContext &sai, std::vector<std::any> &args) {
  return SFBool(sai.context().browser().setOption(arg<SFString>(args, 0), arg<SFString>(args, 1)));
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
      {"created.exports", {}, T::MFString, createdExports},
      {"created.imports", {}, T::MFString, createdImports},
      {"created.nodes", {}, T::MFNode, createdNodes},
      {"getNamedNode", {T::SFString}, T::SFNode, namedNode},
      {"defs.update", {T::SFString, T::SFNode}, std::nullopt, updateNamedNode},
      {"defs.remove", {T::SFString}, std::nullopt, removeNamedNode},
      {"imports.get", {T::SFString}, T::SFNode, importedNode},
      {"inline.exported", {T::SFNode, T::SFString}, T::SFNode, importedFrom},
      {"imports.update", {T::SFNode, T::SFString, T::SFString}, std::nullopt,
       updateImportedNode},
      {"imports.remove", {T::SFString}, std::nullopt, removeImportedNode},
      {"exports.get", {T::SFString}, T::SFNode, exportedNode},
      {"exports.update", {T::SFString, T::SFNode}, std::nullopt, updateExportedNode},
      {"exports.remove", {T::SFString}, std::nullopt, removeExportedNode},
      {"createNode", {T::SFString}, T::SFNode, createNode},
      {"node.same", {T::SFNode, T::SFNode}, T::SFBool, sameNode},
      {"node.name", {T::SFNode}, T::SFString, nodeName},
      {"node.types", {T::SFNode}, T::MFString, nodeTypes},
      {"node.fields", {T::SFNode}, T::MFString, nodeFields},
      {"node.xml", {T::SFNode}, T::SFString, nodeXml},
      {"node.vrml", {T::SFNode}, T::SFString, nodeVrml},
      {"constants", {}, T::MFString, constantNames},
      {"protos", {T::SFBool}, T::MFInt32, sceneProtos},
      {"protos.set", {T::SFBool, T::MFInt32}, std::nullopt, setProtos},
      {"protos.update", {T::SFString, T::SFInt32}, std::nullopt, updateProto},
      {"protos.remove", {T::SFString, T::SFBool}, std::nullopt, removeProto},
      {"created.protos", {}, T::MFInt32, createdProtos},
      {"proto.name", {T::SFInt32}, T::SFString, protoName},
      {"proto.external", {T::SFInt32}, T::SFBool, protoExternal},
      {"proto.fields", {T::SFInt32}, T::MFString, protoFields},
      {"proto.urls", {T::SFInt32}, T::MFString, protoUrls},
      {"proto.state", {T::SFInt32}, T::SFString, protoState},
      {"proto.load", {T::SFInt32}, std::nullopt, loadProto},
      {"proto.create", {T::SFInt32}, T::SFNode, createProtoInstance},
      {"url.fetch", {T::MFString}, T::MFNode, fetchScene},
      {"url.load", {T::MFString}, T::SFInt32, loadScene},
      {"url.loaded", {}, T::SFBool, sceneLoaded},
      {"url.roots", {}, T::MFNode, loadedRoots},
      {"document.head", {}, T::MFString, documentHead},
      {"document.meta", {}, T::MFString, documentMeta},
      {"meta.set", {T::SFString, T::SFString}, std::nullopt, setMetaData},
      {"meta.remove", {T::SFString}, std::nullopt, removeMetaData},
      {"routes.nodes", {}, T::MFNode, routeNodes},
      {"routes.fields", {}, T::MFString, routeFields},
      {"profiles.names", {}, T::MFString, profileNames},
      {"profile.components", {T::SFString}, T::MFString, profileComponentList},
      {"description", {}, T::SFString, description},
      {"description.set", {T::SFString}, std::nullopt, setDescription},
      {"viewpoint", {T::SFInt32, T::SFString}, std::nullopt, changeViewpoint},
      {"properties.rendering", {}, T::MFString, renderingPropertyList},
      {"properties.browser", {}, T::MFString, browserPropertyList},
      {"option", {T::SFString}, T::MFString, browserOption},
      {"option.set", {T::SFString, T::SFString}, T::SFBool, setBrowserOption},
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
    ['URL_UNAVAILABLE', E.UrlUnavailable, X.SAI_URL_UNAVAILABLE],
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
)JS"  // MSVC takes at most 16380 characters in one literal
                                    R"JS(  B.__x3dGuarded = guarded;
})((function () { return this; })(), Browser);
(function (G, B) {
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
  // Table 7.3: (url) gives the scene, (url, callback[, data]) calls
  // callback(scene, data) later. (url, node, field) is the VRML97 form.
  var waiting = {};
  B.createX3DFromURL = B.createVrmlFromURL = function (url, target, extra) {
    if (target === undefined && extra === undefined)
      return madeScene(call('url.fetch', list(url)));
    if (typeof target === 'function' || typeof target === 'string') {
      waiting[call('url.load', list(url))] = { callback: target, data: extra };
      return null;
    }
    call('createX3DFromURL', list(url), target, String(extra));
  };
  Object.defineProperty(G, 'createX3DFromURL callback', { value: function (id) {
    var w = waiting[id];
    if (!w) return;
    delete waiting[id];
    var made = call('url.loaded') ? madeScene(call('url.roots')) : null;
    var f = typeof w.callback === 'string' ? G[w.callback] : w.callback;
    if (typeof f !== 'function') throw new TypeError('no function ' + w.callback);
    f(made, w.data);
  } });
  B.loadURL = function (url, parameter) {
    call('loadURL', list(url), list(parameter === undefined ? new MFString() : parameter));
  };
  B.replaceWorld = function (n) { call('replaceWorld', nodes(n)); };
  // ISO/IEC 19775-2 6.3.15 and 6.3.21 to 6.3.26.
  B.getDescription = function () { return call('description'); };
  B.setDescription = function (text) { call('description.set', String(text)); };
  Object.defineProperty(B, 'description', { get: B.getDescription, set: guarded(B.setDescription),
    enumerable: true, configurable: true });
  function step(which, layer) {
    layer = layer === undefined ? -1 : Number(layer);
    if (layer !== -1 && !(layer >= 0 && layer < 2147483648))
      throw new Error('changeViewpoint: INVALID_OPERATION_TIMING: no layer ' + layer);
    call('viewpoint', layer, which);
  }
  B.changeViewpoint = function (action, layer) { step(String(action).toLowerCase(), layer); };
  B.firstViewpoint = function (layer) { step('first', layer); };
  B.lastViewpoint = function (layer) { step('last', layer); };
  B.nextViewpoint = function (layer) { step('next', layer); };
  B.previousViewpoint = function (layer) { step('previous', layer); };
  function properties(op) {
    var list = call(op), out = {};
    for (var i = 0; i + 2 < list.length; i += 3)
      out[list[i]] = list[i + 1] === 'String' ? list[i + 2]
        : list[i + 1] === 'Boolean' ? list[i + 2] === 'true' : Number(list[i + 2]);
    return out;
  }
  function property(op) {
    return function (name) {
      var all = properties(op);
      return Object.prototype.hasOwnProperty.call(all, name) ? String(all[name]) : undefined;
    };
  }
  B.getRenderingProperties = function () { return properties('properties.rendering'); };
  B.getBrowserProperties = function () { return properties('properties.browser'); };
  B.getRenderingProperty = property('properties.rendering');
  B.getBrowserProperty = property('properties.browser');
  getter(B, 'renderingProperties', B.getRenderingProperties);
  getter(B, 'browserProperties', B.getBrowserProperties);
  B.setBrowserOption = function (name, value) { return call('option.set', String(name), String(value)); };
  B.getBrowserOption = function (name) {
    var value = call('option', String(name))[0];
    return value === 'TRUE' ? true : value === 'FALSE' ? false : value;
  };
)JS"
                                    R"JS(  // A scene made from text (19777-1 7.4): its root nodes, and its DEF names in
  // a table of its own. The members are not enumerable, like rootNodes.
  var fromString = B.createX3DFromString;
  B.createX3DFromString = B.createVrmlFromString = function (text) {
    return madeScene(fromString(text));
  };
  function madeScene(made) {
    // created.nodes comes last: it lets go of the others.
    var out = call('created.exports'), into = call('created.imports'), exported = {}, imported = {};
    var own = declarations(call('created.protos')), kinds = [[], []];
    var names = {}, keys = call('created.names'), found = call('created.nodes');
    if (made.rootNodes === undefined)
      Object.defineProperty(made, 'rootNodes', { value: made, writable: true, configurable: true });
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
    for (var e = 0; e < out.length; e += 2) exported['$' + out[e]] = names['$' + out[e + 1]];
    for (var m = 0; m < into.length; m += 3) imported['$' + into[m]] = [names['$' + into[m + 1]], into[m + 2]];
    function known(op, table, name) {
      if (!table['$' + name]) throw new Error(op + ": INVALID_NAME '" + name + "'");
      return table['$' + name];
    }
    member('getExportedNode', function (name) { return known('getExportedNode', exported, name); });
    member('updateExportedNode', function (name, node) {
      if (!String(name)) throw new Error("updateExportedNode: INVALID_NAME ''");
      if (!node) throw new Error('updateExportedNode: INVALID_NODE');
      exported['$' + name] = node;
    });
    member('removeExportedNode', function (name) {
      known('removeExportedNode', exported, name);
      delete exported['$' + name];
    });
    // An imported node can be read once its Inline has loaded.
    member('getImportedNode', function (name) {
      var from = known('getImportedNode', imported, name);
      return call('inline.exported', from[0], from[1]);
    });
    member('updateImportedNode', function (inline, name, as) {
      call('inline.exported', inline, String(name));
      imported['$' + (as === undefined ? name : as)] = [inline, String(name)];
    });
    member('removeImportedNode', function (name) {
      known('removeImportedNode', imported, name);
      delete imported['$' + name];
    });
    for (var j = 0; j < own.length; j++) kinds[own[j].isExternProto ? 1 : 0].push(own[j]);
    declarationTable(made, function (external) { return kinds[external ? 1 : 0]; },
      function (external, list) { kinds[external ? 1 : 0] = list; }, member);
    return made;
  }
  // X3DProtoDeclaration and X3DExternProtoDeclaration (19777-1 7.8), one
  // object per declaration.
  var declared = {};
  function declaration(id) {
    if (declared[id]) return declared[id];
    var o = {}, external = call('proto.external', id);
    function fixed(name, value) { Object.defineProperty(o, name, { value: value, enumerable: true }); }
    fixed('name', call('proto.name', id));
    fixed('isExternProto', external);
    getter(o, 'fields', function () { return definitions(call('proto.fields', id)); });
    fixed('newInstance', function () { return call('proto.create', id); });
    if (external) {
      getter(o, 'urls', function () { return call('proto.urls', id); });
      getter(o, 'loadState', function () { return X3DConstants()[call('proto.state', id)]; });
      fixed('loadNow', function () { call('proto.load', id); });
    }
    return declared[id] = Object.freeze(o);
  }
  function declarations(ids) {
    var out = [];
    for (var i = 0; i < ids.length; i++) out.push(declaration(ids[i]));
    return out;
  }
  function idOf(o) {
    for (var id in declared) if (declared[id] === o) return Number(id);
    throw new Error('INVALID_NODE: not a PROTO declaration');
  }
  function named(list, name) {
    for (var i = 0; i < list.length; i++) if (list[i].name === String(name)) return list[i];
    return null;
  }
  // The declaration members of a scene, over the functions that read and
  // replace its lists.
  function declarationTable(s, read, write, member) {
    function kind(external, property, word) {
      Object.defineProperty(s, property, { get: function () { return read(external); }, set: guarded(function (v) {
        for (var i = 0; i < v.length; i++) {
          idOf(v[i]);
          if (v[i].isExternProto !== external) throw new Error(property + ': INVALID_NODE ' + v[i].name);
        }
        write(external, v);
      }), enumerable: s === scene, configurable: true });
      member('get' + word, function (name) {
        var d = named(read(external), name);
        if (!d) throw new Error('get' + word + ": INVALID_NAME '" + name + "'");
        return d;
      });
      member('update' + word, function (name, d) {
        idOf(d);
        if (d.isExternProto !== external) throw new Error('update' + word + ': INVALID_NODE ' + d.name);
        if (s === scene) { call('protos.update', String(name), idOf(d)); return; }
        if (d.name !== String(name)) throw new Error('update' + word + ": INVALID_NAME '" + name + "'");
        var list = read(external).slice(0), old = named(list, name);
        if (old) list[list.indexOf(old)] = d;
        else list.push(d);
        write(external, list);
      });
      member('remove' + word, function (name) {
        if (s === scene) { call('protos.remove', String(name), external); return; }
        var list = read(external).slice(0), old = named(list, name);
        if (!old) throw new Error('remove' + word + ": INVALID_NAME '" + name + "'");
        list.splice(list.indexOf(old), 1);
        write(external, list);
      });
    }
    kind(false, 'protos', 'ProtoDeclaration');
    kind(true, 'externprotos', 'ExternProtoDeclaration');
    member('createProto', function (name) {
      var d = named(read(false), name) || named(read(true), name);
      if (!d) throw new Error("createProto: INVALID_NAME '" + name + "'");
      return d.newInstance();
    });
  }
  var scene = {};
  declarationTable(scene, function (external) { return declarations(call('protos', external)); },
    function (external, list) {
      var ids = new MFInt32();
      for (var i = 0; i < list.length; i++) ids[i] = idOf(list[i]);
      call('protos.set', external, ids);
    }, function (name, f) { scene[name] = f; });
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
  // 19777-1 7.9.13; built when a Script first reads it.
  var constants = null;
  function X3DConstants() {
    if (constants) return constants;
    var names = call('constants'), made = {};
    for (var i = 0; i < names.length; i++)
      Object.defineProperty(made, names[i], { value: i + 1, enumerable: true });
    return constants = Object.freeze(made);
  }
  Object.defineProperty(G, 'X3DConstants', { get: X3DConstants });
  function definitions(list) {
    var out = [], X = X3DConstants();
    for (var i = 0; i + 2 < list.length; i += 3)
      out.push(Object.freeze({ name: list[i], accessType: X[list[i + 1]], dataType: X[list[i + 2]] }));
    return out;
  }
  // The functions of an SFNode (19777-1 7.6.5.4). The engine takes this object
  // and offers its members on every node, behind the node's own fields. No
  // prototype, so a node has no other names.
  var methods = {
    equals: function (other) { return call('node.same', this, other); },
    getNodeName: function () { return call('node.name', this); },
    getNodeType: function () {
      var X = X3DConstants();
      return Array.prototype.map.call(call('node.types', this), function (t) { return X[t]; });
    },
    getFieldDefinitions: function () { return definitions(call('node.fields', this)); },
    toVRMLString: function () { return call('node.vrml', this); },
    toXMLString: function () { return call('node.xml', this); }
  };
  B.__x3dNodeMethods = Object.create(null);
  for (var m in methods) B.__x3dNodeMethods[m] = methods[m];
  guard(B);
  guard(scene);
})((function () { return this; })(), Browser);
)JS";

} // namespace x3d::runtime::browser
