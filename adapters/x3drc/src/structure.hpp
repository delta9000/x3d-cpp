// update.structure without its sessions: new nodes from text, the edits of one
// request, and the count of what clients have added (docs/wiki/reference/x3drc.md#editing-the-structure).
#ifndef X3DRC_STRUCTURE_HPP
#define X3DRC_STRUCTURE_HPP

#include "fail.hpp"
#include "rights.hpp"

#include "RuntimeSession.hpp"
#include "x3drc/server.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::x3drc {

using NodeRef = std::shared_ptr<nodes::X3DNode>;

/// Nodes made from the text of an insert, part of the session but not placed.
struct NewNodes {
  std::vector<NodeRef> roots;
  std::vector<NodeRef> all;
  std::map<std::string, NodeRef> names; ///< by DEF
  std::size_t routes = 0;
};

/// What clients have added to the scene and is still alive, whichever session
/// did it: sessions come and go, their nodes stay.
class ClientContent {
public:
  ClientContent(runtime::RuntimeSession &session, const Limits &limits) : rt_(session), limits_(limits) {}

  /// Throws resource_limit when the scene has no room for them.
  void add(const NewNodes &made);
  void addRoute(const NodeRef &from, const NodeRef &to);
  void checkRoutes(std::size_t more);
  /// A field of `node` is about to hold `value`.
  void write(const nodes::X3DNode *node, const runtime::FieldValue &value);
  /// Throws resource_limit when the scene has no room for `more` placements.
  void checkPlacements(std::int64_t more);
  void place(std::int64_t change) { placements_ += change; }

private:
  static constexpr std::size_t kMinSweep = 256;
  struct Made {
    std::weak_ptr<nodes::X3DNode> node;
    std::size_t bytes, routes;
  };
  struct Wire {
    std::weak_ptr<nodes::X3DNode> from, to;
  };
  void recount();
  /// Recounts once the tables have doubled: a weak_ptr keeps its node's allocation.
  void sweep();
  std::int64_t inScene() const;

  runtime::RuntimeSession &rt_;
  const Limits &limits_;
  std::unordered_map<const nodes::X3DNode *, Made> made_;
  std::vector<Wire> wires_;
  std::size_t sweepAt_ = kMinSweep;
  std::size_t bytes_ = 0, routes_ = 0;
  std::int64_t placements_ = 0;
  std::optional<std::int64_t> atFirst_; ///< the placements before the first edit
};

/// The edits of one request.
struct EditPlan {
  struct Edit {
    runtime::SceneEdit::Kind kind;
    bool text = false;
    NewNodes made;
    std::size_t first = 0, count = 1; ///< in `steps`: one per root node of the text
  };
  std::vector<Edit> edits;
  std::vector<runtime::SceneEdit> steps;
  std::vector<std::size_t> editOf; ///< per step
  std::unordered_set<const nodes::X3DNode *> made;
  std::map<std::string, std::size_t> named; ///< `as` to its edit
  /// Nodes that must still stand in the scene when the edits run.
  struct Expected {
    NodeRef node;
    std::size_t edit;
    bool placed; ///< the node an insert places again, which may have been removed
  };
  std::vector<Expected> expected;

  /// `$name` or `$name::DEF`: null when no insert is named so; throws
  /// not_found when its text has no such DEF.
  NodeRef find(const std::string &name, const std::string &def) const;
};

/// Reads and checks the text of an insert, then makes it part of the session.
/// `nodes` is how many it may hold.
NewNodes createNodes(runtime::RuntimeSession &rt, const std::string &text, std::size_t nodes, Role role,
                     const Policy &policy);

/// `node` and all below it.
std::unordered_set<const nodes::X3DNode *> subtreeOf(const runtime::RuntimeSession &rt, const nodes::X3DNode &node);

/// An edit that finds the scene changed since the client looked.
Fail placementChanged(const char *reason, std::string message);

/// Throws when the client may not edit around this node: in a PROTO body, or in
/// the content of an Inline.
void checkEditable(runtime::RuntimeSession &rt, const NodeRef &node);

/// The rights of an editor on the ROUTE edits.
void checkRouteEdits(runtime::RuntimeSession &rt, const EditPlan &plan, Role role);

/// editScene for a plan, or a dry run of it. Throws Fail with `op` and `list`.
/// Returns what the edits add to the count of placements.
std::int64_t runEdits(runtime::RuntimeSession &rt, const EditPlan &plan, Role role, const Limits &limits,
                      ClientContent &content, bool commit, std::vector<runtime::NodeSlot> *slots);

} // namespace x3d::x3drc

#endif // X3DRC_STRUCTURE_HPP
