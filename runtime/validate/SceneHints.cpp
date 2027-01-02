// sceneHints: valid content that has no effect, or not the one it looks like
// it has. Each check reports only what the running scene can prove, and gives
// way to anything that could supply the missing part later: a ROUTE into the
// field, a Script that holds the node, or an Inline.
#include "ValidateInternal.hpp"

#include "Interpolation.hpp"
#include "LayoutFrames.hpp"
#include "NavigationMode.hpp"
#include "RuntimeSession.hpp"
#include "ScriptEngine.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/Anchor.hpp"
#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/Collision.hpp"
#include "x3d/nodes/ForcePhysicsModel.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Viewpoint.hpp"
#include "x3d/nodes/WindPhysicsModel.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include "x3d/nodes/X3DEnvironmentalSensorNode.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include "x3d/nodes/X3DInfoNode.hpp"
#include "x3d/nodes/X3DInterpolatorNode.hpp"
#include "x3d/nodes/X3DLayerNode.hpp"
#include "x3d/nodes/X3DLightNode.hpp"
#include "x3d/nodes/X3DMetadataObject.hpp"
#include "x3d/nodes/X3DParticleEmitterNode.hpp"
#include "x3d/nodes/X3DPointingDeviceSensorNode.hpp"
#include "x3d/nodes/X3DSensorNode.hpp"
#include "x3d/nodes/X3DSequencerNode.hpp"
#include "x3d/nodes/X3DShapeNode.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {
namespace validation_detail {
namespace {

using extract::RenderItem;

std::string number(double value) {
  char text[32];
  std::snprintf(text, sizeof text, "%.4g", value);
  return text;
}

std::string triple(const SFVec3f &v) {
  // Rounding in a matrix leaves 1e-6 for 0.
  const auto part = [](float value) { return number(std::abs(value) < 1e-5f ? 0.0 : value); };
  return part(v.x) + " " + part(v.y) + " " + part(v.z);
}

SFVec3f minus(const SFVec3f &a, const SFVec3f &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double dot(const SFVec3f &a, const SFVec3f &b) {
  return double(a.x) * b.x + double(a.y) * b.y + double(a.z) * b.z;
}

// Collects hints by kind, so that a mistake repeated across a scene is listed
// a few times and then counted.
class Hints {
public:
  explicit Hints(const Scene &scene) : around_(scene) {}

  void add(std::string_view kind, std::string message, const X3DNode *node) {
    Diagnostics one;
    validation_detail::add(one, Category::Hint, Severity::Hint, std::move(message));
    if (node) locate(one, 0, *node, &around_);
    // Instances of a PROTO repeat the node of its declaration.
    if (!seen_.insert(one.front().message).second) return;
    auto &group = groups_[std::string(kind)];
    if (group.shown.size() < kShown) group.shown.push_back(std::move(one.front()));
    else ++group.more;
  }

  bool has(std::string_view kind) const { return groups_.contains(std::string(kind)); }

  Diagnostics take() {
    Diagnostics out;
    for (auto &[kind, group] : groups_) {
      out.insert(out.end(), std::make_move_iterator(group.shown.begin()),
                 std::make_move_iterator(group.shown.end()));
      if (group.more)
        validation_detail::add(out, Category::Hint, Severity::Hint,
                               std::to_string(group.more) + " more: " + kind);
    }
    return out;
  }

private:
  static constexpr std::size_t kShown = 5;
  struct Group {
    Diagnostics shown;
    std::size_t more = 0;
  };
  Surroundings around_;
  std::map<std::string, Group> groups_;
  std::set<std::string> seen_;
};

bool isWordChar(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '$';
}

// The names of the functions `source` defines: `function go`, `go = ...` and
// `["go"] = ...`. It reads no further than that, so a name in a comment counts.
std::vector<std::string> definedFunctions(std::string_view source, bool declaredOnly) {
  std::vector<std::string> names;
  std::string previous;
  for (std::size_t i = 0; i < source.size();) {
    if (previous == "function" && source.substr(i, 2) == "/*") {
      i = std::min(source.find("*/", i), source.size() - 2) + 2;
      continue;
    }
    if (!isWordChar(source[i])) {
      ++i;
      continue;
    }
    std::size_t end = i;
    while (end < source.size() && isWordChar(source[end])) ++end;
    std::string word(source.substr(i, end - i));
    std::size_t next = end;
    const auto skip = [&](std::string_view set) {
      while (next < source.size() && set.find(source[next]) != std::string_view::npos) ++next;
    };
    skip(" \t\r\n");
    if (next + 1 < source.size() && (source[next] == '"' || source[next] == '\'') && source[next + 1] == ']')
      next += 2;
    skip(" \t\r\n");
    const bool assigned = next < source.size() && source[next] == '=' &&
                          (next + 1 == source.size() || (source[next + 1] != '=' && source[next + 1] != '>'));
    if (previous == "function" || (!declaredOnly && assigned)) names.push_back(word);
    previous = std::move(word);
    i = end;
  }
  return names;
}

class SceneHints {
public:
  explicit SceneHints(const RuntimeSession &session)
      : session_(session), doc_(session.document()), scene_(doc_.scene), hints_(scene_) {}

  Diagnostics run() {
    collect();
    for (const auto &node : nodes_) {
      rotations(*node);
      transform(*node);
      script(*node);
      particles(*node);
      shape(*node);
      if (!opaque_ && !outside_.contains(node.get())) dataflow(*node);
    }
    pointing();
    picture();
    return hints_.take();
  }

private:
  using Node = std::shared_ptr<X3DNode>;

  // --- what the scene holds -----------------------------------------------------

  // The document's own nodes, each once: the content of an Inline belongs to
  // its own file.
  void collect() {
    std::vector<Node> pending(scene_.rootNodes.rbegin(), scene_.rootNodes.rend());
    pending.insert(pending.begin(), scene_.protoPeerNodes.begin(), scene_.protoPeerNodes.end());
    while (!pending.empty()) {
      Node node = std::move(pending.back());
      pending.pop_back();
      if (!node) continue;
      if (inlined(*node)) {
        hasInline_ = true;
        continue;
      }
      if (!own_.insert(node.get()).second) continue;
      nodes_.push_back(node);
      hasLight_ |= dynamic_cast<const nodes::X3DLightNode *>(node.get()) != nullptr;
      const auto first = pending.size();
      forEachChild(*node, [&](const Node &child) { pending.push_back(child); });
      std::reverse(pending.begin() + static_cast<std::ptrdiff_t>(first), pending.end());
    }

    const auto leaves = [&](const X3DNode *from) { sources_.insert(from); };
    const auto enters = [&](const X3DNode *to, const std::string &field) {
      inputs_[to].insert(field);
      grows_ |= field.ends_with("children") || field == "addChildren" || field.ends_with("geometry");
    };
    const auto &context = session_.context();
    context.graph().forEachRoute([&](const FieldAddress &from, const FieldAddress &to) {
      // A removed node keeps its ROUTEs for when it is put back.
      if (!context.sceneNodes().contains(from.node) || !context.sceneNodes().contains(to.node)) return;
      leaves(from.node);
      enters(to.node, to.field);
    });
    // The graph has no ROUTE with an end in a file that did not load, or not yet.
    std::unordered_set<std::string> imported;
    for (const auto &entry : scene_.imports) imported.insert(entry.as.empty() ? entry.importedDEF : entry.as);
    const auto awaited = [&](const std::string &def, const Node &node) {
      return !doc_.protoWarnings.empty() || (!node && imported.contains(def));
    };
    for (const Route &route : scene_.routes) {
      if (route.binding != Route::Binding::DefNames) continue;
      const Node from = scene_.resolve(route.fromNode), to = scene_.resolve(route.toNode);
      if (from && awaited(route.toNode, to)) leaves(from.get());
      if (to && awaited(route.fromNode, from)) enters(to.get(), route.toField);
    }

    // Nodes that something other than a ROUTE in this file can drive: PROTO
    // bodies, whose events go through the interface, exported nodes, and nodes
    // a Script holds.
    std::vector<const X3DNode *> outside;
    for (const auto &[node, instance] : scene_.expandedSources) outside.push_back(node);
    for (const auto &peer : scene_.protoPeerNodes) outside.push_back(peer.get());
    for (const auto &entry : scene_.exports) outside.push_back(scene_.resolve(entry.localDEF).get());
    for (const auto &node : nodes_) {
      const auto *script = dynamic_cast<const nodes::Script *>(node.get());
      if (!script) continue;
      opaque_ |= reachesScene(*script);
      if (scene_.authorFields)
        for (const auto &field : scene_.authorFields->authorFields(*script))
          visitNodeField(*script, field, [&](const Node &held) { outside.push_back(held.get()); });
    }
    while (!outside.empty()) {
      const X3DNode *node = outside.back();
      outside.pop_back();
      if (!node || !outside_.insert(node).second) continue;
      forEachChild(*node, [&](const Node &child) { outside.push_back(child.get()); });
    }

    // What sits below a node that moves is carried along.
    std::vector<const X3DNode *> below;
    const auto carry = [&](const X3DNode &node) {
      forEachChild(node, [&](const Node &child) { below.push_back(child.get()); });
    };
    for (const auto &node : nodes_)
      if (inputs_.contains(node.get()) || dynamic_cast<const nodes::Billboard *>(node.get())) carry(*node);
    while (!below.empty()) {
      const X3DNode *node = below.back();
      below.pop_back();
      if (carried_.insert(node).second) carry(*node);
    }
  }

  // The lists a pointing sensor shares with the shapes it reacts to.
  template <typename F> void forEachChildList(F &&f) const {
    f(scene_.rootNodes);
    for (const auto &node : nodes_)
      if (const auto *group = dynamic_cast<const nodes::X3DGroupingNode *>(node.get())) f(group->getChildren());
      else if (const auto *layer = dynamic_cast<const nodes::X3DLayerNode *>(node.get())) {
        std::vector<Node> children;
        forEachChildNode(*layer, [&](const auto &field, const Node &child) {
          if (field.x3dName == "children") children.push_back(child);
        });
        f(children);
      }
  }

  bool inlined(const X3DNode &node) const {
    if (scene_.expandedInlines.contains(const_cast<X3DNode *>(&node))) return true;
    const std::string type = node.nodeTypeName();
    return type == "Inline" || type == "GeoLOD" || type == "InlineGeometry";
  }

  // A Script that can find or make nodes it was not given, or whose program
  // is not in this file.
  static bool reachesScene(const nodes::Script &script) {
    const auto source = program(script);
    if (!source) return true;
    // Browser.print() reaches nothing.
    for (std::size_t at = 0; (at = source->find("Browser", at)) != std::string::npos; ++at)
      if (std::string_view(*source).substr(at + 7, 6) != ".print") return true;
    return std::ranges::any_of(
        std::array<std::string_view, 6>{"currentScene", "getNode", "getNamedNode",
                                        "addRoute", "addDynamicRoute", "rootNodes"},
        [&](std::string_view name) { return source->find(name) != std::string::npos; });
  }

  // The ECMAScript text in the file, or nullopt when the program is elsewhere.
  static std::optional<std::string> program(const nodes::Script &script) {
    if (!script.getSourceCode().empty()) return script.getSourceCode();
    for (const auto &url : script.getUrl())
      return isInlineScriptUrl(url) ? std::optional(url) : std::nullopt;
    return std::string();
  }

  bool hasInput(const X3DNode &node, std::string_view field) const {
    const auto found = inputs_.find(&node);
    return found != inputs_.end() &&
           (found->second.contains(field) || found->second.contains("set_" + std::string(field)));
  }

  /// Whether a ROUTE or Script can change `field` of `node`.
  bool canChange(const X3DNode &node, std::string_view field) const {
    return opaque_ || outside_.contains(&node) || hasInput(node, field);
  }

  static std::string name(const X3DNode &node) {
    return node.nodeTypeName() + (node.getDEF().empty() ? "" : " '" + node.getDEF() + "'");
  }

  // --- values that read as something else ------------------------------------------

  void rotations(const X3DNode &node) {
    // An author who declares a unit for angles has thought about them.
    const bool declared =
        std::ranges::any_of(doc_.head.units, [](const Unit &unit) { return unit.category == "angle"; });
    constexpr double turn = 2 * std::numbers::pi;
    for (const auto &field : node.fields()) {
      if (declared || !field.isReadable() || !field.get) continue;
      double angle = 0;
      if (field.type == core::X3DFieldType::SFRotation) {
        angle = std::any_cast<core::SFRotation>(field.get(node)).angle;
      } else if (field.type == core::X3DFieldType::MFRotation) {
        // Key values may count up over several turns; no single step does.
        double step = 0, last = 0;
        for (const auto &value : std::any_cast<core::MFRotation>(field.get(node))) {
          step = std::max(step, std::abs(value.angle - last));
          last = value.angle;
          if (std::abs(value.angle) > std::abs(angle)) angle = value.angle;
        }
        if (step <= turn + 0.01) angle = 0;
      } else {
        continue;
      }
      if (std::abs(angle) <= turn + 0.01) continue;
      hints_.add("rotation angles beyond a full turn",
                 node.nodeTypeName() + "." + field.x3dName + " has the angle " + number(angle) +
                     ", which is radians and more than a full turn; " + number(angle) + " degrees is " +
                     number(angle * std::numbers::pi / 180),
                 &node);
      return;
    }
    if (const auto *turns = dynamic_cast<const nodes::OrientationInterpolator *>(&node)) shortWay(*turns);
  }

  // Interpolation goes the short way round between two keys (§19.4.5).
  void shortWay(const nodes::OrientationInterpolator &node) {
    const auto &values = node.getKeyValue();
    const auto &keys = node.getKey();
    const std::size_t count = std::min(values.size(), keys.size());
    for (std::size_t i = 1; i < count; ++i) {
      const auto &a = values[i - 1], &b = values[i];
      if (!(keys[i] > keys[i - 1])) continue; // a jump
      if (a.angle != 0 && b.angle != 0) {
        const SFVec3f u{a.x, a.y, a.z}, v{b.x, b.y, b.z};
        const double lengths = std::sqrt(dot(u, u) * dot(v, v));
        if (!(lengths > 0) || std::abs(dot(u, v)) < 0.9999 * lengths) continue;
        // Opposite axes, as in converted quaternions: the way the author meant cannot be told.
        if (dot(u, v) < 0) continue;
      }
      const double step = std::abs(b.angle - a.angle);
      if (step > 2 * std::numbers::pi + 0.01) return; // rotations() has it
      const std::string where = node.nodeTypeName() + ".keyValue turns by " + number(step) +
                                " between keys " + std::to_string(i - 1) + " and " + std::to_string(i);
      if (step > 2 * std::numbers::pi - 0.01)
        hints_.add("whole turns between two keys",
                   where + ", a whole turn, which shows as no motion; add keys in between, each less "
                           "than half a turn (3.1416) from the last", &node);
      else if (runsBackwards(a, b))
        hints_.add("turns that run backwards between two keys",
                   where + ", half a turn (3.14159) or more, so the short way round runs backwards; add a key "
                           "in between, each less than half a turn from the last",
                   &node);
      else continue;
      return;
    }
  }

  static bool runsBackwards(const core::SFRotation &from, const core::SFRotation &to) {
    const Quat a = quatFromRotation(from), b = quatFromRotation(to);
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0;
  }

  void transform(const X3DNode &node) {
    const auto *transform = dynamic_cast<const nodes::Transform *>(&node);
    if (!transform || canChange(node, "scale")) return;
    const auto &scale = transform->getScale();
    if (scale.x != 0 && scale.y != 0 && scale.z != 0) return;
    if (transform->getChildren().empty()) return;
    hints_.add("scales of 0", "Transform.scale is " + triple(scale) + "; a 0 on any axis hides the children", &node);
  }

  // --- Scripts -----------------------------------------------------------------------

  void script(const X3DNode &node) {
    const auto *script = dynamic_cast<const nodes::Script *>(&node);
    if (!script || !scene_.authorFields || hasInput(node, "url")) return;
    const auto source = program(*script);
    if (!source) return;
    const auto fields = scene_.authorFields->authorFields(*script);
    if (source->find_first_not_of(" \t\r\n") == std::string::npos) {
      if (outside_.contains(&node)) return; // an interface field may bring it
      hints_.add("Scripts without a program", name(node) + " has no program: no url and no source text", &node);
      return;
    }
    const auto names = definedFunctions(*source, false);
    const std::set<std::string_view> defined(names.begin(), names.end());
    // eventsProcessed() runs after any event, so an input can be a trigger.
    if (defined.contains("eventsProcessed")) return;
    // Functions that nothing calls: one of them may be meant for the input.
    std::set<std::string, std::less<>> called{"initialize", "prepareEvents", "eventsProcessed", "shutdown"};
    for (const auto &field : fields) called.insert(field.x3dName);
    std::string others;
    std::size_t count = 0;
    for (const auto &function : definedFunctions(*source, true)) {
      if (called.contains(function)) continue;
      if (++count <= kFunctions) others += (others.empty() ? "; the program has " : ", ") + function + "()";
    }
    if (count > kFunctions) others += " and " + std::to_string(count - kFunctions) + " more";
    for (const auto &field : fields)
      if (field.access == core::AccessType::InputOnly && !defined.contains(field.x3dName))
        hints_.add("Script inputs without a function",
                   "Script input '" + field.x3dName + "' has no function of the same name, so its events do nothing" +
                       others,
                   &node);
  }

  // --- particles ----------------------------------------------------------------------

  void particles(const X3DNode &node) {
    const auto *system = dynamic_cast<const nodes::ParticleSystem *>(&node);
    if (!system) return;
    const auto *emitter = dynamic_cast<const nodes::X3DParticleEmitterNode *>(system->getEmitter().get());
    if (!emitter || emitter->getMass() != 0 || canChange(*emitter, "mass")) return;
    for (const auto &model : system->getPhysics()) {
      const auto *force = dynamic_cast<const nodes::ForcePhysicsModel *>(model.get());
      const auto *wind = dynamic_cast<const nodes::WindPhysicsModel *>(model.get());
      if (!(force && force->getForce() != SFVec3f{0, 0, 0}) && !(wind && wind->getSpeed() != 0)) continue;
      hints_.add("forces on massless particles",
                 model->nodeTypeName() + " has no effect: the " + emitter->nodeTypeName() +
                     " has mass 0, its default, and a force moves only particles with a mass",
                 &node);
      return;
    }
  }

  // --- events ------------------------------------------------------------------------------

  void dataflow(const X3DNode &node) {
    const bool drives = sources_.contains(&node);
    const auto dead = [&](const std::string &why) { hints_.add("nodes that drive nothing or never run", name(node) + " " + why, &node); };
    if (const auto *clock = dynamic_cast<const nodes::TimeSensor *>(&node)) {
      if (!drives) dead("drives nothing: no ROUTE starts at it");
      else if (!clock->getEnabled() && !hasInput(node, "enabled"))
        dead("never runs: enabled is FALSE and nothing sets it");
      else if (!clock->getLoop() && clock->getStartTime() <= 0 && !hasInput(node, "loop") && !hasInput(node, "startTime"))
        dead("does not keep running: loop is FALSE and nothing sets startTime, so its one cycle starts "
             "at time 0, long past in a viewer on the time of day");
    } else if (dynamic_cast<const nodes::X3DInterpolatorNode *>(&node)) {
      if (!hasInput(node, "fraction")) dead("never runs: no ROUTE to its set_fraction");
      else if (!drives) dead("drives nothing: no ROUTE starts at it");
    } else if (dynamic_cast<const nodes::X3DSequencerNode *>(&node)) {
      if (!hasInput(node, "fraction") && !hasInput(node, "next") && !hasInput(node, "previous"))
        dead("never runs: no ROUTE to its set_fraction, next or previous");
      else if (!drives) dead("drives nothing: no ROUTE starts at it");
    } else if (const auto *region = dynamic_cast<const nodes::X3DEnvironmentalSensorNode *>(&node)) {
      if (!drives) dead("drives nothing: no ROUTE starts at it");
      else if (region->getSize() == SFVec3f{0, 0, 0} && !hasInput(node, "size"))
        dead("is never active: its size is 0 0 0, the default");
    }
  }

  // Finds the nodes with something under them that a pointing device could hit.
  void findPointable() {
    std::unordered_map<const X3DNode *, std::vector<const X3DNode *>> holders;
    std::vector<const X3DNode *> pending;
    const auto see = [&](const X3DNode &node) {
      if (!neverPointable(node) && (inlined(node) || !dynamic_cast<const nodes::X3DGroupingNode *>(&node)) &&
          pointable_.insert(&node).second)
        pending.push_back(&node);
    };
    for (const auto &node : scene_.rootNodes)
      if (node) see(*node);
    for (const auto &node : nodes_) {
      const bool group = dynamic_cast<const nodes::X3DGroupingNode *>(node.get()) != nullptr;
      if (!group && !dynamic_cast<const nodes::X3DLayerNode *>(node.get())) continue;
      forEachChild(*node, [&](const Node &child) {
        see(*child);
        if (group) holders[child.get()].push_back(node.get());
      });
    }
    while (!pending.empty()) {
      const auto found = holders.find(pending.back());
      pending.pop_back();
      if (found == holders.end()) continue;
      for (const X3DNode *holder : found->second)
        if (pointable_.insert(holder).second) pending.push_back(holder);
    }
  }

  static bool neverPointable(const X3DNode &node) {
    const auto is = [&]<typename... T>() { return (dynamic_cast<const T *>(&node) || ...); };
    return is.template operator()<nodes::X3DSensorNode, nodes::X3DLightNode, nodes::X3DBindableNode, nodes::X3DInfoNode,
                                  nodes::X3DInterpolatorNode, nodes::X3DSequencerNode, nodes::Script,
                                  nodes::X3DMetadataObject>();
  }

  void pointing() {
    // An instance the reader could not expand may be the missing geometry.
    if (opaque_ || grows_ || !doc_.protoWarnings.empty()) return;
    if (std::ranges::none_of(nodes_, [](const Node &node) {
          return dynamic_cast<const nodes::X3DPointingDeviceSensorNode *>(node.get()) != nullptr;
        }))
      return;
    findPointable();
    forEachChildList([&](const std::vector<Node> &siblings) {
      const bool target = std::ranges::any_of(siblings, [&](const auto &node) { return pointable_.contains(node.get()); });
      for (const auto &child : siblings) {
        const auto *sensor = dynamic_cast<const nodes::X3DPointingDeviceSensorNode *>(child.get());
        if (!sensor) continue;
        // A lone sensor reacts to nothing, whatever it drives.
        if (!target)
          hints_.add("pointing sensors with nothing to point at",
                     name(*sensor) + " never reacts: a pointing sensor works on the shapes in the node that "
                     "holds it, and there are none", sensor);
        else if (!sources_.contains(sensor) && !outside_.contains(sensor) && sensor->getDescription().empty())
          hints_.add("nodes that drive nothing or never run", name(*sensor) + " drives nothing: no ROUTE starts at it",
                     sensor);
      }
    });
  }

  // --- what a viewer sees --------------------------------------------------------------------

  void shape(const X3DNode &node) {
    const auto *shape = dynamic_cast<const nodes::Shape *>(&node);
    if (shape && !shape->getGeometry() && !canChange(node, "geometry"))
      hints_.add("Shapes without geometry", name(node) + " has no geometry, so it draws nothing", &node);
  }

  static bool visual(const RenderItem &item) {
    return item.role == RenderItem::Role::Visual && !item.renderedTexture;
  }

  // Whether something can move a node on the way to `item`, or turns it to
  // the viewer.
  bool moves(std::span<const X3DNode *const> path) const {
    return std::ranges::any_of(path, [&](const X3DNode *node) {
      return inputs_.contains(node) || outside_.contains(node) || dynamic_cast<const nodes::Billboard *>(node);
    });
  }

  // Whether something can move `node` or one of the nodes above it.
  bool movable(const X3DNode &node) const {
    return inputs_.contains(&node) || outside_.contains(&node) || carried_.contains(&node);
  }

  // Whether something can bring a shape at the end of `path` from elsewhere
  // by moving or growing it.
  bool arrives(std::span<const X3DNode *const> path) const {
    return std::ranges::any_of(path, [&](const X3DNode *node) {
      return outside_.contains(node) || hasInput(*node, "translation") || hasInput(*node, "scale") ||
             hasInput(*node, "center");
    });
  }

  // The world box of everywhere the Transforms above a shape can turn it to.
  // Empty when that is unknown.
  Aabb reach(const RenderItem &item) {
    const auto turns = [&](const X3DNode *node) { return hasInput(*node, "rotation"); };
    Aabb box = bounds(item);
    if (box.empty || std::ranges::none_of(item.path, turns)) return box;
    box = local(item);
    for (auto at = item.path.rbegin(); at != item.path.rend(); ++at) {
      const X3DNode *node = *at;
      if (dynamic_cast<const nodes::Billboard *>(node) || layout::isLayoutFrame(node)) return {};
      if (!TransformSystem::isTransform(node)) continue;
      const auto *transform = dynamic_cast<const nodes::Transform *>(node);
      if (!turns(node)) {
        box = box.transformed(TransformSystem::localMatrix(node, session_.context().geoProjection()));
        continue;
      }
      if (!transform) return {};
      // A ball round the centre of rotation, through the farthest corner.
      const SFVec3f pivot = transform->getCenter(), scale = transform->getScale(), move = transform->getTranslation();
      const SFVec3f far{std::max(std::abs(box.min.x - pivot.x), std::abs(box.max.x - pivot.x)),
                        std::max(std::abs(box.min.y - pivot.y), std::abs(box.max.y - pivot.y)),
                        std::max(std::abs(box.min.z - pivot.z), std::abs(box.max.z - pivot.z))};
      const float radius = static_cast<float>(std::sqrt(dot(far, far))) *
                           std::max({std::abs(scale.x), std::abs(scale.y), std::abs(scale.z)});
      const SFVec3f middle{pivot.x + move.x, pivot.y + move.y, pivot.z + move.z};
      box = {};
      box.expand({middle.x - radius, middle.y - radius, middle.z - radius});
      box.expand({middle.x + radius, middle.y + radius, middle.z + radius});
    }
    return box;
  }

  void picture() {
    // A copy, so that the session's own delta() goes on from where it was.
    extract::SceneExtractor extractor(session_.extractor());
    extractor.fullSnapshot();
    std::vector<const RenderItem *> items;
    for (const auto id : extractor.placementOrder())
      if (const RenderItem &item = extractor.item(id); visual(item)) items.push_back(&item);
    // What a file that could not be read, or a Script, would draw is unknown.
    const bool complete = !opaque_ && !grows_ && !hasInline_ && doc_.protoWarnings.empty() &&
                          !extractor.budgetExceeded();
    const auto layers = extractor.layers();
    if (items.empty()) {
      const bool background = std::ranges::any_of(layers, [](const auto &layer) { return layer.background.node != nullptr; });
      const bool library = !scene_.protoDeclarations.empty() || !scene_.externProtoDeclarations.empty();
      const bool explained = hints_.has("scales of 0") || hints_.has("Shapes without geometry");
      if (complete && !background && !explained && !(library && scene_.rootNodes.empty()))
        nothingDrawn();
      return;
    }
    if (complete) {
      unseen(items, layers);
      unlit(items, layers);
      farPivots(items, layers);
    }
    forEachChildList([&](const std::vector<Node> &siblings) {
      const bool sensor = std::ranges::any_of(siblings, [](const Node &node) {
        return dynamic_cast<const nodes::X3DPointingDeviceSensorNode *>(node.get()) != nullptr;
      });
      if (!sensor) return;
      for (const Node &node : siblings) sensed_.insert(node.get());
    });
    for (const RenderItem *item : items) transparent(*item);
    if (complete) turnedAway(items, layers);
  }

  void nothingDrawn() {
    bool drawable = false;
    for (const auto &node : nodes_) {
      const auto *shape = dynamic_cast<const nodes::Shape *>(node.get());
      drawable |= shape && shape->getGeometry();
      // The viewer or an event brings another level, choice or size.
      if (node->nodeTypeName() == "LOD") return;
      for (const char *field : {"whichChoice", "visible", "scale"})
        if (hasInput(*node, field) || (outside_.contains(node.get()) && findField(*node, field))) return;
    }
    hints_.add("empty scenes", drawable ? "the scene draws nothing: every Shape is hidden, by an unselected Switch "
                                          "choice, visible FALSE or an empty geometry"
                                        : "the scene draws nothing: it has no Shape with geometry",
               nullptr);
  }

  void transparent(const RenderItem &item) {
    if (item.material.transparency < 1 || item.volume || item.mesh->colorsHaveAlpha ||
        item.material.alphaMode == extract::AlphaMode::Opaque)
      return;
    const X3DNode *leaf = item.path.back();
    if (!own_.contains(leaf)) return;
    // An invisible shape is a common target for a pointing sensor, or a wall.
    if (std::ranges::any_of(item.path, [&](const X3DNode *node) {
          return sensed_.contains(node) || dynamic_cast<const nodes::Anchor *>(node) ||
                 dynamic_cast<const nodes::Collision *>(node);
        }))
      return;
    const X3DNode *material = nullptr;
    forEachChildNode(*leaf, [&](const auto &field, const Node &appearance) {
      if (field.x3dName != "appearance") return;
      forEachChildNode(*appearance, [&](const auto &inner, const Node &child) {
        if (inner.x3dName == "material") material = child.get();
      });
    });
    if (!material || canChange(*material, "transparency")) return;
    hints_.add("fully transparent shapes",
               leaf->nodeTypeName() + " is invisible: its " + material->nodeTypeName() + " has transparency " +
                   number(item.material.transparency) + " (0 is opaque, 1 is invisible)",
               leaf);
  }

  // Every shape is outside the view the scene opens with.
  void unseen(std::span<const RenderItem *const> items, std::span<const extract::LayerDesc> layers) {
    std::size_t behind = 0;
    const bool layered = std::ranges::any_of(items, [&](const RenderItem *item) { return item->layer != items.front()->layer; });
    Aabb all;
    const extract::CameraDesc *camera = nullptr;
    double largest = 0; // share of the view's height
    for (const RenderItem *item : items) {
      const auto layer = std::ranges::find(layers, item->layer, &extract::LayerDesc::ordinal);
      if (layer == layers.end()) return;
      camera = &layer->camera;
      if (camera->ortho || camera->projection || arrives(item->path)) return;
      const Aabb box = reach(*item);
      if (box.empty) return;
      all.unionWith(bounds(*item));
      // A generous view: twice as wide and as high as its narrow side.
      const double wide = 2 * std::tan(std::min(double(camera->fieldOfView), 3.0) / 2);
      std::array<bool, 6> outside;
      outside.fill(true);
      for (int corner = 0; corner < 8; ++corner) {
        const SFVec3f p = camera->viewMatrix.transformPoint({corner & 1 ? box.max.x : box.min.x,
                                                             corner & 2 ? box.max.y : box.min.y,
                                                             corner & 4 ? box.max.z : box.min.z});
        const double depth = -double(p.z);
        outside[0] &= depth <= 0;
        outside[1] &= p.x > wide * depth;
        outside[2] &= -p.x > wide * depth;
        outside[3] &= p.y > wide * depth;
        outside[4] &= -p.y > wide * depth;
        outside[5] &= camera->farLimited && depth > camera->farPlane;
      }
      if (std::ranges::none_of(outside, std::identity{})) {
        const SFVec3f size = box.size();
        const SFVec3f centre = camera->viewMatrix.transformPoint(box.center());
        const double distance = std::sqrt(dot(centre, centre)), extent = std::sqrt(dot(size, size));
        // Points and lines have a width in pixels at any distance.
        const bool surface = item->mesh->topology == extract::Topology::Triangles;
        largest = std::max(largest, surface && distance > extent ? extent / (distance * wide) : 1.0);
      }
      behind += outside[0];
    }
    if (largest >= 0.004) return;
    const X3DNode *viewpoint = nullptr;
    for (const auto &node : nodes_)
      if (dynamic_cast<const nodes::X3DViewpointNode *>(node.get())) {
        viewpoint = node.get();
        break;
      }
    if (viewpoint && movable(*viewpoint)) return;
    const std::string what = largest > 0              ? "the scene opens with its shapes too small to see"
                             : behind == items.size() ? "the scene opens on an empty view, with every shape behind it"
                                                      : "the scene opens on an empty view";
    if (layered) {
      hints_.add("empty first views", what + ", in every layer", nullptr);
      return;
    }
    const Mat4 pose = camera->viewMatrix.inverse();
    const SFVec3f eye = pose.transformPoint({0, 0, 0});
    const SFVec3f ahead = minus(pose.transformPoint({0, 0, -1}), eye);
    const std::string where = std::string(viewpoint ? "the first Viewpoint" : "the default view") + " is at " +
                              triple(eye) + " looking along " + triple(ahead) + ", and the shapes fill " +
                              triple(all.min) + " to " + triple(all.max);
    hints_.add("empty first views",
               what + ": " + where, viewpoint);
  }

  // A Viewpoint that EXAMINE turns about a point far from everything.
  void farPivots(std::span<const RenderItem *const> items, std::span<const extract::LayerDesc> layers) {
    if (layers.size() != 1) return;
    const unsigned offered = offeredNavigationModes(dynamic_cast<const nodes::NavigationInfo *>(layers.front().navigationInfo));
    // Without LOOKAT a browser ignores the field (23.3.1).
    for (const auto mode : {NavigationMode::Examine, NavigationMode::Lookat})
      if (!(offered & navigationModeBit(mode))) return;
    Aabb all;
    for (const RenderItem *item : items) {
      const Aabb box = reach(*item);
      if (box.empty || arrives(item->path)) return;
      all.unionWith(box);
    }
    const SFVec3f size = all.size();
    const double extent = std::sqrt(dot(size, size));
    for (const auto &node : nodes_) {
      const auto *viewpoint = dynamic_cast<const nodes::Viewpoint *>(node.get());
      if (!viewpoint || viewpoint->getViewAll() || movable(*node)) continue;
      const Mat4 world = session_.context().worldTransformAny(node.get());
      const auto inverse = world.tryInverse();
      if (!inverse) continue;
      const SFVec3f pivot = world.transformPoint(viewpoint->getCenterOfRotation());
      const auto gap = [](float low, float high, float at) { return std::max({low - at, at - high, 0.0f}); };
      const SFVec3f apart{gap(all.min.x, all.max.x, pivot.x), gap(all.min.y, all.max.y, pivot.y),
                          gap(all.min.z, all.max.z, pivot.z)};
      if (std::sqrt(dot(apart, apart)) <= extent) continue;
      hints_.add("centres of rotation far from the scene",
                 name(*node) + ".centerOfRotation is " + triple(viewpoint->getCenterOfRotation()) +
                     ", far from every shape, so turning the view in EXAMINE swings the scene out of it; "
                     "the centre of the scene is at " + triple(inverse->transformPoint(all.center())),
                 node.get());
    }
  }

  // Lit materials, and nothing in the scene to light them.
  void unlit(std::span<const RenderItem *const> items, std::span<const extract::LayerDesc> layers) {
    if (hasLight_) return;
    for (const RenderItem *item : items) {
      const auto layer = std::ranges::find(layers, item->layer, &extract::LayerDesc::ordinal);
      if (layer == layers.end() || layer->headlight) return;
      if (layer->navigationInfo && canChange(*layer->navigationInfo, "headlight")) return;
      const auto &material = item->material;
      if (material.model == extract::MaterialModel::Unlit || material.emissive != core::SFColor{0, 0, 0} ||
          item->shaderProgram || item->volume || item->particles || item->mesh->topology != extract::Topology::Triangles ||
          !item->mesh->hasNormals)
        return;
    }
    const X3DNode *info = layers.front().navigationInfo;
    hints_.add("unlit scenes", "every shape is black: NavigationInfo.headlight is FALSE and the scene has no light",
               info && own_.contains(info) ? info : nullptr);
  }

  // Placements of one geometry share its mesh.
  const Aabb &local(const RenderItem &item) {
    const auto [entry, fresh] = meshes_.try_emplace(item.mesh.get());
    if (fresh)
      for (const auto &p : item.mesh->positions) entry->second.expand(p);
    return entry->second;
  }

  Aabb bounds(const RenderItem &item) {
    if (item.geometry_ext.is_packed() || item.particles || item.skin) return {};
    const auto [entry, fresh] = bounds_.try_emplace(&item);
    if (fresh) entry->second = local(item).transformed(item.worldTransform);
    return entry->second;
  }

  // One-sided surfaces that show their back to every viewpoint.
  void turnedAway(std::span<const RenderItem *const> items, std::span<const extract::LayerDesc> layers) {
    std::vector<SFVec3f> eyes;
    for (const auto &layer : layers) eyes.push_back(layer.camera.viewMatrix.inverse().transformPoint({0, 0, 0}));
    for (const auto &node : nodes_) {
      if (!dynamic_cast<const nodes::X3DViewpointNode *>(node.get())) continue;
      if (movable(*node)) return;
      const auto position = node->nodeTypeName() == "Viewpoint" ? findField(*node, "position") : nullptr;
      if (!position || !position->get) return;
      eyes.push_back(session_.context().worldTransformAny(node.get())
                         .transformPoint(std::any_cast<SFVec3f>(position->get(*node))));
    }
    for (const RenderItem *item : items) {
      const auto &mesh = *item->mesh;
      const X3DNode *leaf = item->path.back();
      if (!own_.contains(leaf) || !mesh.solid || item->material.doubleSided || item->material.backMaterial ||
          mesh.topology != extract::Topology::Triangles || mesh.indices.empty() || mesh.isGlyphMesh ||
          item->particles || item->skin || item->volume || item->geometry_ext.is_packed() || moves(item->path))
        continue;
      if (std::ranges::any_of(eyes, [&](const auto &eye) { return showsFront(*item, eye) || hidden(items, *item, eye); }))
        continue;
      const Aabb box = bounds(*item);
      const bool inside = std::ranges::any_of(eyes, [&](const SFVec3f &eye) {
        return eye.x > box.min.x && eye.x < box.max.x && eye.y > box.min.y && eye.y < box.max.y &&
               eye.z > box.min.z && eye.z < box.max.z;
      });
      hints_.add("surfaces that show their back",
                 name(*leaf) + (inside ? " is invisible: the Viewpoint is inside it, and with solid TRUE its faces "
                                         "show only from outside; move the Viewpoint or set solid='false'"
                                       : " is invisible from every Viewpoint: all its faces are turned away, and "
                                         "solid is TRUE; reverse the vertex order or set solid='false'"),
                 leaf);
    }
  }

  bool showsFront(const RenderItem &item, const SFVec3f &eye) {
    const auto inverse = item.worldTransform.tryInverse();
    if (!inverse) return true;
    const SFVec3f at = inverse->transformPoint(eye);
    const auto &mesh = *item.mesh;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
      if (++work_ > kWork) return true;
      const SFVec3f &a = mesh.positions[mesh.indices[i]], &b = mesh.positions[mesh.indices[i + 1]],
                    &c = mesh.positions[mesh.indices[i + 2]];
      const SFVec3f u = minus(b, a), v = minus(c, a), toEye = minus(at, a);
      const double facing = (double(u.y) * v.z - double(u.z) * v.y) * toEye.x +
                            (double(u.z) * v.x - double(u.x) * v.z) * toEye.y +
                            (double(u.x) * v.y - double(u.y) * v.x) * toEye.z;
      if (mesh.ccw ? facing > 0 : facing < 0) return true;
    }
    return false;
  }

  // Whether other shapes stand between `eye` and the surface, as they do for
  // the underside of a table: nobody misses that surface.
  bool hidden(std::span<const RenderItem *const> items, const RenderItem &item, const SFVec3f &eye) {
    const Aabb box = bounds(item);
    const SFVec3f centre = box.center();
    return std::ranges::any_of(items, [&](const RenderItem *other) {
      if (++work_ > kWork) return true;
      if (other == &item) return false;
      const Aabb blocker = bounds(*other);
      if (blocker.empty) return true;
      double from = 0, to = 1;
      for (const auto axis : {&SFVec3f::x, &SFVec3f::y, &SFVec3f::z}) {
        const double start = eye.*axis, step = double(centre.*axis) - start;
        double near = (blocker.min.*axis - 1e-4 - start) / step, far = (blocker.max.*axis + 1e-4 - start) / step;
        if (step == 0) {
          if (start < blocker.min.*axis || start > blocker.max.*axis) return false;
          continue;
        }
        if (near > far) std::swap(near, far);
        from = std::max(from, near);
        to = std::min(to, far);
      }
      return from <= to;
    });
  }

  const RuntimeSession &session_;
  const X3DDocument &doc_;
  const Scene &scene_;
  Hints hints_;
  std::vector<Node> nodes_;
  std::unordered_set<const X3DNode *> own_, sources_, outside_, carried_, sensed_, pointable_;
  std::unordered_map<const X3DNode *, std::set<std::string, std::less<>>> inputs_;
  std::unordered_map<const RenderItem *, Aabb> bounds_;
  std::unordered_map<const void *, Aabb> meshes_;
  // Triangles and blocking shapes looked at; a scene past kWork gets no more
  // hints about surfaces that face away.
  static constexpr std::size_t kWork = 5'000'000, kFunctions = 5;
  std::size_t work_ = 0;
  bool grows_ = false; // a ROUTE brings nodes or geometry
  bool opaque_ = false, hasInline_ = false, hasLight_ = false;
};

} // namespace
} // namespace validation_detail

std::vector<Diagnostic> sceneHints(const RuntimeSession &session) {
  return validation_detail::SceneHints(session).run();
}

} // namespace x3d::runtime
