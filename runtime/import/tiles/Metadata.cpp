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
  if (n>values || n>bytes/width) invalid("metadata budget exceeded");
  parse_meter::checkFieldElements(n);
  values-=n;
  bytes-=n*width;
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

Set entity(const Value *v, std::string_view name, MetadataBudget &budget) {
  if (!v) return {};
  auto *properties=v->member("properties"), *type=v->member("class");
  if (!properties && !type) return {};
  if (!type || type->str().empty() || (properties && !properties->isObject()))
    invalid("invalid metadata entity");
  auto result=budget.node<nodes::MetadataSet>(name);
  budget.consume(type->str().size(),1);
  result->setReference(std::string(type->str()));
  core::MFNode children;
  if (properties) for (const auto &[key,item]:properties->object())
    children.push_back(jsonProperty(key,item,budget));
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
  Set finish(MetadataBudget &budget) {
    core::MFNode rows;
    for (auto &values:fields) {
      auto row=budget.node<nodes::MetadataSet>(std::to_string(rows.size()));
      row->setValue(std::move(values));
      rows.push_back(std::move(row));
    }
    table->setValue(std::move(rows));
    return table;
  }
};
}

Set batchTable(const Value &table, Bytes binary, std::size_t n, MetadataBudget &budget) {
  if (!table.isObject()) invalid("invalid batch table");
  if (table.object().empty()) return {};
  Rows rows(n,budget);
  for (const auto &[name,p]:table.object()) {
    if (name=="extensions" || name=="extras") continue;
    if (p.isArray()) {
      if (p.array().size()!=n) invalid("batch property row count");
      for (std::size_t i=0;i<n;++i) rows.fields[i].push_back(jsonProperty(name,p.at(i),budget));
    } else {
      auto values=binary.subspan(count(field(p,"byteOffset"),binary.size()));
      auto enc=encoding(field(p,"componentType").str());
      auto k=components(field(p,"type").str());
      if (n>values.size()/enc.width/k) invalid("short binary batch property");
      for (std::size_t i=0;i<n;++i)
        rows.fields[i].push_back(numericProperty(name,values,i*k,k,enc,budget));
    }
  }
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
}

Set propertyTable(const Value &table,const Value &schema,const std::function<Bytes(const Value &)> &view,
                  MetadataBudget &budget) {
  auto className=field(table,"class").str();
  const auto &cls=field(field(schema,"classes"),className);
  auto n=count(field(table,"count"),budget.values);
  Rows rows(n,budget);
  budget.consume(className.size(),1);
  rows.table->setReference(std::string(className));
  const auto *props=table.member("properties");
  if (props && !props->isObject()) invalid("invalid property table");
  const auto *definitions=cls.member("properties");
  if (props) for (const auto &[key,p]:props->object()) {
    if (!definitions) invalid("property missing from schema");
    const auto &def=field(*definitions,key);
    const auto type=field(def,"type").str();
    const auto k=components(type);
    const auto *arr=def.member("array"), *fixed=def.member("count");
    auto stride=fixed ? count(*fixed,budget.values) : 1;
    if ((arr && !arr->isBool()) || (fixed && (!arr || !arr->boolean || !stride)))
      invalid("invalid property array declaration");
    const bool isArray=arr && arr->boolean;
    const bool variable=isArray && !fixed;
    const auto values=view(field(p,"values"));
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
      auto &e=field(field(schema,"enums"),field(def,"enumType").str());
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
          if (normalized && normalized->boolean) {
            if (enc.floating) invalid("normalized floating point property");
            d=std::max(-1.,d/(std::ldexp(1.,8*enc.width-unsigned(enc.signedValue))-1));
          }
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
    if (props && props->member(key)) continue;
    if (auto *v=def.member("default")) {
      auto value=jsonProperty(key,*v,budget);
      budget.consume(n,sizeof(Node));
      for (auto &row:rows.fields) row.push_back(value);
    } else if (auto *required=def.member("required"); required && required->boolean)
      invalid("missing required property");
  }
  return rows.finish(budget);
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
