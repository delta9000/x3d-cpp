#include "AuthoredScene.hpp"

#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "RecursionLimits.hpp"
#include "SceneEdge.hpp"
#include "TransformSystem.hpp"
#include "UnitConversion.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/StaticGroup.hpp"

#include <algorithm>
#include <charconv>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <utility>

namespace x3d::runtime {
namespace {

bool holdsNodes(const X3DNode &node, const FieldInfo &field) {
  return field.isNode() && field.get && field.access != AccessType::OutputOnly &&
         !(field.x3dName == "children" && dynamic_cast<const nodes::StaticGroup *>(&node));
}

// Calls visit(name, nodes) for the node's own and author fields until false.
template <class Visit> bool eachOwnField(const X3DNode &node, const DynamicFieldStore &store, Visit &&visit) {
  const auto one = [&](const FieldInfo &field) {
    if (!holdsNodes(node, field)) return true;
    if (field.type == X3DFieldType::SFNode) {
      const FieldRef<SFNode> child(node, field);
      return !child || !*child || visit(field.x3dName, MFNode{*child});
    }
    const FieldRef<MFNode> children(node, field);
    return !children || visit(field.x3dName, *children);
  };
  if (store.hasAuthorFields(node)) {
    for (const auto &field : effectiveFields(node, store))
      if (!one(field)) return false;
    return true;
  }
  for (const auto &field : node.fields())
    if (!one(field)) return false;
  return true;
}

const std::vector<ProtoField> *interfaceOf(const ProtoInstance &instance) {
  return instance.externDeclaration ? &instance.externDeclaration->interface
      : instance.declaration ? &instance.declaration->interface : nullptr;
}

// One step of a tree position: which node field, and which node in it.
struct Step {
  std::size_t field = 0, index = 0;
};

std::vector<Step> parsePosition(std::string_view text) {
  std::vector<Step> steps;
  const auto number = [&](std::size_t &out) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    if (error != std::errc{}) throw std::invalid_argument("not a position in the scene tree");
    text.remove_prefix(static_cast<std::size_t>(end - text.data()));
  };
  const auto skip = [&](char c) {
    if (!text.starts_with(c)) throw std::invalid_argument("not a position in the scene tree");
    text.remove_prefix(1);
  };
  while (!text.empty()) {
    if (!steps.empty()) skip('/');
    if (steps.size() > kMaxNestingDepth) throw std::invalid_argument("not a position in the scene tree");
    auto &step = steps.emplace_back();
    number(step.field);
    skip('.');
    number(step.index);
  }
  return steps;
}

std::string formatPosition(const std::vector<Step> &steps) {
  std::string text;
  for (const auto &step : steps) {
    if (!text.empty()) text += '/';
    text += std::to_string(step.field) + '.' + std::to_string(step.index);
  }
  return text;
}

class TreeWalk {
public:
  TreeWalk(AuthoredScene &scene, const Scene::InlineScenes &mounts, std::size_t depth, std::vector<Step> from,
           const std::function<bool(const SceneTreeRow &)> &visit)
      : scene_(scene), mounts_(mounts), depth_(depth), from_(std::move(from)), visit_(visit),
        resuming_(!from_.empty()) {}

  std::string run(const MFNode &roots) {
    return list({}, 0, roots) ? std::string() : formatPosition(at_);
  }

private:
  bool list(const std::string &field, std::size_t ordinal, const MFNode &nodes) {
    const auto level = at_.size();
    std::size_t first = 0;
    // The wanted position lies in this list only while the steps above match it.
    if (resuming_ && level < from_.size()) {
      if (ordinal < from_[level].field) return true;
      if (ordinal == from_[level].field) first = from_[level].index;
      else resuming_ = false;
    }
    for (std::size_t i = first; i < nodes.size(); ++i) {
      if (!nodes[i]) {
        resuming_ = false;
        continue;
      }
      at_.push_back({ordinal, i});
      const bool shown = resuming_ && i == first && level + 1 < from_.size();
      if (!shown) resuming_ = false;
      if (!node({nodes[i], field, i, level}, shown)) return false;
      at_.pop_back();
    }
    resuming_ = false;
    return true;
  }

  bool node(SceneTreeRow row, bool shown) {
    if (!shown) {
      row.instance = scene_.instanceOf(*row.node);
      row.mountsScene = inlineRoots(mounts_, *row.node) != nullptr;
      if (row.depth == depth_)
        scene_.eachField(*row.node, [&](const std::string &, const MFNode &nodes) {
          row.more = std::ranges::any_of(nodes, [](const auto &child) { return child != nullptr; });
          return !row.more;
        });
      if (!visit_(row)) return false;
    }
    bool all = true;
    std::size_t ordinal = 0;
    if (row.depth < depth_)
      scene_.eachField(*row.node, [&](const std::string &name, const MFNode &nodes) {
        return all = list(name, ordinal++, nodes);
      });
    return all;
  }

  AuthoredScene &scene_;
  const Scene::InlineScenes &mounts_;
  const std::size_t depth_;
  const std::vector<Step> from_;
  const std::function<bool(const SceneTreeRow &)> &visit_;
  std::vector<Step> at_;
  bool resuming_;
};

} // namespace

const ProtoInstance *AuthoredScene::instanceOf(const X3DNode &node) {
  // An instance whose EXTERNPROTO has not loaded is still its placeholder.
  if (const auto *waiting = dynamic_cast<const ProtoInstanceTemplate *>(&node)) return &waiting->instance;
  auto *key = const_cast<X3DNode *>(&node);
  // A record whose instance is gone is not about this node, which has its address.
  if (const auto left = scene_.runtimeInstances.find(key);
      left != scene_.runtimeInstances.end() && left->second.expired())
    return nullptr;
  if (const auto found = scene_.expandedSources.find(key); found != scene_.expandedSources.end()) return &found->second;
  if (!std::exchange(readMounted_, true))
    for (const auto &[_, child] : scene_.expandedInlineScenes)
      if (child)
        for (const auto &[primary, instance] : child->expandedSources) mounted_.emplace(primary, &instance);
  const auto found = mounted_.find(key);
  return found == mounted_.end() ? nullptr : found->second;
}

void AuthoredScene::eachField(const X3DNode &node, const VisitField &visit) {
  if (const auto *roots = inlineRoots(scene_.expandedInlineScenes, node))
    if (!visit(std::string(), *roots)) return;
  const auto *instance = instanceOf(node);
  if (!instance) {
    eachOwnField(node, ctx_.authorFields(), visit);
    return;
  }
  const auto *fields = interfaceOf(*instance);
  if (!fields) return;
  for (const auto &field : *fields) {
    if (field.type != X3DFieldType::SFNode && field.type != X3DFieldType::MFNode) continue;
    if (field.access != AccessType::InitializeOnly && field.access != AccessType::InputOutput) continue;
    const auto mapped = ctx_.protoInterfaceField(&node, field.name);
    if (!mapped) continue;
    const auto &target = mapped->targets.front();
    const auto stored = findEffectiveField(*target.node, ctx_.authorFields(), target.field);
    if (!stored || !stored->get) continue;
    const std::any value = stored->get(*target.node);
    if (const auto *one = std::any_cast<SFNode>(&value)) {
      if (*one && !visit(field.name, MFNode{*one})) return;
    } else if (const auto *many = std::any_cast<MFNode>(&value)) {
      if (!visit(field.name, *many)) return;
    }
  }
}

std::string AuthoredScene::tree(const std::shared_ptr<X3DNode> &at, std::size_t depth, const std::string &after,
                                const std::function<bool(const SceneTreeRow &)> &visit) {
  TreeWalk walk(*this, scene_.expandedInlineScenes, std::min(depth, kMaxNestingDepth), parsePosition(after), visit);
  return walk.run(at ? MFNode{at} : scene_.rootNodes);
}

// The places in one parent, or in the root nodes for null, that name the node.
// A parent that is asked about a second node is indexed, so that asking about
// each of its children takes one walk of them.
void AuthoredScene::edgesIn(const X3DNode *parent, const X3DNode *node, std::vector<Edge> &edges) {
  auto &held = held_[parent];
  const auto each = [&](const auto &visit) {
    bool fixed = false;
    const auto list = [&](const std::string &field, const MFNode &nodes) {
      for (std::size_t i = 0; i < nodes.size(); ++i) visit(nodes[i].get(), Edge{parent, field, i, false, fixed});
      return true;
    };
    if (!parent) {
      list({}, scene_.rootNodes);
      return;
    }
    if (const auto *roots = inlineRoots(scene_.expandedInlineScenes, *parent)) list({}, *roots);
    eachOwnField(*parent, ctx_.authorFields(), list);
    fixed = true;
    if (const auto *still = dynamic_cast<const nodes::StaticGroup *>(parent)) list("children", still->getChildren());
  };
  if (held.asks < 2 && ++held.asks == 1) {
    each([&](const X3DNode *child, Edge edge) {
      if (child == node) edges.push_back(std::move(edge));
    });
    return;
  }
  if (held.edges.empty())
    each([&](const X3DNode *child, Edge edge) {
      if (child) held.edges[child].push_back(std::move(edge));
    });
  if (const auto found = held.edges.find(node); found != held.edges.end())
    edges.insert(edges.end(), found->second.begin(), found->second.end());
}

// Every place that names the node, PROTO bodies included.
std::vector<AuthoredScene::Edge> AuthoredScene::edgesOf(const X3DNode *node) {
  std::vector<Edge> edges;
  edgesIn(nullptr, node, edges);
  for (const auto *parent : ctx_.parentsOf(node)) edgesIn(parent, node, edges);
  if (!std::exchange(readPeers_, true))
    for (const auto &placement : scene_.protoPeerPlacements)
      if (const auto peer = placement.peer.lock())
        if (const auto primary = placement.primary.lock()) peers_.emplace(peer.get(), primary.get());
  for (auto [peer, end] = peers_.equal_range(node); peer != end; ++peer) edges.push_back({peer->second, {}, 0, true});
  return edges;
}

std::vector<FieldAddress> AuthoredScene::exposing(const Edge &edge) const {
  if (!edge.parent || edge.field.empty()) return {};
  return ctx_.interfaceFieldsOf({const_cast<X3DNode *>(edge.parent), edge.field});
}

const X3DNode *AuthoredScene::bodyOf(const X3DNode *node) {
  if (const auto known = bodies_.find(node); known != bodies_.end()) return known->second;
  std::unordered_set<const X3DNode *> within;
  const auto *instance = climb(node, within);
  bodies_.emplace(node, instance);
  return instance;
}

// The outermost instance that has the node in its body on every way up from it.
// `within` holds the instances being climbed from: their own body may name them.
const X3DNode *AuthoredScene::climb(const X3DNode *node, std::unordered_set<const X3DNode *> &within) {
  // One way up is followed to its end before the next. Where it ends outside, the
  // nodes on it are known to be outside, and a later climb stops there.
  struct Step {
    const X3DNode *node;
    std::vector<const X3DNode *> up; // parents not followed yet
  };
  std::vector<Step> way;
  std::unordered_set<const X3DNode *> seen;
  std::vector<const X3DNode *> instances;
  std::unordered_multimap<const X3DNode *, const X3DNode *> below; // parent -> the nodes that lead to it
  std::vector<const X3DNode *> inBody;                             // nodes that an instance has itself
  // Puts a node on the way. False when it is outside of PROTO bodies.
  const auto follow = [&](const X3DNode *at) {
    auto &up = way.emplace_back(Step{at, {}}).up;
    if (outside_.contains(at)) return false;
    if (const auto known = above_.find(at); known != above_.end()) {
      if (known->second) {
        instances.push_back(known->second);
        inBody.push_back(at);
      }
      return true;
    }
    for (const auto &edge : edgesOf(at)) {
      if (!edge.parent) return false;
      if (const auto shown = exposing(edge); !shown.empty()) {
        for (const auto &field : shown) up.push_back(field.node);
      } else if (edge.peer || (!edge.field.empty() && instanceOf(*edge.parent))) {
        instances.push_back(edge.parent);
        inBody.push_back(at);
      } else {
        up.push_back(edge.parent);
      }
    }
    if (std::ranges::any_of(up, [&](const auto *parent) { return outside_.contains(parent); })) return false;
    for (const auto *parent : up) below.emplace(parent, at);
    return true;
  };
  seen.insert(node);
  for (const auto *at = node; at;) {
    if (!follow(at)) {
      for (const auto &step : way) outside_.insert(step.node);
      return nullptr;
    }
    at = nullptr;
    while (!at && !way.empty()) {
      auto &up = way.back().up;
      if (up.empty()) {
        way.pop_back();
        continue;
      }
      if (seen.insert(up.back()).second) at = up.back();
      up.pop_back();
    }
  }
  // Every way up was followed. Where they lead to one instance or to none, that
  // holds for each node on them, and a later climb stops there.
  if (std::ranges::all_of(instances, [&](const auto *instance) { return instance == instances.front(); })) {
    while (!inBody.empty()) {
      const auto *at = inBody.back();
      inBody.pop_back();
      if (seen.erase(at) == 0) continue;
      above_.emplace(at, instances.front());
      for (auto [step, end] = below.equal_range(at); step != end; ++step) inBody.push_back(step->second);
    }
    for (const auto *at : seen) above_.emplace(at, nullptr);
  }
  within.insert(node);
  const X3DNode *found = nullptr;
  for (const auto *instance : instances) {
    if (within.contains(instance)) continue;
    const auto *outer = climb(instance, within);
    found = outer ? outer : instance;
    break;
  }
  within.erase(node);
  return found;
}

const X3DNode *AuthoredScene::mountOf(const X3DNode *node) {
  std::unordered_set<const X3DNode *> seen{node};
  std::vector<const X3DNode *> pending{node};
  while (!pending.empty()) {
    const auto *at = pending.back();
    pending.pop_back();
    for (const auto &edge : edgesOf(at)) {
      if (!edge.parent) continue;
      if (edge.field.empty() && !edge.peer) return edge.parent;
      if (seen.insert(edge.parent).second) pending.push_back(edge.parent);
    }
  }
  return nullptr;
}

NodePlace AuthoredScene::placeOf(const std::shared_ptr<X3DNode> &node) {
  NodePlace place;
  for (const auto &edge : edgesOf(node.get())) {
    if (edge.fixed) continue;
    if (!edge.parent) {
      place.slots.push_back({nullptr, {}, edge.index});
    } else if (const auto shown = exposing(edge); !shown.empty()) {
      for (const auto &field : shown)
        if (!bodyOf(field.node)) place.slots.push_back({ctx_.sceneNodeRef(field.node), field.field, edge.index});
    } else if (!edge.peer && (edge.field.empty() || !instanceOf(*edge.parent)) && !bodyOf(edge.parent)) {
      place.slots.push_back({ctx_.sceneNodeRef(edge.parent), edge.field, edge.index});
    }
  }
  if (place.slots.empty())
    if (const auto *instance = bodyOf(node.get())) place.instance = ctx_.sceneNodeRef(instance);
  return place;
}

WorldBoxes AuthoredScene::worldBoxes(const X3DNode &node, std::size_t most) {
  WorldBoxes found;
  auto &boxes = found.boxes;
  const Aabb local = ctx_.localBounds(&node);
  if (local.empty) return found;
  // Follow each way up to a root node. Parents that only name the node, or that
  // draw it in a picture of their own, do not place it.
  std::unordered_map<const X3DNode *, std::unordered_set<const X3DNode *>> placedBy; // by parent
  const auto places = [&](const X3DNode &parent, const X3DNode *child) {
    const auto [known, unread] = placedBy.try_emplace(&parent);
    auto &placed = known->second;
    if (!unread) return placed.contains(child);
    if (const auto *roots = inlineRoots(scene_.expandedInlineScenes, parent))
      for (const auto &root : *roots) placed.insert(root.get());
    for (const auto &field : parent.fields()) {
      if (!field.isNode() || !field.get) continue;
      const auto edge = sceneEdge(parent, field);
      if (edge != SceneEdge::Placed && edge != SceneEdge::Replaced && edge != SceneEdge::Proxy) continue;
      if (field.type == X3DFieldType::SFNode) {
        if (const FieldRef<SFNode> held(parent, field); held) placed.insert(held->get());
      } else if (const FieldRef<MFNode> held(parent, field); held) {
        for (const auto &node : *held) placed.insert(node.get());
      }
    }
    return placed.contains(child);
  };
  // Ways up can multiply at every level and still end at no root.
  constexpr std::size_t kSteps = 10'000, kParents = 2'000'000;
  struct Way {
    const X3DNode *node;
    Mat4 below;
    std::size_t depth;
  };
  std::unordered_set<const X3DNode *> roots;
  for (const auto &root : scene_.rootNodes) roots.insert(root.get());
  std::vector<Way> ways{{&node, Mat4::identity(), 0}};
  std::size_t parentsSeen = 0;
  for (std::size_t step = 0; !ways.empty(); ++step) {
    if (step == kSteps || parentsSeen > kParents) {
      found.more = true;
      break;
    }
    const Way way = ways.back();
    ways.pop_back();
    const Mat4 to = TransformSystem::isTransform(way.node)
        ? TransformSystem::localMatrix(way.node, ctx_.geoProjection()) * way.below : way.below;
    if (roots.contains(way.node)) {
      if (boxes.size() == most) {
        found.more = true;
        break;
      }
      boxes.push_back(local.transformed(to));
    }
    if (way.depth >= kMaxNestingDepth) {
      found.more = true;
      continue;
    }
    const auto parents = ctx_.parentsOf(way.node);
    parentsSeen += parents.size();
    for (auto parent = parents.rbegin(); parent != parents.rend(); ++parent)
      if (places(**parent, way.node)) ways.push_back({*parent, to, way.depth + 1});
  }
  if (boxes.empty() && most > 0) boxes.push_back(ctx_.worldBounds(&node)); // named only, by a sensor for one
  return found;
}

std::optional<std::vector<const X3DNode *>> AuthoredScene::changedSince(std::uint64_t revision) const {
  std::unordered_set<const X3DNode *> written;
  if (!ctx_.structureChanges().since(revision, [&](const X3DNode *node) { written.insert(node); })) return std::nullopt;
  std::vector<const X3DNode *> parents;
  for (const auto *node : written) {
    if (node && !ctx_.sceneNodes().contains(node)) continue; // its own parent was written too
    parents.push_back(node);
    if (!node) continue;
    for (const auto &field : ctx_.interfaceFieldsOf(node))
      if (!written.contains(field.node) && std::ranges::find(parents, field.node) == parents.end())
        parents.push_back(field.node);
  }
  return parents;
}

std::optional<FieldAddress> AuthoredScene::authoredEnd(const FieldAddress &address, bool asSource) {
  std::optional<FieldAddress> end;
  for (auto &field : ctx_.interfaceFieldsOf(address))
    if (!bodyOf(field.node) && (!end || field.field < end->field)) end = std::move(field);
  if (end) return end;
  if (bodyOf(address.node)) return std::nullopt;
  constexpr std::string_view kOutput = "@proto:"; // @proto:<type>:<name>, a body-supplied output
  if (!address.field.starts_with(kOutput)) return address;
  const auto separator = address.field.find(':', kOutput.size());
  if (separator == std::string::npos) return std::nullopt;
  const auto field = ctx_.protoInterfaceField(address.node, address.field.substr(separator + 1), asSource);
  if (!field || std::ranges::find(field->targets, address) == field->targets.end()) return std::nullopt;
  return FieldAddress{address.node, field->name};
}

std::vector<SceneRoute> AuthoredScene::routes() {
  const auto scopeOf = [&](const X3DNode *node) {
    const auto *body = bodyOf(node);
    return body ? body : instanceOf(*node) ? node : nullptr;
  };
  using Ends = std::pair<FieldAddress, FieldAddress>;
  std::vector<std::pair<std::tuple<std::uint32_t, std::string, std::uint32_t, std::string>, Ends>> found;
  ctx_.graph().forEachRoute([&](const FieldAddress &from, const FieldAddress &to) {
    if (!ctx_.sceneNodes().contains(from.node) || !ctx_.sceneNodes().contains(to.node)) return;
    // Inside one body, whether or not the interface shows an end of it.
    if (const auto *scope = scopeOf(from.node);
        scope && scope == scopeOf(to.node) && !from.field.starts_with("@proto:"))
      return;
    auto source = authoredEnd(from, true);
    auto sink = authoredEnd(to, false);
    if (!source || !sink) return;
    const auto a = ctx_.idOf(source->node), b = ctx_.idOf(sink->node);
    if (a && b) found.push_back({{a.slot, source->field, b.slot, sink->field}, {*source, *sink}});
  });
  std::ranges::sort(found, {}, [](const auto &entry) -> const auto & { return entry.first; });
  const auto same = [](const auto &a, const auto &b) { return a.first == b.first; };
  found.erase(std::unique(found.begin(), found.end(), same), found.end());

  std::vector<SceneRoute> out;
  std::unordered_map<const X3DNode *, const X3DNode *> mounts;
  const auto mount = [&](const X3DNode *node) {
    const auto [known, inserted] = mounts.try_emplace(node);
    if (inserted && !scene_.expandedInlineScenes.empty()) known->second = mountOf(node);
    return known->second;
  };
  for (const auto &[_, ends] : found) {
    const auto &[from, to] = ends;
    const auto *inside = mount(from.node);
    out.push_back({ctx_.sceneNodeRef(from.node), from.field, ctx_.sceneNodeRef(to.node), to.field,
                   inside && inside == mount(to.node) ? ctx_.sceneNodeRef(inside) : nullptr});
  }
  return out;
}

ProtoInstance liveInstance(const X3DExecutionContext &ctx, const ProtoInstance &source, const X3DNode &node,
                           const std::vector<Unit> *units) {
  ProtoInstance instance = source;
  const auto *fields = interfaceOf(instance);
  if (!fields) return instance;
  for (const auto &field : *fields) {
    if (field.access != AccessType::InitializeOnly && field.access != AccessType::InputOutput) continue;
    const auto mapped = ctx.protoInterfaceField(&node, field.name);
    if (!mapped) continue;
    const auto &target = mapped->targets.front();
    const auto stored = findEffectiveField(*target.node, ctx.authorFields(), target.field);
    if (!stored || !stored->get) continue;
    std::any now = stored->get(*target.node);
    if (stored->type == X3DFieldType::MFEnum) now = parseEnumTokens(stored->getEnumString(*target.node));
    else if (stored->getEnumString) now = SFString(stored->getEnumString(*target.node));
    else if (units) unit_detail::rescale(*target.node, *stored, now, *units, true);

    std::erase_if(instance.fieldValues, [&](const auto &value) { return value.name == field.name; });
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
    instance.fieldValues.push_back(std::move(value));
  }
  return instance;
}

} // namespace x3d::runtime
