// What a session below admin may not touch: code, and the fields that make the
// host fetch, listen or open a socket (docs/wiki/reference/x3drc.md#roles).
#ifndef X3DRC_RIGHTS_HPP
#define X3DRC_RIGHTS_HPP

#include "FieldValue.hpp"
#include "X3DExecutionContext.hpp"

#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace x3d::x3drc {

/// Whether a field holds addresses: `url`, or one of the `*Url` fields.
bool isUrlField(std::string_view field);

/// Fields that make the host fetch, listen or open a socket: url fields (`url`
/// and the Background `*Url` family), `load` on nodes that fetch a url, every
/// field of MicrophoneSource, stream and device names, and DIS endpoints.
bool reachesOutside(const nodes::X3DNode &node, const std::string &field);

/// Nodes that hold code. All their fields are denied below admin.
bool holdsCode(const nodes::X3DNode &node);

/// Nodes that run code, listen or open a socket by standing in the scene,
/// whatever their fields hold: only admin adds them.
bool addsReach(const nodes::X3DNode &node);

/// Nodes whose own lists of nodes only admin changes: parts of a shader, what a
/// Script refers to, what goes out on a stream.
bool holdsPrivateNodes(const nodes::X3DNode &node);

inline bool deniedBelowAdmin(const nodes::X3DNode &node, const std::string &field) {
  return holdsCode(node) || reachesOutside(node, field);
}

/// The policy's `urls`: what an editor may have an image, movie or sound load.
/// Relative urls count as what they resolve to against `base`.
bool urlsAllowed(const std::vector<std::string> &prefixes, const nodes::X3DNode &node, const std::string &field,
                 const core::MFString &urls, const std::string &base);
/// Whether any url of that field could pass urlsAllowed.
bool takesUrls(const std::vector<std::string> &prefixes, const nodes::X3DNode &node, const std::string &field);

/// Fields whose value can travel on to a field that reaches outside.
struct RouteWalk {
  using Field = std::pair<const nodes::X3DNode *, std::string>;
  std::set<Field> harmless; ///< followed to the end in an earlier walk
};

/// Where a write to `field` can carry a value that reaches outside, along the
/// scene's ROUTEs: the first such field, as Type.field. A node passes what it
/// receives to its own outputs (a sequencer's keyValue leaves as
/// value_changed). The walk ends at nodes that hold code: what those do with an
/// input is their author's choice.
std::optional<std::string> leadsOutside(runtime::X3DExecutionContext &ctx, const nodes::X3DNode *node,
                                        const std::string &field, RouteWalk &walk);

} // namespace x3d::x3drc

#endif // X3DRC_RIGHTS_HPP
