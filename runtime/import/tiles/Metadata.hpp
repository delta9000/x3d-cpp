#pragma once

#include "TileData.hpp"
#include "ResourceBudget.hpp"
#include "x3d/nodes/MetadataSet.hpp"

#include <unordered_map>

namespace x3d::tiles::detail {

using Set = std::shared_ptr<nodes::MetadataSet>;
using Node = core::SFNode;

// One budget across all entities, rows and columns of the input document.
struct MetadataBudget {
  std::size_t values, bytes;
  void consume(std::size_t n, std::size_t width);
  void charge(std::size_t n); // bytes alone
  // One feature ID per vertex or point. The geometry limits bound their number,
  // so they cost bytes and leave the value budget to properties.
  void chargeIds(std::size_t n);
  template<class T> std::shared_ptr<T> node(std::string_view name) {
    consume(1,sizeof(T)+sizeof(Node)+64);
    consume(name.size(),1);
    parse_meter::chargeNode();
    auto result=std::make_shared<T>();
    result->setName(std::string(name));
    return result;
  }
};

// Finds members of documents that outlive it. Repeated queries of a wide
// object, such as a schema's classes, sort its names once.
class MemberIndex {
public:
  const Value *find(const Value &object, std::string_view name);
  const Value &field(const Value &object, std::string_view name);
private:
  std::unordered_map<const Value *,std::vector<const json::Member *>> sorted;
};

Set entity(const Value *value, std::string_view name, MetadataBudget &, const Value *schema, MemberIndex &);
Node jsonProperty(std::string_view name, const Value &v, MetadataBudget &);
Set batchTable(const Value &, Bytes binary, std::size_t rows, MetadataBudget &);
unsigned propertyTexelBytes(const Value &definition,std::string_view component);
using BufferView = std::function<Bytes(const Value &)>;
using PropertyColumn = std::function<Bytes(const Value &property,const Value &definition)>;
Set structuralRows(const Value &table,const Value &schema,std::size_t rows,const BufferView &view,
                   const PropertyColumn &column,MetadataBudget &);
Set propertyTable(const Value &table, const Value &schema, const std::function<Bytes(const Value &)> &view,
                  MetadataBudget &);
Node featureIds(core::MFInt32 ids);
Set metadataSet(std::string name, core::MFNode children);
const Value *metadataExtension(const Value &);

} // namespace x3d::tiles::detail
