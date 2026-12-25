// libFuzzer harness for edits of a running scene. The input picks a random
// scene (live_edit_scenes.hpp) or a suite scene and a list of edits: field
// values, PROTO interface fields, nodes inserted, shared, removed and reordered,
// the viewer and the surface. After the edits
//
//   - a host that follows deltas alone holds what the extractor holds,
//   - a second extractor over the same scene gives the same placements,
//   - every few steps, a new session of the edited document gives the same
//     placements, bounds, picks and collisions.
//
// A difference aborts, after a line that names it. X3D_FUZZ_TRACE=1 prints the
// scene and each edit while an input is replayed.

#include "FuzzChoices.hpp"
#include "live_edit_compare.hpp"
#include "live_edit_scenes.hpp"

#include "FieldValueIO.hpp"
#include "X3DParse.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <random>
#include <set>

namespace {

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::test::live_edit;
using x3d::core::AccessType;
using x3d::core::X3DFieldType;
using x3d::test::Choices;
namespace core = x3d::core;
namespace codec = x3d::codec;

const bool kTrace = std::getenv("X3D_FUZZ_TRACE") != nullptr;

void trace(const std::string &line) {
  if (kTrace) std::fprintf(stderr, "%s\n", line.c_str());
}

void expectNone(const std::string &difference, const std::string &where) {
  if (difference.empty()) return;
  std::fprintf(stderr, "live edit: %s: %s\n", where.c_str(), difference.c_str());
  std::abort();
}

// ---- Values.

template <class T> T changedNumber(Choices &in, T value) {
  switch (in.below(7)) {
  case 0: return value + T(0.25);
  case 1: return value + 1;
  case 2: return value - 1;
  case 3: return value * 2;
  case 4: return 1;
  case 5: return 0;
  default: return value * T(0.5);
  }
}
void change(Choices &in, float &v) { v = changedNumber(in, v); }
void change(Choices &in, double &v) { v = changedNumber(in, v); }
void change(Choices &in, int &v) { v = int(in.below(7)) - 1; }
void change(Choices &in, core::SFVec2f &v) { change(in, in.below(2) ? v.x : v.y); }
template <class V> void changeAxis(Choices &in, V &v) {
  const auto axis = in.below(3);
  change(in, axis == 0 ? v.x : axis == 1 ? v.y : v.z);
}
void change(Choices &in, core::SFVec3f &v) { changeAxis(in, v); }
void change(Choices &in, core::SFVec3d &v) { changeAxis(in, v); }
void change(Choices &in, core::SFVec4f &v) {
  if (in.below(4) == 3) change(in, v.w);
  else changeAxis(in, v);
}
template <class C> void changeChannel(Choices &in, C &v) {
  const auto channel = in.below(3);
  (channel == 0 ? v.r : channel == 1 ? v.g : v.b) = float(in.below(5)) / 4;
}
void change(Choices &in, core::SFColor &v) { changeChannel(in, v); }
void change(Choices &in, core::SFColorRGBA &v) {
  if (in.below(4) == 3) v.a = float(in.below(5)) / 4;
  else changeChannel(in, v);
}
void change(Choices &in, core::SFRotation &v) { v = {0, float(in.below(2)), 1, float(in.below(7)) * 0.5f}; }
void change(Choices &in, std::string &v) {
  static const char *const kStrings[] = {"ab", "x", "", "hello", "SERIF"};
  v = in.from(kStrings);
}

template <class T> void change(Choices &in, std::vector<T> &list) {
  const auto kind = in.below(8);
  if (list.empty() || kind == 1) return list.push_back(T{});
  const std::size_t at = in.below(unsigned(std::min<std::size_t>(list.size(), 65536)));
  if (kind == 2) {
    list.erase(list.begin() + std::ptrdiff_t(at));
  } else if (kind == 3) {
    list.push_back(T(list[at]));
  } else {
    change(in, list[at]);
  }
}

// Changes a value of one of `Ts` or a list of them.
template <class... Ts> bool changeOneOf(Choices &in, std::any &value) {
  const auto held = [&](auto *typed) { return typed ? (change(in, *typed), true) : false; };
  return ((held(std::any_cast<Ts>(&value)) || held(std::any_cast<std::vector<Ts>>(&value))) || ...);
}
bool change(Choices &in, std::any &value) {
  if (auto *flag = std::any_cast<bool>(&value)) return *flag = !*flag, true;
  return changeOneOf<float, double, int, core::SFVec2f, core::SFVec3f, core::SFVec3d, core::SFVec4f, core::SFColor,
                     core::SFColorRGBA, core::SFRotation, std::string>(in, value);
}

// ---- What the harness leaves alone, because two sessions rightly differ there.

// Files, clocks, names, and `update`, whose NEXT_FRAME_ONLY is spent by a frame.
bool leavesField(const std::string &name) {
  static const std::set<std::string> kNames = {
      "url", "DEF", "name", "class", "id", "style", "metadata", "description", "parameter", "load", "autoRefresh",
      "autoRefreshTimeLimit", "geoSystem", "USE", "update"};
  return kNames.contains(name) || name.find("Time") != name.npos || name.find("Url") != name.npos;
}
// Nodes with state of their own: bound nodes, sensors, simulations.
bool leavesNode(const std::string &type) {
  for (const char *part : {"iewpoint", "NavigationInfo", "Sensor", "Emitter", "ParticleSystem"})
    if (type.find(part) != type.npos) return true;
  return false;
}
// Common nodes with little to change; picked again a few times.
bool isDull(const std::string &type) {
  return type == "Viewpoint" || type == "NavigationInfo" || type == "Group" || type == "Shape" ||
         type == "Appearance" || type.starts_with("Metadata");
}

// ---- Documents.

X3DDocument parse(const std::string &source, bool isFile) {
  auto document = isFile ? codec::parseFile(source)
                         : codec::parseDocument(source, codec::Encoding::XML, "", {}, inlineScene);
  auto &scene = document.scene;
  // Without ROUTEs, only the edits change the scene.
  scene.routes.clear();
  scene.resolvedProtoRoutes.clear();
  scene.resolvedInlineRoutes.clear();
  if (isFile) { // let any node come in, whatever the file declares
    const auto full = codec::parseDocument(x3d::test::live_edit::document(""), codec::Encoding::XML);
    scene.sourceProfile = full.scene.sourceProfile;
    scene.sourceVersion = full.scene.sourceVersion;
    scene.sourceComponents.clear();
  }
  return document;
}

struct Edit {
  enum Kind { Value, Children, Create } kind;
  long node; // Children: -1 for the scene's root nodes
  std::string field;
  std::any value;             // Value
  std::vector<long> children; // Children: the whole list
  std::string text;           // Create
};

// The edits applied to a document that no session runs.
void replay(const std::vector<Edit> &edits, X3DDocument &document, NodeTable &table) {
  auto &scene = document.scene;
  for (const auto &edit : edits) {
    if (edit.kind == Edit::Create) {
      auto made = codec::parseSceneText(edit.text, {},
                                        ModelCapabilities{scene.sourceProfile, scene.sourceVersion, scene.sourceComponents});
      auto &from = made.scene;
      scene.expandedSources.insert(from.expandedSources.begin(), from.expandedSources.end());
      scene.protoRedirects.insert(from.protoRedirects.begin(), from.protoRedirects.end());
      std::copy(from.protoPeerNodes.begin(), from.protoPeerNodes.end(), std::back_inserter(scene.protoPeerNodes));
      std::copy(from.protoPeerPlacements.begin(), from.protoPeerPlacements.end(),
                std::back_inserter(scene.protoPeerPlacements));
      scene.nodeBaseUrls.insert(from.nodeBaseUrls.begin(), from.nodeBaseUrls.end());
      for (const auto &root : from.rootNodes) table.add(root);
      continue;
    }
    if (edit.kind == Edit::Value) {
      auto &node = *table.nodes.at(edit.node);
      findField(node, edit.field)->set(node, edit.value);
      continue;
    }
    MFNode children;
    for (const long id : edit.children) children.push_back(table.nodes.at(id));
    if (edit.node < 0) {
      scene.rootNodes.assign(children.begin(), children.end());
      continue;
    }
    auto &node = *table.nodes.at(edit.node);
    const auto *field = findField(node, edit.field);
    if (field->type == X3DFieldType::SFNode)
      field->set(node, std::any(children.empty() ? SFNode{} : SFNode(children[0])));
    else field->set(node, std::any(children));
  }
}

// ---- One input.

class Run {
public:
  Run(Choices &in, std::string source, bool isFile)
      : in_(in), source_(std::move(source)), isFile_(isFile), noise_(in.below(65536)) {
    if (!isFile_) options_.inlineResolver = inlineScene;
    surface_.width = 640;
    surface_.height = 480;
    auto document = parse(source_, isFile_);
    for (const auto &root : document.scene.rootNodes) table_.add(root);
    session_ = RuntimeSession::create(std::move(document), options_);
    context().setSurface(surface_);
    session_->tick(now_);
    const auto first = session_->fullSnapshot();
    expectNone(host_.apply(extractor(), first), "the first snapshot");
  }

  void step(int number) {
    where_ = "step " + std::to_string(number);
    for (unsigned n = 1 + in_.below(3); n > 0; --n) {
      try {
        edit();
      } catch (const std::invalid_argument &refused) { // SceneEditError too
        trace(std::string("  refused: ") + refused.what());
      }
      if (in_.below(4) == 1) lookAround(3); // caches fill between edits of one tick
    }
    if (in_.below(4) == 1) moveViewer();
    if (in_.below(25) == 1) {
      surface_.width = 300 + int(in_.below(600));
      context().setSurface(surface_);
      trace("  surface " + std::to_string(surface_.width));
    }
    session_->tick(now_ += 0.1);
    if (in_.below(12) == 1) return; // a host that skips a delta
    const auto delta = session_->delta();
    expectNone(host_.apply(extractor(), delta), where_ + ": a host that follows deltas");
    if (in_.below(2)) lookAround(4);
    compareExtractor();
  }

  /// Compares with a new session of the edited document.
  void compareFresh() {
    // The last step may have skipped its delta.
    expectNone(host_.apply(extractor(), session_->delta()), where_ + ": a host that follows deltas");
    auto document = parse(source_, isFile_);
    NodeTable table;
    for (const auto &root : document.scene.rootNodes) table.add(root);
    replay(log_, document, table);
    const auto fresh = RuntimeSession::create(std::move(document), options_);
    fresh->context().setSurface(surface_);
    if (posed_) fresh->context().setViewerWorldPose(pose_);
    fresh->tick(now_);
    fresh->fullSnapshot();
    // Which Viewpoint is bound depends on the order in which they arrived.
    if (session_->navigationState().boundViewpoint != fresh->navigationState().boundViewpoint) return;

    const auto where = where_ + ": against a new session";
    if (context().sceneNodes().size() != fresh->context().sceneNodes().size())
      expectNone(std::to_string(context().sceneNodes().size()) + " scene nodes, not " +
                     std::to_string(fresh->context().sceneNodes().size()),
                 where);
    std::vector<long> layers;
    for (const long id : liveNodes()) {
      const auto *node = table_.nodes[id].get(), *other = table.nodes.at(id).get();
      if (!fresh->context().sceneNodes().contains(other)) expectNone(table_.name(id) + " should have left", where);
      const std::string type = node->nodeTypeName();
      if (type == "Layer" || type == "LayoutLayer") layers.push_back(id);
      if (type != "ParticleSystem" && !near(context().localBounds(node), fresh->context().localBounds(other), 1e-3f))
        expectNone("local bounds of " + table_.name(id), where);
    }
    expectNone(feedDifference(placements(extractor(), table_), placements(fresh->extractor(), table)), where);
    for (const auto &ray : rays(24)) {
      expectNone(pickDifference(context().pick(ray), table_, fresh->context().pick(ray), table, true), where + ": a pick");
      for (const long id : layers)
        expectNone(pickDifference(context().pick(ray, table_.nodes[id].get()), table_,
                                  fresh->context().pick(ray, table.nodes[id].get()), table, true),
                   where + ": a pick in " + table_.name(id));
      std::vector<X3DNode *> groups, freshGroups;
      expectNone(pickDifference(context().collide(ray, 40, &groups), table_,
                                fresh->context().collide(ray, 40, &freshGroups), table, false),
                 where + ": a collision");
      if (groups.size() != freshGroups.size()) expectNone("another number of Collision groups", where);
      (void)session_->pointingSensors(context().pick(ray));
    }
  }

private:
  struct Slot {
    long node; // -1: the scene's root nodes
    std::string field;
  };

  X3DExecutionContext &context() { return session_->context(); }
  SceneExtractor &extractor() { return session_->extractor(); }

  std::vector<long> liveNodes() {
    std::vector<long> out;
    for (std::size_t i = 0; i < table_.nodes.size(); ++i)
      if (table_.nodes[i] && context().sceneNodes().contains(table_.nodes[i].get())) out.push_back(long(i));
    return out;
  }

  void edit() {
    const auto live = liveNodes();
    if (live.empty()) return;
    const auto kind = in_.below(100);
    if (kind < 62) return editValue(live);
    if (kind < 67) return editInterface(live);
    const auto slot = pickSlot(live);
    if (kind < 77) insertNew(slot);
    else if (kind < 83) insertShared(slot, live);
    else if (kind < 93) remove(slot);
    else reorder(slot);
  }

  void logValue(long id, const FieldInfo &field) {
    log_.push_back({Edit::Value, id, field.x3dName, field.get(*table_.nodes[id]), {}, ""});
    if (!kTrace) return;
    const auto value = readFieldValue(*table_.nodes[id], field);
    trace("  " + table_.name(id) + "." + field.x3dName + " = " +
          (value ? codec::formatFieldValue(*value).substr(0, 200) : "?"));
  }

  void editValue(const std::vector<long> &live) {
    long id = in_.from(live);
    for (int again = 0; again < 3 && isDull(table_.nodes[id]->nodeTypeName()); ++again) id = in_.from(live);
    auto *node = table_.nodes[id].get();
    if (leavesNode(node->nodeTypeName())) return;
    std::vector<const FieldInfo *> fields;
    for (const auto &field : node->fields())
      if (!field.isNode() && field.access == AccessType::InputOutput && field.get && field.set &&
          !leavesField(field.x3dName))
        fields.push_back(&field);
    if (fields.empty()) return;
    const auto &field = *in_.from(fields);
    const auto write = [&](const FieldInfo &to, const std::any &value) {
      if (context().writeField(node, to.x3dName, value) == FieldWriteResult::Ok) logValue(id, to);
    };
    if (in_.below(3) == 1) { // values of another node, so that two nodes become equal
      std::vector<long> alike;
      for (const long other : live)
        if (other != id && table_.nodes[other]->nodeTypeName() == node->nodeTypeName()) alike.push_back(other);
      if (alike.empty()) return;
      const auto &from = *table_.nodes[in_.from(alike)];
      if (in_.below(2)) return write(field, field.get(from));
      for (const auto *each : fields) write(*each, each->get(from));
      return;
    }
    if (field.isEnum()) {
      if (field.type != X3DFieldType::SFEnum || field.enumTokens.empty()) return;
      const auto token = field.enumTokens[in_.below(unsigned(field.enumTokens.size()))];
      if (const auto parsed = codec::parseFieldValue(field.type, token); parsed.value) {
        if (context().writeField(node, field.x3dName, *parsed.value) == FieldWriteResult::Ok) logValue(id, field);
      }
      return;
    }
    std::any value = field.get(*node);
    if (change(in_, value) && !context().protoInterfaceField(node, field.x3dName)) write(field, value);
  }

  void editInterface(const std::vector<long> &live) {
    std::vector<long> instances;
    for (const long id : live)
      if (context().protoInterfaceField(table_.nodes[id].get(), "c")) instances.push_back(id);
    if (instances.empty()) return;
    const long id = in_.from(instances);
    const bool translation = in_.below(2);
    const char *name = translation ? "t" : "c";
    const std::any value = translation
                               ? std::any(SFVec3f{float(in_.below(5)) - 2, 0, float(in_.below(3))})
                               : std::any(core::SFColor{float(in_.below(3)) / 2, 0, 1});
    const auto interface = context().protoInterfaceField(table_.nodes[id].get(), name);
    if (!interface || context().writeField(table_.nodes[id].get(), name, value) != FieldWriteResult::Ok) return;
    trace("  interface field " + table_.name(id) + "." + name);
    for (const auto &target : interface->targets)
      if (const long to = table_.idOf(target.node); to >= 0) logValue(to, *findField(*target.node, target.field));
  }

  Slot pickSlot(const std::vector<long> &live) {
    std::vector<Slot> all{{-1, ""}}, children{{-1, ""}};
    for (const long id : live)
      for (const auto &field : table_.nodes[id]->fields()) {
        if (!field.isNode() || field.access != AccessType::InputOutput || !field.get || field.x3dName == "metadata" ||
            field.x3dName == "shaders" || context().protoInterfaceField(table_.nodes[id].get(), field.x3dName))
          continue;
        all.push_back({id, field.x3dName});
        if (field.x3dName == "children") children.push_back(all.back());
      }
    return in_.from(in_.below(2) ? all : children);
  }

  X3DNode *parentOf(const Slot &slot) { return slot.node < 0 ? nullptr : table_.nodes[slot.node].get(); }
  bool holdsOne(const Slot &slot) {
    const auto *parent = parentOf(slot);
    return parent && findField(*parent, slot.field)->type == X3DFieldType::SFNode;
  }
  std::string name(const Slot &slot) { return slot.node < 0 ? "the root nodes" : table_.name(slot.node) + "." + slot.field; }
  std::size_t position(const MFNode &children) { return in_.below(unsigned(children.size() + 1)); }

  void logChildren(const Slot &slot) {
    std::vector<long> ids;
    for (const auto &child : session_->childNodes(parentOf(slot), slot.field)) {
      table_.add(child);
      ids.push_back(table_.idOf(child.get()));
    }
    log_.push_back({Edit::Children, slot.node, slot.field, {}, std::move(ids), ""});
  }

  void insertNew(const Slot &slot) {
    const auto children = session_->childNodes(parentOf(slot), slot.field);
    std::string text;
    if (holdsOne(slot)) {
      if (!children.empty()) return;
      if (slot.field == "geometry") text = in_.from(kGeometries);
      else if (slot.field == "appearance") text = in_.from(kAppearances);
      else return;
    } else if (slot.field == "children" || slot.node < 0) {
      switch (in_.below(4)) {
      case 0: text = shape(in_); break;
      case 1: text = protoDeclarations(in_) + "<ProtoInstance name='P" + std::to_string(in_.below(3)) + "'/>"; break;
      default: text = subtree(in_, 2, false);
      }
    } else {
      return;
    }
    text = document(text);
    trace("  insert into " + name(slot) + ": " + text);
    const auto made = session_->createNodes(text);
    log_.push_back({Edit::Create, 0, "", {}, {}, text});
    for (const auto &node : made) table_.add(node);
    session_->insertNode(parentOf(slot), slot.field, position(children), made.at(0));
    logChildren(slot);
  }

  void insertShared(const Slot &slot, const std::vector<long> &live) {
    auto *parent = parentOf(slot);
    long id = long(in_.below(unsigned(std::min<std::size_t>(table_.nodes.size(), 65536))));
    if (holdsOne(slot)) { // a node that another field of this name holds
      std::vector<long> fitting;
      for (const long other : live)
        if (const auto *field = findField(*table_.nodes[other], slot.field); field && field->isNode() && field->get) {
          const std::any value = field->get(*table_.nodes[other]);
          if (const auto *held = std::any_cast<SFNode>(&value); held && *held && table_.idOf(held->get()) >= 0)
            fitting.push_back(table_.idOf(held->get()));
        }
      if (fitting.empty()) return;
      id = in_.from(fitting);
      if (context().writeField(parent, slot.field, std::any(SFNode(table_.nodes[id]))) != FieldWriteResult::Ok) return;
    } else {
      if (!table_.nodes[id]) return;
      session_->insertNode(parent, slot.field, position(session_->childNodes(parent, slot.field)), table_.nodes[id]);
    }
    trace("  share " + table_.name(id) + " in " + name(slot));
    logChildren(slot);
  }

  void remove(const Slot &slot) {
    auto children = session_->childNodes(parentOf(slot), slot.field);
    if (children.empty() || (slot.node < 0 && children.size() < 3)) return;
    const std::size_t at = in_.below(unsigned(children.size()));
    if (leavesNode(children[at]->nodeTypeName())) return;
    table_.add(children[at]);
    trace("  remove " + table_.name(table_.idOf(children[at].get())) + " from " + name(slot));
    children.clear();
    (void)session_->removeNode(parentOf(slot), slot.field, at);
    logChildren(slot);
    if (!in_.below(2)) return;
    // Let go of everything that has left, so that its addresses come back.
    trace("  forget what left");
    for (auto &node : table_.nodes)
      if (node && !context().sceneNodes().contains(node.get())) {
        table_.ids.erase(node.get());
        node.reset();
      }
  }

  void reorder(const Slot &slot) {
    auto children = session_->childNodes(parentOf(slot), slot.field);
    if (slot.node < 0 || holdsOne(slot) || children.size() < 2) return;
    MFNode list = children;
    switch (in_.below(4)) {
    case 0: std::reverse(list.begin(), list.end()); break;
    case 1: std::swap(list[0], list[in_.below(unsigned(list.size()))]); break;
    case 2: list.erase(list.begin() + in_.below(unsigned(list.size()))); break;
    default: list.push_back(NodeRef(list[0])); // one node twice
    }
    if (context().writeField(parentOf(slot), slot.field, std::any(list)) != FieldWriteResult::Ok) return;
    trace("  reorder " + name(slot));
    logChildren(slot);
  }

  void moveViewer() {
    const float angle = float(in_.below(8)) * 0.785f, away = 2 + float(in_.below(14));
    pose_ = Mat4::identity();
    pose_.m[0] = pose_.m[10] = std::cos(angle);
    pose_.m[8] = std::sin(angle);
    pose_.m[2] = -pose_.m[8];
    pose_.m[12] = away * std::sin(angle);
    pose_.m[13] = float(in_.below(5)) - 2;
    pose_.m[14] = away * std::cos(angle);
    if (context().setViewerWorldPose(pose_)) posed_ = true;
    trace("  move the viewer");
  }

  // Rays from around the scene, mostly at a point on some placement.
  std::vector<Ray> rays(int count) {
    std::uniform_real_distribution<float> unit(-1, 1);
    const auto anywhere = [&](float size) { return SFVec3f{unit(noise_) * size, unit(noise_) * size, unit(noise_) * size}; };
    const auto &order = extractor().placementOrder();
    std::vector<Ray> out;
    for (int i = 0; i < count; ++i) {
      SFVec3f target = anywhere(4);
      if (!order.empty() && noise_() % 5) {
        const auto &item = extractor().item(order[noise_() % order.size()]);
        if (const auto &points = item.mesh->positions; !points.empty()) {
          const auto &a = points[noise_() % points.size()], &b = points[noise_() % points.size()];
          const float w = (unit(noise_) + 1) / 2;
          target = item.worldTransform.transformPoint(
              {a.x * w + b.x * (1 - w), a.y * w + b.y * (1 - w), a.z * w + b.z * (1 - w)});
          if (item.mesh->topology != Topology::Triangles) { // beside a line, within its width or not
            target.x += unit(noise_) * 0.12f;
            target.y += unit(noise_) * 0.12f;
          }
        }
      }
      SFVec3f from = anywhere(8);
      if (noise_() % 3 == 0) from = {0, 0, 10};
      const SFVec3f way{target.x - from.x, target.y - from.y, target.z - from.z};
      const float length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
      if (length > 1e-3f && std::isfinite(length))
        out.push_back(Ray{from, {way.x / length, way.y / length, way.z / length}});
    }
    return out;
  }

  void lookAround(int count) {
    for (const auto &ray : rays(count)) {
      (void)context().pick(ray);
      (void)context().collide(ray, 30);
    }
  }

  void compareExtractor() {
    const auto where = where_ + ": against a new extractor";
    SceneExtractor fresh(context(), session_->document().scene);
    fresh.fullSnapshot();
    expectNone(feedDifference(placements(extractor(), table_), placements(fresh, table_)), where);
    std::vector<ViewVolume> views;
    for (int i = 0; i < 3; ++i) {
      Mat4 view = Mat4::identity(), projection;
      view.m[12] = float(int(noise_() % 9) - 4);
      view.m[13] = -1;
      view.m[14] = float(-6 - i * 3);
      projection.m[0] = projection.m[5] = 2;
      projection.m[10] = -1.02f;
      projection.m[11] = -1;
      projection.m[14] = -0.2f;
      projection.m[15] = 0;
      ViewVolume volume;
      volume.worldToClip = projection * view;
      volume.pixels.width = 640;
      volume.pixels.height = 480;
      views.push_back(volume);
    }
    std::vector<std::uint16_t> seen(extractor().itemCount()), freshSeen(fresh.itemCount());
    extractor().visiblePlacements(views, seen);
    fresh.visiblePlacements(views, freshSeen);
    const auto &order = extractor().placementOrder(), &freshOrder = fresh.placementOrder();
    for (std::size_t i = 0; i < order.size(); ++i)
      if (seen[order[i]] != freshSeen[freshOrder[i]])
        expectNone("visibility of " + table_.path(extractor().item(order[i]).path), where);
    if (!near(extractor().sceneWorldBounds(), fresh.sceneWorldBounds(), 1e-3f)) expectNone("scene bounds", where);
    if (!(extractor().headlight() == fresh.headlight())) expectNone("headlight", where);
  }

  Choices &in_;
  std::string source_;
  bool isFile_;
  std::mt19937 noise_; // rays and views, which need more numbers than an input holds
  SessionOptions options_;
  std::unique_ptr<RuntimeSession> session_;
  NodeTable table_;
  HostCopy host_;
  std::vector<Edit> log_;
  layout::Surface surface_;
  Mat4 pose_ = Mat4::identity();
  bool posed_ = false;
  double now_ = 1;
  std::string where_;
};

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  static const auto files = x3d::test::sceneFiles(X3D_SCENE_DIR);
  Choices in(data, size);
  const bool isFile = in.below(4) == 1;
  std::string source = isFile ? in.from(files) : scene(in);
  trace(source);
  try {
    (void)parse(source, isFile);
  } catch (const std::exception &) {
    return 0; // some suite scenes are files that a reader must refuse
  }
  Run run(in, std::move(source), isFile);
  constexpr int kSteps = 16;
  for (int step = 0; step < kSteps && !in.done(); ++step) {
    run.step(step);
    if (step % 4 == 3) run.compareFresh();
  }
  run.compareFresh();
  return 0;
}
