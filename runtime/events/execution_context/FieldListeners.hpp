// Field-write, field and detach listeners. A callback may add or remove
// listeners while a write is being delivered: the write goes to the listeners
// registered before it, less any removed since.
#ifndef X3D_RUNTIME_FIELD_LISTENERS_HPP
#define X3D_RUNTIME_FIELD_LISTENERS_HPP

#include "X3DExecutionContext.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

class FieldListeners {
public:
  using Id = X3DExecutionContext::ListenerId;
  using Listener = X3DExecutionContext::FieldListener;
  using DetachListener = X3DExecutionContext::NodeDetachListener;

private:
  struct Global {
    Id id;
    const X3DNode *owner; // nullptr = context-lifetime listener
    Listener fn;
  };
  struct Node {
    Id id;
    Listener fn;
  };
  struct Field {
    Id id;
    std::string field; // canonical
    Listener fn;
    bool protoOutput;
  };
  struct Detach {
    Id id;
    DetachListener fn;
  };
  using NodeMap = std::unordered_map<const X3DNode *, std::vector<Node>>;
  using FieldMap = std::unordered_map<const X3DNode *, std::vector<Field>>;

public:
  /// Every write. Detaching `owner`, if there is one, removes the listener.
  Id add(const X3DNode *owner, Listener fn);
  Id addNode(const X3DNode *node, Listener fn);
  /// `field` is canonical, or a PROTO output that deliverOutput() reports.
  Id addField(const X3DNode *node, std::string field, Listener fn, bool protoOutput);
  Id addDetach(DetachListener fn);
  bool remove(Id id);
  void removeOwned(const X3DNode *owner);

  /// Move the field listeners of `from`. `target` edits the field and the PROTO
  /// output flag, and returns the new node or null to drop the listener.
  void retargetFields(const X3DNode *from,
                      const std::function<const X3DNode *(std::string &, bool &)> &target);

  bool empty() const { return !hasSceneWide() && !hasNodes(); }
  /// Whether any listener is found other than by the written node alone.
  bool hasSceneWide() const { return !global_->empty() || !fields_->empty(); }
  bool hasNodes() const { return !nodes_->empty(); }
  bool contains(const X3DNode *node) const { return nodes_->contains(node); }
  /// Changes with every registration.
  std::uint64_t generation() const { return nextId_; }

  void notifyDetached(const X3DNode *node) const;

  /// The listeners of one write, as they were when it began.
  class Dispatch {
  public:
    /// `nodeLive` is false for a removed node, which only the global listeners hear.
    Dispatch(const FieldListeners &listeners, bool nodeLive);
    bool empty() const { return global_->empty() && !nodes_ && !fields_; }
    bool observes(const X3DNode *node) const { return fields_ && fields_->contains(node); }
    /// Listeners owned by a node in `removed` are skipped.
    void deliver(const X3DExecutionContext::FieldEvent &event,
                 const std::unordered_set<const X3DNode *> &removed) const;
    /// To the PROTO output listeners of a node that observes() accepted.
    void deliverOutput(const X3DExecutionContext::FieldEvent &event) const;

  private:
    bool live(Id id) const {
      return listeners_.removals_ == removals_ || listeners_.index_.contains(id);
    }
    const FieldListeners &listeners_;
    const std::shared_ptr<const std::vector<Global>> global_;
    std::shared_ptr<const NodeMap> nodes_;
    std::shared_ptr<const FieldMap> fields_;
    const std::uint64_t removals_;
  };

private:
  enum class Kind : std::uint8_t { Global, Node, Field, Detach };
  // Shared so a dispatch snapshots them by reference, not by deep-copying
  // thousands of std::functions per field write (see writable()).
  std::shared_ptr<std::vector<Global>> global_ = std::make_shared<std::vector<Global>>();
  std::shared_ptr<NodeMap> nodes_ = std::make_shared<NodeMap>();
  std::shared_ptr<FieldMap> fields_ = std::make_shared<FieldMap>();
  std::shared_ptr<std::vector<Detach>> detach_ = std::make_shared<std::vector<Detach>>();
  std::unordered_map<Id, std::pair<Kind, const X3DNode *>> index_;
  Id nextId_ = 1;
  std::uint64_t removals_ = 0; // bumped by every removal; see Dispatch::live
};

} // namespace x3d::runtime

#endif
