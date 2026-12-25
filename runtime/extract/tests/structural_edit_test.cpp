// Random structural edits on a running scene. After each tick the indexes and
// the render feed that the edits kept up to date must equal fresh builds.
#include "BoundsSystem.hpp"
#include "EnvironmentLight.hpp"
#include "GeoNodes.hpp"
#include "LightSystem.hpp"
#include "PickSystem.hpp"
#include "RuntimeSession.hpp"
#include "TextSystem.hpp"
#include "TransformSystem.hpp"
#include "X3DParse.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DSystem.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/Shape.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace x3d::core;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace structural_edit {
namespace {

using Node = std::shared_ptr<X3DNode>;
// Geometry, world matrix, mesh size, the lights that reach the placement, the
// fog and clip planes around it, and the skinned positions.
using Feed = std::map<PathKey, std::tuple<const X3DNode *, std::array<float, 16>, std::size_t, std::vector<PathKey>,
                                          std::optional<LocalFogDesc>, std::size_t, std::vector<SFVec3f>>>;

// The fonts of a host that loads each FontLibrary the extractor lists.
struct Fonts {
  std::vector<FontLibraryDesc> libraries;
  bool loading = false; // glyphs not asked for before wait
  std::set<std::uint32_t> ready;
  std::map<const X3DNode *, int> asked; // by Text

  GlyphResult operator()(const FontKey &key) {
    ++asked[key.node];
    if (key.codepoint != kFontFamilyProbe) {
      if (loading && !ready.contains(key.codepoint)) return GlyphResult::makePending();
      ready.insert(key.codepoint);
    }
    GlyphMetrics metrics;
    metrics.advanceEm = metrics.sizeX = .5f;
    if (key.family == "SERIF") return GlyphResult::makeReady(metrics);
    for (const auto &library : libraries)
      if (library.family == key.family && std::ranges::count(library.scopes, key.scope)) {
        metrics.advanceEm = metrics.sizeX = float(library.urls.at(0).size());
        return GlyphResult::makeReady(metrics);
      }
    return GlyphResult::makeFailed();
  }
};

struct World {
  std::shared_ptr<Fonts> fonts = std::make_shared<Fonts>();
  bool texts = false; // make() and edit() also use Text and FontLibrary
  int scopedTexts = 0;
  std::unique_ptr<RuntimeSession> session;
  std::map<RenderItemId, RenderItem> live;
  std::vector<Node> groups; // every group made so far, in the scene or not
  std::vector<Node> loose;  // nodes with no parent now
  std::vector<Node> sites;  // Inlines
  std::vector<Node> terrain; // GeoLODs
  std::vector<Node> fields; // nodes whose own fields edit() writes
  std::mt19937 random;
  double time = 0;
  std::vector<LightDesc> lights;
  std::vector<LocalFogDesc> fogs;
  int scopedRemovals = 0, scopedLights = 0;
  bool hostEdits = false; // edit() also inserts and removes through the session
  bool hostBatches = false; // edit() also makes batches of edits
  int batches = 0, refusals = 0;
  bool sent = false; // since the last tick
  std::vector<Node> prototypes; // instances made so far
  std::vector<PathKey> environments; // the scopes and nodes at the last check
  std::size_t projectors = 0;
  bool scoped = false; // the last delta kept its baseline
  int scopedEnvironments = 0, scopedProjectors = 0;
  Node eye;                 // the viewer that edit() moves in a scene with GeoLODs
  std::shared_ptr<std::set<std::string>> pending = std::make_shared<std::set<std::string>>(); // still loading

  SessionOptions options() const {
    SessionOptions options;
    if (texts) options.meshOptions.fontMetrics = [fonts = fonts](const FontKey &key) { return (*fonts)(key); };
    options.inlineResolver = [waiting = pending](const MFString &urls, const std::string &) -> std::shared_ptr<Scene> {
      if (waiting->contains(urls.at(0))) throw InlinePendingError(urls.at(0));
      static const std::map<std::string, std::string> files{
          {"plain.x3d", "<Transform translation='0 5 0'><Shape><Box/></Shape></Transform>"},
          {"shared.x3d", "<Group><Shape DEF='S'><Sphere/></Shape><Transform translation='0 6 0'><Shape USE='S'/></Transform></Group>"},
          {"lit.x3d", "<Group><DirectionalLight/><Shape><Box/></Shape></Group><PointLight/>"},
          {"environment.x3d", "<Group><EnvironmentLight/><Transform translation='0 2 0'><TextureProjector/></Transform></Group>"},
          {"twice.x3d", "<Group DEF='G'><Group><PointLight/></Group></Group><Transform translation='5 0 0'><Group USE='G'/></Transform>"},
          {"peers.x3d", "<ProtoDeclare name='P'><ProtoBody><Group><Shape><Box/></Shape></Group><Group DEF='Peer'><PointLight/></Group>"
                        "</ProtoBody></ProtoDeclare><Transform translation='0 3 0'><ProtoInstance name='P'/></Transform>"},
          {"geometry.x3d", "<Shape><InlineGeometry url='\"plain.x3d\"'/></Shape>"},
          {"tiles.x3d", "<Group><GeoLOD geoSystem='\"GC\"' range='3' rootUrl='\"plain.x3d\"' child1Url='\"peers.x3d\"' child3Url='\"nested.x3d\"'/></Group>"},
          {"text.x3d", "<Group><Shape><Text DEF='Label' string='\"plaque\"'><FontStyle family='\"Own\"'/></Text></Shape></Group>"},
          {"font.x3d", "<FontLibrary family='Own' url='\"long\"'/><Shape><Text string='\"plaque\"'><FontStyle family='\"Own\"'/></Text></Shape>"},
          {"nested.x3d", "<Transform translation='1 0 0'><Inline url='\"plain.x3d\"'/><Shape><Cone/></Shape></Transform>"}};
      const auto document = "<X3D profile='Full' version='4.1'><Scene>" + files.at(urls.at(0)) + "</Scene></X3D>";
      return std::make_shared<Scene>(std::move(x3d::codec::parseDocument(document).scene));
    };
    return options;
  }

  explicit World(unsigned seed, const std::string &extra, bool texts = false) : texts(texts), random(seed) {
    std::string scene = "<X3D profile='Full' version='4.1'><Scene>" + extra;
    for (int i = 0; i < 4; ++i)
      scene += "<Transform DEF='G" + std::to_string(i) + "' translation='" + std::to_string(4 * i) +
               " 0 0'><Shape><Box/></Shape><Group><Transform translation='0 2 0'><Shape><Sphere/></Shape>"
               "</Transform></Group></Transform>";
    session = RuntimeSession::create(x3d::codec::parseDocument(scene + "</Scene></X3D>"), options());
    for (int i = 0; i < 3; ++i)
      if (auto site = session->scene().resolve("I" + std::to_string(i))) sites.push_back(site);
    if (auto holder = session->scene().resolve("H")) groups.push_back(holder);
    for (int i = 0; i < 4; ++i) groups.push_back(session->scene().resolve("G" + std::to_string(i)));
    eye = session->scene().resolve("Eye");
    session->tick(time);
    apply(session->fullSnapshot());
    scoped = false;
    loadFonts();
  }

  // What a host does after each delta. Text follows at the next tick.
  bool loadFonts() {
    auto wanted = session->extractor().fontLibraries();
    if (!texts || wanted == fonts->libraries) return false;
    CHECK_FALSE(scoped); // the Text that uses them can be anywhere
    fonts->libraries = std::move(wanted);
    session->extractor().invalidateText();
    session->tick(time += 1);
    apply(session->delta());
    return true;
  }

  std::size_t below(std::size_t n) { return random() % n; }

  MFNode children(const Node &node) const { return session->childNodes(node.get(), "children"); }

  void send(const Node &node, const char *field, std::any value) {
    (void)session->context().postEvent(node.get(), field, std::move(value));
    sent = true;
  }

  // The nodes below a new one that edit() writes to or adds children to.
  void collect(const Node &node) {
    const auto type = node->nodeTypeName();
    if (type == "Switch" || type == "HAnimJoint" || type == "Coordinate" || type == "Text") fields.push_back(node);
    if (type == "HAnimSegment") groups.push_back(node);
    if (type == "GeoLOD") terrain.push_back(node);
    forEachChildNode(*node, [&](const FieldInfo &, const Node &child) {
      if (child) collect(child);
    });
  }

  Node make() {
    const std::string offset = std::to_string(int(below(9)) - 4);
    static const char *const kinds[] = {
        "<Transform translation='%0 1 0'><Shape><Box/></Shape></Transform>",
        "<Group><Transform translation='0 %0 0' scale='2 1 1'><Shape><Cone/></Shape></Transform><Shape><Sphere/></Shape></Group>",
        "<Transform rotation='0 1 0 %0'/>",
        "<Group><Shape DEF='S'><Cylinder/></Shape><Transform translation='0 0 %0'><Shape USE='S'/></Transform></Group>",
        "<Shape><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 %0'/></IndexedFaceSet></Shape>",
        "<Collision><Shape><Box/></Shape></Collision>",
        "<Group bboxSize='9 9 9'><Shape><Box/></Shape></Group>",
        "<PointLight location='%0 0 0'/>",
        "<Group><DirectionalLight/><Shape><Box/></Shape><Transform translation='%0 0 0'><SpotLight/></Transform></Group>",
        "<Group><Switch whichChoice='%0'><PointLight/><Shape><Box/></Shape></Switch><PointLight on='false'/></Group>",
        "<EnvironmentLight origin='%0 0 0'/>",
        "<Transform translation='%0 0 0'><TextureProjector/><Shape><Box/></Shape></Transform>",
        "<Group><Switch whichChoice='%0'><EnvironmentLight/><TextureProjectorParallel location='0 %0 0'/></Switch></Group>",
        "<Group><Switch whichChoice='0'><Group><LocalFog color='1 0 0' visibilityRange='5'/><Shape><Box/></Shape></Group>"
        "<Group><LocalFog color='0 1 0' visibilityRange='5'/><ClipPlane plane='0 1 0 %0'/><Shape><Box/></Shape></Group></Switch></Group>",
        "<Transform translation='%0 0 0'><LOD range='32'><Shape><Box/></Shape><Group><PointLight/><Shape><Cone/></Shape></Group></LOD></Transform>",
        "<Group><HAnimHumanoid><HAnimJoint name='r' containerField='skeleton' skinCoordIndex='0 1 2' skinCoordWeight='1 1 1'>"
        "<HAnimSegment/></HAnimJoint><Coordinate DEF='C' containerField='skinCoord' point='0 0 0 1 0 0 0 1 %0'/>"
        "<Shape containerField='skin'><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='C'/></IndexedFaceSet></Shape></HAnimHumanoid></Group>",
        "<HAnimJoint translation='0 0 %0' name='n' skinCoordIndex='1' skinCoordWeight='2'/>"};
    static const char *const lods[] = {
        "<Transform translation='%0 0 0'><GeoLOD geoSystem='\"GC\"' range='6' rootUrl='\"plain.x3d\"' child1Url='\"peers.x3d\"' child2Url='\"nested.x3d\"'/></Transform>",
        "<Group><GeoLOD geoSystem='\"GC\"' center='%0 0 0' range='6' rootUrl='\"peers.x3d\"' child1Url='\"tiles.x3d\"' child4Url='\"lit.x3d\"'/></Group>",
        ("<Group><GeoLOD geoSystem='\"GC\"' center='%0 0 0' range='6' child1Url='\"twice.x3d\"' child2Url='\"geometry.x3d\"'>"
         "<Group containerField='rootNode'><Shape><Cone/></Shape></Group></GeoLOD></Group>"),
        "<Group><GeoLOD geoSystem='\"GC\"' range='6' rootUrl='\"tiles.x3d\"' child1Url='\"shared.x3d\"' child2Url='\"environment.x3d\"'/></Group>"};
    static const char *const labels[] = {
        "<Shape><Text string='\"p%0\"'/></Shape>",
        ("<Transform translation='%0 0 0'><Shape><Text DEF='T' string='\"plaque\"'><FontStyle family='\"Own\"'/></Text></Shape>"
        "<Transform translation='0 2 0'><Shape><Text USE='T'/></Shape></Transform></Transform>"),
        "<Group><Switch whichChoice='%0'><Shape><Text string='\"p\"'/></Shape><Shape><Text string='\"b\"'/></Shape></Switch></Group>",
        "<FontLibrary family='Own' url='\"f\"'/>",
        "<Group><FontLibrary family='Own' url='\"font\"'/><Shape><Text string='\"plaque\"'><FontStyle family='\"Own\"'/></Text></Shape></Group>"};
    std::string text = texts && below(2) ? labels[below(std::size(labels))] : eye && below(3) == 0 ? lods[below(std::size(lods))] : kinds[below(std::size(kinds))];
    for (auto at = text.find("%0"); at != std::string::npos; at = text.find("%0")) text.replace(at, 2, offset);
    const auto node = session->createNodes(text)[0];
    collect(node);
    if (node->nodeTypeName() == "Group" || node->nodeTypeName() == "Transform") groups.push_back(node);
    return node;
  }

  // PROTO instances, some with body nodes beside the first one.
  Node makeInstance() {
    static const char *const bodies[] = {
        "<Transform translation='0 1 0'><Shape><Box/></Shape></Transform>",
        ("<Transform DEF='T'><Shape><Cone/></Shape></Transform><TimeSensor DEF='C' loop='true'/><PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 1 0 0'/>"
         "<ROUTE fromNode='C' fromField='fraction_changed' toNode='P' toField='set_fraction'/><ROUTE fromNode='P' fromField='value_changed' toNode='T' toField='translation'/>"),
        "<Group><Shape><Sphere/></Shape></Group><Group><PointLight/><Shape><Box/></Shape></Group>",
        "<Group DEF='G'><PointLight/></Group><Script DEF='S'><field name='group' type='SFNode' accessType='inputOutput'><Group USE='G'/></field></Script>"};
    const auto node = session->createNodes("<ProtoDeclare name='P'><ProtoInterface/><ProtoBody>" +
                                           std::string(bodies[below(std::size(bodies))]) +
                                           "</ProtoBody></ProtoDeclare><ProtoInstance name='P'/>")[0];
    groups.push_back(node);
    prototypes.push_back(node);
    return node;
  }

  // What a host does between two ticks: one node at a place in the root list or
  // in a group, which can be the place another one just left.
  void hostEdit() {
    X3DNode *parent = below(2) ? nullptr : groups[below(groups.size())].get();
    if (parent && !session->context().sceneNodes().contains(parent)) parent = nullptr;
    const auto count = session->childNodes(parent, "children").size();
    if (count && below(5) < 2) {
      try {
        const auto gone = session->removeNode(parent, "children", below(count));
        if (below(2)) loose.push_back(gone);
      } catch (const SceneEditError &) { // the list holds a node that now contains the parent
      }
      return;
    }
    Node child = below(3) == 0 ? makeInstance() : make();
    if (!loose.empty() && below(3) == 0) child = loose[below(loose.size())];
    else if (!prototypes.empty() && below(6) == 0) child = prototypes[below(prototypes.size())];
    try {
      session->insertNode(parent, "children", below(count + 2), child);
    } catch (const SceneEditError &) { // it is there already, or holds the parent
    }
  }

  // Several edits as one. An accepted batch leaves the lists that its edits
  // describe and every node that stays keeps its identity; a refused one leaves
  // everything as it was.
  void hostBatch() {
    using Kind = SceneEdit::Kind;
    auto &ctx = session->context();
    std::map<Node, MFNode> lists; // the edited lists as the batch leaves them
    const auto list = [&](const Node &parent) -> MFNode & {
      auto [at, fresh] = lists.try_emplace(parent);
      if (fresh) at->second = session->childNodes(parent.get(), "children");
      return at->second;
    };
    const auto anywhere = [&]() -> Node {
      const auto &group = groups[below(groups.size())];
      return below(3) == 0 || (below(8) && !ctx.sceneNodes().contains(group.get())) ? nullptr : group;
    };
    std::vector<SceneEdit> edits;
    for (std::size_t i = 0, n = 1 + below(6); i < n; ++i) {
      SceneEdit edit;
      const auto source = anywhere();
      const auto &held = list(source);
      if (held.empty() || below(3) == 0) {
        edit.node = below(3) == 0 ? makeInstance() : make();
        if (!loose.empty() && below(3) == 0) edit.node = loose[below(loose.size())];
      } else {
        const auto at = below(held.size());
        edit.kind = below(3) ? Kind::Move : Kind::Remove;
        edit.node = held[at];
        edit.from = SceneEdit::From{source, source ? "children" : "", at};
        list(source).erase(list(source).begin() + std::ptrdiff_t(at));
      }
      if (edit.kind != Kind::Remove) {
        edit.into = anywhere();
        auto &target = list(edit.into);
        auto at = below(target.size() + 1);
        if (edit.into) edit.field = "children";
        if (at < target.size()) {
          edit.before = target[at];
          at = std::size_t(std::ranges::find(target, edit.before) - target.begin());
        }
        target.insert(target.begin() + std::ptrdiff_t(at), edit.node);
      }
      edits.push_back(std::move(edit));
    }
    std::map<const X3DNode *, NodeId> ids;
    for (const auto *node : ctx.sceneNodes()) ids[node] = ctx.idOf(node);
    const auto revision = ctx.sceneTopologyRevision();
    std::map<Node, MFNode> before;
    for (const auto &[parent, nodes] : lists) before[parent] = session->childNodes(parent.get(), "children");
    std::optional<std::pair<SceneEditError::Kind, std::size_t>> foretold;
    try {
      session->checkEdits(edits);
    } catch (const SceneEditError &error) {
      foretold.emplace(error.kind, error.edit);
    }
    CHECK(ctx.sceneTopologyRevision() == revision);
    for (const auto &[parent, nodes] : before) CHECK(session->childNodes(parent.get(), "children") == nodes);
    try {
      session->editScene(edits);
      ++batches;
      CHECK_FALSE(foretold);
      // The events of a removal take those sent before it along.
      if (sent) return;
      for (const auto &[parent, nodes] : lists) CHECK(session->childNodes(parent.get(), "children") == nodes);
      for (const auto *node : ctx.sceneNodes())
        if (const auto known = ids.find(node); known != ids.end()) CHECK(ctx.idOf(node) == known->second);
    } catch (const SceneEditError &error) {
      ++refusals;
      CHECK(foretold == std::pair(error.kind, error.edit));
      CHECK(ctx.sceneTopologyRevision() == revision);
      for (const auto &[parent, nodes] : before) CHECK(session->childNodes(parent.get(), "children") == nodes);
      CHECK(ctx.sceneNodes().size() == ids.size());
      for (const auto *node : ctx.sceneNodes()) CHECK(ctx.idOf(node) == ids[node]);
    }
  }

  void edit() {
    if (hostBatches && below(2)) return hostBatch();
    if (hostEdits && below(2)) return hostEdit();
    if (!sites.empty() && below(4) == 0) {
      const auto &site = sites[below(sites.size())];
      static const char *const urls[] = {"plain.x3d", "shared.x3d", "nested.x3d", "lit.x3d", "twice.x3d", "environment.x3d", "text.x3d", "font.x3d"};
      if (below(3) == 0) send(site, "url", MFString{urls[below(texts ? 8 : 6)]});
      else send(site, "load", bool(below(2)));
      return;
    }
    if (eye && below(3) == 0) {
      static const char *const files[] = {"plain.x3d", "peers.x3d", "nested.x3d", "lit.x3d", "twice.x3d", "tiles.x3d"};
      switch (below(3)) {
      case 0:
        send(eye, "position", SFVec3f{float(below(20)), 0, 2});
        break;
      case 1:
        if (const auto *file = files[below(6)]; !pending->erase(file)) pending->insert(file);
        break;
      default: // an edit of a loaded tile
        if (terrain.empty()) break;
        if (const auto tiles = children(terrain[below(terrain.size())]); !tiles.empty()) {
          const auto &tile = tiles[below(tiles.size())];
          const auto kids = children(tile);
          if (kids.empty() || below(2)) send(tile, "addChildren", MFNode{make()});
          else send(tile, "removeChildren", MFNode{kids[below(kids.size())]});
        }
      }
      return;
    }
    if (!fields.empty() && below(4) == 0) {
      const auto &node = fields[below(fields.size())];
      const auto type = node->nodeTypeName();
      if (type == "Text") send(node, "string", MFString{std::string(1 + below(3), char('a' + below(26)))});
      else if (type == "Switch") send(node, "whichChoice", SFInt32(int(below(3)) - 1));
      else if (type == "HAnimJoint") send(node, "skinCoordWeight", MFFloat{float(below(3)), 1, 1});
      else send(node, "point", MFVec3f{{0, 0, 0}, {float(1 + below(4)), 0, 0}, {0, 1, 0}});
      return;
    }
    const auto target = groups[below(groups.size())];
    switch (below(6)) {
    case 0:
    case 1: {
      MFNode added;
      for (std::size_t i = 0, n = 1 + below(3); i < n; ++i) {
        const bool reuse = !loose.empty() && below(3) == 0;
        added.push_back(reuse ? loose[below(loose.size())] : make());
      }
      send(target, "addChildren", added);
      break;
    }
    case 2: { // a USE of a group that may already be placed
      send(target, "addChildren", MFNode{groups[below(groups.size())]});
      break;
    }
    case 3: {
      const auto kids = children(target);
      if (kids.empty()) break;
      const auto gone = kids[below(kids.size())];
      send(target, "removeChildren", MFNode{gone});
      if (below(2)) loose.push_back(gone);
      break;
    }
    case 4: {
      auto kids = children(target);
      std::shuffle(kids.begin(), kids.end(), random);
      if (!kids.empty() && below(2)) kids.pop_back();
      if (below(2)) kids.push_back(make());
      send(target, "children", kids);
      break;
    }
    default:
      if (target->nodeTypeName() == "Transform")
        send(target, "translation", SFVec3f{float(below(7)), float(below(3)), 0});
    }
  }

  void apply(const RenderDelta &delta) {
    scoped = !delta.replacement;
    if (scoped)
      for (auto id : delta.added) scopedTexts += session->extractor().item(id).geometry.node->nodeTypeName() == "Text";
    if (!delta.replacement && !delta.removed.empty()) ++scopedRemovals;
    if (!delta.replacement && delta.lightsChanged) ++scopedLights;
    if (delta.lightsChanged) lights = session->extractor().snapshotLights();
    if (delta.fogChanged) fogs = session->extractor().snapshotLocalFogs();
    for (auto id : delta.removed) REQUIRE(live.erase(id) == 1);
    for (auto id : delta.added) REQUIRE(live.emplace(id, session->extractor().item(id)).second);
    // The host contract: a new light list can move the indices of every item.
    if (delta.lightsChanged)
      for (auto &[id, item] : live) item.lights = session->extractor().lightsOf(id);
    for (const auto *updates : {&delta.updatedTransform, &delta.updatedGeometry, &delta.updatedMaterial})
      for (auto id : *updates) {
        REQUIRE(live.contains(id));
        live.at(id) = session->extractor().item(id);
      }
  }

  Feed feedOf(const SceneExtractor &extractor, const std::map<RenderItemId, RenderItem> &items,
              const std::vector<LightDesc> &lights, const std::vector<LocalFogDesc> &fogs) const {
    Feed feed;
    for (const auto &[id, item] : items) {
      std::vector<PathKey> reached;
      for (auto light : item.lights) {
        reached.push_back(lights.at(light).path);
        reached.back().push_back(lights.at(light).node);
      }
      std::optional<LocalFogDesc> fog;
      if (item.localFog >= 0) fog = fogs.at(item.localFog);
      std::vector<SFVec3f> skin;
      if (item.geometry.node->nodeTypeName() == "IndexedFaceSet") skin = extractor.deformedMesh(id).positions;
      else if (texts || item.geometry.node->nodeTypeName() != "Text") skin = item.mesh->positions;
      feed[item.path] = {item.geometry.node, item.worldTransform.m, item.mesh->positions.size(), reached,
                         fog, item.clipPlanes.size, skin};
    }
    return feed;
  }

  // The authored tree of a reader that asks again only for the nodes that
  // changedSince() names and for nodes it has not seen, against all of it.
  struct Below {
    std::weak_ptr<X3DNode> node;
    std::vector<std::tuple<std::string, std::size_t, const X3DNode *>> rows;
  };
  std::map<const X3DNode *, Below> mirror;
  std::uint64_t mirrored = 0;
  int namedChanges = 0;

  void checkTree() {
    auto &ctx = session->context();
    auto authored = session->authored();
    const auto read = [&](std::map<const X3DNode *, Below> &into, const Node &at, const auto &self) -> void {
      std::vector<Node> children;
      auto &below = into[at.get()] = {at, {}};
      authored.tree(at, at ? 1 : 0, "", [&](const x3d::runtime::SceneTreeRow &row) {
        if (at && row.depth == 0) return true;
        below.rows.emplace_back(row.field, row.index, row.node.get());
        children.push_back(row.node);
        return true;
      });
      for (const auto &child : children)
        if (const auto seen = into.find(child.get()); seen == into.end() || seen->second.node.expired()) self(into, child, self);
    };
    std::map<const X3DNode *, Below> whole;
    read(whole, nullptr, read);
    const auto changed = authored.changedSince(mirrored);
    if (changed && !mirror.empty()) {
      ++namedChanges;
      for (const auto *node : *changed)
        if (!node) read(mirror, nullptr, read);
        else if (const auto seen = mirror.find(node); seen != mirror.end())
          if (const auto live = seen->second.node.lock()) read(mirror, live, read);
    } else {
      mirror = whole;
    }
    std::erase_if(mirror, [&](const auto &entry) { return !whole.contains(entry.first); });
    CHECK(mirror.size() == whole.size());
    for (const auto &[node, below] : whole) CHECK(mirror[node].rows == below.rows);
    mirrored = ctx.sceneTopologyRevision();
  }

  // The tree and the ROUTEs in terms that do not depend on one session. A node
  // that stands in two places has one number.
  static std::vector<std::string> outline(RuntimeSession &of) {
    std::vector<std::string> lines;
    std::map<const X3DNode *, std::size_t> numbers;
    auto authored = of.authored();
    const auto number = [&](const X3DNode *node) { return std::to_string(numbers.try_emplace(node, numbers.size()).first->second); };
    authored.tree(nullptr, 1000, "", [&](const x3d::runtime::SceneTreeRow &row) {
      lines.push_back(std::string(row.depth, ' ') + row.field + ":" + std::to_string(row.index) + " " +
                      row.node->nodeTypeName() + " " + number(row.node.get()));
      return true;
    });
    std::vector<std::string> routes;
    for (const auto &route : authored.routes())
      if (!route.mount) // the rest comes with the Inline
        routes.push_back(number(route.from.get()) + "." + route.fromField + " > " + number(route.to.get()) + "." + route.toField);
    std::ranges::sort(routes);
    lines.insert(lines.end(), routes.begin(), routes.end());
    return lines;
  }

  // The scene saved and loaded again.
  void checkSaved() {
    pending->clear();
    const auto settle = [&](RuntimeSession &of) { // an Inline in an Inline loads at the next tick
      for (int i = 0; i < 4; ++i) of.tick(time += 1);
    };
    settle(*session);
    const auto encoding = std::array{x3d::codec::Encoding::XML, x3d::codec::Encoding::ClassicVRML,
                                     x3d::codec::Encoding::JSON}[below(3)];
    const auto text = session->writeScene(encoding);
    CAPTURE(text);
    const auto again = RuntimeSession::create(x3d::codec::parseDocument(text), options());
    settle(*again);
    const auto was = outline(*session), is = outline(*again);
    CHECK(was.size() == is.size());
    for (std::size_t i = 0; i < std::min(was.size(), is.size()); ++i) REQUIRE(was[i] == is[i]);
    CHECK(again->writeScene(encoding) == text);
  }

  // environmentLights() and projectors() against walks of the whole scene.
  void checkEnvironment() {
    const auto &ctx = session->context();
    LightSystem plain;
    x3d::WalkBudget budget(x3d::kMaxGraphWalkVisits);
    const auto lightsExpected = plain.collectEnvironmentLights(session->scene(), ctx.geoProjection(), budget,
                                                               ctx.cameraWorldPosition(), ctx.cameraWorldUp());
    const auto lightsGot = session->extractor().environmentLights();
    std::vector<PathKey> placed;
    REQUIRE(lightsGot.size() == lightsExpected.size());
    for (std::size_t i = 0; i < lightsGot.size(); ++i) {
      CHECK(lightsGot[i].path == lightsExpected[i].path);
      CHECK((lightsGot[i].worldOrigin == lightsExpected[i].worldOrigin));
      placed.push_back(lightsGot[i].path);
    }
    const auto projectorsExpected = plain.collectProjectors(session->scene(), ctx.geoProjection(), budget,
                                                            ctx.cameraWorldPosition(), ctx.cameraWorldUp());
    const auto projectorsGot = session->extractor().projectors();
    REQUIRE(projectorsGot.size() == projectorsExpected.size());
    for (std::size_t i = 0; i < projectorsGot.size(); ++i) {
      CHECK(projectorsGot[i].type == projectorsExpected[i].type);
      CHECK(projectorsGot[i].scopePath == projectorsExpected[i].scopePath);
      CHECK((projectorsGot[i].worldLocation == projectorsExpected[i].worldLocation));
    }
    if (scoped && placed != environments) ++scopedEnvironments;
    if (scoped && projectorsGot.size() != projectors) ++scopedProjectors;
    environments = std::move(placed);
    projectors = projectorsGot.size();
  }

  void check() {
    checkEnvironment();
    checkTree();
    auto &ctx = session->context();
    const auto &scene = session->scene();
    std::set<const X3DNode *> reachable, known(ctx.sceneNodes().begin(), ctx.sceneNodes().end());
    x3d::runtime::detail::forEachNode(scene, [&](X3DNode *node) { reachable.insert(node); });
    const auto drawn = reachable;
    // A Script beside a PROTO instance keeps what it names until the instance
    // is found missing, at the next tick.
    const auto hold = [&](auto &self, const Node &node) -> void {
      if (!node || !reachable.insert(node.get()).second) return;
      forEachChildNode(*node, [&](const FieldInfo &, const Node &child) { self(self, child); });
      if (const auto mounted = scene.expandedInlineScenes.find(node); mounted != scene.expandedInlineScenes.end())
        for (const auto &root : mounted->second->rootNodes) self(self, root);
    };
    for (const auto &peer : scene.protoPeerNodes)
      scene.authorFields->forEachHeldNode(*peer, [&](const Node &node) { hold(hold, node); });
    CHECK(known == reachable);
    TransformSystem transforms;
    transforms.buildIndex(scene);
    BoundsSystem bounds;
    bounds.buildBounds(scene, transforms);
    PickSystem picks;
    picks.build(scene);

    std::map<RenderItemId, RenderItem> expected;
    MeshBuildOptions meshes;
    if (texts) {
      meshes.fontMetrics = [this](const FontKey &key) { auto quiet = *fonts; return quiet(key); };
      bounds.setFontMetrics(ctx.scopedFonts(meshes.fontMetrics));
      bounds.buildBounds(scene, transforms);
      picks.setFontMetrics(ctx.scopedFonts(meshes.fontMetrics));
      std::vector<const X3DNode *> libraries;
      for (const auto &library : session->extractor().fontLibraries()) libraries.push_back(library.node);
      CHECK(libraries == collectFontLibraries(scene));
    }
    SceneExtractor fresh(ctx, scene, meshes); // takes over the Text outputs
    if (texts) ctx.findSystem<TextSystem>()->setFontMetrics(ctx.scopedFonts(options().meshOptions.fontMetrics));
    for (auto id : fresh.fullSnapshot().added) expected.emplace(id, fresh.item(id));
    CHECK(lights == fresh.snapshotLights());
    CHECK(session->extractor().snapshotLights() == fresh.snapshotLights());
    CHECK(fogs == fresh.snapshotLocalFogs());
    CHECK(feedOf(session->extractor(), live, lights, fogs) ==
          feedOf(fresh, expected, fresh.snapshotLights(), fresh.snapshotLocalFogs()));

    for (const auto *node : ctx.sceneNodes()) {
      CAPTURE(node->nodeTypeName());
      const Aabb a = ctx.localBounds(node), b = bounds.localBounds(node);
      REQUIRE(a.empty == b.empty);
      if (!a.empty) {
        CHECK((a.min == b.min));
        CHECK((a.max == b.max));
      }
      if (drawn.contains(node)) CHECK(ctx.layerIndex().contains(node));
    }
    for (int i = 0; i < 6; ++i) {
      const Ray ray{{float(below(20)) - 4, float(below(5)) - .5f, 30}, {0, 0, -1}};
      const auto a = ctx.pick(ray), b = picks.pickClosest(ray, bounds, ctx.cameraWorldPosition(), ctx.cameraWorldUp(),
                                                          x3d::kMaxGraphWalkVisits, &transforms);
      CHECK(a.hit == b.hit);
      if (a.hit && b.hit) CHECK(a.distance == b.distance);
    }
  }
};

// Edits the scene from its callbacks, and counts what it is attached to.
struct Meddler : System {
  World *world = nullptr;
  std::map<const X3DNode *, int> attached;
  bool inAttach = false, inBefore = false, inDetach = false;
  int edits = 0; // left in this step

  void meddle(bool enabled) {
    if (!enabled || edits <= 0 || world->below(4)) return;
    --edits;
    world->edit();
  }
  void attach(X3DNode *node, X3DExecutionContext &) override {
    CHECK(++attached[node] == 1);
    meddle(inAttach);
  }
  void beforeDetach(X3DNode *, X3DExecutionContext &) override { meddle(inBefore); }
  void detach(X3DNode *node, X3DExecutionContext &) override {
    CHECK(--attached[node] == 0);
    meddle(inDetach);
  }
  std::set<const X3DNode *> nodes() const {
    std::set<const X3DNode *> out;
    for (const auto &[node, count] : attached)
      if (count) out.insert(node);
    return out;
  }
};

} // namespace

TEST_SUITE_BEGIN("structural_edit");

TEST_CASE("indexes and the feed after random edits equal fresh builds") {
  int scopedRemovals = 0, scopedLights = 0, scopedEnvironments = 0, scopedProjectors = 0, namedChanges = 0;
  for (const std::string &extra : {std::string{},
                                   std::string{"<Inline DEF='I0' url='\"plain.x3d\"'/><Transform DEF='H' translation='0 9 0'>"
                                               "<Inline DEF='I1' url='\"shared.x3d\"' load='false'/></Transform><Inline DEF='I2' url='\"nested.x3d\"'/>"}, std::string{"<PointLight/>"},
                                   std::string{"<Group DEF='Shared'><Shape><Box/></Shape></Group><Group><Group USE='Shared'/></Group>"}})
    for (unsigned seed = 1; seed <= 16; ++seed) {
      CAPTURE(extra);
      CAPTURE(seed);
      World world(seed, extra);
      for (int step = 1; step <= 25; ++step) {
        CAPTURE(step);
        for (std::size_t i = 0, n = 1 + world.below(3); i < n; ++i) world.edit();
        // A node created next can take a destroyed node's address.
        if (world.below(4) == 0) world.loose.clear();
        world.session->tick(world.time += 1);
        // A host can also miss a tick.
        if (world.below(16) == 0) world.session->tick(world.time += 1);
        world.apply(world.session->delta());
        world.check();
      }
      world.checkSaved();
      scopedRemovals += world.scopedRemovals;
      scopedLights += world.scopedLights;
      scopedEnvironments += world.scopedEnvironments;
      scopedProjectors += world.scopedProjectors;
      namedChanges += world.namedChanges;
    }
  CHECK(namedChanges > 500);
  CHECK(scopedRemovals > 50);
  CHECK(scopedLights > 50);
  CHECK(scopedEnvironments > 20);
  CHECK(scopedProjectors > 20);
  MESSAGE(scopedRemovals << " scoped removals, " << scopedLights << " scoped light changes, "
                         << scopedEnvironments << " of EnvironmentLights, " << scopedProjectors << " of projectors, "
                         << namedChanges << " named changes");
}

TEST_CASE("root nodes and PROTO instances that come and go keep the scene whole") {
  int scopedRemovals = 0, scopedLights = 0;
  for (const std::string &extra : {std::string{},
                                   std::string{"<Inline DEF='I0' url='\"plain.x3d\"'/><Inline DEF='I1' url='\"shared.x3d\"' load='false'/>"},
                                   std::string{"<ProtoDeclare name='Q'><ProtoBody><Group/><TimeSensor loop='true'/></ProtoBody></ProtoDeclare>"
                                               "<ProtoInstance name='Q'/><Group><ProtoInstance name='Q'/></Group>"},
                                   std::string{"<StaticGroup><Shape><Box/></Shape></StaticGroup>"},
                                   std::string{"<LayerSet order='0 1'><Layer><Shape><Box/></Shape></Layer></LayerSet>"}})
    for (unsigned seed = 1; seed <= 16; ++seed) {
      CAPTURE(extra);
      CAPTURE(seed);
      World world(seed, extra);
      world.hostEdits = true;
      // A system is told when a member of a StaticGroup leaves, not when it joins.
      const bool callbacks = seed % 4 == 0 && !extra.starts_with("<StaticGroup") && !extra.starts_with("<Inline");
      const auto meddler = std::make_shared<Meddler>();
      meddler->world = &world;
      if (callbacks) world.session->context().addSystem(meddler);
      for (const auto *node : world.session->context().sceneNodes()) meddler->attached[node] = 1;
      meddler->inAttach = meddler->inBefore = meddler->inDetach = true;
      for (int step = 1; step <= 25; ++step) {
        CAPTURE(step);
        meddler->edits = 3;
        for (std::size_t i = 0, n = 1 + world.below(3); i < n; ++i) world.edit();
        if (world.below(4) == 0) world.loose.clear();
        world.session->tick(world.time += 1);
        world.apply(world.session->delta());
        world.check();
        const auto &nodes = world.session->context().sceneNodes();
        if (callbacks) CHECK(meddler->nodes() == std::set<const X3DNode *>(nodes.begin(), nodes.end()));
      }
      meddler->edits = 0;
      world.checkSaved();
      scopedRemovals += world.scopedRemovals;
      scopedLights += world.scopedLights;
    }
  CHECK(scopedRemovals > 50);
  CHECK(scopedLights > 20);
  MESSAGE(scopedRemovals << " scoped removals, " << scopedLights << " scoped light changes");
}

TEST_CASE("batches of edits are taken whole or not at all") {
  int batches = 0, refusals = 0;
  for (const std::string &extra : {std::string{},
                                   std::string{"<Inline DEF='I0' url='\"plain.x3d\"'/><Inline DEF='I1' url='\"shared.x3d\"' load='false'/>"},
                                   std::string{"<StaticGroup><Shape><Box/></Shape></StaticGroup>"},
                                   std::string{"<LayerSet order='0 1'><Layer><Shape><Box/></Shape></Layer></LayerSet>"}})
    for (unsigned seed = 1; seed <= 16; ++seed) {
      CAPTURE(extra);
      CAPTURE(seed);
      World world(seed, extra);
      world.hostBatches = true;
      for (int step = 1; step <= 25; ++step) {
        CAPTURE(step);
        world.sent = false;
        for (std::size_t i = 0, n = 1 + world.below(3); i < n; ++i) world.edit();
        if (world.below(4) == 0) world.loose.clear();
        world.session->tick(world.time += 1);
        world.apply(world.session->delta());
        world.check();
      }
      world.checkSaved();
      batches += world.batches;
      refusals += world.refusals;
    }
  CHECK(batches > 300);
  CHECK(refusals > 100);
  MESSAGE(batches << " batches taken, " << refusals << " refused");
}

TEST_CASE("random edits from the callbacks of a system keep the scene whole") {
  const std::string inlines = "<Inline DEF='I0' url='\"plain.x3d\"'/><Transform DEF='H' translation='0 9 0'>"
                              "<Inline DEF='I1' url='\"shared.x3d\"' load='false'/></Transform>";
  for (unsigned seed = 1; seed <= 60; ++seed) {
    CAPTURE(seed);
    World world(seed, seed % 2 ? inlines : "");
    auto &ctx = world.session->context();
    const auto meddler = std::make_shared<Meddler>();
    meddler->world = &world;
    ctx.addSystem(meddler);
    for (const auto *node : ctx.sceneNodes()) meddler->attached[node] = 1;
    const unsigned where = 1 + seed % 7;
    meddler->inAttach = where & 1;
    meddler->inBefore = where & 2;
    meddler->inDetach = where & 4;
    for (int step = 1; step <= 12; ++step) {
      CAPTURE(step);
      meddler->edits = 4;
      for (std::size_t i = 0, n = 1 + world.below(3); i < n; ++i) world.edit();
      world.session->tick(world.time += 1);
      world.apply(world.session->delta());
      world.check();
      CHECK(meddler->nodes() == std::set<const X3DNode *>(ctx.sceneNodes().begin(), ctx.sceneNodes().end()));
    }
    meddler->edits = 0;
  }
}

TEST_CASE("GeoLOD tiles that load, swap and leave keep the scene whole") {
  const std::string scene = "<Viewpoint DEF='Eye' position='30 0 2'/><Inline DEF='I0' url='\"tiles.x3d\"'/>";
  for (unsigned seed = 1; seed <= 80; ++seed) {
    CAPTURE(seed);
    World world(seed, scene);
    auto &ctx = world.session->context();
    const auto meddler = std::make_shared<Meddler>();
    meddler->world = &world;
    ctx.addSystem(meddler);
    for (const auto *node : ctx.sceneNodes()) meddler->attached[node] = 1;
    const unsigned where = seed % 8;
    meddler->inAttach = where & 1;
    meddler->inBefore = where & 2;
    meddler->inDetach = where & 4;
    for (int step = 1; step <= 15; ++step) {
      CAPTURE(step);
      meddler->edits = 4;
      for (std::size_t i = 0, n = 1 + world.below(3); i < n; ++i) world.edit();
      if (world.below(4) == 0) world.loose.clear();
      world.session->tick(world.time += 1);
      world.apply(world.session->delta());
      world.check();
      // An InlineGeometry stays attached while its geometry stands in its place.
      auto attached = meddler->nodes();
      std::erase_if(attached, [&](const X3DNode *node) {
        return node->nodeTypeName() == "InlineGeometry" && !ctx.sceneNodes().contains(node);
      });
      CHECK(attached == std::set<const X3DNode *>(ctx.sceneNodes().begin(), ctx.sceneNodes().end()));
    }
    meddler->edits = 0;
  }
}

TEST_CASE("GeoOrigin and geographic writes give the feed of a fresh build") {
  const std::string origin = "<GeoOrigin DEF='O' geoSystem='\"GC\"' geoCoords='6378137 0 0' containerField='geoOrigin'/>";
  const std::string use = "<GeoOrigin USE='O' containerField='geoOrigin'/>";
  const std::string scene =
      "<GeoViewpoint DEF='V' geoSystem='\"GC\"' position='6378167 0 0' orientation='0 1 0 1'>" + origin + "</GeoViewpoint>"
      "<GeoOrigin DEF='P' geoSystem='\"GD\"' geoCoords='0 0 10' rotateYUp='true'/>"
      "<Transform DEF='T'><GeoLocation DEF='L' geoCoords='0.0001 0 5'>" + use + "<Shape><Box/></Shape><PointLight/>"
      "<Transform translation='0 3 0'><Shape><Sphere/></Shape></Transform></GeoLocation></Transform>"
      "<GeoTransform DEF='F' geoCenter='0 0.0001 2' rotation='0 1 0 .5' scale='2 1 1'>" + use + "<Shape><Cone/></Shape>"
      "<LocalFog/><ClipPlane/></GeoTransform>"
      "<GeoLocation DEF='R' geoCoords='0.0002 0 5'><GeoOrigin USE='P' containerField='geoOrigin'/><Shape><Box/></Shape></GeoLocation>"
      "<Shape><IndexedFaceSet coordIndex='0 1 2 -1'><GeoCoordinate DEF='C' geoSystem='\"GC\"' point='6378137 0 0 6378137 1 0 6378137 0 1'>" +
      use + "</GeoCoordinate></IndexedFaceSet></Shape><Shape><PointSet><GeoCoordinate USE='C'/></PointSet></Shape>"
      "<Shape><GeoElevationGrid xDimension='3' zDimension='3' xSpacing='.0001' zSpacing='.0001' height='0 1 0 1 0 1 0 1 0'>" + use +
      "</GeoElevationGrid></Shape>"
      "<EspduTransform DEF='E' geoCoords='0 0.0003 4'>" + use + "<Shape><Box/></Shape></EspduTransform>"
      "<LOD range='20' center='0 0 0'><GeoLocation geoCoords='0 0 1'>" + use + "<Shape><Box/></Shape></GeoLocation><Shape><Sphere/></Shape></LOD>"
      "<Switch DEF='W' whichChoice='0'><GeoLocation geoCoords='0 0 3'>" + use + "<Shape><Cylinder/></Shape><SpotLight/></GeoLocation></Switch>"
      "<GeoLOD geoSystem='\"GC\"' center='6378137 0 0' range='25'>" + use + "<Group containerField='rootNode'><Shape><Box/></Shape></Group></GeoLOD>"
      "<GeoLOD geoSystem='\"GC\"' center='6378137 0 0' range='25' rootUrl='\"plain.x3d\"' child1Url='\"shared.x3d\"'>" + use + "</GeoLOD>";
  for (unsigned seed = 1; seed <= 40; ++seed) {
    CAPTURE(seed);
    World world(seed, scene);
    REQUIRE(world.live.size() > 15);
    auto &ctx = world.session->context();
    const auto named = [&](const char *name) { return world.session->scene().resolve(name); };
    const auto small = [&] { return double(world.below(9)) * 1e-4; };
    for (int step = 1; step <= 15; ++step) {
      CAPTURE(step);
      for (std::size_t i = 0, n = 1 + world.below(3); i < n; ++i)
        switch (world.below(11)) {
        case 0:
        case 1: world.send(named("O"), "geoCoords", SFVec3d{6378137 + double(world.below(40)), double(world.below(9)), 0}); break;
        case 2: world.send(named("P"), "geoCoords", SFVec3d{small(), small(), double(world.below(9))}); break;
        case 3: world.send(named("L"), "geoCoords", SFVec3d{small(), small(), double(world.below(9))}); break;
        case 4: world.send(named("F"), "geoCenter", SFVec3d{small(), small(), double(world.below(9))}); break;
        case 5: world.send(named("F"), "translation", SFVec3f{float(world.below(9)), 0, 0}); break;
        case 6: world.send(named("E"), "geoCoords", SFVec3d{small(), small(), double(world.below(9))}); break;
        case 7: world.send(named("C"), "point", MFVec3d{{6378137, double(world.below(9)), 0}, {6378137, 1, 9}, {6378138, 9, 1}}); break;
        case 8: world.send(named("T"), "translation", SFVec3f{0, float(world.below(9)), 0}); break;
        case 9: world.send(named("W"), "whichChoice", SFInt32(int(world.below(2)) - 1)); break;
        default: world.send(named("V"), "position", SFVec3d{6378137 + double(world.below(60)), 0, 0}); break;
        }
      world.session->tick(world.time += 1);
      world.apply(world.session->delta());
      world.check();
      // The viewer stands at its geographic position from the origin of now.
      SFVec3f eye;
      const auto view = named("V");
      REQUIRE(geo::toWorld(*view, geo::fieldOf<SFVec3d>(*view, "position", {}), eye, ctx.geoProjection()));
      const auto got = ctx.cameraWorldPosition();
      CHECK(got.x == doctest::Approx(eye.x));
      CHECK(got.y == doctest::Approx(eye.y));
      CHECK(got.z == doctest::Approx(eye.z));
      for (const auto *node : ctx.sceneNodes())
        if (TransformSystem::isTransform(node)) {
          CAPTURE(node->nodeTypeName());
          TransformSystem fresh;
          fresh.buildIndex(world.session->scene());
          CHECK(ctx.worldTransform(node).m == fresh.worldTransform(node).m);
        }
    }
  }
}

TEST_CASE("a loading Inline attaches a node that two of its roots share once") {
  // With a second PROTO body node a mount indexes the whole scene again.
  const std::string proto = "<ProtoDeclare name='P'><ProtoBody><Group/><Group/></ProtoBody></ProtoDeclare>"
                            "<ProtoInstance name='P'/>";
  for (const std::string &extra : {std::string{}, proto}) {
    CAPTURE(extra);
    World world(1, extra + "<Inline DEF='I0' url='\"twice.x3d\"' load='false'/>");
    auto &ctx = world.session->context();
    const auto meddler = std::make_shared<Meddler>();
    meddler->world = &world;
    ctx.addSystem(meddler);
    for (const auto *node : ctx.sceneNodes()) meddler->attached[node] = 1;
    world.send(world.sites[0], "load", true);
    world.session->tick(world.time += 1);
    CHECK(meddler->nodes() == std::set<const X3DNode *>(ctx.sceneNodes().begin(), ctx.sceneNodes().end()));
  }
}

TEST_CASE("a node written in a tick can go before the delta") {
  World world(1, "");
  auto loose = world.session->createNodes("<Transform><Shape><Box/></Shape></Transform>")[0];
  world.send(loose, "translation", SFVec3f{1, 0, 0});
  world.session->tick(world.time += 1);
  loose.reset();
  const auto delta = world.session->delta();
  CHECK_FALSE(delta.replacement);
  CHECK(delta.updatedTransform.empty());
}

TEST_CASE("removing children keeps every other placement live") {
  World world(1, "<DirectionalLight/><Group><PointLight/></Group><Shape><Appearance DEF='A'><Material/></Appearance><Box DEF='B'/></Shape>");
  auto &session = *world.session;
  const auto before = world.live.size();
  const auto step = [&] {
    session.tick(world.time += 1);
    const auto delta = session.delta();
    world.apply(delta);
    world.check();
    if (delta.replacement) MESSAGE(std::string(replacementReasonName(*delta.replacement)));
    return delta;
  };
  const auto target = world.groups[1];
  const auto added = session.createNodes("<Shape><Box/></Shape><Transform><Shape><Sphere/></Shape></Transform><Shape><Cone/></Shape>");
  world.send(target, "addChildren", MFNode(added));
  auto delta = step();
  CHECK_FALSE(delta.replacement);
  CHECK(delta.added.size() == 3);

  // Two writes before one tick act as one edit.
  world.send(target, "removeChildren", MFNode{added[1]});
  world.send(target, "removeChildren", MFNode{added[0]});
  delta = step();
  CHECK_FALSE(delta.replacement);
  CHECK(delta.removed.size() == 2);
  CHECK(delta.added.empty());

  // So do a removal and an append.
  world.send(target, "removeChildren", MFNode{added[2]});
  world.send(target, "addChildren", MFNode{session.createNodes("<Shape><Cylinder/></Shape>")[0]});
  delta = step();
  CHECK_FALSE(delta.replacement);
  CHECK(delta.removed.size() == 1);
  CHECK(delta.added.size() == 1);
  CHECK(world.live.size() == before + 1);

  // Content that stays in use elsewhere keeps following its fields.
  auto shape = session.createNodes("<Shape/>")[0];
  const auto shared = session.scene().resolve("A");
  const auto box = session.scene().resolve("B");
  auto &fields = *std::dynamic_pointer_cast<x3d::nodes::Shape>(shape);
  fields.setAppearance(shared);
  fields.setGeometry(box);
  world.send(target, "addChildren", MFNode{shape});
  CHECK_FALSE(step().replacement);
  world.send(target, "removeChildren", MFNode{shape});
  shape.reset();
  delta = step();
  CHECK_FALSE(delta.replacement);
  CHECK(delta.removed.size() == 1);
  world.send(box, "size", SFVec3f{3, 3, 3});
  delta = step();
  CHECK(delta.updatedGeometry.size() == 1);
}

TEST_CASE("Text that comes and goes keeps every other placement live") {
  World world(1, "<FontLibrary DEF='Font' family='Own' url='\"library\"'/>"
                 "<Shape><Text DEF='Plaque' string='\"plaque\"'><FontStyle family='\"Own\"'/></Text></Shape>"
                 "<Inline DEF='I0' url='\"plain.x3d\"' load='false'/>", true);
  auto &session = *world.session;
  const auto site = session.scene().resolve("I0");
  const auto plaque = session.scene().resolve("Plaque");
  const auto step = [&](std::size_t added, std::size_t removed) {
    world.fonts->asked.clear();
    session.tick(world.time += 1);
    const auto delta = session.delta();
    world.apply(delta);
    CHECK_FALSE(delta.replacement);
    CHECK(delta.added.size() == added);
    CHECK(delta.removed.size() == removed);
    CHECK(delta.updatedGeometry.empty());
    CHECK(world.fonts->asked[plaque.get()] == 0);
    world.check();
    // The outputs of a new Text do not have its mesh built again.
    session.tick(world.time += 1);
    const auto next = session.delta();
    CHECK(next.updatedGeometry.empty());
    world.apply(next);
  };
  world.send(site, "load", true);
  step(1, 0);
  world.send(site, "url", MFString{"text.x3d"}); // its Text does not see the font around it
  step(1, 1);
  world.send(site, "load", false);
  step(0, 1);

  // A glyph that arrives late reaches a Text of a scoped edit.
  world.fonts->loading = true;
  const auto label = session.createNodes("<Shape><Text string='\"x\"'/></Shape>")[0];
  world.send(world.groups[0], "addChildren", MFNode{label});
  step(0, 0);
  world.fonts->loading = false;
  session.tick(world.time += 1);
  auto delta = session.delta();
  world.apply(delta);
  world.check();
  CHECK(delta.added.size() == 1);
  session.tick(world.time += 1);
  world.apply(session.delta());
  world.fonts->loading = true;
  const auto other = session.createNodes("<Shape><Text string='\"yz\"'/></Shape>")[0];
  world.send(world.groups[0], "addChildren", MFNode{other});
  step(0, 0);
  world.send(world.groups[0], "removeChildren", MFNode{other}); // while it waits
  step(0, 0);
  world.fonts->loading = false;
  step(0, 0);

  // Fonts that arrive or leave can change the layout of every Text.
  world.send(site, "url", MFString{"font.x3d"});
  world.send(site, "load", true);
  for (std::size_t fonts : {2, 1}) {
    session.tick(world.time += 1);
    delta = session.delta();
    world.apply(delta);
    CHECK(delta.replacement == ReplacementReason::StructureEdit);
    CHECK(session.extractor().fontLibraries().size() == fonts);
    CHECK(world.loadFonts());
    world.check();
    world.send(site, "load", false);
  }
}

TEST_CASE("removing the last InlineGeometry retires its source file's FontLibrary in the delta") {
  World world(1, "<Shape><InlineGeometry url='\"font.x3d\"'/></Shape>"
                 "<Shape><Text string='\"other\"'><FontStyle family='\"Own\"'/></Text></Shape>", true);
  auto &session = *world.session;
  REQUIRE(session.scene().expandedInlines.size() == 1);
  REQUIRE(world.fonts->libraries.size() == 1);
  // Only the Text was placed. Its sibling FontLibrary belongs to the source file.
  REQUIRE_FALSE(session.context().sceneNodes().contains(world.fonts->libraries.front().node));
  REQUIRE(session.removeNode(nullptr, "", 0));
  session.tick(world.time += 1);
  const auto delta = session.delta();
  REQUIRE(delta.replacement.has_value());
  world.apply(delta);
  CHECK(session.extractor().fontLibraries().empty());
  CHECK(world.loadFonts());
  world.check();
}

TEST_CASE("equal Text meshes share within one font scope and stay separate across files") {
  World world(1, "<FontLibrary family='Own' url='\"library\"'/>"
                 "<Shape><Text string='\"plaque\"'><FontStyle family='\"Own\"'/></Text></Shape>"
                 "<Shape><Text string='\"plaque\"'><FontStyle family='\"Own\"'/></Text></Shape>"
                 "<Inline url='\"text.x3d\"'/>", true);
  std::vector<const MeshData *> meshes;
  for (const auto id : world.session->extractor().placementOrder()) {
    const auto &item = world.session->extractor().item(id);
    if (item.geometry.node->nodeTypeName() == "Text") meshes.push_back(item.mesh.get());
  }
  REQUIRE(meshes.size() == 3);
  CHECK(meshes[0] == meshes[1]);
  CHECK(meshes[1] != meshes[2]);
}

TEST_CASE("a delayed glyph takes its place after a wide group edit with shared shapes") {
  std::string children = "<Shape DEF='Tile'><Box/></Shape>";
  for (int i = 1; i < 256; ++i)
    children += "<Transform translation='" + std::to_string(i) + " 0 0'><Shape USE='Tile'/></Transform>";
  World world(1, "<Group DEF='H'>" + children + "</Group>", true);
  auto &session = *world.session;
  const auto group = session.scene().resolve("H");
  const auto label = session.createNodes("<Shape><Text string='\"x\"'/></Shape>").at(0);
  auto list = world.children(group);
  const auto step = [&] {
    world.send(group, "children", list);
    session.tick(world.time += 1);
    world.apply(session.delta());
  };

  world.fonts->loading = true;
  const auto before = world.live.size();
  list.insert(list.begin() + 10, label);
  step();
  REQUIRE(world.live.size() == before);
  // Reorder and remove placements while the label has no mesh.
  list.erase(list.begin() + 10);
  std::swap(list[1], list[200]);
  list.pop_back();
  list.insert(list.begin() + 120, label);
  step();
  REQUIRE(world.live.size() == before - 1);
  world.fonts->loading = false;
  session.tick(world.time += 1);
  world.apply(session.delta());
  REQUIRE(world.live.size() == before);
  const auto order = session.extractor().placementOrder();
  REQUIRE(order.size() == world.live.size());
  for (std::size_t i = 0; i < list.size(); ++i) {
    const auto &path = world.live.at(order[i]).path;
    CHECK(std::ranges::find(path, list[i].get()) != path.end());
  }
  world.check();
}

TEST_CASE("random edits of Text and FontLibraries give the feed of a fresh build") {
  const std::string inlines = "<Inline DEF='I0' url='\"text.x3d\"'/><Transform DEF='H' translation='0 9 0'>"
                              "<Inline DEF='I1' url='\"font.x3d\"' load='false'/></Transform>";
  int scopedTexts = 0;
  for (unsigned seed = 1; seed <= 40; ++seed) {
    CAPTURE(seed);
    World world(seed, seed % 2 ? inlines : "", true);
    world.hostEdits = seed % 4 < 2;
    for (int step = 1; step <= 20; ++step) {
      CAPTURE(step);
      world.fonts->loading = world.below(3) == 0;
      for (std::size_t i = 0, n = 1 + world.below(2); i < n; ++i) world.edit();
      if (world.below(4) == 0) world.loose.clear();
      world.session->tick(world.time += 1);
      world.apply(world.session->delta());
      while (world.loadFonts()) {}
      world.check();
    }
    scopedTexts += world.scopedTexts;
  }
  MESSAGE(scopedTexts << " Texts placed in scoped deltas");
  CHECK(scopedTexts > 50);
}

TEST_CASE("lights that come and go keep every other placement live") {
  World world(1, "<PointLight/><Switch DEF='Choice' whichChoice='-1'><Group><PointLight/><Shape><Sphere/></Shape></Group></Switch>"
                 "<Inline DEF='I0' url='\"lit.x3d\"' load='false'/>");
  auto &session = *world.session;
  const auto step = [&](std::size_t added, std::size_t removed, std::size_t lights) {
    session.tick(world.time += 1);
    const auto delta = session.delta();
    world.apply(delta);
    world.check();
    CHECK_FALSE(delta.replacement);
    CHECK(delta.added.size() == added);
    CHECK(delta.removed.size() == removed);
    CHECK(delta.lightsChanged);
    CHECK(world.lights.size() == lights);
  };
  // The first group, so its lights take the front of the list's tail.
  const auto &group = world.groups[0];
  const auto light = session.createNodes("<SpotLight/>")[0];
  world.send(group, "addChildren", MFNode{light});
  step(0, 0, 2);
  world.send(group, "removeChildren", MFNode{light});
  step(0, 0, 1);
  world.send(group, "addChildren", MFNode{light}); // the same node returns
  step(0, 0, 2);
  const auto lamp = session.createNodes("<Transform><DirectionalLight global='true'/><Shape><Box/></Shape></Transform>")[0];
  world.send(group, "addChildren", MFNode{lamp});
  step(1, 0, 3);
  world.send(lamp, "translation", SFVec3f{0, 3, 0});
  world.send(world.groups[1], "addChildren", session.createNodes("<PointLight/>"));
  session.tick(world.time += 1);
  auto delta = session.delta();
  world.apply(delta);
  world.check();
  CHECK_FALSE(delta.replacement);
  CHECK(world.lights.size() == 4);
  world.send(group, "removeChildren", MFNode{lamp, light});
  step(0, 1, 2);

  const auto choice = session.scene().resolve("Choice");
  world.send(choice, "whichChoice", SFInt32{0});
  step(1, 0, 3);
  world.send(choice, "whichChoice", SFInt32{-1});
  step(0, 1, 2);

  const auto site = session.scene().resolve("I0");
  world.send(site, "load", true);
  step(1, 0, 4);
  world.send(site, "load", false);
  step(0, 1, 2);
  world.send(site, "url", MFString{"twice.x3d"});
  world.send(site, "load", true);
  step(0, 0, 4);
}

TEST_CASE("the last light can leave and a first one can arrive") {
  World world(1, "");
  auto &session = *world.session;
  const auto lights = session.createNodes("<PointLight/><Group><PointLight/></Group>");
  for (int round = 0; round < 2; ++round)
    for (const char *field : {"addChildren", "removeChildren"})
      for (const auto &light : lights) {
        world.send(world.groups[0], field, MFNode{light});
        session.tick(world.time += 1);
        const auto delta = session.delta();
        world.apply(delta);
        world.check();
        CHECK_FALSE(delta.replacement);
        CHECK(delta.lightsChanged);
        CHECK(delta.added.empty());
        CHECK(delta.removed.empty());
      }
  CHECK(world.lights.empty());
}

TEST_CASE("an LOD outlives a Transform destroyed in the tick that removes it") {
  World world(1, "<Group DEF='Holder'><Transform DEF='Gone' translation='100 0 0'><LOD DEF='L' range='5'><Shape><Box/></Shape>"
                 "<Shape><Sphere/></Shape></LOD></Transform></Group><Transform translation='0 0 9'><LOD USE='L'/></Transform>");
  auto &session = *world.session;
  auto gone = session.scene().resolve("Gone");
  const std::weak_ptr<X3DNode> watch = gone;
  session.scene().defs.erase("Gone");
  world.send(session.scene().resolve("Holder"), "removeChildren", MFNode{gone});
  gone.reset();
  session.tick(world.time += 1);
  CHECK(watch.expired());
  world.apply(session.delta());
  world.check();
}

TEST_CASE("a late arrival that reuses an earlier one keeps its bounds") {
  World world(1, "");
  const auto add = [&](const Node &parent, const Node &child) {
    world.send(parent, "addChildren", MFNode{child});
    world.session->tick(world.time += 1);
    world.apply(world.session->delta());
    world.check();
  };
  const auto made = world.session->createNodes("<Transform/><Group><Shape><Box/></Shape></Group><Transform/>");
  const auto &outer = made[0], &shared = made[1], &user = made[2];
  add(world.groups[0], outer); // outer, then what it holds, are all late arrivals
  add(outer, shared);
  world.send(user, "addChildren", MFNode{shared});
  add(outer, user);
  CHECK_FALSE(world.session->context().localBounds(user.get()).empty);
}

TEST_SUITE_END();

} // namespace structural_edit
