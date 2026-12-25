// SceneStage.hpp — new node lists for a running scene, all taken or none.
#ifndef X3D_RUNTIME_SCENE_STAGE_HPP
#define X3D_RUNTIME_SCENE_STAGE_HPP

#include "X3DExecutionContext.hpp"

#include <any>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

/// Writes node fields and the root list at once, before anything observes them,
/// so the scene's rules check each write against the ones before it. commit()
/// makes the whole of it one change of the scene: a node that goes from one list
/// to another never leaves. Without commit(), destruction puts every value back.
/// Use it between ticks and outside callbacks.
class SceneStage {
public:
  /// Throws std::logic_error during a tick or a callback of a scene edit.
  SceneStage(X3DExecutionContext &ctx, Scene &scene);
  ~SceneStage();
  SceneStage(const SceneStage &) = delete;
  SceneStage &operator=(const SceneStage &) = delete;

  /// What X3DExecutionContext::writeField would answer. A PROTO interface field
  /// reaches every body field it feeds, or none.
  FieldWriteResult write(X3DNode *node, const std::string &field, const std::any &value);
  /// False when the scene's rules refuse a new root node.
  bool insertRoot(std::size_t index, const SFNode &node);
  void removeRoot(std::size_t index);
  /// Whether the scene holds the node once these writes are committed.
  bool holds(const X3DNode *node);
  /// Nodes that the writes so far brought in, with what they hold.
  const std::unordered_set<const X3DNode *> &placed() const { return placed_; }
  std::shared_ptr<X3DNode> placedRef(const X3DNode *node) const;
  /// The nodes whose fields were written, in order of their first write.
  std::vector<X3DNode *> written() const;
  /// Update the scene, then tell listeners. An exception from a system or a
  /// listener leaves the change in place.
  void commit();

private:
  struct Write {
    FieldAddress at;
    FieldInfo info;
    std::any before;
  };
  FieldWriteResult store(const FieldAddress &target, const std::any &value);
  void track(const std::any &value);
  MFNode &changedRoots();
  void plan();
  void putBack() noexcept;

  X3DExecutionContext &ctx_;
  Scene &scene_;
  std::vector<Write> writes_; // one per field
  std::optional<MFNode> rootsBefore_;
  std::unordered_set<const X3DNode *> placed_, frozen_;
  std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>> placedRefs_;
  X3DExecutionContext::ChildEdit edit_;
  X3DExecutionContext::RootChange roots_;
  bool rootsChanged_ = false, planned_ = false, committed_ = false;
  std::optional<std::vector<std::weak_ptr<X3DNode>>> contextRoots_; // the context's own list, once plan() replaced it
  std::optional<X3DExecutionContext::ListChange> change_;
  std::unordered_set<const X3DNode *> reached_; // when only a walk of the scene can tell
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCENE_STAGE_HPP
