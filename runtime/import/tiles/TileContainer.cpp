#include "Metadata.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace x3d::tiles::detail {
namespace {

std::uint32_t word(Bytes b, std::size_t at) {
  if (at > b.size() || b.size()-at < 4) invalid("short binary header");
  return std::uint32_t(b[at]) | std::uint32_t(b[at+1]) << 8 |
         std::uint32_t(b[at+2]) << 16 | std::uint32_t(b[at+3]) << 24;
}

Bytes take(Bytes &b, std::size_t n) {
  if (n > b.size()) invalid("section exceeds container length");
  auto result = b.first(n);
  b = b.subspan(n);
  return result;
}

std::string_view magic(Bytes b) {
  return b.size() < 4 ? std::string_view{} :
      std::string_view(reinterpret_cast<const char *>(b.data()),4);
}

double scalar(Bytes b, std::size_t i) {
  const auto f = std::bit_cast<float>(word(b,i*4));
  if (!std::isfinite(f)) invalid("nonfinite feature attribute");
  return f;
}
unsigned shortValue(Bytes b, std::size_t i) {
  return b[2*i] | (unsigned(b[2*i+1]) << 8);
}

struct Table {
  const Value &json;
  Bytes binary;
  std::size_t n;

  Bytes attribute(std::string_view name, unsigned stride, std::size_t elements) const {
    const auto *desc = json.member(name);
    if (!desc) return {};
    const auto offset = count(field(*desc,"byteOffset"),binary.size());
    if (elements > (binary.size()-offset)/stride) invalid("feature attribute exceeds section");
    return binary.subspan(offset,elements*stride);
  }
  Bytes attribute(std::string_view name, unsigned stride) const { return attribute(name,stride,n); }

  std::size_t cardinality(std::string_view name, std::size_t maximum) const {
    const auto &v = field(json,name);
    if (v.isNumber()) return count(v,maximum);
    const auto n = word(attribute(name,4,1),0);
    if (n > maximum) invalid("binary feature count out of range");
    return n;
  }

  SFVec3d global(std::string_view name) const {
    const auto &v = field(json,name);
    if (v.isArray()) {
      auto [x,y,z] = numbers<3>(v);
      return {x,y,z};
    }
    const auto b = attribute(name,12,1);
    return {scalar(b,0),scalar(b,1),scalar(b,2)};
  }
};

SFVec3d triple(Bytes b, std::size_t i) {
  return {scalar(b,i*3),scalar(b,i*3+1),scalar(b,i*3+2)};
}

struct Positions {
  Bytes direct, quantized;
  SFVec3d offset{}, scale{};
  explicit Positions(const Table &t)
      : direct(t.attribute("POSITION",12)), quantized(t.attribute("POSITION_QUANTIZED",6)) {
    if (direct.empty() == quantized.empty()) invalid("expected one position attribute");
    if (!quantized.empty()) {
      offset = t.global("QUANTIZED_VOLUME_OFFSET");
      scale = t.global("QUANTIZED_VOLUME_SCALE");
    }
  }
  SFVec3d operator[](std::size_t i) const {
    if (!direct.empty()) return triple(direct,i);
    auto q = [&](int k) { return shortValue(quantized,i*3+k)/65535.; };
    return {offset.x + scale.x*q(0), offset.y + scale.y*q(1), offset.z + scale.z*q(2)};
  }
};

SFVec3d unit(SFVec3d v) {
  const double len = std::hypot(v.x,v.y,v.z);
  if (len < 1e-12 || !std::isfinite(len)) invalid("invalid orientation");
  return {v.x/len,v.y/len,v.z/len};
}
SFVec3d cross(SFVec3d a, SFVec3d b) {
  return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
SFVec3d oct(double x, double y, double max) {
  x = 2*x/max-1; y = 2*y/max-1;
  double z = 1-std::abs(x)-std::abs(y);
  if (z < 0) {
    double oldX = x;
    x = std::copysign(1-std::abs(y),x);
    y = std::copysign(1-std::abs(oldX),y);
  }
  return unit({x,y,z});
}

core::SFVec3f narrow(SFVec3d v) {
  if (std::max({std::abs(v.x),std::abs(v.y),std::abs(v.z)}) > std::numeric_limits<float>::max())
    invalid("point exceeds local coordinate range");
  return {static_cast<float>(v.x),static_cast<float>(v.y),static_cast<float>(v.z)};
}

void points(Part &p, const Table &t) {
  Positions pos(t);
  auto normals = t.attribute("NORMAL",12), octets = t.attribute("NORMAL_OCT16P",2);
  auto rgb = t.attribute("RGB",3), rgba = t.attribute("RGBA",4), packed = t.attribute("RGB565",2);
  std::optional<core::SFColorRGBA> constant;
  if (const auto *v = t.json.member("CONSTANT_RGBA")) {
    if (!v->isArray() || v->array().size()!=4) invalid("invalid constant RGBA");
    auto c = [&](int k){ return static_cast<float>(count(v->at(k),255))/255.f; };
    constant = {c(0),c(1),c(2),c(3)};
  }
  p.pointCloud = true;
  p.positions.reserve(t.n);
  if (!normals.empty() || !octets.empty()) p.normals.reserve(t.n);
  if (!rgb.empty() || !rgba.empty() || !packed.empty() || constant) p.colors.reserve(t.n);
  for (std::size_t i = 0; i < t.n; ++i) {
    p.positions.push_back(narrow(pos[i]));
    if (!normals.empty()) p.normals.push_back(narrow(triple(normals,i)));
    else if (!octets.empty()) p.normals.push_back(narrow(oct(octets[2*i],octets[2*i+1],255)));
    if (!rgba.empty() || !rgb.empty()) {
      auto b = !rgba.empty() ? rgba.subspan(i*4,4) : rgb.subspan(i*3,3);
      p.colors.push_back({b[0]/255.f,b[1]/255.f,b[2]/255.f,b.size()==4 ? b[3]/255.f : 1.f});
    } else if (!packed.empty()) {
      unsigned c = shortValue(packed,i);
      p.colors.push_back({(c>>11)/31.f, ((c>>5)&63)/63.f,(c&31)/31.f,1});
    } else if (constant) p.colors.push_back(*constant);
  }
}

void instances(Part &p, const Table &t, SFVec3d rtc) {
  Positions positions(t);
  auto up = t.attribute("NORMAL_UP",12), right = t.attribute("NORMAL_RIGHT",12);
  auto upOct = t.attribute("NORMAL_UP_OCT32P",4), rightOct = t.attribute("NORMAL_RIGHT_OCT32P",4);
  auto scale = t.attribute("SCALE",4), xyz = t.attribute("SCALE_NON_UNIFORM",12);
  if (up.empty()!=right.empty() || upOct.empty()!=rightOct.empty()) invalid("incomplete instance orientation");
  const auto *enu = t.json.member("EAST_NORTH_UP");
  if (enu && !enu->isBool()) invalid("invalid EAST_NORTH_UP");
  p.instances.reserve(t.n);
  for (std::size_t i = 0; i < t.n; ++i) {
    auto v = positions[i];
    v = {v.x+rtc.x,v.y+rtc.y,v.z+rtc.z};
    SFVec3d x{1,0,0}, y{0,1,0}, z{0,0,1};
    if (!up.empty() || !upOct.empty()) {
      auto axis = [&](Bytes raw, Bytes encoded) {
        return raw.empty() ? oct(shortValue(encoded,i*2),shortValue(encoded,i*2+1),65535) : unit(triple(raw,i));
      };
      x = axis(right,rightOct);
      z = axis(up,upOct);
      y = unit(cross(z,x));
    } else if (enu && enu->boolean) {
      double lat, lon, height;
      if (!runtime::geo::builtinProjection().geocentricToGeodetic({},v,lat,lon,height))
        invalid("undefined east-north-up frame");
      auto basis = runtime::geo::localBasis(lat,lon);
      x = basis.east; z = basis.up; y = {-basis.south.x,-basis.south.y,-basis.south.z};
    }
    double s = scale.empty() ? 1 : scalar(scale,i);
    SFVec3d k = xyz.empty() ? SFVec3d{1,1,1} : triple(xyz,i);
    Matrix m{x.x*k.x*s,x.y*k.x*s,x.z*k.x*s,0, y.x*k.y*s,y.y*k.y*s,y.z*k.y*s,0,
             z.x*k.z*s,z.y*k.z*s,z.z*k.z*s,0,v.x,v.y,v.z,1};
    p.instances.push_back(product(m,yToZ));
  }
}

struct ContainerReader {
  const Limits &limits;
  std::vector<Part> parts;
  std::size_t pointsLeft, instancesLeft, tilesLeft, memory, metadataLeft;

  void charge(std::size_t n, std::size_t size) {
    if (n > memory/size) invalid("decoded content budget");
    memory -= n*size;
  }
  void read(Bytes bytes, std::size_t depth) {
    if (depth >= limits.depth || depth >= 64 || !tilesLeft) invalid("composite nesting or tile limit");
    --tilesLeft;
    if (bytes.size()>limits.contentBytes || word(bytes,4)!=1 || word(bytes,8)!=bytes.size())
      invalid("invalid container header");
    const auto kind = magic(bytes);
    if (kind == "cmpt") {
      const auto n = word(bytes,12);
      auto rest = bytes.subspan(16);
      if (!n || n > tilesLeft || n > limits.children || n > rest.size()/16) invalid("composite child count");
      for (unsigned i = 0; i < n; ++i) {
        const auto length = word(rest,8);
        if (!length || length%8) invalid("composite tile alignment");
        read(take(rest,length),depth+1);
      }
      if (!rest.empty()) invalid("trailing composite bytes");
      return;
    }
    if (kind != "b3dm" && kind != "i3dm" && kind != "pnts") invalid("unknown tile format");
    auto ftJson = word(bytes,12), ftBin = word(bytes,16), btJson = word(bytes,20), btBin = word(bytes,24);
    const auto format = kind == "i3dm" ? word(bytes,28) : 1u;
    auto rest = bytes.subspan(kind == "i3dm" ? 32 : 28);
    auto json = readJson(take(rest,ftJson),limits);
    auto bin = take(rest,ftBin);
    auto batchJson=take(rest,btJson), batchBin=take(rest,btBin);
    Table t{*json,bin,0};
    Part p;
    SFVec3d rtc{};
    if (json->member("RTC_CENTER")) rtc = t.global("RTC_CENTER");
    charge(1,sizeof(Part));
    if (kind == "pnts") {
      if (!rest.empty()) invalid("trailing point cloud data");
      t.n = t.cardinality("POINTS_LENGTH",pointsLeft);
      pointsLeft -= t.n;
      charge(t.n,sizeof(core::SFVec3f)*2+sizeof(core::SFColorRGBA));
      points(p,t);
      p.instances.push_back(translation(rtc));
    } else {
      if (format == 1) {
        // Legacy tile alignment may add up to seven padding bytes after the GLB.
        auto n = word(rest,8);
        p.model = take(rest,n);
        if (rest.size()>7 || std::ranges::any_of(rest,[](auto c){return c!=0 && c!=32;}))
          invalid("invalid GLB padding");
        checkGlb(p.model,limits);
      } else if (format == 0) {
        while (!rest.empty() && (rest.back()==0 || rest.back()==32)) rest = rest.first(rest.size()-1);
        if (rest.empty() || rest.size()>16384 || std::ranges::any_of(rest,[](auto c){return c<32;}))
          invalid("invalid i3dm model URI");
        p.modelUri.assign(rest.begin(),rest.end());
      } else invalid("unknown i3dm glTF format");
      if (kind == "i3dm") {
        t.n = t.cardinality("INSTANCES_LENGTH",instancesLeft);
        instancesLeft -= t.n;
        charge(t.n,sizeof(Matrix));
        instances(p,t,rtc);
      } else {
        t.cardinality("BATCH_LENGTH",std::numeric_limits<std::uint32_t>::max());
        p.instances.push_back(product(translation(rtc),yToZ));
      }
    }
    std::size_t rows=t.n;
    if (json->member("BATCH_LENGTH")) rows=t.cardinality("BATCH_LENGTH",limits.metadataValues);
    if (auto *desc=json->member("BATCH_ID")) {
      if (kind=="b3dm") invalid("unexpected batch ID in b3dm feature table");
      const auto *ct=desc->member("componentType");
      auto type=ct ? ct->str() : "UNSIGNED_SHORT";
      unsigned width=type=="UNSIGNED_BYTE" ? 1 : type=="UNSIGNED_SHORT" ? 2 : type=="UNSIGNED_INT" ? 4 : 0;
      if (!width) invalid("invalid batch ID component");
      auto ids=t.attribute("BATCH_ID",width);
      if (t.n>metadataLeft) invalid("batch ID count");
      metadataLeft-=t.n;
      charge(t.n,sizeof(std::int32_t));
      p.batchIds.reserve(t.n);
      auto maxId=std::size_t{};
      for (std::size_t i=0;i<t.n;++i) {
        auto id=width==4 ? word(ids,4*i) : width==2 ? shortValue(ids,i) : ids[i];
        if (id>=limits.metadataValues || id>INT32_MAX) invalid("batch ID limit");
        maxId=std::max(maxId,std::size_t(id)+1);
        p.batchIds.push_back(static_cast<std::int32_t>(id));
      }
      if (kind=="i3dm") rows=maxId;
      if (maxId>rows) invalid("batch ID out of range");
    }
    if (!batchJson.empty()) {
      auto table=readJson(batchJson,limits);
      MetadataBudget budget{metadataLeft,memory};
      p.batch=batchTable(*table,batchBin,rows,budget);
      p.metadataBytes=memory-budget.bytes;
      metadataLeft=budget.values;
      memory=budget.bytes;
    } else if (!batchBin.empty()) invalid("missing batch table JSON");
    parts.push_back(std::move(p));
  }
};
} // namespace

void checkGlb(Bytes b, const Limits &limits) {
  if (b.size()>limits.contentBytes || magic(b)!="glTF" || word(b,4)!=2 || word(b,8)!=b.size())
    invalid("invalid GLB header");
  Bytes chunks = b.subspan(12);
  if (word(chunks,4)!=0x4e4f534a) invalid("missing GLB JSON");
  bool first = true;
  while (!chunks.empty()) {
    const auto size = word(chunks,0);
    take(chunks,8);
    if (size%4) invalid("invalid GLB chunk alignment");
    auto chunk = take(chunks,size);
    if (first) {
      auto json = readJson(chunk,limits);
      if (field(field(*json,"asset"),"version").str()!="2.0") invalid("unsupported glTF asset");
      first = false;
    }
  }
}

std::vector<Part> readContainer(Bytes bytes, const Limits &limits) {
  ContainerReader reader{limits,{},limits.points,limits.instances,limits.tiles,limits.residentBytes,limits.metadataValues};
  reader.read(bytes,0);
  return std::move(reader.parts);
}
} // namespace x3d::tiles::detail
