#include "Metadata.hpp"
#include "ShaderExtract.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

namespace x3d::tiles::detail {

std::string expandUri(std::string_view pattern, Address a, unsigned branches,std::size_t limit) {
  limit=std::min<std::size_t>(limit,16384);
  std::string result;
  while (!pattern.empty()) {
    const auto mark = pattern.find_first_of("{}");
    const auto literal = pattern.substr(0,mark);
    if (literal.size()>limit-result.size()) invalid("expanded URI limit");
    result += literal;
    if (mark==pattern.npos) break;
    pattern.remove_prefix(mark);
    auto end = pattern.find('}');
    if (pattern.front()!='{' || end==pattern.npos) invalid("malformed URI template");
    auto key = pattern.substr(1,end-1);
    std::uint64_t value;
    if (key=="level") value=a.level;
    else if (key=="x") value=a.x;
    else if (key=="y") value=a.y;
    else if (key=="z" && branches==8) value=a.z;
    else invalid("unknown URI template variable");
    auto digits = std::to_string(value);
    if (digits.size()>limit-result.size()) invalid("expanded URI limit");
    result += digits;
    pattern.remove_prefix(end+1);
  }
  return result;
}

void subtreeDimensions(const Implicit &s, std::size_t &tiles, std::size_t &leaves, const Limits &l) {
  tiles=0;
  leaves=1;
  for (unsigned i=0;i<s.subtreeLevels;++i) {
    if (leaves>l.subtreeBits/s.branches) invalid("subtree availability limit");
    tiles+=leaves;
    leaves*=s.branches;
  }
}

Subtree readSubtree(Bytes bytes, const Limits &l) {
  if (bytes.size()>l.contentBytes) invalid("subtree size limit");
  Subtree s;
  if (bytes.size()>=4 && std::memcmp(bytes.data(),"subt",4)==0) {
    if (bytes.size()<24) invalid("short subtree header");
    auto integer = [&](unsigned offset,unsigned width) {
      std::uint64_t n=0;
      for (unsigned i=0;i<width;++i) n |= std::uint64_t(bytes[offset+i])<<(8*i);
      return n;
    };
    const auto json=integer(8,8), bin=integer(16,8);
    if (integer(4,4)!=1 || json%8 || bin%8 || json>bytes.size()-24 || bin!=bytes.size()-24-json)
      invalid("invalid subtree header");
    s.internal=bytes.last(bin);
    bytes=bytes.subspan(24,json);
  }
  s.json=readJson(bytes,l);
  if (auto *buffers=s.json->member("buffers")) {
    if (!buffers->isArray() || buffers->array().size()>l.children) invalid("subtree buffer count");
    std::size_t left=l.contentBytes, decodedLeft=l.residentBytes;
    for (const auto &b : buffers->array()) {
      const auto n=count(field(b,"byteLength"),left);
      if (!n) invalid("empty subtree buffer");
      left-=n;
      auto *u=b.member("uri");
      if (!u && (!s.buffers.empty() || n>s.internal.size() || s.internal.size()-n>7))
        invalid("invalid internal subtree buffer");
      if (u && u->str().starts_with("data:")) {
        auto text=u->str();
        auto comma=text.find(',');
        if (comma==text.npos || !text.substr(0,comma).ends_with(";base64"))
          invalid("invalid subtree data URI");
        auto encoded=text.substr(comma+1);
        if (encoded.size()%4 || encoded.size()/4!=n/3+(n%3!=0) || n>decodedLeft)
          invalid("embedded subtree buffer length");
        decodedLeft-=n;
        auto data=runtime::extract::shader_detail::decodeBase64(std::string(encoded));
        if (!data || data->size()!=n) invalid("invalid embedded subtree buffer");
        s.buffers.push_back({{},n,{data->begin(),data->end()}});
      } else s.buffers.push_back({u ? uri(*u) : std::string{},n,{}});
    }
  }
  return s;
}

namespace {
struct Availability {
  bool constant=false;
  Bytes bits;
  Set table;
  std::vector<std::size_t> prefix; // cumulative population per 64-byte block

  void bind(Set propertyTable,std::size_t length,MetadataBudget &budget) {
    table=std::move(propertyTable);
    std::size_t n=constant ? length : 0;
    if (!bits.empty()) {
      budget.consume((bits.size()+63)/64,sizeof(std::size_t));
      for (std::size_t i=0;i<bits.size();++i) {
        if (i%64==0) prefix.push_back(n);
        auto byte=bits[i];
        if (i==length/8 && length%8) byte &= (1u<<(length%8))-1;
        n+=std::popcount(byte);
      }
    }
    if (n!=table->getValue().size()) invalid("subtree metadata row count");
  }

  Set entityAt(std::size_t index,std::string name,std::size_t &memory) const {
    if (!table) return {};
    std::size_t row=index;
    if (!bits.empty()) {
      auto byte=index/8;
      row=prefix[byte/64];
      for (auto i=byte-byte%64;i<byte;++i) row+=std::popcount(bits[i]);
      row+=std::popcount(bits[byte]&((1u<<(index%8))-1));
    }
    auto entity=featureProperties(*table,row);
    if (table->getReference().size()>memory) throw BudgetExceeded("expanded metadata byte budget");
    memory-=table->getReference().size();
    entity->setName(std::move(name));
    entity->setReference(table->getReference());
    return entity;
  }
  bool at(std::size_t index) const {
    return bits.empty() ? constant : ((bits[index/8]>>(index%8))&1)!=0;
  }
};

Availability stream(const Value &v, std::size_t length, const std::vector<Bytes> &views) {
  auto *c=v.member("constant"), *b=v.member("bitstream");
  if (bool(c)==bool(b)) invalid("expected one availability encoding");
  Availability a;
  if (c) a.constant=count(*c,1)!=0;
  else {
    auto index=count(*b,views.size());
    if (index>=views.size()) invalid("availability buffer view index");
    a.bits=views[index];
    if (a.bits.size()!=length/8+(length%8!=0)) invalid("availability bitstream length");
  }
  if (auto *n=v.member("availableCount")) {
    auto expected=count(*n,length);
    std::size_t actual=a.constant ? length : 0;
    if (!a.bits.empty()) {
      for (auto byte : a.bits.first(length/8)) actual+=std::popcount(byte);
      if (length%8) actual+=std::popcount(a.bits.back() & ((1u<<(length%8))-1));
    }
    if (expected!=actual) invalid("incorrect availableCount");
  }
  return a;
}

struct Expansion {
  const Tile &root;
  const Implicit &spec;
  const Limits &limits;
  const runtime::geo::OriginFrame &origin;
  Availability tiles, subtrees;
  std::vector<Availability> contents;
  std::size_t &remaining, &memory;

  void charge(std::size_t n) {
    if (n>memory) throw BudgetExceeded("expanded subtree byte budget");
    memory-=n;
  }

  Tile tile(Address a, unsigned level, std::size_t first, std::size_t morton) {
    if (!remaining) invalid("expanded tile count");
    --remaining;
    charge(sizeof(Tile));
    Tile t;
    t.address=a;
    t.tilesetMetadata=root.tilesetMetadata;
    if (level==0) t.metadata=root.metadata;
    t.transform=root.transform;
    t.bound=implicitBound(spec,a,origin);
    t.error=std::ldexp(root.error,-int(level));
    t.add=root.add;
    if (level==spec.subtreeLevels) {
      t.implicit=root.implicit;
      Source src;
      charge(sizeof(Source));
      src.uri=expandUri(spec.subtreeUri,a,spec.branches,memory);
      charge(src.uri.size());
      t.sources.push_back(std::move(src));
      return t;
    }
    if (tiles.table) t.metadata=tiles.entityAt(first+morton,"tile",memory);
    const auto sources=static_cast<std::size_t>(std::ranges::count_if(contents,[&](const Availability &s) {
      return s.at(first+morton);
    }));
    if (sources>memory/sizeof(Source)) throw BudgetExceeded("expanded sources byte budget");
    charge(sources*sizeof(Source));
    t.sources.reserve(sources);
    for (std::size_t i=0;i<contents.size();++i) {
      if (!contents[i].at(first+morton)) continue;
      const auto &pattern=spec.contents[i];
      Source src;
      src.group=pattern.group;
      src.groupMetadata=pattern.groupMetadata;
      src.metadata=pattern.metadata;
      if (contents[i].table) src.metadata=contents[i].entityAt(first+morton,"content",memory);
      src.uri=expandUri(pattern.uri,a,spec.branches,memory);
      charge(src.uri.size());
      t.sources.push_back(std::move(src));
    }
    if (a.level+1>=spec.levels) return t;
    const auto next=first*spec.branches+1;
    std::array<unsigned,8> children{};
    std::size_t n=0;
    for (unsigned i=0;i<spec.branches;++i) {
      const auto child=morton*spec.branches+i;
      if (level+1==spec.subtreeLevels ? subtrees.at(child) : tiles.at(next+child)) children[n++]=i;
    }
    if (n>limits.children) invalid("implicit child limit");
    if (n>remaining || n>memory/sizeof(Tile)) throw BudgetExceeded("implicit child limit");
    t.children.reserve(n);
    for (unsigned i : std::span(children).first(n)) {
      const auto child=morton*spec.branches+i;
      Address address{a.level+1,a.x*2+(i&1),a.y*2+((i>>1)&1),a.z*2+(i>>2)};
      t.children.push_back(tile(address,level+1,next,child));
    }
    return t;
  }
};
} // namespace

Tile expandSubtree(const Subtree &s, const Tile &root, const Limits &l, std::size_t &remaining,
                   std::size_t &memory, const runtime::geo::OriginFrame &origin) {
  const auto &spec=*root.implicit;
  std::size_t tiles, leaves;
  subtreeDimensions(spec,tiles,leaves,l);
  std::vector<Bytes> views;
  if (auto *v=s.json->member("bufferViews")) {
    if (!v->isArray() || v->array().size()>l.children) invalid("subtree buffer view count");
    for (const auto &desc : v->array()) {
      const auto index=count(field(desc,"buffer"),s.buffers.size());
      if (index>=s.buffers.size()) invalid("subtree buffer index");
      const auto &b=s.buffers[index];
      Bytes data=b.uri.empty() && b.data.empty() ? s.internal : Bytes(b.data);
      if (data.size()<b.size) invalid("short subtree buffer");
      auto *offset=desc.member("byteOffset");
      const auto start=offset ? count(*offset,b.size) : 0;
      const auto size=count(field(desc,"byteLength"),b.size-start);
      views.push_back(data.subspan(start,size));
    }
  }
  Expansion e{root,spec,l,origin,stream(field(*s.json,"tileAvailability"),tiles,views),
              stream(field(*s.json,"childSubtreeAvailability"),leaves,views),{},remaining,memory};
  if (!e.tiles.at(0)) invalid("unavailable subtree root");
  auto *c=s.json->member("contentAvailability");
  if (c && !c->isArray()) invalid("invalid content availability");
  if ((c ? c->array().size() : 0)!=spec.contents.size()) invalid("content availability count");
  if (c) for (const auto &item : c->array()) e.contents.push_back(stream(item,tiles,views));
  if (auto *p=s.json->member("propertyTables")) {
    const auto schema=s.schema ? s.schema : spec.schema;
    if (!schema || !p->isArray() || p->array().size()>l.children) invalid("invalid subtree property tables");
    MetadataBudget budget{l.metadataValues,memory};
    auto bind=[&](Availability &a,const Value &idx) {
      auto i=count(idx,p->array().size());
      if (i>=p->array().size()) invalid("subtree property table index");
      auto view=[&](const Value &idx) {
        auto j=count(idx,views.size());
        if (j>=views.size()) invalid("metadata view index");
        return views[j];
      };
      a.bind(propertyTable(p->at(i),*schema,view,budget),tiles,budget);
    };
    if (auto *idx=s.json->member("tileMetadata")) bind(e.tiles,*idx);
    if (auto *indices=s.json->member("contentMetadata")) {
      if (!indices->isArray() || indices->array().size()!=e.contents.size()) invalid("content metadata count");
      for (std::size_t i=0;i<e.contents.size();++i)
        if (!indices->at(i).isNull()) bind(e.contents[i],indices->at(i));
    }
    memory=budget.bytes;
  } else if (s.json->member("tileMetadata") || s.json->member("contentMetadata")) invalid("missing property tables");
  return e.tile(root.address,0,0,0);
}
} // namespace x3d::tiles::detail
