#include "Metadata.hpp"
#include "x3d/nodes/MetadataBoolean.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/nodes/MetadataString.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <map>

namespace x3d::tiles::detail {

void MetadataBudget::consume(std::size_t n, std::size_t width) {
  if (n>values || n>bytes/width) throw BudgetExceeded("metadata budget exceeded");
  parse_meter::checkFieldElements(n);
  values-=n;
  bytes-=n*width;
}

void MetadataBudget::charge(std::size_t n) {
  if (n>bytes) throw BudgetExceeded("tile hierarchy byte budget");
  bytes-=n;
}

void MetadataBudget::chargeIds(std::size_t n) {
  if (n>bytes/sizeof(std::int32_t)) throw BudgetExceeded("feature ID byte budget");
  parse_meter::checkFieldElements(n);
  bytes-=n*sizeof(std::int32_t);
}

const Value *MemberIndex::find(const Value &object, std::string_view name) {
  const auto members=object.object();
  if (members.size()<=16) return object.member(name);
  auto [it,added]=sorted.try_emplace(&object);
  auto &order=it->second;
  if (added) {
    order.reserve(members.size());
    for (const auto &m:members) order.push_back(&m);
    // Stable: a repeated name keeps meaning its first member.
    std::ranges::stable_sort(order,{},&json::Member::first);
  }
  const auto found=std::ranges::lower_bound(order,name,{},&json::Member::first);
  return found!=order.end() && (*found)->first==name ? &(*found)->second : nullptr;
}
const Value &MemberIndex::field(const Value &object, std::string_view name) {
  if (auto *v=find(object,name)) return *v;
  invalid("missing "+std::string(name));
}

Set metadataSet(std::string name, core::MFNode children) {
  parse_meter::chargeNode();
  auto s=std::make_shared<nodes::MetadataSet>();
  s->setName(std::move(name));
  s->setValue(std::move(children));
  return s;
}
Node featureIds(core::MFInt32 ids) {
  parse_meter::chargeNode();
  auto result=std::make_shared<nodes::MetadataInteger>();
  result->setName("featureIds");
  result->setValue(std::move(ids));
  return result;
}

const Value *metadataExtension(const Value &v) {
  const auto *extensions=v.member("extensions");
  return extensions ? extensions->member("3DTILES_metadata") : nullptr;
}

namespace {
template<class T,class Values>
Node property(std::string_view name, Values values, MetadataBudget &budget) {
  auto p=budget.node<T>(name);
  p->setValue(std::move(values));
  return p;
}
bool int32(const Value &v) {
  return v.isNumber() && std::floor(v.number)==v.number && v.number>=INT32_MIN && v.number<=INT32_MAX;
}
}

Node jsonProperty(std::string_view name, const Value &v, MetadataBudget &budget) {
  auto span=v.isArray() ? std::span(v.array().begin(),v.array().size()) : std::span(&v,1);
  budget.consume(span.size(),sizeof(double));
  if (!span.empty() && std::ranges::all_of(span,int32)) {
    core::MFInt32 out;
    for (const auto &e:span) out.push_back(static_cast<std::int32_t>(e.number));
    return property<nodes::MetadataInteger>(name,std::move(out),budget);
  }
  if (!span.empty() && std::ranges::all_of(span,&Value::isNumber)) {
    if (std::ranges::any_of(span,[](const Value &e) {
          return std::abs(e.number)>=0x1p53 && e.numberLexeme().find_first_of(".eE")==std::string_view::npos;
        })) {
      core::MFString out;
      for (const auto &e:span) {
        budget.consume(e.numberLexeme().size(),1);
        out.emplace_back(e.numberLexeme());
      }
      return property<nodes::MetadataString>(name,std::move(out),budget);
    }
    core::MFDouble out;
    for (const auto &e:span) out.push_back(numeric(e));
    return property<nodes::MetadataDouble>(name,std::move(out),budget);
  }
  if (!span.empty() && std::ranges::all_of(span,&Value::isString)) {
    core::MFString out;
    for (const auto &e:span) {
      budget.consume(e.str().size(),1);
      out.emplace_back(e.str());
    }
    return property<nodes::MetadataString>(name,std::move(out),budget);
  }
  if (!span.empty() && std::ranges::all_of(span,&Value::isBool)) {
    core::MFBool out;
    for (const auto &e:span) out.push_back(e.boolean);
    return property<nodes::MetadataBoolean>(name,std::move(out),budget);
  }
  auto result=budget.node<nodes::MetadataSet>(name);
  core::MFNode children;
  if (v.isArray()) for (const auto &e:span)
    children.push_back(jsonProperty(std::to_string(children.size()),e,budget));
  for (const auto &[key,item]:v.object()) children.push_back(jsonProperty(key,item,budget));
  result->setValue(std::move(children));
  return result;
}

namespace {
unsigned components(std::string_view type) {
  if (type=="SCALAR" || type=="ENUM" || type=="STRING" || type=="BOOLEAN") return 1;
  if (type=="VEC2") return 2;
  if (type=="VEC3") return 3;
  if (type=="VEC4" || type=="MAT2") return 4;
  if (type=="MAT3") return 9;
  if (type=="MAT4") return 16;
  invalid("unknown property type");
}
struct Encoding {
  unsigned width;
  bool signedValue=false, floating=false;
};
Encoding encoding(std::string_view type) {
  if (type=="UINT8" || type=="UNSIGNED_BYTE") return {1};
  if (type=="INT8" || type=="BYTE") return {1,true};
  if (type=="UINT16" || type=="UNSIGNED_SHORT") return {2};
  if (type=="INT16" || type=="SHORT") return {2,true};
  if (type=="UINT32" || type=="UNSIGNED_INT") return {4};
  if (type=="INT32" || type=="INT") return {4,true};
  if (type=="UINT64") return {8};
  if (type=="INT64") return {8,true};
  if (type=="FLOAT32" || type=="FLOAT") return {4,false,true};
  if (type=="FLOAT64" || type=="DOUBLE") return {8,false,true};
  invalid("unknown metadata component type");
}

std::uint64_t raw(Bytes b, std::size_t index, unsigned width) {
  if (index>=b.size()/width) invalid("short metadata buffer");
  std::uint64_t result=0;
  for (unsigned i=0;i<width;++i) result|=std::uint64_t(b[index*width+i])<<(i*8);
  return result;
}
std::int64_t signedNumber(std::uint64_t n,unsigned width) {
  const auto sign=std::uint64_t(1)<<(width*8-1);
  return std::bit_cast<std::int64_t>((n^sign)-sign);
}
double number(std::uint64_t n,Encoding e) {
  if (e.floating) {
    const double d=e.width==8 ? std::bit_cast<double>(n) : std::bit_cast<float>(static_cast<std::uint32_t>(n));
    if (!std::isfinite(d)) invalid("nonfinite metadata value");
    return d;
  }
  return e.signedValue ? double(signedNumber(n,e.width)) : double(n);
}

Node numericProperty(std::string_view name,Bytes b,std::size_t start,std::size_t n,Encoding e,
                     MetadataBudget &budget) {
  if (start>b.size()/e.width || n>b.size()/e.width-start) invalid("short metadata values");
  budget.consume(n,sizeof(double));
  if (!e.floating && (e.width<4 || (e.width==4 && e.signedValue))) {
    core::MFInt32 out;
    for (std::size_t i=0;i<n;++i) out.push_back(static_cast<std::int32_t>(number(raw(b,start+i,e.width),e)));
    return property<nodes::MetadataInteger>(name,std::move(out),budget);
  }
  // X3D has no 64-bit integer metadata field. Decimal text preserves all bits.
  if (e.width==8 && !e.floating) {
    core::MFString out;
    budget.consume(n,32);
    for (std::size_t i=0;i<n;++i) {
      auto bits=raw(b,start+i,e.width);
      out.push_back(e.signedValue ? std::to_string(signedNumber(bits,8)) : std::to_string(bits));
    }
    return property<nodes::MetadataString>(name,std::move(out),budget);
  }
  core::MFDouble out;
  for (std::size_t i=0;i<n;++i) out.push_back(number(raw(b,start+i,e.width),e));
  return property<nodes::MetadataDouble>(name,std::move(out),budget);
}

struct Rows {
  Set table;
  std::vector<core::MFNode> fields;
  Rows(std::size_t n,MetadataBudget &b) : table(b.node<nodes::MetadataSet>("propertyTable")) {
    b.consume(n,sizeof(core::MFNode)+sizeof(Node));
    fields.resize(n);
  }
  Set finish(MetadataBudget &budget,std::span<const std::string_view> classes={}) {
    core::MFNode rows;
    for (auto &values:fields) {
      auto row=budget.node<nodes::MetadataSet>(std::to_string(rows.size()));
      if (!classes.empty()) {
        auto name=classes[rows.size()];
        budget.consume(name.size(),1);
        row->setReference(std::string(name));
      }
      row->setValue(std::move(values));
      rows.push_back(std::move(row));
    }
    table->setValue(std::move(rows));
    return table;
  }
};

using Fields = std::vector<core::MFNode>;

void batchColumns(Fields &rows, const Value &props, Bytes binary, MetadataBudget &budget, bool topLevel) {
  if (!props.isObject()) invalid("invalid batch properties");
  const auto n=rows.size();
  for (const auto &[name,p]:props.object()) {
    if (topLevel && (name=="extensions" || name=="extras")) continue;
    if (p.isArray()) {
      // A JSON column with the wrong row count is dropped rather than failing the tile:
      // production b3dm (e.g. FME exports) carry such stray columns beside valid ones.
      if (p.array().size()!=n) continue;
      for (std::size_t i=0;i<n;++i) rows[i].push_back(jsonProperty(name,p.at(i),budget));
    } else {
      auto values=binary.subspan(count(field(p,"byteOffset"),binary.size()));
      auto enc=encoding(field(p,"componentType").str());
      auto k=components(field(p,"type").str());
      if (n>values.size()/enc.width/k) invalid("short binary batch property");
      for (std::size_t i=0;i<n;++i)
        rows[i].push_back(numericProperty(name,values,i*k,k,enc,budget));
    }
  }
}

std::vector<std::size_t> hierarchyIndices(const Value &v, Bytes binary, std::size_t n,
                                          std::size_t maximum, MetadataBudget &budget) {
  Bytes data;
  unsigned width=0;
  if (v.isArray()) {
    if (v.array().size()!=n) invalid("hierarchy index count");
  } else {
    const auto *ct=v.member("componentType");
    const auto e=encoding(ct ? ct->str() : "UNSIGNED_SHORT");
    if (e.signedValue || e.floating || e.width>4) invalid("hierarchy index component");
    width=e.width;
    data=binary.subspan(count(field(v,"byteOffset"),binary.size()));
    if (n>data.size()/width) invalid("short hierarchy index buffer");
  }
  budget.consume(n,sizeof(std::size_t));
  std::vector<std::size_t> result;
  result.reserve(n);
  for (std::size_t i=0;i<n;++i) {
    const auto id=width ? raw(data,i,width) : count(v.at(i),maximum);
    if (id>maximum) invalid("hierarchy index out of range");
    result.push_back(static_cast<std::size_t>(id));
  }
  return result;
}

Set inheritBatch(Rows &table,const Value &h,Bytes binary,MetadataBudget &budget) {
  auto &rows=table.fields;
  const auto n=count(field(h,"instancesLength"),budget.values);
  const auto &classes=field(h,"classes");
  if (!n || n<rows.size() || !classes.isArray() || classes.array().empty())
    invalid("invalid hierarchy instances or classes");
  struct Class { Fields fields; const Value *name=nullptr; std::size_t next=0; };
  budget.consume(classes.array().size(),sizeof(Class));
  std::vector<Class> decoded;
  decoded.reserve(classes.array().size());
  std::size_t remaining=n;
  for (const auto &c:classes.array()) {
    auto length=count(field(c,"length"),remaining);
    remaining-=length;
    budget.consume(length,sizeof(core::MFNode));
    auto &cls=decoded.emplace_back();
    cls.name=c.member("name");
    cls.fields.resize(length);
    batchColumns(cls.fields,field(c,"instances"),binary,budget,false);
  }
  if (remaining) invalid("hierarchy class lengths");
  const auto classIds=hierarchyIndices(field(h,"classIds"),binary,n,decoded.size()-1,budget);
  const auto *counts=h.member("parentCounts"), *ids=h.member("parentIds");
  budget.consume(n+1,sizeof(std::size_t));
  std::vector<std::size_t> offsets(n+1);
  if (counts) {
    auto lengths=hierarchyIndices(*counts,binary,n,n,budget);
    for (std::size_t i=0;i<n;++i) {
      if (lengths[i]>budget.values-offsets[i]) invalid("hierarchy edge count");
      offsets[i+1]=offsets[i]+lengths[i];
    }
  } else if (ids) {
    for (std::size_t i=0;i<n;++i) offsets[i+1]=i+1;
  }
  if (!ids && offsets.back()) invalid("missing hierarchy parents");
  const auto parents=ids ? hierarchyIndices(*ids,binary,offsets.back(),n-1,budget) : std::vector<std::size_t>{};

  struct Instance {
    std::map<std::string_view,Node> properties;
    std::size_t nextParent=0;
    enum { unseen, visiting, done } state=unseen;
  };
  budget.consume(n,sizeof(Instance)+sizeof(std::size_t));
  std::vector<Instance> instances(n);
  auto merge=[&](Instance &dst,const Node &property) {
    budget.consume(1,sizeof(Node)+sizeof(std::string_view)+64);
    auto meta=std::dynamic_pointer_cast<nodes::X3DMetadataObject>(property);
    dst.properties.try_emplace(meta->getName(),property);
  };
  for (std::size_t i=0;i<n;++i) {
    auto &cls=decoded[classIds[i]];
    if (cls.next>=cls.fields.size()) invalid("hierarchy class ID count");
    auto &instance=instances[i];
    instance.nextParent=offsets[i];
    for (auto &p:cls.fields[cls.next++]) merge(instance,p);
  }
  // Resolve each ancestor once in parent order. The explicit stack also validates
  // disconnected components and bounds traversal independently of the C++ stack.
  std::vector<std::size_t> stack;
  stack.reserve(n);
  for (std::size_t i=0;i<n;++i) {
    if (instances[i].state==Instance::done) continue;
    stack.push_back(i);
    while (!stack.empty()) {
      auto id=stack.back();
      auto &child=instances[id];
      child.state=Instance::visiting;
      if (child.nextParent==offsets[id+1]) {
        child.state=Instance::done;
        stack.pop_back();
        continue;
      }
      auto parentId=parents[child.nextParent];
      if (parentId==id && !counts) { ++child.nextParent; continue; } // single-parent root
      auto &parent=instances[parentId];
      if (parent.state==Instance::visiting) invalid("cyclic batch hierarchy");
      if (parent.state==Instance::unseen) { stack.push_back(parentId); continue; }
      for (const auto &[name,p]:parent.properties) merge(child,p);
      ++child.nextParent;
    }
  }
  budget.consume(rows.size(),sizeof(std::string_view));
  std::vector<std::string_view> names;
  names.reserve(rows.size());
  for (std::size_t i=0;i<rows.size();++i) {
    const auto *name=decoded[classIds[i]].name;
    if (!name) invalid("missing name");
    names.push_back(name->str());
    auto &properties=instances[i].properties;
    for (const auto &p:rows[i])
      properties.erase(std::dynamic_pointer_cast<nodes::X3DMetadataObject>(p)->getName());
    budget.consume(properties.size(),sizeof(Node));
    for (auto &[name,p]:properties) rows[i].push_back(std::move(p));
  }
  return table.finish(budget,names);
}
}

Set batchTable(const Value &table, Bytes binary, std::size_t n, MetadataBudget &budget) {
  if (!table.isObject()) invalid("invalid batch table");
  if (table.object().empty()) return {};
  Rows rows(n,budget);
  batchColumns(rows.fields,table,binary,budget,true);
  if (auto *ext=table.member("extensions"))
    if (auto *h=ext->member("3DTILES_batch_table_hierarchy")) return inheritBatch(rows,*h,binary,budget);
  return rows.finish(budget);
}

namespace {
struct Offsets {
  Bytes bytes;
  unsigned width=0;
  std::size_t at(std::size_t i) const {
    const auto n=raw(bytes,i,width);
    if (n>SIZE_MAX) invalid("metadata offset overflow");
    return static_cast<std::size_t>(n);
  }
};

Offsets offsets(const Value &p,std::string_view key,std::string_view typeKey,std::size_t items,
                const std::function<Bytes(const Value &)> &view) {
  const auto *type=p.member(typeKey);
  auto enc=encoding(type ? type->str() : "UINT32");
  Offsets result{view(field(p,key)),enc.width};
  if (enc.floating || enc.signedValue || items>=result.bytes.size()/enc.width || result.at(0)!=0)
    invalid("invalid property offsets");
  return result;
}

double transformComponent(const Value *v,unsigned component,unsigned width,double fallback) {
  if (!v) return fallback;
  if (width==1) return numeric(*v);
  if (v->array().size()!=width) invalid("invalid metadata scale or offset");
  return numeric(v->at(component));
}
double normalize(double d,Encoding enc) {
  if (enc.floating) invalid("normalized floating point property");
  return std::max(-1.,d/(std::ldexp(1.,8*enc.width-unsigned(enc.signedValue))-1));
}

bool sameValue(const Value &a,const Value &b) {
  if (a.type!=b.type) return false;
  if (a.isNumber()) {
    if (std::abs(a.number)>=0x1p53 && a.numberLexeme().find_first_of(".eE")==std::string_view::npos &&
        b.numberLexeme().find_first_of(".eE")==std::string_view::npos)
      return a.numberLexeme()==b.numberLexeme();
    return numeric(a)==numeric(b);
  }
  if (a.isString()) return a.str()==b.str();
  if (a.isBool()) return a.boolean==b.boolean;
  if (a.isArray() && a.array().size()==b.array().size()) {
    for (std::size_t i=0;i<a.array().size();++i)
      if (!sameValue(a.at(i),b.at(i))) return false;
    return true;
  }
  return a.isNull();
}

Node entityProperty(std::string_view key,const Value *value,const Value &def,MetadataBudget &budget,
                    MemberIndex &index) {
  const auto *sentinel=index.find(def,"noData");
  if (!value || (sentinel && sameValue(*value,*sentinel))) {
    if (auto *fallback=index.find(def,"default")) return jsonProperty(key,*fallback,budget);
    if (!value && index.find(def,"required") && index.find(def,"required")->boolean)
      invalid("missing required entity property");
    return {};
  }
  const auto *scale=index.find(def,"scale"), *offset=index.find(def,"offset"), *norm=index.find(def,"normalized");
  if (!scale && !offset && !(norm && norm->boolean)) return jsonProperty(key,*value,budget);
  const auto enc=encoding(index.field(def,"componentType").str());
  const auto width=components(index.field(def,"type").str());
  const bool array=index.find(def,"array") && index.find(def,"array")->boolean;
  if (array && !value->isArray()) invalid("expected metadata array");
  const auto length=array ? value->array().size() : 1;
  if (array && index.find(def,"count") && count(*index.find(def,"count"),SIZE_MAX)!=length)
    invalid("metadata array length");
  if (length>budget.values/width) invalid("metadata component count");
  budget.consume(length*width,sizeof(double));
  core::MFDouble decoded;
  decoded.reserve(length*width);
  for (std::size_t i=0;i<length;++i) {
    const auto *item=array ? &value->at(i) : value;
    auto parameter=[&](const Value *v) {
      if (!array || !v) return v;
      if (v->array().size()!=length) invalid("metadata transform array length");
      return &v->at(i);
    };
    for (unsigned j=0;j<width;++j) {
      auto d=transformComponent(item,j,width,0);
      if (norm && norm->boolean) d=normalize(d,enc);
      d=d*transformComponent(parameter(scale),j,width,1)+transformComponent(parameter(offset),j,width,0);
      if (!std::isfinite(d)) invalid("metadata transform overflow");
      decoded.push_back(d);
    }
  }
  return property<nodes::MetadataDouble>(key,std::move(decoded),budget);
}
}

Set entity(const Value *v, std::string_view name, MetadataBudget &budget,const Value *schema,MemberIndex &index) {
  if (!v) return {};
  auto *properties=v->member("properties"), *type=v->member("class");
  if (!properties && !type) return {};
  if (!type || type->str().empty() || (properties && !properties->isObject()))
    invalid("invalid metadata entity");
  auto result=budget.node<nodes::MetadataSet>(name);
  budget.consume(type->str().size(),1);
  result->setReference(std::string(type->str()));
  core::MFNode children;
  const auto *defs=schema ? index.find(index.field(index.field(*schema,"classes"),type->str()),"properties") : nullptr;
  if (defs && !defs->isObject()) invalid("invalid class properties");
  if (properties) for (const auto &[key,item]:properties->object()) {
    const auto *def=defs ? index.find(*defs,key) : nullptr;
    auto node=def ? entityProperty(key,&item,*def,budget,index) : jsonProperty(key,item,budget);
    if (node) children.push_back(std::move(node));
  }
  if (defs) for (const auto &[key,def]:defs->object()) {
    budget.consume(1,sizeof(Node));
    if (properties && index.find(*properties,key)) continue;
    if (auto node=entityProperty(key,nullptr,def,budget,index)) children.push_back(std::move(node));
  }
  result->setValue(std::move(children));
  return result;
}

unsigned propertyTexelBytes(const Value &def,std::string_view component) {
  const auto width=encoding(component).width*components(field(def,"type").str());
  auto length=std::size_t{1};
  if (auto *arr=def.member("array"); arr && arr->boolean)
    length=count(field(def,"count"),4);
  if (!length || length>4/width) invalid("property does not fit a texel");
  return static_cast<unsigned>(length*width);
}

Set structuralRows(const Value &table,const Value &schema,std::size_t n,const BufferView &view,
                   const PropertyColumn &column,MetadataBudget &budget) {
  MemberIndex index;
  auto className=field(table,"class").str();
  const auto &cls=index.field(index.field(schema,"classes"),className);
  Rows rows(n,budget);
  budget.consume(className.size(),1);
  rows.table->setReference(std::string(className));
  const auto *props=table.member("properties");
  if (props && !props->isObject()) invalid("invalid property table");
  const auto *definitions=cls.member("properties");
  if (props) for (const auto &[key,p]:props->object()) {
    if (!definitions) invalid("property missing from schema");
    const auto &def=index.field(*definitions,key);
    const auto type=field(def,"type").str();
    const auto k=components(type);
    const auto *arr=def.member("array"), *fixed=def.member("count");
    auto stride=fixed ? count(*fixed,budget.values) : 1;
    if ((arr && !arr->isBool()) || (fixed && (!arr || !arr->boolean || !stride)))
      invalid("invalid property array declaration");
    const bool isArray=arr && arr->boolean;
    const bool variable=isArray && !fixed;
    const auto values=column(p,def);
    Offsets arrays;
    if (variable) arrays=offsets(p,"arrayOffsets","arrayOffsetType",n,view);
    if (!variable && stride && n>budget.values/stride) invalid("metadata array size");
    auto length=variable ? arrays.at(n) : n*stride;
    if (length>budget.values/k) invalid("property value count");
    Offsets strings;
    Encoding enc{};
    std::map<std::int64_t,std::string_view> enums;
    if (type=="STRING") {
      strings=offsets(p,"stringOffsets","stringOffsetType",length,view);
      if (strings.at(length)>values.size()) invalid("string range exceeds property buffer");
    } else if (type=="BOOLEAN") {
      if (length/8+(length%8!=0)>values.size()) invalid("short boolean property");
    } else if (type=="ENUM") {
      auto &e=index.field(index.field(schema,"enums"),field(def,"enumType").str());
      auto *ct=e.member("valueType");
      enc=encoding(ct ? ct->str() : "UINT16");
      if (enc.floating) invalid("invalid enum component");
      for (const auto &entry:field(e,"values").array()) {
        budget.consume(1,64);
        auto token=field(entry,"value").numberLexeme();
        if (token.empty()) invalid("invalid enum value");
        std::int64_t id{};
        auto [end,err]=std::from_chars(token.data(),token.data()+token.size(),id);
        if (err!=std::errc{} || end!=token.data()+token.size()) invalid("invalid enum value");
        enums.emplace(id,field(entry,"name").str());
      }
    } else enc=encoding(field(def,"componentType").str());
    if (enc.width && length>values.size()/enc.width/k) invalid("short property values");
    auto *scale=p.member("scale"), *offset=p.member("offset"), *normalized=def.member("normalized");
    if (!scale) scale=def.member("scale");
    if (!offset) offset=def.member("offset");
    auto *noData=def.member("noData"), *fallback=def.member("default");
    Node defaultValue;
    for (std::size_t row=0;row<n;++row) {
      const auto first=variable ? arrays.at(row) : row*stride;
      const auto end=variable ? arrays.at(row+1) : first+stride;
      if (end<first || end>length) invalid("invalid property array range");
      auto &out=rows.fields[row];
      auto stringValue=[&](std::size_t i) -> std::string_view {
        if (type=="ENUM") {
          auto id=raw(values,i,enc.width);
          auto it=enums.find(enc.signedValue ? signedNumber(id,enc.width) : std::bit_cast<std::int64_t>(id));
          if (it==enums.end()) invalid("unknown metadata enumeration value");
          return it->second;
        }
        auto a=strings.at(i), b=strings.at(i+1);
        if (a>b || b>values.size()) invalid("invalid metadata string range");
        if (a==b) return {};
        return {reinterpret_cast<const char *>(values.data()+a),b-a};
      };
      // Compare the stored value to noData before normalization, scale and offset.
      auto matches=[&](const Value &sentinel) {
        if (isArray && (!sentinel.isArray() || sentinel.array().size()!=end-first)) return false;
        for (auto i=first;i<end;++i) {
          const auto &item=isArray ? sentinel.at(i-first) : sentinel;
          if (type=="STRING" || type=="ENUM") {
            if (!item.isString() || item.str()!=stringValue(i)) return false;
          } else if (type=="BOOLEAN") {
            if (!item.isBool() || item.boolean!=bool((values[i/8]>>(i%8))&1)) return false;
          } else {
            if (k>1 && item.array().size()!=k) return false;
            for (unsigned j=0;j<k;++j) {
              const auto &v=k==1 ? item : item.at(j);
              auto bits=raw(values,i*k+j,enc.width);
              if (!v.isNumber()) return false;
              if (!enc.floating && enc.width==8) {
                auto integer=enc.signedValue ? std::to_string(signedNumber(bits,8)) : std::to_string(bits);
                if (v.numberLexeme()!=integer) return false;
              } else {
                const double expected=enc.floating && enc.width==4 ? static_cast<float>(v.number) : v.number;
                if (number(bits,enc)!=expected) return false;
              }
            }
          }
        }
        return true;
      };
      if (noData && matches(*noData)) {
        // An absent value takes as much work to read as a present one.
        budget.consume(end-first+1,1);
        if (type=="STRING") budget.consume(strings.at(end)-strings.at(first),1);
        if (fallback) {
          if (!defaultValue) defaultValue=jsonProperty(key,*fallback,budget);
          budget.consume(1,sizeof(Node));
          out.push_back(defaultValue);
        }
        continue;
      }
      if (type=="STRING" || type=="ENUM") {
        core::MFString decoded;
        budget.consume(end-first,sizeof(std::string));
        for (auto i=first;i<end;++i) {
          auto s=stringValue(i);
          budget.consume(s.size(),1);
          decoded.emplace_back(s);
        }
        out.push_back(property<nodes::MetadataString>(key,std::move(decoded),budget));
      } else if (type=="BOOLEAN") {
        core::MFBool decoded;
        budget.consume(end-first,1);
        for (auto i=first;i<end;++i) decoded.push_back((values[i/8]>>(i%8))&1);
        out.push_back(property<nodes::MetadataBoolean>(key,std::move(decoded),budget));
      } else if (scale || offset || (normalized && normalized->boolean)) {
        core::MFDouble decoded;
        budget.consume((end-first)*k,sizeof(double));
        for (auto i=first*k;i<end*k;++i) {
          auto d=number(raw(values,i,enc.width),enc);
          if (normalized && normalized->boolean) d=normalize(d,enc);
          auto transform=[&](const Value *parameter,double fallback) {
            if (parameter && isArray) {
              if (parameter->array().size()!=end-first) invalid("metadata transform array length");
              parameter=&parameter->at(i/k-first);
            }
            return transformComponent(parameter,i%k,k,fallback);
          };
          d=d*transform(scale,1)+transform(offset,0);
          if (!std::isfinite(d)) invalid("metadata transform overflow");
          decoded.push_back(d);
        }
        out.push_back(property<nodes::MetadataDouble>(key,std::move(decoded),budget));
      } else out.push_back(numericProperty(key,values,first*k,(end-first)*k,enc,budget));
    }
  }
  if (definitions) for (const auto &[key,def]:definitions->object()) {
    if (props && index.find(*props,key)) continue;
    if (auto *v=def.member("default")) {
      auto value=jsonProperty(key,*v,budget);
      budget.consume(n,sizeof(Node));
      for (auto &row:rows.fields) row.push_back(value);
    } else if (auto *required=def.member("required"); required && required->boolean)
      invalid("missing required property");
  }
  return rows.finish(budget);
}

Set propertyTable(const Value &table,const Value &schema,const BufferView &view,MetadataBudget &budget) {
  return structuralRows(table,schema,count(field(table,"count"),budget.values),view,
    [&](const Value &p,const Value &) { return view(field(p,"values")); },budget);
}
} // namespace x3d::tiles::detail

namespace x3d::tiles {
std::shared_ptr<nodes::MetadataSet> featureProperties(const nodes::MetadataSet &propertyTable,
                                                      std::size_t featureId) {
  const auto &rows=propertyTable.getValue();
  if (featureId>=rows.size()) return {};
  return std::dynamic_pointer_cast<nodes::MetadataSet>(rows[featureId]);
}
} // namespace x3d::tiles
