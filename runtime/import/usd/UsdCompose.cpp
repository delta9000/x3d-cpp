// UsdCompose.cpp — see UsdCompose.hpp.
//
// The model is Pcp's, reduced to what one flattened stage needs. A Site is one
// place that holds opinions about a prim: a path in a layer stack, with the
// maps that carry its paths and times to the stage. A prim's sites are listed
// strongest first; its children's sites come from its own, so an override deep
// under a reference meets what the reference brought. Only the flattened
// result copies scene data.
#include "UsdCompose.hpp"

#include "UsdFiles.hpp"

#include "asset-resolution.hh"
#include "tinyusdz.hh"
#include "usdMtlx.hh"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::runtime::importer {

namespace {
using Content = ImportWarning::Content;
using Effect = ImportWarning::Effect;

namespace tu = tinyusdz;
namespace value = tinyusdz::value;
using tu::ListEditQual;
using tu::PrimSpec;

// ---------------------------------------------------------------- budget

constexpr std::size_t kMaxPrimDepth = 256;  ///< as in the USDC reader
constexpr std::size_t kMaxNesting = 400;    ///< arcs, and parents of their targets, followed at once
constexpr std::size_t kMaxLayerDepth = 32;  ///< sublayers of sublayers
constexpr std::size_t kPrimCost = 8192;     ///< a PrimSpec and the typed Prim made from it
constexpr std::size_t kSiteCost = 512;
constexpr std::size_t kLayerCost = 65536;
constexpr std::size_t kNodeCost = 64;       ///< the bookkeeping of a std::map entry
constexpr std::size_t kElementCost = 16;

// About the bytes a copy of each of these takes, itself included.
std::size_t costOf(const std::string &s) { return sizeof(s) + s.size(); }
std::size_t costOf(const value::token &t) { return sizeof(t) + t.str().size(); }
std::size_t costOf(const value::StringData &s) { return sizeof(s) + s.value.size(); }
std::size_t costOf(const value::AssetPath &a) { return sizeof(a) + a.GetAssetPath().size() + a.GetResolvedPath().size(); }
// The last element of the prim part is stored twice.
std::size_t costOf(const tu::Path &p) { return sizeof(p) + 2 * p.prim_part().size() + p.prop_part().size(); }
std::size_t costOf(const std::map<std::string, std::string> &m) {
  std::size_t bytes = 0;
  for (const auto &item : m) bytes += kNodeCost + costOf(item.first) + costOf(item.second);
  return bytes;
}
std::size_t costOf(const tu::Dictionary &dict);
template <class T> std::size_t costOf(const std::vector<T> &items) {
  std::size_t bytes = 0;
  for (const T &item : items) bytes += costOf(item);
  return bytes;
}
template <class T> std::size_t costOf(const nonstd::optional<T> &item) { return item ? costOf(item.value()) : 0; }

/// Adds the cost of `v` when it holds a T.
template <class T> bool addIfHeld(const value::Value &v, std::size_t &bytes) {
  const T *held = v.as<T>(/*strict=*/true);
  if (held) bytes += costOf(*held);
  return held != nullptr;
}
template <class... T> bool addIfNumbers(const value::Value &v, std::size_t &bytes) {
  const auto one = [&](const auto *held) {
    if (held) bytes += sizeof((*held)[0]) * held->size();
    return held != nullptr;
  };
  return (one(v.as<std::vector<T>>(/*strict=*/true)) || ...);
}

std::size_t costOf(const value::Value &v) {
  std::size_t bytes = sizeof(v);
  if (addIfHeld<std::string>(v, bytes) || addIfHeld<value::token>(v, bytes) || addIfHeld<value::StringData>(v, bytes) ||
      addIfHeld<value::AssetPath>(v, bytes) || addIfHeld<tu::Dictionary>(v, bytes) ||
      addIfHeld<std::vector<std::string>>(v, bytes) || addIfHeld<std::vector<value::token>>(v, bytes) ||
      addIfHeld<std::vector<value::StringData>>(v, bytes) || addIfHeld<std::vector<value::AssetPath>>(v, bytes))
    return bytes;
  // The numbers of more than 16 bytes, and those array_size() does not count.
  if (addIfNumbers<value::double3, value::double4, value::quatd, value::point3d, value::vector3d, value::normal3d,
                   value::color3d, value::color4d, value::texcoord3d, value::frame4d, value::matrix2f, value::matrix3f,
                   value::matrix4f, value::matrix2d, value::matrix3d, value::matrix4d>(v, bytes))
    return bytes;
  return bytes + (v.is_array() ? kElementCost * v.array_size() : 2 * kElementCost);
}

// The readers bound how deep dictionaries nest.
std::size_t costOf(const tu::Dictionary &dict) {
  std::size_t bytes = 0;
  for (const auto &item : dict)
    bytes += kNodeCost + costOf(item.first) + costOf(item.second.get_name()) + costOf(item.second.get_raw_value());
  return bytes;
}

std::size_t costOf(const tu::AttrMetas &m) {
  return costOf(m.comment) + costOf(m.customData) + costOf(m.connectability) + costOf(m.outputName) +
         costOf(m.renderType) + costOf(m.sdrMetadata) + costOf(m.displayName) + costOf(m.displayGroup) +
         costOf(m.bindMaterialAs) + costOf(m.meta) + costOf(m.stringData);
}

std::size_t costOf(const tu::PrimMetas &m) {
  return costOf(m._kind_str) + costOf(m.assetInfo) + costOf(m.customData) + costOf(m.doc) + costOf(m.comment) +
         costOf(m.sdrMetadata) + costOf(m.clips) + costOf(m.sceneName) + costOf(m.displayName) +
         costOf(m.unregisteredMetas) + costOf(m.meta);
}

std::size_t costOf(const tu::Property &prop) {
  std::size_t bytes = sizeof(prop);
  if (!prop.is_attribute() && !prop.is_attribute_connection()) {
    const tu::Relationship &rel = prop.get_relationship();
    return bytes + costOf(rel.targetPath) + costOf(rel.targetPathVector) + costOf(rel.metas());
  }
  const tu::Attribute &attr = prop.get_attribute();
  bytes += costOf(attr.connections()) + costOf(attr.metas()) + costOf(attr.get_var().value_raw());
  for (const auto &sample : attr.get_var().ts_raw().get_samples()) bytes += sizeof(sample) + costOf(sample.value);
  return bytes;
}

// ---------------------------------------------------------------- sites

/// Time in the layer to time on the stage: t * scale + offset.
struct TimeMap {
  double offset = 0, scale = 1;
  bool identity() const { return offset == 0 && scale == 1; }
};
/// `inner` first, then `outer`.
TimeMap then(const TimeMap &inner, const TimeMap &outer) {
  return {inner.offset * outer.scale + outer.offset, inner.scale * outer.scale};
}

/// One arc's move of a namespace: paths at or under `from` go to `to`. Others
/// mean nothing on the far side of a reference, and stay as they are across an
/// inherit.
struct Move {
  std::string from, to;
  bool keepOthers;
};

bool contains(const std::string &parent, const std::string &path) {
  return path.compare(0, parent.size(), parent) == 0 && (path.size() == parent.size() || path[parent.size()] == '/');
}

struct Stack;

struct Site {
  std::vector<const PrimSpec *> specs; ///< strongest first, one per sublayer at most
  std::vector<TimeMap> times;          ///< per spec, to the stack's time codes
  Stack *stack = nullptr;
  std::string path; ///< in the stack
  std::shared_ptr<const std::vector<Move>> moves; ///< to the stage, in order; null: none
  TimeMap time;
};

/// A composed prim of one stack: its sites, and its children's sites before
/// their own arcs are followed.
struct Node {
  std::vector<Site> sites;
  std::vector<std::string> childNames;
  std::unordered_map<std::string, std::vector<Site>> children;
};

struct SubLayer {
  std::unique_ptr<tu::Layer> layer;
  TimeMap time;
};

/// A layer with its sublayers, strongest first.
struct Stack {
  std::string key;
  std::vector<SubLayer> layers;
  double timeCodesPerSecond = 24;
  std::map<std::string, std::unique_ptr<Node>> nodes; ///< by path; null while being composed
};

double timeCodesPerSecond(const tu::LayerMetas &m) {
  double v = 24;
  if (m.timeCodesPerSecond.authored())
    v = m.timeCodesPerSecond.get_value();
  else if (m.framesPerSecond.authored())
    v = m.framesPerSecond.get_value();
  return v > 0 ? v : 24;
}

/// The items a list-edited field ends up with, opinions given strongest first.
template <class T> class ListOp {
public:
  void add(const nonstd::optional<std::pair<ListEditQual, std::vector<T>>> &opinion, TimeMap time) {
    if (closed_ || !opinion) return;
    const auto &[qual, items] = opinion.value();
    if (qual == ListEditQual::Delete || qual == ListEditQual::Order || qual == ListEditQual::Invalid) return;
    auto &dst = qual == ListEditQual::Append ? back_ : front_;
    std::vector<std::pair<T, TimeMap>> added;
    for (const T &item : items) added.emplace_back(item, time);
    // A weaker layer's appended items come before a stronger one's.
    dst.insert(qual == ListEditQual::Append ? dst.begin() : dst.end(), added.begin(), added.end());
    closed_ = qual == ListEditQual::ResetToExplicit;
  }
  std::vector<std::pair<T, TimeMap>> items() const {
    auto all = front_;
    all.insert(all.end(), back_.begin(), back_.end());
    return all;
  }

private:
  std::vector<std::pair<T, TimeMap>> front_, back_;
  bool closed_ = false;
};

class Composer {
public:
  Composer(UsdFiles &files, std::size_t maxBytes, ImportWarnings &warnings)
      : files_(files), left_(maxBytes), warnings_(warnings) {}

  UsdComposition run(const std::string &rootKey) {
    std::string err;
    Stack *root = open(rootKey, err);
    if (!root) throw std::runtime_error(usdMessage(err));
    UsdComposition result;
    tu::Layer &out = result.layer;
    out.metas() = root->layers.front().layer->metas();
    out.metas().subLayers.clear();
    out.metas().primChildren.clear();
    for (const std::string &name : rootNames(*root)) {
      auto prim = flatten(*root, "/" + name, name, true);
      if (!prim) continue;
      out.metas().primChildren.emplace_back(name);
      out.primspecs()[name] = std::move(*prim);
    }
    if (animatedMeshes_)
      dropped(Content::Animation, std::to_string(animatedMeshes_) + " meshes with animated points keep their first shape");
    result.instances = std::move(instances_);
    return result;
  }

private:
  UsdFiles &files_;
  std::size_t left_;
  ImportWarnings &warnings_;
  std::set<std::string> warned_;
  std::size_t animatedMeshes_ = 0;
  std::map<std::string, std::unique_ptr<Stack>> stacks_;
  std::size_t nesting_ = 0;
  std::map<std::string, std::string> masters_; ///< instanceKey() -> stage path
  std::map<std::string, std::string> instances_;

  /// Bounds the recursion that arcs drive.
  struct Nesting {
    Composer &c;
    explicit Nesting(Composer &composer) : c(composer) {
      if (c.nesting_ >= kMaxNesting) throw std::runtime_error("Composition arcs nest too deeply.");
      ++c.nesting_;
    }
    ~Nesting() { --c.nesting_; }
  };

  using Selections = std::map<std::string, std::string>;

  void warn(Content content, Effect effect, std::string w) {
    if (warned_.insert(w).second) warnings_.push_back({content, effect, std::move(w)});
  }
  void dropped(Content content, std::string w) { warn(content, Effect::Dropped, std::move(w)); }
  void approximated(Content content, std::string w) { warn(content, Effect::Approximated, std::move(w)); }
  void charge(std::size_t bytes) {
    if (bytes > left_) throw std::runtime_error("Composition grows too large.");
    left_ -= bytes;
  }

  // ---- layers ------------------------------------------------------------

  /// Rewrites every asset path of `ps` as a key, so that it keeps its meaning
  /// away from its layer.
  void anchorPaths(const std::string &layer, PrimSpec &ps) {
    const auto key = [&](const value::AssetPath &a) {
      return a.GetAssetPath().empty() ? a : value::AssetPath(files_.anchor(layer, a.GetAssetPath()));
    };
    if (ps.metas().references)
      for (auto &r : ps.metas().references.value().second) r.asset_path = key(r.asset_path);
    if (ps.metas().payload)
      for (auto &p : ps.metas().payload.value().second) p.asset_path = key(p.asset_path);
    for (auto &[name, prop] : ps.props()) {
      if (!prop.is_attribute()) continue;
      auto &var = prop.attribute().get_var();
      if (const auto *a = var.value_raw().as<value::AssetPath>(/*strict=*/true)) var.set_value(key(*a));
    }
    for (auto &child : ps.children()) anchorPaths(layer, child);
    for (auto &[name, set] : ps.variantSets())
      for (auto &[variant, spec] : set.variantSet) anchorPaths(layer, spec);
  }

  bool load(const std::string &key, tu::Layer &layer, std::string &err) {
    const auto bytes = files_.read(key);
    if (!bytes) {
      err = "could not read '" + key + "' within the model's size limit";
      return false;
    }
    charge(kLayerCost + bytes->size);
    std::string warning;
    if (usdKeyExtension(key) == "mtlx") {
      tu::Asset asset;
      asset.set_data(std::vector<std::uint8_t>(bytes->data, bytes->data + bytes->size));
      PrimSpec ps;
      if (!tu::LoadMaterialXFromAsset(asset, key, ps, &warning, &err)) return false;
      ps.name() = "MaterialX";
      layer.primspecs()["MaterialX"] = std::move(ps);
    } else if (!tu::LoadLayerFromMemory(bytes->data, bytes->size, key, &layer, &warning, &err)) {
      return false;
    }
    for (auto &[name, ps] : layer.primspecs()) anchorPaths(key, ps);
    return true;
  }

  /// Adds the layer `key` and its sublayers to `stack`. `above` holds the
  /// layers that lead here; a layer below itself is skipped.
  bool addLayer(Stack &stack, const std::string &key, TimeMap time, std::vector<std::string> &above, std::string &err) {
    if (above.size() >= kMaxLayerDepth) throw std::runtime_error("Sublayers nest too deeply.");
    auto layer = std::make_unique<tu::Layer>();
    if (!load(key, *layer, err)) return false;
    const double rate = timeCodesPerSecond(layer->metas());
    if (above.empty()) stack.timeCodesPerSecond = rate;
    const auto subLayers = layer->metas().subLayers;
    stack.layers.push_back({std::move(layer), time});
    above.push_back(key);
    for (const auto &sub : subLayers) {
      const std::string name = sub.assetPath.GetAssetPath();
      const std::string subKey = files_.layerKey(files_.anchor(key, name));
      if (std::find(above.begin(), above.end(), subKey) != above.end()) continue;
      std::string subErr;
      const TimeMap offset{sub.layerOffset._offset, sub.layerOffset._scale};
      if (subKey.empty()) subErr = "missing or outside the model's directory";
      if (subKey.empty() || !addLayer(stack, subKey, then(offset, time), above, subErr))
        dropped(Content::File, "sublayer '" + name + "' skipped: " + usdMessage(subErr));
    }
    above.pop_back();
    return true;
  }

  /// The layer stack of `key`; null, with a reason in `err`, when its layer
  /// cannot be read.
  Stack *open(const std::string &key, std::string &err) {
    const auto [it, added] = stacks_.try_emplace(key);
    if (added) {
      auto stack = std::make_unique<Stack>();
      stack->key = key;
      std::vector<std::string> above;
      if (addLayer(*stack, key, {}, above, err)) it->second = std::move(stack);
    }
    if (!it->second && err.empty()) err = "its layer could not be read";
    return it->second.get();
  }

  /// Root prims, in the order the layers list them.
  static std::vector<std::string> rootNames(const Stack &stack) {
    std::vector<std::string> names;
    std::set<std::string> seen;
    for (const auto &sub : stack.layers) {
      const auto &prims = sub.layer->primspecs();
      for (const auto &t : sub.layer->metas().primChildren)
        if (prims.count(t.str()) && seen.insert(t.str()).second) names.push_back(t.str());
      std::vector<std::string> rest;
      for (const auto &[name, ps] : prims)
        if (seen.insert(name).second) rest.push_back(name);
      std::sort(rest.begin(), rest.end());
      names.insert(names.end(), rest.begin(), rest.end());
    }
    return names;
  }

  // ---- composition -------------------------------------------------------

  /// The sites of the prim at `path` before its own arcs are followed.
  std::vector<Site> unexpanded(Stack &stack, const std::string &path) {
    const auto slash = path.rfind('/');
    const std::string name = path.substr(slash + 1);
    if (slash == 0) {
      Site site;
      site.stack = &stack;
      site.path = path;
      for (const auto &sub : stack.layers) {
        const auto it = sub.layer->primspecs().find(name);
        if (it == sub.layer->primspecs().end()) continue;
        site.specs.push_back(&it->second);
        site.times.push_back(sub.time);
      }
      if (site.specs.empty()) return {};
      return {std::move(site)};
    }
    const Node *parent = node(stack, path.substr(0, slash));
    if (!parent) return {};
    const auto it = parent->children.find(name);
    return it == parent->children.end() ? std::vector<Site>{} : it->second;
  }

  /// The composed prim at `path`; null when an arc leads back into it.
  const Node *node(Stack &stack, const std::string &path) {
    const auto [it, added] = stack.nodes.try_emplace(path);
    if (!added) return it->second.get();
    if (static_cast<std::size_t>(std::count(path.begin(), path.end(), '/')) > kMaxPrimDepth)
      throw std::runtime_error("Prims nest too deeply.");
    const Nesting nesting(*this);
    auto n = std::make_unique<Node>();
    n->sites = resolve(unexpanded(stack, path));
    for (const Site &site : n->sites) {
      std::unordered_map<std::string, std::size_t> mine; // this site's entry per child
      for (std::size_t i = 0; i < site.specs.size(); ++i)
        for (const PrimSpec &child : site.specs[i]->children()) {
          auto &sites = n->children[child.name()];
          if (sites.empty()) n->childNames.push_back(child.name());
          if (mine.emplace(child.name(), sites.size()).second) {
            charge(kSiteCost + site.path.size());
            Site s;
            s.stack = site.stack;
            s.path = site.path + "/" + child.name();
            s.moves = site.moves;
            s.time = site.time;
            sites.push_back(std::move(s));
          }
          Site &s = sites[mine[child.name()]];
          s.specs.push_back(&child);
          s.times.push_back(site.times[i]);
        }
    }
    it->second = std::move(n);
    return it->second.get();
  }

  /// Follows the arcs of `sites`. A variant can bring the selection for
  /// another set, so sets are selected one at a time, each by the strongest
  /// opinion among the sites found so far.
  std::vector<Site> resolve(const std::vector<Site> &sites) {
    Selections selections;
    for (;;) {
      std::vector<Site> all;
      for (const Site &s : sites) expand(s, selections, all);
      const std::string *open = nullptr;
      for (const Site &s : all)
        for (const PrimSpec *spec : s.specs)
          for (const auto &[name, set] : spec->variantSets())
            if (!open && !selections.count(name)) open = &name;
      if (!open) {
        reportVariants(all, selections);
        return all;
      }
      std::string &selected = selections[*open];
      for (const Site &s : all)
        for (const PrimSpec *spec : s.specs)
          if (selected.empty() && spec->metas().variants)
            if (const auto it = spec->metas().variants.value().find(*open); it != spec->metas().variants.value().end())
              selected = it->second;
    }
  }

  /// A document holds one look: names the variants that stay behind.
  void reportVariants(const std::vector<Site> &sites, const Selections &selections) {
    constexpr std::size_t kNamed = 8;
    for (const auto &[name, selected] : selections) {
      std::set<std::string> others;
      for (const Site &s : sites)
        for (const PrimSpec *spec : s.specs)
          if (const auto set = spec->variantSets().find(name); set != spec->variantSets().end())
            for (const auto &variant : set->second.variantSet)
              if (variant.first != selected) others.insert(variant.first);
      if (others.empty()) continue;
      const bool exists = std::any_of(sites.begin(), sites.end(), [&](const Site &s) {
        return std::any_of(s.specs.begin(), s.specs.end(), [&](const PrimSpec *spec) {
          const auto set = spec->variantSets().find(name);
          return set != spec->variantSets().end() && set->second.variantSet.count(selected);
        });
      });
      std::string list;
      std::size_t listed = 0;
      for (const std::string &other : others) {
        if (listed++ == kNamed) break;
        list += (list.empty() ? "'" : ", '") + other + "'";
      }
      if (others.size() > kNamed) list += " and " + std::to_string(others.size() - kNamed) + " more";
      dropped(Content::Hierarchy, "prim '" + sites.front().path + "': variant set '" + name + "' imports " + (!exists ? "no variant" : "'" + selected + "' only") +
           "; left out: " + list);
    }
  }

  void expand(const Site &site, const Selections &selections, std::vector<Site> &all) {
    const Nesting nesting(*this);
    charge(kSiteCost + site.path.size());
    all.push_back(site);

    ListOp<tu::Path> inherits, specializes;
    ListOp<tu::Reference> references;
    ListOp<tu::Payload> payloads;
    std::set<std::string> sets;
    for (std::size_t i = 0; i < site.specs.size(); ++i) {
      const auto &m = site.specs[i]->metas();
      inherits.add(m.inherits, {});
      specializes.add(m.specializes, {});
      references.add(m.references, site.times[i]);
      payloads.add(m.payload, site.times[i]);
      for (const auto &[name, set] : site.specs[i]->variantSets()) sets.insert(name);
    }

    for (const auto &[path, time] : inherits.items()) follow(site, *site.stack, path, {}, true, selections, all);
    for (const std::string &name : sets) {
      const auto selected = selections.find(name);
      if (selected == selections.end()) continue;
      Site v = site;
      v.specs.clear();
      v.times.clear();
      for (std::size_t i = 0; i < site.specs.size(); ++i) {
        const auto set = site.specs[i]->variantSets().find(name);
        if (set == site.specs[i]->variantSets().end()) continue;
        const auto variant = set->second.variantSet.find(selected->second);
        if (variant == set->second.variantSet.end()) continue;
        v.specs.push_back(&variant->second);
        v.times.push_back(site.times[i]);
      }
      if (!v.specs.empty()) expand(v, selections, all);
    }
    for (const auto &[r, time] : references.items()) followFile(site, r, time, selections, all);
    for (const auto &[p, time] : payloads.items()) followFile(site, p, time, selections, all);
    for (const auto &[path, time] : specializes.items()) follow(site, *site.stack, path, {}, true, selections, all);
  }

  /// A reference or payload: to a prim of another file or of this layer stack.
  template <class Arc>
  void followFile(const Site &site, const Arc &arc, TimeMap layerTime, const Selections &selections,
                  std::vector<Site> &all) {
    const std::string name = arc.asset_path.GetAssetPath();
    TimeMap time = then({arc.layerOffset._offset, arc.layerOffset._scale}, layerTime);
    if (name.empty()) {
      // "references = None" is an arc to nothing.
      if (arc.prim_path.is_valid() && !arc.prim_path.prim_part().empty())
        follow(site, *site.stack, arc.prim_path, time, false, selections, all);
      return;
    }
    const std::string key = files_.layerKey(name);
    std::string err;
    Stack *stack = nullptr;
    if (key.empty())
      err = "missing or outside the model's directory";
    else
      stack = open(key, err);
    if (!stack) {
      dropped(Content::File, "reference to '" + name + "' skipped: " + usdMessage(err));
      return;
    }
    time.scale *= site.stack->timeCodesPerSecond / stack->timeCodesPerSecond;
    if (arc.prim_path.is_valid() && !arc.prim_path.prim_part().empty()) {
      follow(site, *stack, arc.prim_path, time, false, selections, all);
      return;
    }
    std::string prim = stack->layers.front().layer->metas().defaultPrim.str();
    if (prim.empty()) {
      const auto names = rootNames(*stack);
      if (names.size() != 1) {
        dropped(Content::File, "reference to '" + name + "' skipped: it names no prim and the file has no defaultPrim");
        return;
      }
      prim = names.front();
    }
    if (prim.front() != '/') prim.insert(prim.begin(), '/');
    follow(site, *stack, tu::Path(prim, ""), time, false, selections, all);
  }

  void follow(const Site &site, Stack &stack, const tu::Path &target, TimeMap time, bool keepOthers,
              const Selections &selections, std::vector<Site> &all) {
    const std::string path = absolute(target.prim_part(), site.path);
    const auto found = path.size() > 1 ? unexpanded(stack, path) : std::vector<Site>{};
    if (found.empty()) {
      // USD lets a class be missing.
      if (!keepOthers) dropped(Content::File, "reference to prim '" + path + "' of '" + stack.key + "' skipped: there is no such prim");
      return;
    }
    for (Site s : found) {
      auto moves = std::make_shared<std::vector<Move>>();
      if (s.moves) *moves = *s.moves;
      moves->push_back({path, site.path, keepOthers});
      if (site.moves) moves->insert(moves->end(), site.moves->begin(), site.moves->end());
      for (const Move &m : *moves) charge(sizeof(m) + m.from.size() + m.to.size());
      s.moves = std::move(moves);
      s.time = then(then(s.time, time), site.time);
      expand(s, selections, all);
    }
  }

  // ---- flattening --------------------------------------------------------

  /// `path` as an absolute path, read from the prim `base`.
  static std::string absolute(const std::string &path, const std::string &base) {
    if (!path.empty() && path.front() == '/') return path;
    std::string at = base;
    std::string_view rest = path;
    while (!rest.empty()) {
      const auto slash = rest.find('/');
      const std::string_view part = rest.substr(0, slash);
      rest = slash == std::string_view::npos ? std::string_view{} : rest.substr(slash + 1);
      if (part == "..")
        at.erase(at.rfind('/') == std::string::npos ? 0 : at.rfind('/'));
      else if (part != "." && !part.empty())
        (at += '/') += part;
    }
    return at.empty() ? "/" : at;
  }

  /// `p` on the stage, or nothing when it points out of a reference.
  static std::optional<tu::Path> onStage(const tu::Path &p, const Site &site) {
    if (!site.moves && p.is_absolute_path()) return p;
    std::string prim = absolute(p.prim_part(), site.path);
    if (site.moves)
      for (const Move &m : *site.moves) {
        if (contains(m.from, prim))
          prim = m.to + prim.substr(m.from.size());
        else if (!m.keepOthers)
          return std::nullopt;
      }
    return tu::Path(prim, p.prop_part());
  }

  static std::vector<tu::Path> onStage(const std::vector<tu::Path> &paths, const Site &site) {
    std::vector<tu::Path> out;
    for (const auto &p : paths)
      if (const auto q = onStage(p, site)) out.push_back(*q);
    return out;
  }

  /// `prop` with its paths and times on the stage; nothing for a relationship
  /// whose targets all lie outside the reference it came through.
  static std::optional<tu::Property> onStage(tu::Property prop, const Site &site, const TimeMap &time) {
    if (prop.is_relationship()) {
      tu::Relationship &rel = prop.relationship();
      if (rel.is_path()) {
        const auto p = onStage(rel.targetPath, site);
        if (!p) return std::nullopt;
        rel.targetPath = *p;
      } else if (rel.is_pathvector() && !rel.targetPathVector.empty()) {
        rel.targetPathVector = onStage(rel.targetPathVector, site);
        if (rel.targetPathVector.empty()) return std::nullopt;
      }
      return prop;
    }
    tu::Attribute &attr = prop.attribute();
    if (attr.has_connections()) attr.set_connections(onStage(attr.connections(), site));
    if (!time.identity())
      for (auto &sample : attr.get_var().ts_raw().samples()) sample.t = sample.t * time.scale + time.offset;
    return prop;
  }

  /// The arrays of a mesh are read at the start of the animation only, so its
  /// other time samples, by far the largest part of such a file, are not
  /// copied. Joint animation (SkelAnimation) needs all of its arrays.
  static const value::Value *startArray(const tu::Property &p, const std::string &primType) {
    if (p.is_relationship() || primType == "SkelAnimation") return nullptr;
    for (const auto &sample : p.get_attribute().get_var().ts_raw().get_samples())
      if (!sample.blocked) return sample.value.is_array() ? &sample.value : nullptr;
    return nullptr;
  }

  static tu::Property withValue(const tu::Property &p, const value::Value &v) {
    const tu::Attribute &from = p.get_attribute();
    tu::Attribute out;
    out.set_name(from.name());
    out.set_type_name(from.type_name());
    out.variability() = from.variability();
    out.metas() = from.metas();
    out.set_connections(from.connections());
    out.get_var().set_value(v);
    return tu::Property(std::move(out), p.has_custom());
  }

  static tu::ListEditQual listOp(const tu::Property &p) {
    const tu::ListEditQual op = p.get_relationship().get_listedit_qual();
    return op == tu::ListEditQual::ResetToExplicit ? p.get_listedit_qual() : op;
  }

  /// The targets of one relationship from its opinions, strongest first.
  static std::vector<tu::Path> targets(const std::vector<tu::Property> &opinions) {
    std::vector<tu::Path> out;
    for (auto opinion = opinions.rbegin(); opinion != opinions.rend(); ++opinion) {
      const tu::Relationship &rel = opinion->get_relationship();
      const std::vector<tu::Path> edit =
          rel.is_path() ? std::vector<tu::Path>{rel.targetPath} : rel.targetPathVector;
      const tu::ListEditQual op = listOp(*opinion);
      if (op == tu::ListEditQual::Order) continue;
      if (op == tu::ListEditQual::ResetToExplicit) {
        out = edit;
        continue;
      }
      std::set<std::string> edited;
      for (const tu::Path &p : edit) edited.insert(p.full_path_name());
      const auto in = [&](const tu::Path &p) { return edited.count(p.full_path_name()) != 0; };
      if (op == tu::ListEditQual::Add) {
        for (const tu::Path &p : out) edited.erase(p.full_path_name());
        std::copy_if(edit.begin(), edit.end(), std::back_inserter(out), in);
        continue;
      }
      out.erase(std::remove_if(out.begin(), out.end(), in), out.end());
      if (op == tu::ListEditQual::Prepend) out.insert(out.begin(), edit.begin(), edit.end());
      if (op == tu::ListEditQual::Append) out.insert(out.end(), edit.begin(), edit.end());
    }
    return out;
  }

  static bool hasOpinion(const tu::Property &p) {
    if (p.is_relationship()) return p.get_relationship().has_value();
    const auto &a = p.get_attribute();
    return a.has_value() || a.has_blocked() || a.has_timesamples() || a.has_connections();
  }

  static void addSchemas(tu::PrimMetas &dst, const tu::PrimMetas &src) {
    if (!src.apiSchemas) return;
    if (!dst.apiSchemas) dst.apiSchemas = tu::APISchemas{};
    auto &names = dst.apiSchemas.value().names;
    for (const auto &n : src.apiSchemas.value().names)
      if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
  }

  /// Names what the arcs of an instance bring. USD ignores what a stage says
  /// below an instance, so instances with equal keys have equal children.
  static std::string instanceKey(const Node &n) {
    std::string key;
    const auto add = [&](const auto &v) { key.append(reinterpret_cast<const char *>(&v), sizeof(v)); };
    for (const Site &site : n.sites) {
      if (!site.moves) continue; // the instance itself
      add(site.time.offset);
      add(site.time.scale);
      for (const PrimSpec *spec : site.specs) add(spec);
    }
    return key;
  }

  /// Joints and bindings are per character, so their prims are not shared.
  static bool skinned(const PrimSpec &ps) {
    if (ps.typeName() == "SkelRoot" || ps.typeName() == "Skeleton" || ps.props().count("skel:skeleton")) return true;
    return std::any_of(ps.children().begin(), ps.children().end(), skinned);
  }

  /// The prim at `path` of the root stack; nothing when it is inactive.
  /// `drawn`: no ancestor keeps it from being drawn.
  std::optional<PrimSpec> flatten(Stack &root, const std::string &path, const std::string &name, bool drawn) {
    const Node *n = node(root, path);
    if (!n) return std::nullopt;
    charge(kPrimCost + costOf(name));
    PrimSpec out(tu::Specifier::Over, name);
    tu::PrimMetas &metas = out.metas();
    for (const Site &site : n->sites)
      for (const PrimSpec *spec : site.specs)
        if (out.typeName().empty() && spec->typeName() != "Model") out.typeName() = spec->typeName();
    std::map<std::string, std::vector<tu::Property>> lists; // relationships edited by several layers
    for (const Site &site : n->sites)
      for (std::size_t i = 0; i < site.specs.size(); ++i) {
        const PrimSpec &spec = *site.specs[i];
        // The strongest def or class counts. A variant has no specifier of its
        // own and reads as an unnamed def.
        if (out.specifier() == tu::Specifier::Over && !spec.name().empty()) out.specifier() = spec.specifier();
        charge(costOf(spec.metas()));
        metas.update_from(spec.metas(), /*override_authored=*/false);
        addSchemas(metas, spec.metas());
        const TimeMap time = then(site.times[i], site.time);
        for (const auto &[propName, prop] : spec.props()) {
          const auto it = out.props().find(propName);
          if (const auto list = lists.find(propName); list != lists.end()) {
            if (!prop.is_relationship() || !hasOpinion(prop) ||
                listOp(list->second.back()) == tu::ListEditQual::ResetToExplicit)
              continue;
            charge(costOf(prop));
            if (auto placed = onStage(prop, site, time)) list->second.push_back(std::move(*placed));
            continue;
          }
          // A declaration without a value leaves a weaker value in place.
          if (it != out.props().end() && (hasOpinion(it->second) || !hasOpinion(prop))) continue;
          if (const value::Value *start = startArray(prop, out.typeName())) {
            charge(kNodeCost + costOf(propName) + costOf(*start));
            out.props()[propName] = withValue(prop, *start);
            if (propName == "points" && prop.get_attribute().get_var().ts_raw().size() > 1)
              ++animatedMeshes_;
            continue;
          }
          charge(kNodeCost + costOf(propName) + costOf(prop));
          if (auto placed = onStage(prop, site, time)) {
            if (placed->is_relationship() && listOp(*placed) != tu::ListEditQual::ResetToExplicit)
              lists[propName] = {*placed};
            out.props()[propName] = std::move(*placed);
          }
        }
      }
    for (const auto &[propName, opinions] : lists) {
      tu::Property &prop = out.props()[propName];
      prop.set_listedit_qual(tu::ListEditQual::ResetToExplicit);
      prop.relationship().set_listedit_qual(tu::ListEditQual::ResetToExplicit);
      const std::vector<tu::Path> paths = targets(opinions);
      if (paths.empty())
        out.props().erase(propName);
      else if (paths.size() == 1)
        prop.relationship().set(paths.front());
      else
        prop.relationship().set(paths);
    }
    if (metas.active && !metas.active.value()) return std::nullopt;
    metas.references.reset();
    metas.payload.reset();
    metas.inherits.reset();
    metas.specializes.reset();
    metas.variantSets.reset();
    metas.variants.reset();
    const auto purpose = out.props().find("purpose");
    drawn = drawn && out.specifier() == tu::Specifier::Def && purpose == out.props().end();
    std::string key;
    if (drawn && metas.instanceable && metas.instanceable.value()) key = instanceKey(*n);
    if (const auto master = masters_.find(key); !key.empty() && master != masters_.end()) {
      charge(kNodeCost + costOf(path) + costOf(master->second));
      instances_.emplace(path, master->second);
      return out;
    }
    for (const std::string &child : n->childNames)
      if (auto c = flatten(root, path + "/" + child, child, drawn)) out.children().push_back(std::move(*c));
    if (!key.empty() && !skinned(out)) masters_.emplace(std::move(key), path);
    return out;
  }
};

} // namespace

UsdComposition composeUsd(UsdFiles &files, const std::string &rootKey, std::size_t maxBytes,
                          ImportWarnings &warnings) {
  return Composer(files, maxBytes, warnings).run(rootKey);
}

} // namespace x3d::runtime::importer
