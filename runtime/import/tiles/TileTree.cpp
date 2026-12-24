#include "Metadata.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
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

SFVec3d combine(double s, const SFVec3d &a, double t, const SFVec3d &b) {
  return {s*a.x+t*b.x, s*a.y+t*b.y, s*a.z+t*b.z};
}

// The three-argument std::hypot of libc++ before LLVM 19 squares its arguments,
// which overflows or underflows at extreme scales.
double norm(double x, double y, double z) {
  return std::hypot(std::hypot(x,y),z);
}

double length(const SFVec3d &v) {
  return norm(v.x,v.y,v.z);
}

SFVec3d unit(const SFVec3d &v, double n) {
  if (n == 0) return {};
  return {v.x/n,v.y/n,v.z/n};
}

// A request volume uses exact zero for membership. Projections onto a
// boundary (in particular a collapsed axis) can leave a roundoff residual.
double boundaryDistance(double distance, double scale) {
  return std::isfinite(scale) && distance <= 4*std::numeric_limits<double>::epsilon()*scale
      ? 0 : distance;
}

Bound box(const Matrix &axes) {
  Box b;
  b.center = {axes[12],axes[13],axes[14]};
  for (int i = 0; i < 3; ++i) {
    b.axes[i] = {axes[4*i],axes[4*i+1],axes[4*i+2]};
    b.lengths[i] = length(b.axes[i]);
    if (b.lengths[i] == 0) b.orthogonal = false;
    for (int j = 0; j < i; ++j)
      if (dot(unit(b.axes[i],b.lengths[i]),b.axes[j]) != 0) b.orthogonal = false;
  }
  return {b};
}

double distanceTo(const Box &box, const SFVec3d &eye) {
  const auto p = combine(1,eye,-1,box.center);
  const auto &axes = box.axes;
  std::array<SFVec3d,3> direction;
  for (int i=0; i<3; ++i) direction[i] = unit(axes[i],box.lengths[i]);
  if (box.orthogonal) {
    auto outside = [&](int i) {
      return std::max(0.,std::abs(dot(p,direction[i]))-box.lengths[i]);
    };
    return boundaryDistance(norm(outside(0),outside(1),outside(2)),length(p));
  }

  // A closest point outside a full-rank box lies on a face. For a singular
  // map the faces cover the entire image: move along the kernel until a
  // coefficient reaches +/-1. Test face interiors and all twelve closed edges.
  bool inside = true;
  // The centre is always feasible, including when all three axes coincide.
  const double toCenter = length(p);
  double best = toCenter;
  for (int i=0; i<3; ++i) {
    const int j = (i+1)%3;
    const auto &a = direction[i], &b = direction[j], &c = axes[(i+2)%3];
    const auto normal = cross(a,b);
    const double sine = length(normal);
    const auto n = unit(normal,sine);
    const double thickness = std::abs(dot(n,c));
    if (thickness == 0 || std::abs(dot(n,p)) > thickness) inside = false;
    for (double sign : {-1.,1.}) {
      const auto q = combine(1,p,-sign,c);
      if (sine > 0) {
        // The two in-plane dual vectors ignore the normal component of q.
        if (std::abs(dot(q,cross(b,n))) <= sine*box.lengths[i] &&
            std::abs(dot(q,cross(n,a))) <= sine*box.lengths[j])
          best = std::min(best,std::abs(dot(q,n)));
      }
      for (double side : {-1.,1.}) {
        const auto d = combine(1,q,-side,axes[j]);
        // The cross product gives the perpendicular distance without
        // subtracting nearly equal projections along a collapsed edge.
        const double along = dot(d,a);
        const double gap = std::abs(along) < box.lengths[i] ? length(cross(d,a))
            : length(combine(1,d,-std::copysign(1.,along),axes[i]));
        best = std::min(best,gap);
      }
    }
  }
  return inside ? 0 : boundaryDistance(best,toCenter);
}

double support(const Box &box, const SFVec3d &normal) {
  return dot(normal,box.center) + std::abs(dot(normal,box.axes[0]))
      + std::abs(dot(normal,box.axes[1])) + std::abs(dot(normal,box.axes[2]));
}

// One-sided Jacobi SVD. Orthogonalize the rows of the linear map with
// plane rotations, retaining the world directions even for zero radii.
// The row lengths are the semiaxes of the transformed unit ball.
Ellipsoid principalAxes(const Matrix &m) {
  Ellipsoid result;
  auto &directions = result.directions;
  directions = {{{1,0,0},{0,1,0},{0,0,1}}};
  std::array<SFVec3d,3> rows;
  double scale = 0;
  for (int i=0; i<3; ++i) {
    rows[i] = {m[i],m[i+4],m[i+8]};
    scale = std::max({scale,std::abs(m[i]),std::abs(m[i+4]),std::abs(m[i+8])});
  }
  if (scale == 0) return result;
  // Keep the pairwise dot products in range without changing directions.
  for (auto &row : rows) row = {row.x/scale,row.y/scale,row.z/scale};
  for (int sweep=0; sweep<12; ++sweep) {
    bool changed = false;
    for (int i=0; i<3; ++i) {
      for (int j=i+1; j<3; ++j) {
        const double a = dot(rows[i],rows[i]), b = dot(rows[j],rows[j]);
        const double d = dot(rows[i],rows[j]);
        if (std::abs(d) <= std::numeric_limits<double>::epsilon()*std::sqrt(a)*std::sqrt(b)) continue;
        const double diff = (a-b)/2;
        const double t = d/(diff+std::copysign(std::hypot(diff,d),diff));
        const double c = 1/std::hypot(1.,t), s = t*c;
        for (auto *basis : {&rows,&directions}) {
          const auto x = (*basis)[i], y = (*basis)[j];
          (*basis)[i] = combine(c,x,s,y);
          (*basis)[j] = combine(c,y,-s,x);
        }
        changed = true;
      }
    }
    if (!changed) break;
  }
  for (int i=0; i<3; ++i) result.radii[i] = scale*length(rows[i]);
  return result;
}

double scaleOf(const Matrix &m) {
  return std::ranges::max(principalAxes(m).radii);
}

double distanceTo(const Ellipsoid &e, const SFVec3d &eye) {
  const auto delta = combine(1,eye,-1,e.center);
  const auto &r = e.radii;
  if (r[0] == r[1] && r[1] == r[2]) return std::max(0.,length(delta)-r[0]);

  // In principal coordinates project onto sum((x_i/r_i)^2) <= 1.
  // Collapsed coordinates contribute their full distance even when the
  // projection falls inside the remaining disk or segment.
  std::array<double,3> p{}, ratio{};
  double perpendicular = 0;
  for (int i=0; i<3; ++i) {
    p[i] = std::abs(dot(delta,e.directions[i]));
    if (r[i] == 0) perpendicular = std::hypot(perpendicular,p[i]);
    else ratio[i] = p[i]/r[i];
  }
  if (norm(ratio[0],ratio[1],ratio[2]) <= 1)
    return boundaryDistance(perpendicular,length(delta));

  // Outside, x_i/r_i = r_i*p_i/(r_i^2 + lambda). Its norm decreases
  // monotonically to one for lambda in [0, |r*p|]. Bisect geometrically
  // across widely separated scales, then linearly down to roundoff.
  // Scale before multiplying so that squared distances stay representable.
  const double scale = std::max(std::ranges::max(r),std::ranges::max(p));
  std::array<double,3> squared{}, product{};
  double smallest = 1;
  for (int i=0; i<3; ++i) {
    const double radius = r[i]/scale;
    squared[i] = radius*radius;
    product[i] = radius*(p[i]/scale);
    if (squared[i] > 0) smallest = std::min(smallest,squared[i]);
  }
  double low = 0, high = norm(product[0],product[1],product[2]);
  if (high == 0) return length(delta);
  for (int step=0; step<80; ++step) {
    const double base = std::max(smallest,low);
    const double mid = high > 2*base ? std::sqrt(base)*std::sqrt(high) : std::midpoint(low,high);
    if (mid == low || mid == high) break;
    double norm2 = 0;
    for (int i=0; i<3; ++i) {
      const double t = product[i]/(squared[i]+mid);
      norm2 += t*t;
    }
    if (norm2 > 1) low = mid;
    else high = mid;
  }
  for (int i=0; i<3; ++i) p[i] *= high/(squared[i]+high);
  return boundaryDistance(norm(p[0],p[1],p[2]),length(delta));
}

double support(const Ellipsoid &e, const SFVec3d &normal) {
  auto axis = [&](int i) { return e.radii[i]*dot(normal,e.directions[i]); };
  return dot(normal,e.center) + norm(axis(0),axis(1),axis(2));
}

// Regions are absolute ECEF coordinates, independent of the tile transform.
SFVec3d unrotate(const runtime::geo::OriginFrame &origin, const SFVec3d &v) {
  if (!origin.rotateYUp) return v;
  const auto &b = origin.basis;
  return combine(1,combine(v.x,b.east,v.y,b.up),v.z,b.south);
}

struct Meridian {
  double along, across;
};

// Every point in the supported height range has nonnegative cylindrical
// radius. Maximizing the horizontal dot product therefore chooses the same
// longitude for every latitude and height, for both distance and support.
Meridian nearestMeridian(const Region &region, const SFVec3d &p) {
  const auto &r = region.limits;
  const double w = r[0], e = r[2], lon = std::atan2(p.y,p.x);
  if (w <= e ? (w <= lon && lon <= e) : (w <= lon || lon <= e))
    return {std::hypot(p.x,p.y),0};
  // Compare angles directly. For a narrow gap between the two meridians
  // both cosines can round to one even when the eye is closer to the east.
  auto gap = [&](double angle) { return std::abs(std::remainder(lon-angle,2*std::numbers::pi)); };
  const double angle = gap(w) <= gap(e) ? w : e;
  const double c = std::cos(angle), s = std::sin(angle);
  return {p.x*c+p.y*s,p.y*c-p.x*s};
}

double distanceTo(const Region &region, const SFVec3d &eye) {
  const auto p = combine(1,region.origin.origin,1,unrotate(region.origin,eye));
  const Meridian meridian = nearestMeridian(region,p);
  const double u = meridian.along, v = meridian.across;
  const double z = p.z;
  const auto &r = region.limits;
  const runtime::geo::Ellipsoid earth;
  const double e2 = earth.e2(), k = earth.a*e2;

  // At latitude phi, project onto the ellipsoid normal and clamp height.
  // The other component is tangent to the meridian. The derivative of
  // squared distance has the sign of -tangent, since the meridional radius
  // of curvature plus any permitted height is positive.
  auto tangent = [&](double phi) {
    const double s = std::sin(phi);
    return (z+k*s/std::sqrt(1-e2*s*s))*std::cos(phi)-u*s;
  };
  auto heightGap = [&](double phi) {
    const double s = std::sin(phi);
    const double height = u*std::cos(phi)+z*s-earth.a*std::sqrt(1-e2*s*s);
    return height-std::clamp(height,r[4],r[5]);
  };
  double best = std::min(std::hypot(tangent(r[1]),heightGap(r[1])),
                         std::hypot(tangent(r[3]),heightGap(r[3])));

  // With t = tan(phi), -tangent/cos(phi) = u*t-z-k*t/sqrt(1+(1-e2)*t^2).
  // Only increasing roots can minimize distance. Deep inside the ellipsoid
  // there can be two, separated by a decreasing interval around the equator.
  auto minimum = [&](double lo, double hi) {
    if (lo >= hi || tangent(lo) <= 0 || tangent(hi) >= 0) return;
    for (int step=0; step<64; ++step) {
      const double mid = std::midpoint(lo,hi);
      if (mid == lo || mid == hi) break;
      if (tangent(mid) > 0) lo = mid;
      else hi = mid;
    }
    best = std::min(best,std::abs(heightGap(std::midpoint(lo,hi))));
  };
  if (u >= k) minimum(r[1],r[3]);
  else if (u > 0) {
    const double t = std::cbrt(k/u);
    const double turn = std::atan(std::sqrt((t*t-1)/(1-e2)));
    minimum(r[1],std::min(r[3],-turn));
    minimum(std::max(r[1],turn),r[3]);
  }
  return boundaryDistance(std::hypot(v,best),std::max({earth.a,std::abs(u),std::abs(z)}));
}

double support(const Region &region, const SFVec3d &normal) {
  const auto n = unrotate(region.origin,normal);
  const double u = nearestMeridian(region,n).along;
  const auto &r = region.limits;
  const runtime::geo::Ellipsoid earth;
  auto at = [&](double phi) {
    const double c = std::cos(phi), s = std::sin(phi);
    const double radius = earth.a/std::sqrt(1-earth.e2()*s*s);
    const double h = u*c+n.z*s > 0 ? r[5] : r[4];
    return u*(radius+h)*c+n.z*(radius*(1-earth.e2())+h)*s;
  };
  // At either height an interior maximum has its normal parallel to n
  // projected into this meridian. Otherwise it lies on a latitude limit.
  const double phi = std::atan2(n.z,u);
  double best = std::max(at(r[1]),at(r[3]));
  if (r[1] < phi && phi < r[3]) best = std::max(best,at(phi));
  return best-dot(n,region.origin.origin);
}
} // namespace

double Bound::distance(const SFVec3d &eye) const {
  return std::visit([&](const auto &v) { return distanceTo(v,eye); },shape);
}

bool Bound::visible(const runtime::Mat4 &clip, runtime::ClipDepth depth) const {
  for (int axis = 0; axis < 3; ++axis) {
    for (int sign : {-1,1}) {
      const bool lowerZ = axis == 2 && sign == 1 && depth == runtime::ClipDepth::ZeroToOne;
      auto plane = [&](int col) {
        return (lowerZ ? 0.0 : double(clip.m[col*4+3])) + sign*double(clip.m[col*4+axis]);
      };
      const SFVec3d normal{plane(0),plane(1),plane(2)};
      const double farthest = std::visit([&](const auto &v) { return support(v,normal); },shape);
      if (farthest+plane(3) < 0) return false;
    }
  }
  return true;
}

namespace {
Bound region(std::array<double,6> value, const runtime::geo::OriginFrame &origin) {
  auto [w,s,e,n,h0,h1] = value;
  constexpr double pi = std::numbers::pi;
  if (std::abs(w)>pi || std::abs(e)>pi || std::abs(s)>pi/2 || std::abs(n)>pi/2 ||
      s>n || h0>h1 || h0 < -6300000) invalid("invalid geographic region");
  return {Region{value,origin}};
}

Bound volume(const Value &v, const Matrix &local, const runtime::geo::OriginFrame &origin) {
  auto *r = v.member("region"), *b = v.member("box"), *s = v.member("sphere");
  if (bool(r)+bool(b)+bool(s) != 1) invalid("expected one bounding volume");
  if (r) return region(numbers<6>(*r),origin);
  if (s) {
    auto [x,y,z,radius] = numbers<4>(*s);
    if (radius < 0) invalid("negative radius");
    auto result = principalAxes(local);
    result.center = point(local,{x,y,z});
    for (double &r : result.radii) {
      r *= radius;
      if (!std::isfinite(r)) invalid("sphere overflow");
    }
    if (!std::isfinite(result.center.x) || !std::isfinite(result.center.y) ||
        !std::isfinite(result.center.z)) invalid("sphere overflow");
    return {result};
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
  MemberIndex &index;

  // inheritedError stands in for a missing geometricError. 3D Tiles requires the
  // property; exporters leave it out, and other readers take the parent's.
  Tile tile(const Value &v, std::size_t depth, const Matrix &parent, bool add, double inheritedError) {
    if (depth >= limits.depth || depth >= 64) invalid("tile hierarchy limit");
    if (!remaining) throw BudgetExceeded("tile hierarchy limit");
    --remaining;
    Tile t;
    t.tilesetMetadata=tilesetMetadata;
    const auto *tileMetadata=v.member("metadata");
    t.metadata=entity(tileMetadata ? tileMetadata : metadataExtension(v),"tile",metadataBudget,schema.get(),index);
    t.transform = parent;
    if (auto *tr = v.member("transform"); tr && !tr->isNull()) {
      const auto m = numbers<16>(*tr);
      if (m[3] || m[7] || m[11] || m[15] != 1) invalid("non-affine transform");
      t.transform = product(parent,m);
    }
    auto bound = [&](const Value &b) { return volume(b,relative(t.transform,origin),origin); };
    auto shared = [&](const Value &b) {
      metadataBudget.charge(sizeof(Bound));
      return std::make_shared<const Bound>(bound(b));
    };
    t.bound = bound(field(v,"boundingVolume"));
    if (auto *request = v.member("viewerRequestVolume")) t.requestVolume = shared(*request);
    const auto *authoredError = v.member("geometricError");
    const double error = authoredError ? numeric(*authoredError) : inheritedError;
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
      metadataBudget.charge(sizeof(Source)+source.uri.size());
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
      source.metadata=entity(c.member("metadata") ? c.member("metadata") : ext,"content",metadataBudget,schema.get(),index);
      // A bound that holds only extensions leaves the tile's own in charge.
      if (auto *b = c.member("boundingVolume"); b && (b->member("box") || b->member("region") || b->member("sphere")))
        source.bound = shared(*b);
      t.sources.push_back(std::move(source));
    };
    auto *single = v.member("content");
    if (single && single->isNull()) single = nullptr;
    if (single) content(*single);
    if (auto *many = v.member("contents")) {
      if (single || !many->isArray() || many->array().empty() || many->array().size()>limits.children)
        invalid("invalid contents array");
      for (const auto &c : many->array()) content(c);
    }
    if (auto *implicit = v.member("implicitTiling")) {
      if (v.member("children")) invalid("implicit root with explicit children");
      auto spec = std::make_shared<Implicit>();
      metadataBudget.charge(sizeof(Implicit)+schemaUri.size());
      auto scheme = field(*implicit,"subdivisionScheme").str();
      if (scheme != "OCTREE" && scheme != "QUADTREE") invalid("unknown subdivision scheme");
      spec->branches = scheme == "OCTREE" ? 8 : 4;
      spec->levels = static_cast<unsigned>(count(field(*implicit,"availableLevels"),std::min<std::size_t>(64,limits.depth)-depth));
      spec->subtreeLevels = static_cast<unsigned>(count(field(*implicit,"subtreeLevels"),64));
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
      metadataBudget.charge(sizeof(Source)+spec->subtreeUri.size()+source.uri.size());
      t.sources = {std::move(source)};
      t.implicit = std::move(spec);
    }
    if (auto *children = v.member("children")) {
      auto n = children->array().size();
      if (!children->isArray() || n > limits.children) invalid("tile child limit");
      if (n > remaining) throw BudgetExceeded("tile child limit");
      t.children.reserve(n);
      for (const auto &c : children->array()) t.children.push_back(tile(c,depth+1,t.transform,t.add,error));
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
  const auto &root = std::get<Box>(spec.box.shape);
  Matrix m = translation(root.center);
  const std::array indices{a.x,a.y,a.z};
  for (unsigned i=0;i<3;++i) {
    const auto &axis = root.axes[i];
    const double scale = i==2 && spec.branches==4 ? 1 : 1/divisions;
    const double offset = (2*double(indices[i])+1)*scale-1;
    m[4*i]=axis.x*scale; m[4*i+1]=axis.y*scale; m[4*i+2]=axis.z*scale;
    m[12]+=axis.x*offset; m[13]+=axis.y*offset; m[14]+=axis.z*offset;
  }
  return box(m);
}

Matrix legacyUpAxis(const Value &doc) {
  const auto *asset = doc.member("asset");
  const auto *axis = asset ? asset->member("gltfUpAxis") : nullptr;
  if (!axis || !axis->isString() || axis->str()=="Y" || axis->str()=="y") return identity;
  if (axis->str()=="Z" || axis->str()=="z") return {1,0,0,0, 0,0,-1,0, 0,1,0,0, 0,0,0,1};
  if (axis->str()=="X" || axis->str()=="x") return {0,1,0,0, 0,0,-1,0, -1,0,0,0, 0,0,0,1};
  invalid("unknown glTF up axis");
}

Tile readTree(const Value &doc, const Limits &limits, std::size_t depth,
              std::size_t &remaining, const Matrix &parent, const runtime::geo::OriginFrame &origin,
              std::shared_ptr<const Value> schema, std::size_t *hierarchyBytes, bool *entities) {
  const auto version = field(field(doc,"asset"),"version").str();
  if (version != "1.0" && version != "1.1") invalid("unsupported tileset version");
  if (auto *r = doc.member("extensionsRequired")) {
    if (!r->isArray()) invalid("invalid required extensions");
    for (const auto &ext:r->array())
      if (ext.str()!="3DTILES_metadata" && ext.str()!="3DTILES_batch_table_hierarchy" &&
          ext.str()!="3DTILES_content_gltf") invalid("unsupported required tileset extension");
  }
  // The tileset's own error matters only to a root tile without one.
  const auto *authoredError = doc.member("geometricError");
  const double error = authoredError ? numeric(*authoredError) : 0;
  if (error < 0) invalid("negative tileset error");
  auto *ext=metadataExtension(doc);
  auto *meta=doc.member("metadata");
  if (!meta && ext) meta=ext->member("tileset");
  MetadataBudget budget{limits.metadataValues,limits.residentBytes};
  MemberIndex index;
  const auto *schemaUri=doc.member("schemaUri");
  if (!schemaUri && ext) schemaUri=ext->member("schemaUri");
  TreeReader reader{limits,remaining,origin,{},{},entity(meta,"tileset",budget,schema.get(),index),budget,std::move(schema),
                    schemaUri ? uri(*schemaUri) : "",index};
  if (auto *groups=doc.member("groups")) {
    if (!groups->isArray() || groups->array().size()>limits.metadataValues) invalid("invalid groups");
    budget.consume(groups->array().size(),sizeof(Set));
    for (const auto &g:groups->array()) reader.groups.push_back(entity(&g,"group",budget,reader.schema.get(),index));
  } else if (auto *groups=ext ? ext->member("groups") : nullptr) {
    if (!groups->isObject() || groups->object().size()>limits.metadataValues) invalid("invalid groups");
    for (const auto &[name,g]:groups->object()) {
      budget.consume(name.size()+1,1);
      reader.groupNames.emplace(name,reader.groups.size());
      reader.groups.push_back(entity(&g,"group",budget,reader.schema.get(),index));
    }
  }
  auto root=reader.tile(field(doc,"root"),depth,parent,false,error);
  if (hierarchyBytes) *hierarchyBytes=limits.residentBytes-budget.bytes;
  if (entities) *entities=budget.values!=limits.metadataValues;
  return root;
}

} // namespace x3d::tiles::detail

namespace x3d::tiles {

Frame frameOf(std::span<const std::uint8_t> json, const Limits &limits) {
  using namespace detail;
  namespace geo = runtime::geo;
  const auto doc = readJson(json,limits);
  const auto &root = field(*doc,"root");
  Matrix transform = identity;
  if (auto *t = root.member("transform"); t && !t->isNull()) transform = numbers<16>(*t);
  const Bound bound = volume(field(root,"boundingVolume"),transform,{});
  const auto &projection = geo::builtinProjection();

  SFVec3d center{};
  double radius = 0;
  if (const auto *r = std::get_if<Region>(&bound.shape)) {
    const auto [w,s,e,n,low,high] = r->limits;
    constexpr double pi = std::numbers::pi, earth = 6378137;
    // West above east crosses the antimeridian.
    const double span = e>=w ? e-w : e-w+2*pi;
    const double latitude = (s+n)/2;
    if (!projection.geodeticToGeocentric(geo::Ellipsoid{},latitude,std::remainder(w+span/2,2*pi),(low+high)/2,center))
      invalid("invalid geographic region");
    radius = norm(span*earth*std::cos(latitude),(n-s)*earth,high-low)/2;
  } else if (const auto *b = std::get_if<Box>(&bound.shape)) {
    center = b->center;
    radius = norm(b->lengths[0],b->lengths[1],b->lengths[2]);
  } else {
    const auto &sphere = std::get<Ellipsoid>(bound.shape);
    center = sphere.center;
    radius = *std::ranges::max_element(sphere.radii);
  }

  Frame frame;
  frame.origin.rotateYUp = true;
  frame.origin.basis = {{1,0,0},{0,0,1},{0,-1,0}};
  constexpr double near = 1e6; // of the earth's centre, in metres
  if (length(center) > near) {
    const SFVec3d placed{transform[12],transform[13],transform[14]};
    frame.origin.origin = length(placed) > near ? placed : center;
    double latitude, longitude, height;
    if (!projection.geocentricToGeodetic(geo::Ellipsoid{},frame.origin.origin,latitude,longitude,height))
      invalid("invalid earth-fixed position");
    frame.origin.basis = geo::localBasis(latitude,longitude);
  }
  frame.center = frame.origin.toWorld(center);
  frame.radius = static_cast<float>(radius);
  return frame;
}

} // namespace x3d::tiles
