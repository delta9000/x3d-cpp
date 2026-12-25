#include "rights.hpp"

#include "AssetDocumentResolvers.hpp"
#include "DynamicField.hpp"
#include "FieldRead.hpp"
#include "X3DEventGraph.hpp"

#include <algorithm>
#include <cctype>

namespace x3d::x3drc {

using core::AccessType;
using core::FieldInfo;
using nodes::X3DNode;

namespace {
const std::set<std::string> kDis{"EspduTransform", "ReceiverPdu", "SignalPdu", "TransmitterPdu", "DISEntityManager"};
// What only draws or plays the bytes it fetches.
const std::set<std::string> kMedia{"ImageTexture", "ImageCubeMapTexture", "ImageTexture3D", "MovieTexture",
                                   "AudioClip",    "BufferAudioSource",   "Background"};
} // namespace

bool isUrlField(std::string_view name) { return name == "url" || (name.size() > 3 && name.ends_with("Url")); }

bool reachesOutside(const X3DNode &node, const std::string &field) {
  static const std::set<std::string> endpoints{"address", "port", "multicastRelayHost",
                                               "multicastRelayPort", "networkMode"};
  const std::string type = node.nodeTypeName();
  if (isUrlField(field) || type == "MicrophoneSource" || field == "streamIdentifier" ||
      (kDis.count(type) && endpoints.count(field)))
    return true;
  if (field != "load") return false;
  const auto &fields = node.fields();
  return std::any_of(fields.begin(), fields.end(),
                     [&](const FieldInfo &f) { return isUrlField(f.x3dName); });
}

bool holdsCode(const X3DNode &node) {
  static const std::set<std::string> code{"Script",         "ShaderProgram",  "ShaderPart",
                                          "PackagedShader", "ComposedShader", "ProgramShader"};
  return code.count(node.nodeTypeName()) > 0;
}

bool holdsPrivateNodes(const X3DNode &node) {
  static const std::set<std::string> audio{"MicrophoneSource", "StreamAudioSource", "StreamAudioDestination"};
  return holdsCode(node) || audio.count(node.nodeTypeName());
}

bool addsReach(const X3DNode &node) {
  const std::string type = node.nodeTypeName();
  return holdsPrivateNodes(node) || kDis.count(type) || type == "Inline" || type == "InlineGeometry";
}

bool takesUrls(const std::vector<std::string> &prefixes, const X3DNode &node, const std::string &field) {
  return !prefixes.empty() && isUrlField(field) && kMedia.count(node.nodeTypeName());
}

bool urlsAllowed(const std::vector<std::string> &prefixes, const X3DNode &node, const std::string &field,
                 const core::MFString &urls, const std::string &base) {
  if (!takesUrls(prefixes, node, field)) return false;
  return std::ranges::all_of(urls, [&](const std::string &url) {
    if (url.starts_with("data:")) return std::ranges::find(prefixes, "data:") != prefixes.end();
    const std::string full = codec::asset_document_detail::resolveUrl(url, base);
    // Forms that a loader could still turn into another path.
    if (std::ranges::any_of(full, [](unsigned char c) { return c <= ' ' || c == 0x7f || c == '\\'; })) return false;
    std::string low = full;
    std::ranges::transform(low, low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const char *part : {"..", "%2e", "%2f", "%5c"})
      if (low.find(part) != std::string::npos) return false;
    return std::ranges::any_of(prefixes, [&](const std::string &prefix) {
      return prefix != "data:" && full.starts_with(prefix);
    });
  });
}

std::optional<std::string> leadsOutside(runtime::X3DExecutionContext &ctx, const X3DNode *node,
                                        const std::string &field, RouteWalk &walk) {
  std::set<RouteWalk::Field> seen;
  std::vector<RouteWalk::Field> open;
  const auto follow = [&](const X3DNode *n, const std::string &out) -> std::optional<std::string> {
    for (const auto &to : ctx.graph().sinks({const_cast<X3DNode *>(n), out})) {
      if (reachesOutside(*to.node, to.field)) return to.node->nodeTypeName() + "." + to.field;
      RouteWalk::Field next{to.node, to.field};
      if (!holdsCode(*to.node) && !walk.harmless.count(next) && seen.insert(next).second)
        open.push_back(std::move(next));
    }
    return std::nullopt;
  };
  open.push_back({node, field});
  while (!open.empty()) {
    const auto [n, in] = std::move(open.back());
    open.pop_back();
    if (auto hit = follow(n, in)) return hit;
    if (in == "metadata" || in == "description") continue;
    const auto *info = runtime::findField(*n, in);
    const bool inputOnly = info && info->access == AccessType::InputOnly;
    for (const auto &f : n->fields())
      if (f.access == AccessType::OutputOnly ||
          (inputOnly && f.access == AccessType::InputOutput)) // BooleanToggle.toggle
        if (auto hit = follow(n, f.x3dName)) return hit;
  }
  walk.harmless.merge(seen);
  return std::nullopt;
}

} // namespace x3d::x3drc
