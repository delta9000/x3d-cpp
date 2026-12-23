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

void Collector::endpoint(const std::shared_ptr<nodes::X3DNode> &node,
                         const std::string &name, const DynamicFieldStore &store) {
  if (!node) return;
  if (const auto f = endpointField(*node, store, name)) field(*node, *f);
}

void Collector::node(const std::shared_ptr<nodes::X3DNode> &n,
                     const AuthoredScalarFields &authored) {
  // Only a node with a second owner can be reached twice.
  if (!n || (n.use_count() > 1 && !seen.insert(n.get()).second)) return;
  if (floor < n->introducedIn())
    uses.insert({n->nodeTypeName(), {}, n->introducedIn(), n->sourceLine()});
  for (const auto &f : n->fields())
    if (floor < f.since && !f.isNode() && authored.contains(n, f.x3dName)) field(*n, f);
  // Values whose allowed range grew in a later version.
  if (floor < X3DVersion{4, 1}) {
    int loa = -1;
    const auto type = checks(*n);
    if (const auto *h = type.as<nodes::HAnimHumanoid>())
      loa = h->getLoa();
    else if (const auto *m = type.as<nodes::HAnimMotion>())
      loa = m->getLoa();
    if (loa > 4) uses.insert({n->nodeTypeName(), "loa " + std::to_string(loa),
                              X3DVersion{4, 1}, n->sourceLine()});
    if (const auto *sensor = type.as<nodes::X3DEnvironmentalSensorNode>()) {
      const auto size = sensor->getSize();
      if (size.x == -1 && size.y == -1 && size.z == -1)
        uses.insert({n->nodeTypeName(), "size -1 -1 -1", X3DVersion{4, 1}, n->sourceLine()});
    }
  }
  forEachChildNode(*n, [&](const core::FieldInfo &f,
                           const std::shared_ptr<nodes::X3DNode> &child) {
    if (child) field(*n, f); // a node-valued field counts once it holds a node
    node(child, authored);
  });
}

} // namespace version_fit_detail

std::vector<VersionUse> versionUsesAbove(const Scene &scene,
                                         X3DVersion floor) {
  version_fit_detail::Collector c{floor, {}, {}, {}};
  const auto described = [&](const char *statement, const auto &entries) {
    constexpr X3DVersion since{4, 1};
    if (!(floor < since)) return;
    const auto first = std::find_if(entries.begin(), entries.end(),
                                    [](const auto &e) { return !e.description.empty(); });
    if (first != entries.end())
      c.uses.insert({statement, "description", since, first->sourceLine});
  };
  described("IMPORT", scene.imports);
  described("EXPORT", scene.exports);
  for (const auto &root : scene.rootNodes) c.node(root, scene.authoredScalarFields);
  for (const auto &r : scene.routes) {
    auto from = r.from.lock(), to = r.to.lock();
    if (!from) from = scene.resolve(r.fromNode);
    if (!to) to = scene.resolve(r.toNode);
    c.endpoint(from, r.fromField, *scene.authorFields);
    c.endpoint(to, r.toField, *scene.authorFields);
  }
  for (const auto &decl : scene.protoDeclarations) {
    if (!decl) continue;
    described("IMPORT", decl->body.imports);
    for (const auto &n : decl->body.nodes) c.node(n, decl->authoredScalarFields);
    for (const auto &r : decl->body.routes) {
      c.endpoint(version_fit_detail::findDef(decl->body.nodes, r.fromNode), r.fromField,
                 *decl->authorFields);
      c.endpoint(version_fit_detail::findDef(decl->body.nodes, r.toNode), r.toField,
                 *decl->authorFields);
    }
    for (const auto &is : decl->body.isConnections)
      c.endpoint(is.node, is.nodeField, *decl->authorFields);
  }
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
