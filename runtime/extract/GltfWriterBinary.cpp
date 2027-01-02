#include "gltf/GltfWriterDetail.hpp"
#include "GltfExtras.hpp"
#include "Utf8.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace x3d::runtime::extract::gltf_detail {

std::string num(double v) {
  if (!std::isfinite(v) || v == 0.0) v = 0.0; // also folds -0 to 0
  // to_chars ignores LC_NUMERIC; snprintf would emit ',' under some locales.
  char buf[40];
  const auto res = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::general, 9);
  return std::string(buf, res.ptr);
}

// A JSON string literal; malformed UTF-8 bytes become U+FFFD (the JSON chunk
// must be UTF-8).
std::string quote(const std::string &text) {
  const bool malformed = codec::utf8::firstInvalid(text) != std::string::npos;
  const std::string cleaned = malformed ? codec::utf8::sanitize(text) : std::string();
  const std::string &s = malformed ? cleaned : text;
  std::string out = "\"";
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof buf, "\\u%04x", c);
          out += buf;
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  return out + "\"";
}

std::string join(const std::vector<std::string> &parts) {
  std::string out;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (i) out += ",";
    out += parts[i];
  }
  return out;
}

const std::string &x3dExtrasHead() {
  static const std::string head =
      "\"extras\":{\"x3d\":{\"format\":" + std::to_string(kGltfExtrasFormat) + ",";
  return head;
}

std::string x3dExtras(const std::string &members) { return x3dExtrasHead() + members + "}}"; }

std::string array(std::initializer_list<double> values) {
  std::vector<std::string> parts;
  for (double v : values) parts.push_back(num(v));
  return "[" + join(parts) + "]";
}

std::string nameMember(const X3DNode *node) {
  return node && !node->getDEF().empty() ? ",\"name\":" + quote(node->getDEF()) : std::string();
}

/// Bytes of the binary chunk so far.
std::size_t Writer::binaryBytes() const { return binBytes_; }

std::string Writer::finish() {
  writeAnimations();
  if (cameras_.size() > 1 && (!fogScopes_.empty() || !animatedTargets_.empty() ||
                              !keptTransforms_.empty()))
    prioritizeCamera();
  report_.nodes = itemNodes_;
  report_.lights = lights_.size();
  report_.cameras = cameras_.size();
  // Several bindings may share a frame. Its single marker names the union
  // of their palettes, while each skin keeps its own inverse bind accessor.
  for (const auto &[anchor, marker] : skinMarkers_) {
    const auto &humanoid = *marker.humanoid;
    std::vector<std::string> names, info;
    for (const auto &[node, name] : marker.jointNames)
      names.push_back(quote(std::to_string(node)) + ":" + quote(name));
    for (const auto &entry : humanoid.getInfo()) info.push_back(quote(entry));
    const std::string hanim =
        "\"hanim\":{\"name\":" + quote(humanoid.getName()) +
        ",\"loa\":" + std::to_string(humanoid.getLoa()) +
        ",\"version\":" + quote(to_string(humanoid.getVersion())) +
        ",\"info\":[" + join(info) + "],\"skeletalConfiguration\":" +
        quote(humanoid.getSkeletalConfiguration()) + ",\"jointNames\":{" + join(names) + "}}";
    // A LocalFog scope node already holds extras.x3d; share that object.
    std::string &body = nodes_[static_cast<std::size_t>(anchor)].body;
    if (const auto at = body.find(x3dExtrasHead()); at != std::string::npos)
      body.insert(at + x3dExtrasHead().size(), hanim + ",");
    else
      body += "," + x3dExtras(hanim);
  }
  std::vector<std::string> nodes;
  for (const Node &n : nodes_) {
    std::string json = n.body;
    if (!n.children.empty()) {
      std::vector<std::string> kids;
      kids.reserve(n.children.size());
      for (int c : n.children) kids.push_back(std::to_string(c));
      json += ",\"children\":[" + join(kids) + "]";
    }
    nodes.push_back(json + "}");
  }
  report_.meshes = meshes_.size();
  report_.materials = materials_.size();
  report_.textures = textures_.size();

  std::vector<std::string> top;
  top.push_back("\"asset\":{\"version\":\"2.0\",\"generator\":" +
                quote(options_.generator) + "}");
  std::vector<std::string> used;
  if (usesUnlit_) used.push_back("\"KHR_materials_unlit\"");
  if (usesPointer_) used.push_back("\"KHR_animation_pointer\"");
  if (usesSplats_) used.push_back("\"KHR_gaussian_splatting\"");
  if (!lights_.empty()) used.push_back("\"KHR_lights_punctual\"");
  if (!used.empty())
    top.push_back("\"extensionsUsed\":[" + join(used) + "]");
  if (!lights_.empty())
    top.push_back("\"extensions\":{\"KHR_lights_punctual\":{\"lights\":[" +
                  join(lights_) + "]}}");
  std::vector<std::string> roots;
  roots.reserve(roots_.size());
  for (int r : roots_) roots.push_back(std::to_string(r));
  top.push_back("\"scene\":0");
  std::vector<std::string> scene;
  if (!roots.empty()) scene.push_back("\"nodes\":[" + join(roots) + "]");
  if (!sceneExtras_.empty())
    scene.push_back(x3dExtras(join(sceneExtras_)));
  top.push_back("\"scenes\":[{" + join(scene) + "}]");
  auto section = [&](const char *name, const std::vector<std::string> &v) {
    if (!v.empty())
      top.push_back(std::string("\"") + name + "\":[" + join(v) + "]");
  };
  section("nodes", nodes);
  section("meshes", meshes_);
  section("skins", skins_);
  section("materials", materials_);
  section("textures", textures_);
  section("images", images_);
  section("samplers", samplers_);
  section("cameras", cameras_);
  section("animations", animationJson_);
  section("accessors", accessors_);
  section("bufferViews", views_);
  if (binBytes_)
    top.push_back("\"buffers\":[{\"byteLength\":" +
                  std::to_string(binBytes_) + "}]");
  std::string json = "{" + join(top) + "}";
  while (json.size() % 4) json += ' ';

  std::string out;
  auto u32 = [&](std::size_t v) {
    const std::uint32_t x = static_cast<std::uint32_t>(v);
    const unsigned char b[4] = {
        static_cast<unsigned char>(x), static_cast<unsigned char>(x >> 8),
        static_cast<unsigned char>(x >> 16),
        static_cast<unsigned char>(x >> 24)};
    out.append(reinterpret_cast<const char *>(b), 4);
  };
  const std::size_t total =
      12 + 8 + json.size() + (binBytes_ ? 8 + binBytes_ : 0);
  out.reserve(total);
  u32(0x46546C67); // "glTF"
  u32(2);
  u32(total);
  u32(json.size());
  u32(0x4E4F534A); // "JSON"
  out += json;
  if (binBytes_) {
    u32(binBytes_);
    u32(0x004E4942); // "BIN\0"
    for (const std::string &chunk : binChunks_) out += chunk;
  }
  return out;
}

// Keep neighbouring small views together without repeatedly moving the
// entire BIN chunk as it grows. Large views get their own storage.
std::size_t Writer::appendBinary(const void *data, std::size_t bytes) {
  const std::size_t offset = binBytes_;
  if (!bytes) return offset;
  const std::size_t padding = (4 - bytes % 4) % 4;
  const std::size_t padded = bytes + padding;
  if (padded > std::string{}.max_size() - offset)
    throw std::length_error("glTF: binary chunk too large");
  constexpr std::size_t chunkSize = 128 * 1024;
  if (binChunks_.empty() || binChunks_.back().size() + padded > chunkSize)
    binChunks_.emplace_back();
  std::string &chunk = binChunks_.back();
  if (padding) chunk.reserve(chunk.size() + padded);
  chunk.append(static_cast<const char *>(data), bytes);
  chunk.append(padding, '\0');
  binBytes_ += padded;
  return offset;
}

// Append little-endian floats / uint32s as a 4-byte-aligned buffer view.
// `target` 0 marks data that is not vertex data (animation samples).
int Writer::view(const void *data, std::size_t bytes, int target) {
  const std::size_t offset = appendBinary(data, bytes);
  views_.push_back("{\"buffer\":0,\"byteOffset\":" + std::to_string(offset) +
                   ",\"byteLength\":" + std::to_string(bytes) +
                   (target ? ",\"target\":" + std::to_string(target) : "") +
                   "}");
  return static_cast<int>(views_.size()) - 1;
}

} // namespace x3d::runtime::extract::gltf_detail
