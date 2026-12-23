// Floor emitted document versions at X3D 3.0, including hand-built documents,
// and spell enum tokens the way the declared version does.
#ifndef X3D_CODECS_VERSION_HEADER_HPP
#define X3D_CODECS_VERSION_HEADER_HPP

#include "x3d/core/X3Denums.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <charconv>
#include <string>
#include <string_view>

namespace x3d::codec {

/// X3D has no version below 3.0; floor a sub-3.0/legacy token to "3.0" so the
/// emitted header is always valid. >= 3.0 (incl. future) passes
/// through, and a token with no leading integer major floors to "3.0". Only
/// the leading run of digits and dots is kept: the version is read verbatim
/// from the input and is written into headers, attributes and the DOCTYPE.
inline std::string headerVersion(const std::string &v) {
  std::size_t n = 0;
  while (n < v.size() && ((v[n] >= '0' && v[n] <= '9') || v[n] == '.')) ++n;
  const std::string kept = v.substr(0, n);
  int major = 0;
  const char *end = kept.data() + kept.size();
  if (std::from_chars(kept.data(), end, major).ec != std::errc{})
    return "3.0"; // no leading integer major
  return (major < 3) ? std::string("3.0") : kept;
}

/// An enum field's token(s) as a document declaring `version` spells them:
/// "SPHERE-LOCAL" for 4.0 and earlier, "SPHERE_LOCAL" from 4.1. An empty or
/// unparsable version keeps the current spelling.
inline std::string enumTokensForDocVersion(const std::string &tokens,
                                           const std::string &version) {
  const char *b = version.data();
  const char *e = b + version.size();
  int major = 0, minor = 0;
  auto r = std::from_chars(b, e, major);
  if (r.ec != std::errc{} || r.ptr == e || *r.ptr != '.') return tokens;
  if (std::from_chars(r.ptr + 1, e, minor).ec != std::errc{}) return tokens;
  return core::enumTokensForVersion(tokens, major, minor);
}

/// Whether the default of `field` depends on the document's version
/// (runtime::applyVersionDefaults). The X3D writers always write such a field,
/// so its value does not change with the version the output is read as.
inline bool defaultVariesByVersion(const nodes::X3DNode &node, std::string_view field) {
  return (field == "beamWidth" && node.nodeTypeName() == "SpotLight") ||
         (field == "upVector" && node.nodeTypeName() == "TextureProjector");
}

} // namespace x3d::codec

#endif // X3D_CODECS_VERSION_HEADER_HPP
