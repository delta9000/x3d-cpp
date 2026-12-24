#include "Metadata.hpp"
#include "ImportEmit.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Transform.hpp"

#include "AssetDocumentResolvers.hpp"
#include "X3DDocument.hpp"
#include "X3DProtoClone.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/ColorRGBA.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/PointSet.hpp"
#include "x3d/nodes/Shape.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace x3d::tiles {

// A Scene copy aliases mutable nodes, including cached property tables.
runtime::X3DDocument documentOf(const runtime::Scene &source) {
  runtime::X3DDocument doc;
  doc.profile = source.sourceProfile.value_or(runtime::Profile::Full);
  if (source.sourceVersion) doc.version = source.sourceVersion->str();
  doc.head.components = source.sourceComponents;
  doc.head.units = source.sourceUnits;
  auto &scene = doc.scene;
  std::unordered_map<const nodes::X3DNode *, core::SFNode> clones;
  const runtime::CloneContext context{source.authorFields.get(), scene.authorFields.get(), {}};
  for (const auto &root : source.rootNodes)
    scene.rootNodes.push_back(runtime::deepClone(root, clones, context));
  for (const auto &[name, node] : source.defs)
    if (auto it = clones.find(node.get()); it != clones.end()) scene.define(name, it->second);
  for (const auto &[weak, base] : source.nodeBaseUrls) {
    if (auto node = weak.lock()) {
      if (auto it = clones.find(node.get()); it != clones.end())
        scene.nodeBaseUrls[it->second] = base;
    }
  }
  for (const auto &route : source.routes)
    scene.routes.emplace_back(route.fromNode, route.fromField, route.toNode, route.toField);
  return doc;
}

runtime::X3DDocument placedDocumentOf(const Content &content) {
  auto doc = documentOf(*content.scene);
  auto &roots = doc.scene.rootNodes;
  core::MFNode placed;
  for (const auto &placement : content.placements) {
    runtime::Mat4 matrix;
    std::ranges::transform(placement, matrix.m.begin(), [](double v) { return static_cast<float>(v); });
    auto transform = std::make_shared<nodes::Transform>();
    runtime::importer::setAffine(*transform, matrix);
    transform->setChildren(roots);
    placed.push_back(std::move(transform));
  }
  if (placed.size() == 1) roots = std::move(placed);
  else {
    auto group = std::make_shared<nodes::Group>();
    group->setChildren(std::move(placed));
    roots = {std::move(group)};
  }
  return doc;
}

namespace detail {
// Each loaded document shares one source directory and ancestry chain across
// its children, including queued requests.
struct Document {
  std::string uri;
  std::string directory;
  std::shared_ptr<const Document> parent;
  Matrix upAxis = identity; // of its models, applied before the glTF axis change
};
struct Usage {
  std::size_t bytes = 0, tiles = 0, pending = 0;
};
// Fits the budget by itself. wanted is what the content held and asked for.
struct CachePressure : BudgetExceeded {
  explicit CachePressure(std::size_t n) : BudgetExceeded("resident byte budget"), wanted(n) {}
  std::size_t wanted;
};
struct Resident {
  explicit Resident(Usage &counter) : usage(counter) {}
  ~Resident() {
    usage.bytes -= charge;
    usage.tiles -= nodes;
    if (outstanding) --usage.pending;
  }
  Usage &usage;
  std::size_t charge = 0, nodes = 0;
  std::size_t visit = 0, lastRequest = 0;
  std::string url, error;
  std::vector<std::uint8_t> bytes;
  std::vector<Part> parts;
  std::vector<std::string> modelCandidates;
  std::size_t modelUriCharge = 0;
  std::vector<std::shared_ptr<const Content>> decoded;
  std::unique_ptr<Tile> external;
  std::optional<Subtree> subtree;
  std::size_t nextBuffer=0;
  std::shared_ptr<const Document> document;
  bool ready = false, standalone = false, outstanding = false;
  std::optional<std::size_t> wanted; // retry a failure once this many bytes are free

  void setOutstanding(bool value) {
    if (value == outstanding) return;
    outstanding = value;
    if (outstanding) ++usage.pending;
    else --usage.pending;
  }

  void admit(std::size_t amount, const Limits &limits) {
    if (amount > limits.residentBytes-charge) invalid("content exceeds resident byte budget");
    if (amount > limits.residentBytes-usage.bytes) throw CachePressure{charge+amount};
    charge += amount;
    usage.bytes += amount;
  }
};
} // namespace detail

namespace {
using namespace detail;
using codec::asset_document_detail::documentBaseDir;
using codec::asset_document_detail::resolveUrl;

std::string contentUrl(const std::string &uri, const std::string &base) {
  auto url = resolveUrl(uri.substr(0,uri.find('#')),base);
  if (url.empty() || url.size()>65536) invalid("invalid resolved URI");
  return url;
}

std::shared_ptr<runtime::Scene> pointScene(Part &p) {
  auto coord = std::make_shared<nodes::Coordinate>();
  coord->setPoint(std::move(p.positions));
  auto points = std::make_shared<nodes::PointSet>();
  points->setCoord(coord);
  if (!p.colors.empty()) {
    auto color = std::make_shared<nodes::ColorRGBA>();
    color->setColor(std::move(p.colors));
    points->setColor(color);
  }
  if (!p.normals.empty()) {
    auto normal = std::make_shared<nodes::Normal>();
    normal->setVector(std::move(p.normals));
    points->setNormal(normal);
  }
  auto shape = std::make_shared<nodes::Shape>();
  shape->setGeometry(points);
  auto scene = std::make_shared<runtime::Scene>();
  scene->rootNodes.push_back(std::move(shape));
  return scene;
}

// Embedded models have no fetchable URI. Give the InlineResolver a complete
// RFC 2397 resource and the real source directory for secondary resources.
constexpr std::string_view glbPrefix = "data:model/gltf-binary;base64,";

std::string modelDataUri(Bytes b) {
  static constexpr char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out(glbPrefix);
  out.reserve(out.size()+4*((b.size()+2)/3));
  for (std::size_t i = 0; i < b.size(); i += 3) {
    const unsigned a=b[i], c=i+1<b.size()?b[i+1]:0, d=i+2<b.size()?b[i+2]:0;
    out.push_back(digits[a>>2]);
    out.push_back(digits[((a&3)<<4)|(c>>4)]);
    out.push_back(i+1<b.size()?digits[((c&15)<<2)|(d>>6)]:'=');
    out.push_back(i+2<b.size()?digits[d&63]:'=');
  }
  return out;
}

bool visible(const Bound &b, const View &v) {
  return !v.worldToClip || b.visible(*v.worldToClip, v.depth);
}

detail::Tile documentTree(json::Document doc,const Limits &limits,std::size_t depth,
                          std::size_t &left,const Matrix &parent,const runtime::geo::OriginFrame &origin,
                          std::size_t &hierarchyBytes) {
  const Value *location=doc.get();
  if (!location->member("schema") && !location->member("schemaUri") && metadataExtension(*doc))
    location=metadataExtension(*doc);
  auto *inlineSchema=location->member("schema"), *schemaUri=location->member("schemaUri");
  if (!inlineSchema && !schemaUri) return readTree(*doc,limits,depth,left,parent,origin,{},&hierarchyBytes);
  if (inlineSchema && schemaUri) invalid("ambiguous metadata schema");
  auto owner=std::make_shared<json::Document>(std::move(doc));
  std::shared_ptr<const Value> schema;
  if (inlineSchema) schema={owner,inlineSchema};
  const auto available=left;
  bool entities=false;
  auto root=readTree(**owner,limits,depth,left,parent,origin,std::move(schema),&hierarchyBytes,&entities);
  if (schemaUri && entities) {
    // Resolve once at the declaring document before publishing any of its entities.
    Tile pending;
    pending.bound=root.bound;
    pending.requestVolume=root.requestVolume;
    pending.transform=parent;
    pending.schemaManifest={owner,owner->get()};
    pending.sources.emplace_back().uri=uri(*schemaUri);
    left=available;
    root=std::move(pending);
    hierarchyBytes=0;
  }
  if (owner.use_count()>1) {
    if (owner->storageBytes()>limits.residentBytes-hierarchyBytes) throw BudgetExceeded("metadata schema byte budget");
    hierarchyBytes+=owner->storageBytes();
  }
  return root;
}

struct Work {
  Source *source;
  Tile *tile;
  std::size_t depth;
  std::shared_ptr<const Document> document;
};

} // namespace

struct Tileset::Impl {
  runtime::extract::AssetResolver assets;
  runtime::InlineResolver models;
  Limits limits;
  runtime::geo::OriginFrame origin;
  std::shared_ptr<const detail::Document> document;
  detail::Usage usage; // outlives residents in root
  detail::Tile root;
  std::vector<detail::Source *> loaded; // every source with a resident, in root, oldest first
  std::size_t generation = 0, requestSerial = 0;
  bool ticking = false;
  bool loading = false; // the last tick left requests or conversions unfinished

  Impl(detail::Bytes json, std::string url, runtime::extract::AssetResolver a,
       runtime::InlineResolver m, Limits l, runtime::geo::OriginFrame frame)
      : assets(std::move(a)),models(std::move(m)),limits(l),origin(frame) {
    url = contentUrl(url,{});
    auto doc = detail::readJson(json,limits);
    document = std::make_shared<detail::Document>(
        detail::Document{url,documentBaseDir(url),{},detail::legacyUpAxis(*doc)});
    std::size_t remaining = limits.tiles;
    root = documentTree(std::move(doc),limits,0,remaining,identity,origin,usage.bytes);
    usage.tiles = limits.tiles-remaining;
  }

  // A source commits all its composite parts together. A pending model keeps
  // its validated container and already converted siblings for the next tick.
  void materialize(detail::Resident &r, const Work &w) {
    auto &part = r.parts.at(r.decoded.size());
    auto content = std::make_shared<Content>();
    if (part.pointCloud) content->scene = pointScene(part);
    else {
      if (!models) detail::invalid("missing glTF InlineResolver");
      const auto base = r.standalone ? w.document->directory : documentBaseDir(r.url);
      if (r.modelCandidates.empty()) {
        if (r.standalone) r.modelCandidates.push_back(w.source->uri);
        else if (!part.modelUri.empty()) r.modelCandidates.push_back(part.modelUri);
        else {
          const auto groups = part.model.size()/3 + (part.model.size()%3 != 0);
          if (groups > (limits.residentBytes-std::min(limits.residentBytes,glbPrefix.size()))/4)
            detail::invalid("embedded model URI exceeds memory budget");
          const auto cost = glbPrefix.size() + 4*groups;
          r.admit(cost,limits);
          r.modelUriCharge = cost;
          r.modelCandidates.push_back(modelDataUri(part.model));
        }
      }
      content->scene = models(r.modelCandidates,base);
      r.setOutstanding(false);
      if (!content->scene) detail::invalid("model resolver failed");
      r.modelCandidates.clear();
      usage.bytes -= r.modelUriCharge;
      r.charge -= r.modelUriCharge;
      r.modelUriCharge = 0;
    }
    core::MFNode scopes;
    for (const auto &meta:{w.tile->tilesetMetadata,w.tile->metadata,w.source->groupMetadata,w.source->metadata})
      if (meta) scopes.push_back(meta);
    if (part.batch || !part.batchIds.empty()) {
      core::MFNode features;
      if (!part.batchIds.empty()) features.push_back(detail::featureIds(std::move(part.batchIds)));
      if (part.batch) features.push_back(part.batch);
      scopes.push_back(detail::metadataSet("batch",std::move(features)));
    }
    if (!scopes.empty()) {
      auto metadata=detail::metadataSet("3DTiles",std::move(scopes));
      if (part.pointCloud) {
        auto shape=std::dynamic_pointer_cast<nodes::Shape>(content->scene->rootNodes.front());
        shape->setMetadata(metadata);
      } else {
        auto group=std::make_shared<nodes::Group>();
        group->setMetadata(metadata);
        group->setChildren(content->scene->rootNodes);
        content->scene=std::make_shared<runtime::Scene>(*content->scene);
        content->scene->rootNodes={group};
      }
    }
    content->tilesetUri = w.document->uri;
    content->uri = r.url;
    content->group = w.source->group;
    const Matrix local = detail::relative(w.tile->transform,origin);
    for (auto &placement : part.instances) {
      placement = detail::product(local,placement);
      if (!part.pointCloud) placement = detail::product(placement,w.document->upAxis);
    }
    content->placements = std::move(part.instances);
    r.decoded.push_back(std::move(content));
    if (r.decoded.size()==r.parts.size()) {
      r.ready = true;
      std::vector<detail::Part>().swap(r.parts);
      // Keep the encoded-size charge as the streaming cache's cost for host models.
      std::vector<std::uint8_t>().swap(r.bytes);
    }
  }

  void loadSubtree(detail::Resident &r, const Work &w) {
    auto &subtree=*r.subtree;
    while (r.nextBuffer<subtree.buffers.size()) {
      auto &b=subtree.buffers[r.nextBuffer];
      if (!b.uri.empty()) {
        auto url=contentUrl(b.uri,documentBaseDir(r.url));
        auto answer=assets(url,runtime::extract::AssetKind::Inline);
        if (answer.pending()) { r.setOutstanding(true); return; }
        r.setOutstanding(false);
        if (!answer.ready() || answer.bytes.size()!=b.size) detail::invalid("invalid external subtree buffer");
        r.admit(b.size,limits);
        b.data=std::move(answer.bytes);
        ++r.nextBuffer;
        return;
      }
      ++r.nextBuffer;
    }
    if (subtree.json->member("propertyTables") && !w.tile->implicit->schema && !subtree.schema &&
        !w.tile->implicit->schemaUri.empty()) {
      auto url=contentUrl(w.tile->implicit->schemaUri,w.document->directory);
      auto answer=assets(url,runtime::extract::AssetKind::Inline);
      if (answer.pending()) { r.setOutstanding(true); return; }
      r.setOutstanding(false);
      if (!answer.ready()) detail::invalid("schema resolver failed");
      auto owner=std::make_shared<json::Document>(detail::readJson(answer.bytes,limits));
      r.admit(owner->storageBytes(),limits);
      subtree.schema={owner,owner->get()};
      return;
    }
    auto left=limits.tiles-usage.tiles, memory=limits.residentBytes-usage.bytes;
    const auto nodes=left, budget=memory;
    r.external=std::make_unique<detail::Tile>(
        detail::expandSubtree(subtree,*w.tile,limits,left,memory,origin));
    r.admit(budget-memory,limits);
    r.nodes=nodes-left;
    usage.tiles+=r.nodes;
    r.document=w.document; // templates remain relative to the declaring tileset
    r.subtree.reset();
    std::vector<std::uint8_t>().swap(r.bytes);
    r.ready=true;
  }

  void fetch(detail::Resident &r, const Work &w) {
    if (r.subtree) { loadSubtree(r,w); return; }
    if (!r.parts.empty()) { materialize(r,w); return; }
    r.url = contentUrl(w.source->uri,w.document->directory);
    if (!assets) detail::invalid("missing AssetResolver");
    auto answer = assets(r.url,runtime::extract::AssetKind::Inline);
    if (answer.pending()) { r.setOutstanding(true); return; }
    r.setOutstanding(false);
    if (!answer.ready()) detail::invalid("asset resolver failed");
    // Relative urls in the content, and the cycle check, follow a redirect.
    if (!answer.finalUrl.empty()) r.url = contentUrl(answer.finalUrl,{});
    r.admit(r.url.size(),limits);
    if (answer.bytes.empty() || answer.bytes.size()>limits.contentBytes)
      detail::invalid("content size limit");
    if (w.tile->schemaManifest) {
      auto available=limits;
      available.residentBytes-=usage.bytes;
      auto owner=std::make_shared<json::Document>(detail::readJson(answer.bytes,available));
      if (owner->storageBytes()>available.residentBytes) throw detail::BudgetExceeded("external schema byte budget");
      available.residentBytes-=owner->storageBytes();
      const auto nodeBudget=std::min(limits.tiles-usage.tiles,available.residentBytes/sizeof(detail::Tile));
      auto left=nodeBudget;
      std::size_t hierarchyBytes=0;
      r.external=std::make_unique<detail::Tile>(detail::readTree(*w.tile->schemaManifest,available,w.depth,left,
          w.tile->transform,origin,{owner,owner->get()},&hierarchyBytes));
      if (owner.use_count()>1) r.admit(owner->storageBytes(),limits);
      r.admit(hierarchyBytes,limits);
      r.admit((nodeBudget-left)*sizeof(detail::Tile),limits);
      r.nodes=nodeBudget-left;
      usage.tiles+=r.nodes;
      r.document=w.document;
      r.ready=true;
      return;
    }
    r.admit(answer.bytes.size(),limits);
    r.bytes = std::move(answer.bytes);
    detail::Bytes bytes = r.bytes;
    if (w.tile->implicit) {
      Limits available=limits;
      available.residentBytes-=usage.bytes;
      r.subtree=detail::readSubtree(bytes,available);
      for (const auto &buf:r.subtree->buffers) r.admit(buf.data.size(),limits);
      r.admit(r.subtree->json.storageBytes(),limits);
      return;
    }
    std::string_view magic(reinterpret_cast<const char *>(bytes.data()),std::min<std::size_t>(4,bytes.size()));
    if (magic=="b3dm" || magic=="i3dm" || magic=="pnts" || magic=="cmpt") {
      Limits available = limits;
      available.residentBytes -= usage.bytes;
      r.parts = detail::readContainer(bytes,available);
    } else {
      if (magic=="glTF") detail::checkGlb(bytes,limits);
      else {
        auto doc = detail::readJson(bytes,limits);
        if (doc->member("root")) {
          for (auto ancestor=w.document; ancestor; ancestor=ancestor->parent) {
            if (ancestor->uri==r.url) detail::invalid("external tileset cycle");
          }
          const auto nodeBudget = std::min(limits.tiles-usage.tiles,
                                           (limits.residentBytes-usage.bytes)/sizeof(detail::Tile));
          auto left = nodeBudget;
          auto available=limits;
          available.residentBytes-=usage.bytes;
          std::size_t hierarchyBytes=0;
          const auto upAxis = detail::legacyUpAxis(*doc);
          r.external = std::make_unique<detail::Tile>(documentTree(std::move(doc),available,w.depth+1,left,
                                                                   w.tile->transform,origin,hierarchyBytes));
          r.admit(hierarchyBytes,limits);
          r.admit(2*r.url.size(),limits); // Document
          r.document = std::make_shared<detail::Document>(
              detail::Document{r.url,documentBaseDir(r.url),w.document,upAxis});
          r.nodes = nodeBudget-left;
          usage.tiles += r.nodes;
          r.admit(r.nodes*sizeof(detail::Tile),limits);
          r.ready = true;
          std::vector<std::uint8_t>().swap(r.bytes);
          return;
        }
        if (detail::field(detail::field(*doc,"asset"),"version").str()!="2.0")
          detail::invalid("unknown JSON content");
      }
      r.standalone = true;
      detail::Part part;
      part.model = bytes;
      part.instances.push_back(detail::yToZ);
      r.parts.push_back(std::move(part));
    }
    for (const auto &p : r.parts) {
      r.admit(p.instances.size()*sizeof(Matrix) + p.positions.size()*sizeof(core::SFVec3f)
          + p.normals.size()*sizeof(core::SFVec3f) + p.colors.size()*sizeof(core::SFColorRGBA)
          + p.metadataBytes + p.batchIds.size()*sizeof(std::int32_t) + sizeof(Content) + sizeof(detail::Part)
          + r.url.size() + w.document->uri.size(),limits);
    }
  }

  struct Traversal {
    Impl &impl;
    std::span<const View> views;
    double threshold;
    Selection result;
    std::vector<Work> requests;
    bool collect;
    bool retry = false; // content that failed for lack of room now has it
    std::size_t promised = 0; // free bytes that earlier retries of this pass want

    // replaced: the branch stands in for the content of a refined REPLACE tile.
    bool visit(detail::Tile &tile, std::size_t depth, const std::shared_ptr<const detail::Document> &document,
               bool replaced = false) {
      // A tile without content refines by its error like any other, which culls
      // distant branches. It always refines if the branch would lose content
      // that it replaces, or if it has no error to go by.
      const bool empty = tile.sources.empty();
      bool seen = false, refine = empty && (replaced || tile.error==0);
      for (const auto &v : views) {
        if (!visible(tile.bound,v) || (tile.requestVolume && tile.requestVolume->distance(v.eye)>0)) continue;
        seen = true;
        if (!refine && tile.error > 0) {
          const double distance = tile.bound.distance(v.eye);
          double focalLength = 0;
          if (v.worldToClip) {
            // Remove the asymmetric centre (row W) before measuring row Y.
            const auto &m = v.worldToClip->m;
            const double x = m[3], y = m[7], z = m[11];
            const double ww = x*x + y*y + z*z;
            const double k = ww ? (m[1]*x + m[5]*y + m[9]*z)/ww : 0;
            focalLength = std::hypot(m[1]-k*x, m[5]-k*y, m[9]-k*z) * v.heightPixels / 2;
          } else {
            focalLength = v.heightPixels / (2*std::tan(v.verticalFov/2));
          }
          // Rounding tan(pi/4) and projecting can move an exact threshold
          // outward by one representable pixel value.
          const double limit = std::nextafter(threshold,std::numeric_limits<double>::infinity());
          if (distance == 0 || (tile.error/distance)*focalLength > limit) refine = true;
        }
      }
      if (!seen) return true;
      auto begin = result.contents.size();
      bool covered = true;
      if (refine && !tile.children.empty()) {
        for (auto &child : tile.children) {
          if (!visit(child,depth+1,document,empty ? replaced : !tile.add)) covered = false;
        }
        if (covered && !tile.add) return true;
      }
      auto childrenEnd = result.contents.size();
      bool own = true;
      for (auto &src : tile.sources) {
        if (src.bound && std::ranges::none_of(views,[&](auto &v){return visible(*src.bound,v);})) continue;
        if (!src.resident) {
          if (!src.listed) impl.loaded.push_back(&src);
          src.listed = true;
          src.resident = std::make_shared<detail::Resident>(impl.usage);
        }
        auto &r = *src.resident;
        // Wait until other loads finish: their temporary charges come and go,
        // and each attempt fetches the content again.
        if (r.wanted && *r.wanted+promised <= impl.limits.residentBytes-(impl.usage.bytes-r.charge)) {
          if (!collect) retry = true;
          else if (!impl.loading) {
            promised += *r.wanted;
            r.wanted.reset();
            r.error.clear();
          }
        }
        r.visit = impl.generation;
        if (!r.error.empty()) {
          own = false;
          result.errors.push_back(r.url + " - " + r.error);
        } else if (!r.ready) {
          own = false;
          result.pending = true;
          if (collect) requests.push_back({&src,&tile,depth,document});
        } else if (r.external) {
          if (!visit(*r.external,depth+(tile.implicit || tile.schemaManifest ? 0 : 1),r.document,replaced)) own = false;
        } else {
          result.contents.insert(result.contents.end(),r.decoded.begin(),r.decoded.end());
        }
      }
      if (!own && !refine && !tile.add) {
        // The view moved away before this tile was loaded. Keep showing its
        // loaded descendants, so that the branch does not go blank meanwhile.
        for (auto &child : tile.children) standIn(child);
      }
      if (!tile.sources.empty() && own && !tile.add) {
        // A REPLACE fallback covers the whole branch. Avoid double drawing
        // children which completed before their siblings.
        result.contents.erase(result.contents.begin()+begin,result.contents.begin()+childrenEnd);
      }
      return tile.sources.empty() ? covered : own || (refine && !tile.children.empty() && covered);
    }

    // Adds the shallowest loaded content of a visible branch and requests nothing.
    void standIn(detail::Tile &tile) {
      if (std::ranges::none_of(views,[&](auto &v) {
            return visible(tile.bound,v) && !(tile.requestVolume && tile.requestVolume->distance(v.eye)>0);
          })) return;
      bool own = !tile.sources.empty();
      for (auto &src : tile.sources) {
        if (src.bound && std::ranges::none_of(views,[&](auto &v){return visible(*src.bound,v);})) continue;
        if (!src.resident || !src.resident->ready) {
          own = false;
          continue;
        }
        auto &r = *src.resident;
        r.visit = impl.generation;
        if (r.external) standIn(*r.external);
        else result.contents.insert(result.contents.end(),r.decoded.begin(),r.decoded.end());
      }
      if (!own) for (auto &child : tile.children) standIn(child);
    }
  };

  // Fetched content outside the selection, kept in case the view returns. The
  // position is the one in loaded.
  struct Idle {
    std::size_t position, visit, charge;
  };

  void release(std::size_t position) {
    auto *source = std::exchange(loaded[position],nullptr);
    source->listed = false;
    source->resident.reset(); // the sources of a hierarchy go with it
  }

  // Drops unselected requests, or everything unselected without keep, and
  // returns the idle content. Backwards: a hierarchy is listed before the
  // sources inside it, and was selected whenever one of them was.
  std::vector<Idle> prune(bool keep) {
    std::erase(loaded,nullptr);
    std::vector<Idle> idle;
    for (std::size_t i = loaded.size(); i-->0;) {
      const auto *r = loaded[i]->resident.get();
      if (r && r->visit==generation) continue;
      // Fetched content waiting for its conversion stays as well.
      if (r && keep && (r->ready || (!r->bytes.empty() && !r->outstanding))) idle.push_back({i,r->visit,r->charge});
      else release(i);
    }
    return idle;
  }

  // Releases idle content, least recently selected first, until at most
  // maximum bytes of it remain.
  void trim(std::vector<Idle> &idle, std::size_t maximum) {
    std::size_t bytes = 0;
    for (const auto &i : idle) bytes += i.charge;
    if (bytes<=maximum) return;
    std::ranges::stable_sort(idle,{},&Idle::visit);
    for (const auto &i : idle) {
      if (bytes<=maximum) break;
      bytes -= i.charge;
      release(i.position);
    }
  }

  Selection tick(std::span<const View> views, double threshold) {
    // A nested tick would release the resident that the outer one is fetching.
    if (ticking) throw std::logic_error("3D Tiles: tick called from a resolver callback");
    struct Reset {
      bool &flag;
      ~Reset() { flag = false; }
    } reset{ticking};
    ticking = true;
    if (views.size()>16 || !std::isfinite(threshold) || threshold<0) detail::invalid("invalid selection parameters");
    for (auto &v : views) {
      if (!std::isfinite(v.eye.x) || !std::isfinite(v.eye.y) || !std::isfinite(v.eye.z) ||
          (!v.worldToClip && !(v.verticalFov>0 && v.verticalFov<std::numbers::pi)) || !(v.heightPixels>0) ||
          !std::isfinite(v.heightPixels) || (v.worldToClip && !std::ranges::all_of(v.worldToClip->m,
          [](float n){return std::isfinite(n);}))) detail::invalid("invalid perspective view");
    }
    ++generation;
    Traversal plan{*this,views,threshold,{},{},true};
    plan.visit(root,0,document);
    plan.result = {};
    auto idle = prune(!views.empty());
    // Oldest last poll first. Pending siblings cannot monopolise a one-request budget.
    std::stable_sort(plan.requests.begin(),plan.requests.end(),[](const Work &a,const Work &b) {
      if (a.source->resident->lastRequest!=b.source->resident->lastRequest)
        return a.source->resident->lastRequest<b.source->resident->lastRequest;
      return a.depth<b.depth;
    });
    std::size_t steps = 0;
    for (const Work &w : plan.requests) {
      if (steps == limits.requestsPerTick) break;
      auto &r = *w.source->resident;
      const bool localPoints = !r.parts.empty() && r.parts.at(r.decoded.size()).pointCloud;
      if (!localPoints && !r.outstanding && usage.pending >= limits.inFlightRequests) continue;
      ++steps;
      r.lastRequest = ++requestSerial;
      try {
        fetch(r,w);
      } catch (const runtime::InlinePendingError &) {
        r.setOutstanding(true);
      } catch (const std::runtime_error &e) {
        // The host's cancellation or metered budget ends the tick. A limit that
        // a nested document meets by itself is that content's failure.
        if (dynamic_cast<const x3d::OperationCancelled *>(&e) ||
            (dynamic_cast<const x3d::ParseResourceLimitError *>(&e) && parse_meter::active())) {
          w.source->resident.reset();
          throw;
        }
        if (dynamic_cast<const detail::BudgetExceeded *>(&e) && !idle.empty()) {
          // Content in view comes before idle content. Load it again without that.
          trim(idle,0);
          idle.clear();
          w.source->resident.reset();
          continue;
        }
        auto failed = std::make_shared<detail::Resident>(usage);
        failed->url = r.url.empty() ? w.source->uri : r.url;
        failed->error = e.what();
        w.source->resident = failed; // releases what r had charged
        // Diagnostics with long URIs count against the budget as well.
        const auto text = failed->url.size()+failed->error.size();
        if (text<=limits.residentBytes-usage.bytes) failed->admit(text,limits);
        else {
          failed->url.clear();
          failed->error = "3D Tiles: content failed; resident byte budget";
        }
        if (const auto *pressure = dynamic_cast<const detail::CachePressure *>(&e)) failed->wanted = pressure->wanted;
      } catch (...) {
        // A caller may recover from an allocation or host exception and tick
        // again. Discard the partially converted container before propagating.
        w.source->resident.reset();
        throw;
      }
    }
    ++generation;
    Traversal display{*this,views,threshold,{},{},false};
    display.visit(root,0,document);
    loading = display.result.pending;
    if (display.retry) display.result.pending = true; // the next tick loads it
    idle = prune(!views.empty());
    trim(idle,limits.residentBytes/4);
    return std::move(display.result);
  }
};

Tileset::Tileset(std::span<const std::uint8_t> json, std::string url,
                 runtime::extract::AssetResolver assets, runtime::InlineResolver models,
                 Limits limits, runtime::geo::OriginFrame origin)
    : impl_(std::make_unique<Impl>(json,std::move(url),std::move(assets),std::move(models),limits,origin)) {}
Tileset::~Tileset() = default;
Tileset::Tileset(Tileset &&) noexcept = default;
Tileset &Tileset::operator=(Tileset &&) noexcept = default;
Selection Tileset::tick(std::span<const View> views, double maximumErrorPixels) {
  return impl_->tick(views,maximumErrorPixels);
}
} // namespace x3d::tiles
