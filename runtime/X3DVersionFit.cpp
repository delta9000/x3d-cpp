#include "X3DVersionFit.hpp"

#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/SpotLight.hpp"
#include "x3d/nodes/TextureProjector.hpp"
#include "x3d/nodes/X3DEnvironmentalSensorNode.hpp"

#include <algorithm>
#include <charconv>
#include <numbers>
#include <string_view>

namespace x3d::runtime {

std::optional<X3DVersion> parseX3DVersion(const std::string &token) {
  const auto dot = token.find('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 >= token.size())
    return std::nullopt;
  int major = 0, minor = 0;
  const char *b = token.data();
  const char *e = b + token.size();
  auto r1 = std::from_chars(b, b + dot, major);
  if (r1.ec != std::errc{} || r1.ptr != b + dot) return std::nullopt;
  auto r2 = std::from_chars(b + dot + 1, e, minor);
  if (r2.ec != std::errc{} || r2.ptr != e) return std::nullopt;
  return X3DVersion{major, minor};
}

namespace version_fit_detail {

std::optional<core::FieldInfo> endpointField(const nodes::X3DNode &node,
                                              const DynamicFieldStore &store,
                                              const std::string &name) {
  if (auto field = findEffectiveField(node, store, std::string_view(name))) return field;
  std::string base;
  if (name.rfind("set_", 0) == 0)
    base = name.substr(4);
  else if (name.size() > 8 && name.compare(name.size() - 8, 8, "_changed") == 0)
    base = name.substr(0, name.size() - 8);
  if (base.empty()) return std::nullopt;
  return findEffectiveField(node, store, std::string_view(base));
}

std::shared_ptr<nodes::X3DNode>
findDef(const std::vector<std::shared_ptr<nodes::X3DNode>> &roots,
        const std::string &def) {
  std::shared_ptr<nodes::X3DNode> found;
  std::unordered_set<const nodes::X3DNode *> seen;
  auto visit = [&](auto &&self, const std::shared_ptr<nodes::X3DNode> &n) -> void {
    if (!n || found || !seen.insert(n.get()).second) return;
    if (n->getDEF() == def) { found = n; return; }
    forEachChildNode(*n, [&](const core::FieldInfo &,
                             const std::shared_ptr<nodes::X3DNode> &c) { self(self, c); });
  };
  for (const auto &r : roots) visit(visit, r);
  return found;
}

void Collector::field(const nodes::X3DNode &node, const core::FieldInfo &f) {
  if (floor < f.since && node.introducedIn() < f.since)
    uses.insert({node.nodeTypeName(), f.x3dName, f.since, node.sourceLine()});
}

void Collector::endpoint(const nodes::X3DNode &node, const std::string &name,
                         const DynamicFieldStore &store) {
  if (const auto f = endpointField(node, store, name)) field(node, *f);
}

void Collector::type(const nodes::X3DNode &n) {
  if (floor < n.introducedIn())
    uses.insert({n.nodeTypeName(), {}, n.introducedIn(), n.sourceLine()});
  // Values whose allowed range grew in a later version.
  if (!(floor < X3DVersion{4, 1})) return;
  int loa = -1;
  const auto type = checks(n);
  if (const auto *h = type.as<nodes::HAnimHumanoid>())
    loa = h->getLoa();
  else if (const auto *m = type.as<nodes::HAnimMotion>())
    loa = m->getLoa();
  if (loa > 4) uses.insert({n.nodeTypeName(), "loa " + std::to_string(loa),
                            X3DVersion{4, 1}, n.sourceLine()});
  if (const auto *sensor = type.as<nodes::X3DEnvironmentalSensorNode>()) {
    const auto size = sensor->getSize();
    if (size.x == -1 && size.y == -1 && size.z == -1)
      uses.insert({n.nodeTypeName(), "size -1 -1 -1", X3DVersion{4, 1}, n.sourceLine()});
  }
}

bool Collector::holdsNode(const nodes::X3DNode &n, const core::FieldInfo &f) {
  if (!f.isReadable() || !f.get) return false;
  const std::any value = f.get(n);
  if (const auto *one = std::any_cast<core::SFNode>(&value)) return bool(*one);
  const auto *many = std::any_cast<core::MFNode>(&value);
  return many && std::ranges::any_of(*many, [](const auto &child) { return bool(child); });
}

void Collector::node(const std::shared_ptr<nodes::X3DNode> &n,
                     const AuthoredScalarFields &authored) {
  // Only a node with a second owner can be reached twice.
  if (!n || (n.use_count() > 1 && !seen.insert(n.get()).second)) return;
  if (const auto *instance = dynamic_cast<const ProtoInstanceTemplate *>(n.get()))
    return passed(instance->instance, authored);
  own(*n, [&](const core::FieldInfo &f) { return authored.contains(n, f.x3dName); });
  forEachChildNode(*n, [&](const core::FieldInfo &,
                           const std::shared_ptr<nodes::X3DNode> &child) { node(child, authored); });
}

void Collector::passed(const ProtoInstance &instance, const AuthoredScalarFields &authored) {
  for (const auto &value : instance.fieldValues)
    for (const auto &n : value.nodeValue) node(n, authored);
}

void Collector::statements(const Scene &scene) {
  const auto described = [&](const char *statement, const auto &entries) {
    constexpr X3DVersion since{4, 1};
    if (!(floor < since)) return;
    const auto first = std::find_if(entries.begin(), entries.end(),
                                    [](const auto &e) { return !e.description.empty(); });
    if (first != entries.end())
      uses.insert({statement, "description", since, first->sourceLine});
  };
  described("IMPORT", scene.imports);
  described("EXPORT", scene.exports);
  // Declarations nest in the bodies of others.
  std::vector<const ProtoDeclaration *> open;
  std::unordered_set<const ProtoDeclaration *> met;
  const auto declared = [&](const std::shared_ptr<ProtoDeclaration> &decl) {
    if (decl && met.insert(decl.get()).second) open.push_back(decl.get());
  };
  for (const auto &decl : scene.protoDeclarations) declared(decl);
  while (!open.empty()) {
    const ProtoDeclaration *decl = open.back();
    open.pop_back();
    for (const auto &statement : decl->body.statements) declared(statement.proto);
    for (const auto &[_, statements] : decl->body.nodeStatements)
      for (const auto &statement : statements) declared(statement.proto);
    described("IMPORT", decl->body.imports);
    for (const auto &f : decl->interface)
      for (const auto &n : f.nodeDefault) node(n, decl->authoredScalarFields);
    for (const auto &instance : decl->body.nestedInstances) passed(instance, decl->authoredScalarFields);
    for (const auto &n : decl->body.nodes) node(n, decl->authoredScalarFields);
    for (const auto &r : decl->body.routes) {
      endpoint(findDef(decl->body.nodes, r.fromNode), r.fromField, *decl->authorFields);
      endpoint(findDef(decl->body.nodes, r.toNode), r.toField, *decl->authorFields);
    }
    for (const auto &is : decl->body.isConnections)
      endpoint(is.node, is.nodeField, *decl->authorFields);
  }
}

} // namespace version_fit_detail

std::vector<VersionUse> versionUsesAbove(const Scene &scene,
                                         X3DVersion floor) {
  version_fit_detail::Collector c{floor, {}, {}, {}};
  for (const auto &root : scene.rootNodes) c.node(root, scene.authoredScalarFields);
  for (const auto &r : scene.routes) {
    auto from = r.from.lock(), to = r.to.lock();
    if (!from) from = scene.resolve(r.fromNode);
    if (!to) to = scene.resolve(r.toNode);
    c.endpoint(from, r.fromField, *scene.authorFields);
    c.endpoint(to, r.toField, *scene.authorFields);
  }
  // A value that the PROTO makes no use of is not among the nodes above.
  for (const auto &instance : scene.protoInstances) c.passed(instance, scene.authoredScalarFields);
  c.statements(scene);
  return {c.uses.begin(), c.uses.end()};
}

void applyVersionDefaults(X3DDocument &doc) {
  const auto declared = parseX3DVersion(doc.version);
  if (!declared || !(*declared < X3DVersion{4, 1})) return;
  const bool beforeX3D4 = *declared < X3DVersion{4, 0};
  const float beamWidth4 = nodes::SpotLight{}.getBeamWidth();
  std::unordered_set<const nodes::X3DNode *> seen;
  auto visit = [&](auto &&self, const std::shared_ptr<nodes::X3DNode> &n,
                   const AuthoredScalarFields &authored) -> void {
    if (!n || !seen.insert(n.get()).second) return;
    if (auto *p = dynamic_cast<nodes::TextureProjector *>(n.get()))
      if (!authored.contains(n, "upVector")) p->setUpVector(core::SFVec3f{0, 0, 1});
    if (auto *light = beforeX3D4 ? dynamic_cast<nodes::SpotLight *>(n.get()) : nullptr)
      // The VRML97 reader has already set that encoding's own default.
      if (!authored.contains(n, "beamWidth") && light->getBeamWidth() == beamWidth4)
        light->setBeamWidth(std::numbers::pi_v<float> / 4);
    forEachChildNode(*n, [&](const core::FieldInfo &,
                             const std::shared_ptr<nodes::X3DNode> &c) {
      self(self, c, authored);
    });
  };
  for (const auto &root : doc.scene.rootNodes)
    visit(visit, root, doc.scene.authoredScalarFields);
  for (const auto &decl : doc.scene.protoDeclarations)
    if (decl)
      for (const auto &n : decl->body.nodes) visit(visit, n, decl->authoredScalarFields);
}

X3DVersion requiredVersion(const Scene &scene) {
  X3DVersion need{3, 0};
  for (const auto &u : versionUsesAbove(scene, need))
    need = std::max(need, u.since);
  return need;
}

void collectVersionWarnings(X3DDocument &doc) {
  if (!doc.versionDeclared) return;
  const auto declared = parseX3DVersion(doc.version);
  if (!declared) return;
  for (const auto &u : versionUsesAbove(doc.scene, *declared)) {
    ReaderWarning warning{ReaderWarning::Kind::Version,
                          u.label() + " needs X3D " + u.since.str() +
                              " but the document declares " + doc.version};
    setWarningLine(warning, u.line);
    doc.readerWarnings.push_back(std::move(warning));
  }
}

} // namespace x3d::runtime
