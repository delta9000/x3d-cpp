// SceneInfo.hpp — what script services report about the running world beyond
// its node tables: its ROUTEs, the supported profiles and the document's
// metadata (ISO/IEC 19775-2 6.3, 6.4). Shared by the ECMAScript browser
// services and the X3DRC Java Script host.
#ifndef X3D_RUNTIME_SCENE_INFO_HPP
#define X3D_RUNTIME_SCENE_INFO_HPP

#include "CoreTypes.hpp"
#include "X3DFieldAddress.hpp"

#include <string>
#include <utility>
#include <vector>

namespace x3d::runtime {
enum class Profile;
class Scene;
class X3DDocument;
class X3DExecutionContext;
} // namespace x3d::runtime

namespace x3d::runtime::scene_info {

/// The ROUTEs between scene nodes, in the route graph's order.
std::vector<std::pair<FieldAddress, FieldAddress>> routes(X3DExecutionContext &ctx);

/// Public field declarations of the node or of its visible prototype.
FieldTable fields(const X3DExecutionContext &ctx, const Scene *scene, const X3DNode &node);

/// Every profile the runtime supports, smallest first.
std::vector<Profile> supportedProfiles();

/// The encoding a world url names by its extension (".gz" and a query
/// ignored): "XML", "VRML" (ClassicVRML), "ASCII" (VRML97), "BINARY", "JSON",
/// else "NONE".
std::string encodingOf(const std::string &url);

/// Give `name` the one value `content`, replacing its earlier values.
void setMeta(X3DDocument &document, const std::string &name, const std::string &content);
/// Remove every value of `name`; false when it had none.
bool removeMeta(X3DDocument &document, const std::string &name);

} // namespace x3d::runtime::scene_info

#endif // X3D_RUNTIME_SCENE_INFO_HPP
