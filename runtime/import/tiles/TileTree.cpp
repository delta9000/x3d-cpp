#include "Metadata.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <unordered_map>

namespace x3d::tiles::detail {

const Value &field(const Value &object, std::string_view name) {
  if (auto *v = object.member(name)) return *v;
  invalid("missing " + std::string(name));
}

double numeric(const Value &v) {
  if (!v.isNumber() || !std::isfinite(v.number)) invalid("expected finite number");
  return v.number;
}

std::size_t count(const Value &v, std::size_t maximum) {
  const double n = numeric(v);
  if (n < 0 || n >= 0x1p53 || n > static_cast<double>(maximum) || std::floor(n) != n)
    invalid("count out of range");
  return static_cast<std::size_t>(n);
}

std::string uri(const Value &v) {
  const auto s = v.str();
  if (s.empty() || s.size() > 16384 || std::ranges::any_of(s, [](unsigned char c){ return c < 32; }))
    invalid("invalid content URI");
  return std::string(s);
}

json::Document readJson(Bytes bytes, const Limits &limits) {
  if (bytes.empty() || bytes.size() > limits.jsonBytes) invalid("JSON size limit");
  // Bound the DOM's recursive pass even when nesting occurs inside ignored metadata.
  struct Container { std::size_t limit=SIZE_MAX, elements=0; bool metadata=false; };
  std::array<Container,192> stack{};
  std::size_t depth = 0, stringStart = 0;
  bool quoted=false, escaped=false, metadata=false;
  std::size_t nextLimit=SIZE_MAX;
  const std::string_view text(reinterpret_cast<const char *>(bytes.data()),bytes.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto c = static_cast<unsigned char>(text[i]);
    if (quoted) {
      if (c < 32) invalid("control character inside string");
      if (escaped) escaped = false;
      else if (c == '\\') escaped = true;
      else if (c == '"') {
        quoted = false;
        auto token = text.substr(stringStart,i-stringStart+1);
        std::string_view name=token.substr(1,token.size()-2);
        json::Document escapedName;
        if (token.size()<=128 && token.find('\\')!=token.npos) {
          escapedName=json::parseComplete(std::string(token));
          name=escapedName->str();
        }
        metadata=name=="properties" || name=="propertyTextures" || name=="propertyAttributes" ||
                 name=="3DTILES_batch_table_hierarchy" || name=="propertyTables" || name=="groups" || name=="featureIds";
        if (name=="children" || name=="contents" ||
            name=="propertyAttributes" || name=="propertyTextures" ||
            name=="contentAvailability" || name=="featureIds" || name=="propertyTables") nextLimit=limits.children;
        else nextLimit=metadata ? limits.metadataValues : SIZE_MAX;
      }
      continue;
    }
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ':') continue;
    if (depth && c!=']' && c!='}') {
      auto &n = stack[depth-1].elements;
      if (n == 0 || c == ',') ++n;
      if (n>stack[depth-1].limit) invalid("JSON container count limit");
    }
    if (c == '"') { quoted = true; stringStart = i; }
    else if (c == '{' || c == '[') {
      if (depth == stack.size()) invalid("JSON nesting limit");
      metadata=metadata || (depth && stack[depth-1].metadata);
      stack[depth++]={metadata ? std::min(nextLimit,limits.metadataValues) : nextLimit,0,metadata};
    } else if (c == '}' || c == ']') {
      if (!depth) invalid("unmatched JSON delimiter");
      --depth;
    }
    nextLimit=SIZE_MAX;
    metadata=false;
  }
  if (depth || quoted) invalid("incomplete JSON");
  return json::parseComplete(std::string(bytes.begin(), bytes.end()));
}

Matrix product(const Matrix &a, const Matrix &b) {
  Matrix result{};
  for (unsigned col = 0; col < 4; ++col)
    for (unsigned row = 0; row < 4; ++row) {
      for (unsigned k = 0; k < 4; ++k) result[4*col+row] += a[4*k+row] * b[4*col+k];
      if (!std::isfinite(result[4*col+row])) invalid("transform overflow");
    }
  return result;
}

Matrix translation(const SFVec3d &t) {
  Matrix m = identity;
  m[12] = t.x; m[13] = t.y; m[14] = t.z;
  return m;
}

SFVec3d point(const Matrix &m, const SFVec3d &v) {
  return {m[0]*v.x + m[4]*v.y + m[8]*v.z + m[12],
          m[1]*v.x + m[5]*v.y + m[9]*v.z + m[13],
          m[2]*v.x + m[6]*v.y + m[10]*v.z + m[14]};
}

Matrix relative(const Matrix &ecef, const runtime::geo::OriginFrame &origin) {
  Matrix local = ecef;
  for (int i = 0; i < 4; ++i) {
    SFVec3d v{ecef[i*4], ecef[i*4+1], ecef[i*4+2]};
    v = i == 3 ? origin.toWorldD(v) : origin.rotate(v);
    local[i*4] = v.x; local[i*4+1] = v.y; local[i*4+2] = v.z;
  }
  return local;
}

namespace {
double dot(const SFVec3d &a, const SFVec3d &b) {
  return a.x*b.x + a.y*b.y + a.z*b.z;
}
}

double Bound::distance(const SFVec3d &eye) const {
  const double x = std::abs(eye.x-center.x), y = std::abs(eye.y-center.y), z = std::abs(eye.z-center.z);
  if (radius >= 0) return std::max(0., std::hypot(x,y,z)-radius);
  if (orthogonal) {
    SFVec3d delta{eye.x-center.x,eye.y-center.y,eye.z-center.z};
    auto outside = [&](int axis) {
      return std::max(0.,std::abs(dot(delta,axes[axis]))/lengths[axis]-lengths[axis]);
    };
    return std::hypot(outside(0),outside(1),outside(2));
  }
  return std::hypot(std::max(0.,x-half.x), std::max(0.,y-half.y), std::max(0.,z-half.z));
}

bool Bound::visible(const runtime::Mat4 &clip) const {
  for (int axis = 0; axis < 3; ++axis) {
    for (int sign : {-1,1}) {
      auto plane = [&](int col) { return double(clip.m[col*4+3]) + sign*double(clip.m[col*4+axis]); };
      const double x = plane(0), y = plane(1), z = plane(2);
      const SFVec3d normal{x,y,z};
      const double extent = radius >= 0 ? radius * std::hypot(x,y,z)
          : std::abs(dot(normal,axes[0])) + std::abs(dot(normal,axes[1])) + std::abs(dot(normal,axes[2]));
      if (x*center.x + y*center.y + z*center.z + plane(3) < -extent) return false;
    }
  }
  return true;
}

namespace {
// An upper bound on the largest singular value, exact for orthogonal columns.
double scaleOf(const Matrix &m) {
  double largest = 0;
  for (int i = 0; i < 3; ++i) {
    double row = 0;
    for (int j = 0; j < 3; ++j)
      row += std::abs(m[4*i]*m[4*j] + m[4*i+1]*m[4*j+1] + m[4*i+2]*m[4*j+2]);
    largest = std::max(largest, row);
  }
  return std::sqrt(largest);
}

Bound box(const Matrix &axes) {
  auto extent = [&](int i) { return std::abs(axes[i])+std::abs(axes[4+i])+std::abs(axes[8+i]); };
  Bound b;
  b.center = {axes[12],axes[13],axes[14]};
  b.half = {extent(0),extent(1),extent(2)};
  b.orthogonal = true;
  for (int i = 0; i < 3; ++i) {
    b.axes[i] = {axes[4*i],axes[4*i+1],axes[4*i+2]};
    b.lengths[i] = std::hypot(axes[4*i],axes[4*i+1],axes[4*i+2]);
    if (b.lengths[i] == 0) b.orthogonal = false;
    for (int j = 0; j < i; ++j) {
      if (std::abs(dot(b.axes[i],b.axes[j])) > 1e-12*b.lengths[i]*b.lengths[j])
        b.orthogonal = false;
    }
  }
  return b;
}

Bound region(std::array<double,6> value, const runtime::geo::OriginFrame &origin) {
  auto [w,s,e,n,h0,h1] = value;
  constexpr double pi = std::numbers::pi;
  if (std::abs(w)>pi || std::abs(e)>pi || std::abs(s)>pi/2 || std::abs(n)>pi/2 ||
      s>n || h0>h1 || h0 < -6300000) invalid("invalid geographic region");
  if (e < w) e += 2*pi;
  SFVec3d lo{}, hi{};
  bool first = true;
  // At fixed height the extrema in ECEF occur on an edge, the equator,
  // or a quadrant meridian. Enclose the curved volume before rotating it.
  for (double lon : {w,e,-pi,-pi/2,0.,pi/2,pi,1.5*pi,2*pi,2.5*pi,3*pi}) {
    if (lon < w || lon > e) continue;
    for (double lat : {s,n,0.}) {
      if (lat < s || lat > n) continue;
      for (double h : {h0,h1}) {
        SFVec3d p;
        runtime::geo::builtinProjection().geodeticToGeocentric({},lat,lon,h,p);
        if (first) { lo = hi = p; first = false; }
        lo = {std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
        hi = {std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
      }
    }
  }
  Matrix m = translation({lo.x/2+hi.x/2,lo.y/2+hi.y/2,lo.z/2+hi.z/2});
  m[0]=hi.x/2-lo.x/2; m[5]=hi.y/2-lo.y/2; m[10]=hi.z/2-lo.z/2;
  return box(relative(m,origin));
}

Bound volume(const Value &v, const Matrix &local, const runtime::geo::OriginFrame &origin) {
  auto *r = v.member("region"), *b = v.member("box"), *s = v.member("sphere");
  if (bool(r)+bool(b)+bool(s) != 1) invalid("expected one bounding volume");
  if (r) return region(numbers<6>(*r),origin);
  if (s) {
    auto [x,y,z,radius] = numbers<4>(*s);
    if (radius < 0) invalid("negative radius");
    Bound result;
    result.center = point(local,{x,y,z});
    result.radius = radius*scaleOf(local);
    if (!std::isfinite(result.radius) || !std::isfinite(result.center.x) ||
        !std::isfinite(result.center.y) || !std::isfinite(result.center.z)) invalid("sphere overflow");
    return result;
  }
  auto a = numbers<12>(*b);
  Matrix axes = {a[3],a[4],a[5],0, a[6],a[7],a[8],0, a[9],a[10],a[11],0, a[0],a[1],a[2],1};
  return box(product(local, axes));
}

struct TreeReader {
  const Limits &limits;
  std::size_t &remaining;
  const runtime::geo::OriginFrame &origin;
  std::vector<Set> groups;
  std::unordered_map<std::string,std::size_t> groupNames;
  Set tilesetMetadata;
  MetadataBudget &metadataBudget;
  std::shared_ptr<const Value> schema;
  std::string schemaUri;

  Tile tile(const Value &v, std::size_t depth, const Matrix &parent, bool add) {
    if (depth >= limits.depth || depth >= 64 || !remaining) invalid("tile hierarchy limit");
    --remaining;
    Tile t;
    t.tilesetMetadata=tilesetMetadata;
    const auto *tileMetadata=v.member("metadata");
    t.metadata=entity(tileMetadata ? tileMetadata : metadataExtension(v),"tile",metadataBudget,schema.get());
    t.transform = parent;
    if (auto *tr = v.member("transform")) {
      const auto m = numbers<16>(*tr);
      if (m[3] || m[7] || m[11] || m[15] != 1) invalid("non-affine transform");
      t.transform = product(parent,m);
    }
    auto bound = [&](const Value &b) { return volume(b,relative(t.transform,origin),origin); };
    t.bound = bound(field(v,"boundingVolume"));
    if (auto *request = v.member("viewerRequestVolume")) t.requestVolume = bound(*request);
    const double error = numeric(field(v,"geometricError"));
    t.error = error * scaleOf(t.transform);
    if (error < 0 || !std::isfinite(t.error)) invalid("invalid geometric error");
    t.add = add;
    if (auto *r = v.member("refine")) {
      if (r->str() == "ADD" || r->str() == "add") t.add = true;
      else if (r->str() == "REPLACE" || r->str() == "replace") t.add = false;
      else invalid("unknown refinement");
    }
    auto content = [&](const Value &c) {
      Source source;
      auto *u = c.member("uri");
      source.uri = uri(u ? *u : field(c,"url"));
      auto *ext=metadataExtension(c);
      auto *g=c.member("group");
      if (!g && ext) g=ext->member("group");
      if (g) {
        if (g->isString()) {
          auto it=groupNames.find(std::string(g->str()));
          if (it==groupNames.end()) invalid("unknown metadata group");
          source.group=it->second;
        } else source.group=count(*g,groups.size());
        if (*source.group>=groups.size()) invalid("group index out of range");
        source.groupMetadata=groups[*source.group];
      }
      source.metadata=entity(c.member("metadata") ? c.member("metadata") : ext,"content",metadataBudget,schema.get());
      if (auto *b = c.member("boundingVolume")) source.bound = bound(*b);
      t.sources.push_back(std::move(source));
    };
    auto *single = v.member("content");
    if (single) content(*single);
    if (auto *many = v.member("contents")) {
      if (single || !many->isArray() || many->array().empty() || many->array().size()>limits.children)
        invalid("invalid contents array");
      for (const auto &c : many->array()) content(c);
    }
    if (auto *implicit = v.member("implicitTiling")) {
      if (v.member("children")) invalid("implicit root with explicit children");
      auto spec = std::make_shared<Implicit>();
      auto scheme = field(*implicit,"subdivisionScheme").str();
      if (scheme != "OCTREE" && scheme != "QUADTREE") invalid("unknown subdivision scheme");
      spec->branches = scheme == "OCTREE" ? 8 : 4;
      spec->levels = count(field(*implicit,"availableLevels"),std::min<std::size_t>(64,limits.depth)-depth);
      spec->subtreeLevels = count(field(*implicit,"subtreeLevels"),64);
      if (!spec->levels || !spec->subtreeLevels) invalid("empty implicit hierarchy");
      std::size_t nodes, leaves;
      subtreeDimensions(*spec,nodes,leaves,limits);
      const auto &bv = field(v,"boundingVolume");
      if (auto *r = bv.member("region")) spec->region = numbers<6>(*r);
      else if (bv.member("box")) spec->box = t.bound;
      else invalid("implicit tiling requires a region or box");
      spec->schema=schema;
      spec->schemaUri=schemaUri;
      spec->contents = std::move(t.sources);
      for (const auto &src : spec->contents) {
        if (src.bound) invalid("implicit content bounding volume");
        expandUri(src.uri,{},spec->branches);
      }
      spec->subtreeUri = uri(field(field(*implicit,"subtrees"),"uri"));
      Source source;
      source.uri = expandUri(spec->subtreeUri,{},spec->branches);
      t.sources = {std::move(source)};
      t.implicit = std::move(spec);
    }
    if (auto *children = v.member("children")) {
      auto n = children->array().size();
      if (!children->isArray() || n > limits.children || n > remaining) invalid("tile child limit");
      t.children.reserve(n);
      for (const auto &c : children->array()) t.children.push_back(tile(c,depth+1,t.transform,t.add));
    }
    return t;
  }
};
} // namespace

Bound implicitBound(const Implicit &spec, Address a, const runtime::geo::OriginFrame &origin) {
  const double divisions = std::ldexp(1.,a.level);
  if (spec.region) {
    auto r = *spec.region;
    constexpr double pi = std::numbers::pi;
    double east = r[2] < r[0] ? r[2]+2*pi : r[2];
    auto split = [&](unsigned low, unsigned high, double end, std::uint64_t index) {
      const double start = r[low];
      r[low] = std::lerp(start,end,double(index)/divisions);
      r[high] = std::lerp(start,end,(double(index)+1)/divisions);
    };
    split(0,2,east,a.x);
    if (r[0]>pi) r[0]-=2*pi;
    if (r[2]>pi) r[2]-=2*pi;
    split(1,3,r[3],a.y);
    if (spec.branches==8) split(4,5,r[5],a.z);
    return region(r,origin);
  }
  Matrix m = translation(spec.box.center);
  const std::array indices{a.x,a.y,a.z};
  for (unsigned i=0;i<3;++i) {
    const auto &axis = spec.box.axes[i];
    const double scale = i==2 && spec.branches==4 ? 1 : 1/divisions;
    const double offset = (2*double(indices[i])+1)*scale-1;
    m[4*i]=axis.x*scale; m[4*i+1]=axis.y*scale; m[4*i+2]=axis.z*scale;
    m[12]+=axis.x*offset; m[13]+=axis.y*offset; m[14]+=axis.z*offset;
  }
  return box(m);
}

Tile readTree(const Value &doc, const Limits &limits, std::size_t depth,
              std::size_t &remaining, const Matrix &parent, const runtime::geo::OriginFrame &origin,
              std::shared_ptr<const Value> schema, std::size_t *metadataBytes) {
  const auto version = field(field(doc,"asset"),"version").str();
  if (version != "1.0" && version != "1.1") invalid("unsupported tileset version");
  if (auto *r = doc.member("extensionsRequired")) {
    if (!r->isArray()) invalid("invalid required extensions");
    for (const auto &ext:r->array())
      if (ext.str()!="3DTILES_metadata" && ext.str()!="3DTILES_batch_table_hierarchy") invalid("unsupported required tileset extension");
  }
  if (numeric(field(doc,"geometricError")) < 0) invalid("negative tileset error");
  auto *ext=metadataExtension(doc);
  auto *meta=doc.member("metadata");
  if (!meta && ext) meta=ext->member("tileset");
  MetadataBudget budget{limits.metadataValues,limits.residentBytes};
  const auto *schemaUri=doc.member("schemaUri");
  if (!schemaUri && ext) schemaUri=ext->member("schemaUri");
  TreeReader reader{limits,remaining,origin,{},{},entity(meta,"tileset",budget,schema.get()),budget,std::move(schema),
                    schemaUri ? uri(*schemaUri) : ""};
  if (auto *groups=doc.member("groups")) {
    if (!groups->isArray() || groups->array().size()>limits.metadataValues) invalid("invalid groups");
    budget.consume(groups->array().size(),sizeof(Set));
    for (const auto &g:groups->array()) reader.groups.push_back(entity(&g,"group",budget,reader.schema.get()));
  } else if (auto *groups=ext ? ext->member("groups") : nullptr) {
    if (!groups->isObject() || groups->object().size()>limits.metadataValues) invalid("invalid groups");
    for (const auto &[name,g]:groups->object()) {
      budget.consume(name.size()+1,1);
      reader.groupNames.emplace(name,reader.groups.size());
      reader.groups.push_back(entity(&g,"group",budget,reader.schema.get()));
    }
  }
  auto root=reader.tile(field(doc,"root"),depth,parent,false);
  if (metadataBytes) *metadataBytes=limits.residentBytes-budget.bytes;
  return root;
}

} // namespace x3d::tiles::detail
