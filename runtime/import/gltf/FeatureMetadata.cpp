#include "FeatureMetadata.hpp"
#include "FilePath.hpp"
#include "PathConfine.hpp"
#include "ShaderExtract.hpp"

#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/nodes/MetadataString.hpp"

#include <cmath>
#include <cstring>
#include <fstream>

namespace x3d::runtime::importer {
namespace {
using namespace tiles::detail;

json::Document extension(const cgltf_extension *entries, std::size_t n, std::string_view name,
                         const tiles::Limits &limits) {
  for (std::size_t i=0;i<n;++i) {
    const auto &ext=entries[i];
    if (!ext.name || ext.name!=name) continue;
    if (!ext.data) invalid("empty glTF extension");
    return readJson({reinterpret_cast<const std::uint8_t *>(ext.data),std::strlen(ext.data)},limits);
  }
  return {};
}
Bytes buffer(const cgltf_buffer_view &v) {
  if (!v.buffer || v.offset>v.buffer->size || v.size>v.buffer->size-v.offset)
    invalid("metadata buffer view range");
  auto *data=cgltf_buffer_view_data(&v);
  if (!data) invalid("missing metadata buffer");
  return {data,v.size};
}
const cgltf_accessor *attribute(const cgltf_primitive &p,std::string_view name) {
  for (std::size_t i=0;i<p.attributes_count;++i)
    if (p.attributes[i].name && p.attributes[i].name==name) return p.attributes[i].data;
  return nullptr;
}

void validateAttribute(const cgltf_accessor &a,std::size_t vertices,cgltf_type type) {
  auto element=cgltf_calc_size(a.type,a.component_type);
  if (a.count!=vertices || !a.count || a.type!=type || !element) invalid("invalid feature accessor");
  if (a.buffer_view) {
    auto b=buffer(*a.buffer_view);
    if (a.offset>b.size() || element>b.size()-a.offset || a.stride<element ||
        a.count-1>(b.size()-a.offset-element)/a.stride) invalid("feature accessor range");
  }
}

// Read sparse overrides with their tightly packed stride. The base may be interleaved.
template<class F>
void elements(cgltf_accessor base,F read) {
  cgltf_accessor indices{}, values=base;
  auto &s=base.sparse;
  if (base.is_sparse) {
    if (!s.indices_buffer_view || !s.values_buffer_view || !s.count || s.count>base.count)
      invalid("invalid sparse feature accessor");
    indices.type=cgltf_type_scalar;
    indices.component_type=s.indices_component_type;
    indices.count=s.count;
    indices.stride=cgltf_component_size(indices.component_type);
    indices.offset=s.indices_byte_offset;
    indices.buffer_view=s.indices_buffer_view;
    values.count=s.count;
    values.is_sparse=false;
    values.stride=cgltf_calc_size(base.type,base.component_type);
    values.offset=s.values_byte_offset;
    values.buffer_view=s.values_buffer_view;
    validateAttribute(indices,s.count,cgltf_type_scalar);
    validateAttribute(values,s.count,base.type);
  }
  base.is_sparse=false;
  std::size_t j=0,next=indices.count ? cgltf_accessor_read_index(&indices,0) : base.count;
  for (std::size_t i=0;i<base.count;++i) {
    if (i==next) {
      read(values,j);
      ++j;
      next=j<indices.count ? cgltf_accessor_read_index(&indices,j) : base.count;
      if (next<=i) invalid("unordered sparse feature indices");
    } else read(base,i);
  }
  if (j!=indices.count) invalid("sparse feature index out of range");
}

Node ids(const cgltf_accessor *a,std::size_t vertices,std::size_t rows,
         std::optional<std::uint32_t> null,MetadataBudget &budget) {
  budget.consume(vertices,sizeof(std::int32_t));
  if (a) {
    validateAttribute(*a,vertices,cgltf_type_scalar);
    if (a->normalized) invalid("normalized feature ID accessor");
  }
  core::MFInt32 out;
  out.reserve(vertices);
  auto append=[&](std::uint32_t id) {
    if (null && id==*null) out.push_back(-1);
    else {
      if (id>=rows || id>INT32_MAX) invalid("feature ID outside property table or integer range");
      out.push_back(static_cast<std::int32_t>(id));
    }
  };
  if (a) elements(*a,[&](const cgltf_accessor &part,std::size_t i) {
    cgltf_uint id;
    if (part.component_type==cgltf_component_type_r_32f) {
      // Quantized float IDs (Draco-compressed legacy _BATCHID) decode a little off whole
      // numbers; take the nearest integer when it is within a quarter of one.
      float f;
      if (!cgltf_accessor_read_float(&part,i,&f,1) || !std::isfinite(f) || f<0 ||
          double(f)>UINT32_MAX) invalid("invalid floating point feature ID");
      const double r=std::nearbyint(double(f));
      if (std::abs(double(f)-r)>0.25) invalid("invalid floating point feature ID");
      id=static_cast<cgltf_uint>(r);
    } else if (!cgltf_accessor_read_uint(&part,i,&id,1)) invalid("invalid feature ID attribute");
    append(id);
  });
  else for (std::size_t i=0;i<vertices;++i) append(static_cast<std::uint32_t>(i));
  return featureIds(std::move(out));
}

Set textureBinding(const Value &v,const cgltf_data &data,const cgltf_primitive &p,
                    std::size_t vertices,MetadataBudget &budget,std::size_t expectedChannels=0) {
  auto index=count(field(v,"index"),data.textures_count);
  if (index>=data.textures_count) invalid("feature texture index");
  const auto &texture=data.textures[index];
  if (!texture.image) invalid("missing feature texture image");
  const auto *ext=v.member("extensions");
  const auto *transform=ext ? ext->member("KHR_texture_transform") : nullptr;
  auto *tc=transform ? transform->member("texCoord") : nullptr;
  if (!tc) tc=v.member("texCoord");
  auto set=tc ? count(*tc,INT32_MAX) : 0;
  auto *uv=attribute(p,"TEXCOORD_"+std::to_string(set));
  if (!uv) invalid("missing feature texture coordinates");
  validateAttribute(*uv,vertices,cgltf_type_vec2);
  budget.consume(vertices,2*sizeof(double));
  core::MFDouble coords;
  parse_meter::checkFieldElements(2*vertices);
  coords.reserve(2*vertices);
  elements(*uv,[&](const cgltf_accessor &part,std::size_t i) {
    float xy[2];
    if (!cgltf_accessor_read_float(&part,i,xy,2) || !std::isfinite(xy[0]) || !std::isfinite(xy[1]))
      invalid("invalid feature texture coordinates");
    coords.insert(coords.end(),{xy[0],xy[1]});
  });
  auto texcoords=budget.node<nodes::MetadataDouble>("texCoords");
  texcoords->setValue(std::move(coords));
  core::MFNode fields{texcoords};
  if (transform) fields.push_back(jsonProperty("KHR_texture_transform",*transform,budget));
  auto channels=budget.node<nodes::MetadataInteger>("channels");
  core::MFInt32 indices;
  if (const auto *c=v.member("channels")) {
    if (c->array().empty() || c->array().size()>4) invalid("invalid feature texture channels");
    for (const auto &i:c->array()) indices.push_back(static_cast<int>(count(i,3)));
  } else indices.push_back(0);
  if (expectedChannels && expectedChannels!=indices.size()) invalid("property texture channel count");
  channels->setValue(std::move(indices));
  fields.push_back(channels);
  if (texture.sampler) {
    auto wrap=budget.node<nodes::MetadataInteger>("wrap");
    wrap->setValue({texture.sampler->wrap_s,texture.sampler->wrap_t});
    fields.push_back(wrap);
    if (expectedChannels) {
      auto filter=budget.node<nodes::MetadataInteger>("filter");
      filter->setValue({texture.sampler->min_filter,texture.sampler->mag_filter});
      fields.push_back(filter);
    }
  }
  if (texture.image->uri) {
    auto image=budget.node<nodes::MetadataString>("imageUri");
    budget.consume(std::strlen(texture.image->uri),1);
    image->setValue({texture.image->uri});
    fields.push_back(image);
  } else if (texture.image->buffer_view) {
    auto bytes=buffer(*texture.image->buffer_view);
    budget.consume(bytes.size(),sizeof(std::int32_t));
    auto image=budget.node<nodes::MetadataInteger>("encodedImage");
    image->setValue(core::MFInt32(bytes.begin(),bytes.end()));
    fields.push_back(image);
  } else invalid("missing feature texture image bytes");
  return metadataSet("texture",std::move(fields));
}

std::string_view componentName(cgltf_component_type type) {
  switch (type) {
    case cgltf_component_type_r_8: return "INT8";
    case cgltf_component_type_r_8u: return "UINT8";
    case cgltf_component_type_r_16: return "INT16";
    case cgltf_component_type_r_16u: return "UINT16";
    case cgltf_component_type_r_32u: return "UINT32";
    case cgltf_component_type_r_32f: return "FLOAT32";
    default: invalid("invalid property attribute component");
  }
}

std::string_view propertyComponent(const Value &def,const Value &schema) {
  if (field(def,"type").str()!="ENUM") return field(def,"componentType").str();
  const auto &e=field(field(schema,"enums"),field(def,"enumType").str());
  auto *ct=e.member("valueType");
  return ct ? ct->str() : "UINT16";
}

Set attributeRows(const Value &binding,const Value &schema,const cgltf_primitive &prim,
                  std::size_t vertices,MetadataBudget &budget) {
  std::vector<std::uint8_t> packed;
  auto column=[&](const Value &p,const Value &def) -> Bytes {
    auto *a=attribute(prim,field(p,"attribute").str());
    if (!a || (def.member("array") && def.member("array")->boolean))
      invalid("invalid structural property attribute");
    const auto type=field(def,"type").str();
    constexpr std::string_view shapes[]={"","SCALAR","VEC2","VEC3","VEC4","MAT2","MAT3","MAT4"};
    if (a->type<=cgltf_type_invalid || a->type>cgltf_type_mat4 ||
        shapes[a->type]!=(type=="ENUM" ? "SCALAR" : type) ||
        componentName(a->component_type)!=propertyComponent(def,schema) ||
        bool(a->normalized)!=bool(def.member("normalized") && def.member("normalized")->boolean))
      invalid("property attribute disagrees with schema");
    validateAttribute(*a,vertices,a->type);
    const auto size=cgltf_component_size(a->component_type)*cgltf_num_components(a->type);
    const unsigned columns=a->type==cgltf_type_mat2 ? 2 : a->type==cgltf_type_mat3 ? 3 :
                           a->type==cgltf_type_mat4 ? 4 : 1;
    const auto columnBytes=size/columns;
    const auto columnStride=cgltf_calc_size(a->type,a->component_type)/columns;
    if (!a->is_sparse && a->buffer_view && a->stride==size)
      return buffer(*a->buffer_view).subspan(a->offset,vertices*size);
    budget.consume(vertices,size);
    packed.assign(vertices*size,0);
    std::size_t dest=0;
    elements(*a,[&](const cgltf_accessor &part,std::size_t i) {
      if (part.buffer_view) {
        const auto *src=buffer(*part.buffer_view).data()+part.offset+i*part.stride;
        // glTF aligns matrix columns to four bytes. Structural values are packed.
        for (unsigned j=0;j<columns;++j)
          std::memcpy(packed.data()+dest+j*columnBytes,src+j*columnStride,columnBytes);
      }
      dest+=size;
    });
    return packed;
  };
  return structuralRows(binding,schema,vertices,{},column,budget);
}

Set propertyTexture(const Value &binding,const Value &schema,const cgltf_data &data,
                    const cgltf_primitive &prim,std::size_t vertices,MetadataBudget &budget) {
  auto className=field(binding,"class").str();
  const auto &cls=field(field(schema,"classes"),className);
  auto set=budget.node<nodes::MetadataSet>("propertyTexture");
  budget.consume(className.size(),1);
  set->setReference(std::string(className));
  const auto *props=binding.member("properties");
  if (props && !props->isObject()) invalid("invalid texture properties");
  core::MFNode properties;
  const auto *defs=cls.member("properties");
  if (defs) budget.consume(defs->object().size(),1); // read again for each primitive
  MemberIndex index;
  if (props) for (const auto &[key,p]:props->object()) {
    if (!defs) invalid("missing texture class properties");
    const auto &def=index.field(*defs,key);
    auto channels=propertyTexelBytes(def,propertyComponent(def,schema));
    auto descriptor=textureBinding(p,data,prim,vertices,budget,channels);
    budget.consume(key.size(),1);
    descriptor->setName(std::string(key));
    auto fields=descriptor->getValue();
    fields.push_back(jsonProperty("schema",def,budget));
    if (auto *e=def.member("enumType"))
      fields.push_back(jsonProperty("enum",field(field(schema,"enums"),e->str()),budget));
    for (auto name:{"offset","scale"})
      if (auto *override=p.member(name)) fields.push_back(jsonProperty(name,*override,budget));
    descriptor->setValue(std::move(fields));
    properties.push_back(std::move(descriptor));
  }
  if (defs) for (const auto &[key,def]:defs->object()) {
    if (props && index.find(*props,key)) continue;
    if (auto *fallback=def.member("default")) properties.push_back(jsonProperty(key,*fallback,budget));
    else if (def.member("required") && def.member("required")->boolean) invalid("missing required texture property");
  }
  set->setValue(std::move(properties));
  return set;
}
} // namespace

void FeatureMetadata::checkBufferBudget(const cgltf_data &data) {
  bool usesMetadata=false;
  for (std::size_t i=0;i<data.data_extensions_count;++i)
    if (std::string_view(data.data_extensions[i].name)=="EXT_structural_metadata") usesMetadata=true;
  for (std::size_t m=0;!usesMetadata && m<data.meshes_count;++m) {
    for (std::size_t p=0;p<data.meshes[m].primitives_count;++p) {
      const auto &prim=data.meshes[m].primitives[p];
      for (std::size_t i=0;i<prim.extensions_count;++i)
        if (std::string_view(prim.extensions[i].name)=="EXT_mesh_features" ||
            std::string_view(prim.extensions[i].name)=="EXT_structural_metadata") usesMetadata=true;
      if (attribute(prim,"_BATCHID") || attribute(prim,"BATCHID")) usesMetadata=true;
    }
  }
  if (!usesMetadata) return;
  // cgltf allocates each URI buffer at its declared length. Apply the aggregate
  // cap before asking it to read files or decode data URIs.
  auto remaining=tiles::Limits{}.residentBytes;
  for (std::size_t b=0;b<data.buffers_count;++b) {
    if (data.buffers[b].size>remaining) invalid("glTF metadata buffer budget");
    remaining-=data.buffers[b].size;
  }
}

void FeatureMetadata::readDeclarations(const cgltf_data &data,const std::string &path,
                                       const GltfReader *read) {
  document_=extension(data.data_extensions,data.data_extensions_count,"EXT_structural_metadata",limits_);
  if (!document_) return;
  if (!document_->isObject()) invalid("invalid structural metadata declaration");
  for (auto name:{"propertyTables","propertyTextures","propertyAttributes"}) {
    if (auto *list=document_->member(name); list && (!list->isArray() || list->array().size()>limits_.children))
      invalid("structural metadata declaration count");
  }
  auto *tables=document_->member("propertyTables");
  if (!tables && !document_->member("propertyTextures") && !document_->member("propertyAttributes")) return;
  auto view=[&](const Value &v) {
    auto i=count(v,data.buffer_views_count);
    if (i>=data.buffer_views_count) invalid("property buffer view index");
    return buffer(data.buffer_views[i]);
  };
  schema_=document_->member("schema");
  if (!schema_) {
    auto url=field(*document_,"schemaUri").str();
    if (url.starts_with("data:")) {
      if (url.size()>limits_.jsonBytes) invalid("schema data URI size");
      auto text=extract::shader_detail::decodeDataUrl(std::string(url));
      if (!text) invalid("invalid schema data URI");
      externalSchema_=readJson({reinterpret_cast<const std::uint8_t *>(text->data()),text->size()},limits_);
    } else if (read) {
      auto bytes=(*read)(uri(field(*document_,"schemaUri")));
      if (!bytes || bytes->empty() || bytes->size()>limits_.jsonBytes) invalid("external schema size");
      externalSchema_=readJson(*bytes,limits_);
    } else {
      auto dir=pathText(utf8Path(path).parent_path());
      auto local=codec::confineLocalIncludePath(uri(field(*document_,"schemaUri")),dir,dir);
      if (!local) invalid("external schema outside model directory");
      std::ifstream input(utf8Path(*local),std::ios::binary|std::ios::ate);
      auto size=input.tellg();
      if (size<=0 || static_cast<std::uintmax_t>(size)>limits_.jsonBytes) invalid("external schema size");
      std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
      input.seekg(0);
      if (!input.read(reinterpret_cast<char *>(bytes.data()),size)) invalid("short external schema");
      externalSchema_=readJson(bytes,limits_);
    }
    schema_=externalSchema_.get();
  }
  if (!tables) return;
  core::MFNode decoded;
  for (const auto &t:tables->array())
    decoded.push_back(propertyTable(t,*schema_,view,budget_));
  tables_=metadataSet("propertyTables",std::move(decoded));
}

tiles::detail::Set FeatureMetadata::primitive(const cgltf_data &data,const cgltf_primitive &prim,std::size_t vertices) {
  core::MFNode sets;
  if (auto doc=extension(prim.extensions,prim.extensions_count,"EXT_mesh_features",limits_)) {
    const auto &features=field(*doc,"featureIds");
    if (!features.isArray() || features.array().empty() || features.array().size()>limits_.children)
      invalid("feature ID set count");
    for (const auto &f:features.array()) {
      budget_.consume(1,sizeof(nodes::MetadataSet));
      core::MFNode fields;
      auto rows=std::size_t(INT32_MAX)+1;
      if (auto *table=f.member("propertyTable")) {
        if (!tables_) invalid("missing feature property tables");
        auto i=count(*table,tables_->getValue().size());
        if (i>=tables_->getValue().size()) invalid("feature property table index");
        const auto &t=tables_->getValue()[i];
        rows=std::dynamic_pointer_cast<nodes::MetadataSet>(t)->getValue().size();
        fields.push_back(t);
      }
      count(field(f,"featureCount"),rows);
      std::optional<std::uint32_t> nullId;
      if (auto *v=f.member("nullFeatureId")) {
        nullId=static_cast<std::uint32_t>(count(*v,UINT32_MAX));
        fields.push_back(jsonProperty("nullFeatureId",*v,budget_));
      }
      auto *attr=f.member("attribute");
      if (auto *texture=f.member("texture")) {
        if (attr) invalid("ambiguous feature ID source");
        fields.push_back(textureBinding(*texture,data,prim,vertices,budget_));
      } else {
        const cgltf_accessor *a=nullptr;
        if (attr) {
          a=attribute(prim,"_FEATURE_ID_"+std::to_string(count(*attr,INT32_MAX)));
          if (!a) invalid("missing feature ID accessor");
        }
        fields.push_back(ids(a,vertices,rows,nullId,budget_));
      }
      auto *label=f.member("label");
      auto name=label ? std::string(label->str()) : "featureId_"+std::to_string(sets.size());
      sets.push_back(metadataSet(std::move(name),std::move(fields)));
    }
  }
  if (auto doc=extension(prim.extensions,prim.extensions_count,"EXT_structural_metadata",limits_)) {
    if (!doc->isObject()) invalid("invalid primitive structural metadata");
    for (bool textures:{true,false}) {
      const char *key=textures ? "propertyTextures" : "propertyAttributes";
      auto *refs=doc->member(key);
      if (!refs) continue;
      auto *list=document_ ? document_->member(key) : nullptr;
      if (!schema_ || !list || !refs->isArray() || refs->array().size()>limits_.children)
        invalid("invalid structural metadata references");
      for (const auto &ref:refs->array()) {
        const auto i=count(ref,list->array().size());
        if (i>=list->array().size()) invalid("structural metadata index");
        auto set=textures ? propertyTexture(list->at(i),*schema_,data,prim,vertices,budget_)
                          : attributeRows(list->at(i),*schema_,prim,vertices,budget_);
        set->setName((textures ? "propertyTexture_" : "propertyAttribute_")+std::to_string(i));
        sets.push_back(std::move(set));
      }
    }
  }
  auto *batch=attribute(prim,"_BATCHID");
  if (!batch) batch=attribute(prim,"BATCHID");
  if (batch) sets.push_back(metadataSet("batch",{ids(batch,vertices,std::size_t(INT32_MAX)+1,{},budget_)}));
  if (tables_) sets.push_back(tables_);
  return sets.empty() ? nullptr : metadataSet("meshFeatures",std::move(sets));
}

} // namespace x3d::runtime::importer
