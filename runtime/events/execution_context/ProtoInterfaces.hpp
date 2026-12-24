// The IS-connected interface fields of the scene's PROTO instances, and the
// newest event of each outputOnly field that a PROTO body supplies.
#ifndef X3D_RUNTIME_PROTO_INTERFACES_HPP
#define X3D_RUNTIME_PROTO_INTERFACES_HPP

#include "X3DExecutionContext.hpp"

#include <any>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

class ProtoInterfaces {
public:
  using Field = X3DExecutionContext::ProtoInterfaceField;
  using Owners = OrderedNodeMap<const X3DNode, std::shared_ptr<X3DNode>>;

  /// Read the instances of `scene` and its Inlines, except the nodes `removed`
  /// reports. An output that is still declared keeps its newest event.
  /// Instances that share a source are ordered as in `attached`.
  void index(const Scene &scene, const DynamicFieldStore &fields, const Owners &attached,
             const std::function<bool(const X3DNode *)> &removed);
  /// Read one more instance of `scene`, whose body no other instance shares.
  void add(const Scene &scene, const X3DNode *node, const DynamicFieldStore &fields);
  void removeNodes(const std::unordered_set<const X3DNode *> &nodes);
  void clearOutputs() { outputs_.clear(); }

  /// The interface field `field` or its `set_`/`_changed` alias, if connected.
  std::optional<Field> find(const X3DNode *node, const std::string &field, bool asSource) const;

  /// The interface fields that are connected to `target`, in no order.
  std::vector<FieldAddress> exposing(const FieldAddress &target) const;
  /// The same for any field of `node`.
  std::vector<FieldAddress> exposing(const X3DNode *node) const;

  /// The type of a body-supplied output, and its newest or current value.
  std::optional<X3DFieldType> outputType(const FieldAddress &output) const;
  std::any outputValue(const FieldAddress &output, const DynamicFieldStore &fields) const;

  struct Delivery {
    FieldAddress address;
    X3DFieldType type;
    std::any value;
  };
  bool hasSources() const { return !outputsBySource_.empty(); }
  /// Record a write to a body field. Returns the outputs that accept it at
  /// `now` and whose node is `observed`, in declaration order.
  std::vector<Delivery> record(const FieldAddress &source, const std::any &value, double now,
                               const DynamicFieldStore &fields,
                               const std::function<bool(const X3DNode *)> &observed);

private:
  struct Output {
    X3DFieldType type;
    std::vector<FieldAddress> sources;
    std::optional<double> time;
    std::any value;
  };
  using Removed = std::function<bool(const X3DNode *)>;
  void read(const Scene &scope, X3DNode *node, const ProtoInstance &instance, const DynamicFieldStore &store,
            const Removed &removed, std::unordered_map<FieldAddress, Output> &previous);

  std::unordered_map<FieldAddress, Field> fields_;
  std::unordered_map<const X3DNode *, std::vector<FieldAddress>> exposed_; // by target node: interface fields
  std::unordered_map<FieldAddress, Output> outputs_;
  std::unordered_map<FieldAddress, std::vector<FieldAddress>> outputsBySource_;
};

} // namespace x3d::runtime

#endif
