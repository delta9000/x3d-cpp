#include "BrowserState.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <span>
#include <stdexcept>
#include <utility>

namespace x3d::runtime {
namespace {

constexpr std::string_view kBoolean[] = {"TRUE", "FALSE"};
constexpr std::string_view kQuality[] = {"Low", "Medium", "High"};
constexpr std::string_view kMoving[] = {"Low", "Medium", "High", "Same"};
constexpr std::string_view kShading[] = {"Wireframe", "Flat", "Gouraud", "Phong"};

struct Option {
  std::string_view name;
  std::span<const std::string_view> values;
};

// ISO/IEC 19775-1 Table 9.2.
constexpr Option kOptions[] = {
    {"Antialiased", kBoolean},      {"Dashboard", kBoolean},         {"EnableInlineViewpoints", kBoolean},
    {"MotionBlur", kBoolean},       {"PrimitiveQuality", kQuality},  {"QualityWhenMoving", kMoving},
    {"Shading", kShading},          {"SplashScreen", kBoolean},      {"TextureQuality", kQuality},
};

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// The table's spelling of `value` for the option `name`, or empty.
std::string_view spelled(std::string_view name, std::string_view value) {
  const auto option = std::ranges::find(kOptions, name, &Option::name);
  if (option == std::end(kOptions)) return {};
  for (const std::string_view known : option->values)
    if (std::ranges::equal(known, value, {}, lower, lower)) return known;
  return {};
}

BrowserProperty boolean(std::string name, bool value) {
  return {std::move(name), BrowserProperty::Type::Boolean, value ? "true" : "false"};
}

} // namespace

const std::vector<BrowserProperty> &browserProperties() {
  static const std::vector<BrowserProperty> properties = {
      boolean("ABSTRACT_NODES", true),
      boolean("CONCRETE_NODES", true),
      boolean("EXTERNAL_INTERACTIONS", false), // 6.3.22: not for a Script's browser
      boolean("PROTOTYPE_CREATE", true),
      boolean("DOM_IMPORT", false),
      boolean("XML_ENCODING", true),
      boolean("CLASSIC_VRML_ENCODING", true),
      boolean("COMPRESSED_BINARY_ENCODING", false),
  };
  return properties;
}

void BrowserState::setDescription(std::string text) {
  if (text.size() > kMaxDescription) throw std::length_error("Browser.description: over 64 KiB");
  description_ = std::move(text);
}

void BrowserState::setRenderingProperties(const RenderingProperties &p) {
  using Type = BrowserProperty::Type;
  std::array<char, 32> memory{};
  const float megabytes = std::isfinite(p.textureMemory) ? std::max(0.f, p.textureMemory) : 0.f;
  const auto end = std::to_chars(memory.data(), memory.data() + memory.size(), megabytes).ptr;
  rendering_ = {
      {"Shading", Type::String, p.shading},
      {"MaxTextureSize", Type::String,
       std::to_string(p.maxTextureWidth) + "x" + std::to_string(p.maxTextureHeight)},
      {"TextureUnits", Type::Integer, std::to_string(p.textureUnits)},
      boolean("AntiAliased", p.antialiased),
      {"ColorDepth", Type::Integer, std::to_string(p.colorDepth)},
      {"TextureMemory", Type::Float, std::string(memory.data(), end)},
  };
}

bool BrowserState::offerOption(std::string_view name, std::string_view value) {
  const auto known = spelled(name, value);
  if (known.empty()) return false;
  options_.insert_or_assign(std::string(name), std::string(known));
  return true;
}

bool BrowserState::setOption(std::string_view name, std::string_view value) {
  return options_.contains(name) && offerOption(name, value);
}

int BrowserState::primitiveFaces(int chosen) const {
  constexpr int kFewest = 6, kMost = 4096;
  const std::string &quality = options_.find("PrimitiveQuality")->second;
  // A count outside the limits is the host's own choice, and stays.
  if (quality == "Low") return std::min(chosen, std::max(kFewest, chosen / 2));
  if (quality == "High") return std::max(chosen, std::min(chosen, kMost / 2) * 2);
  return chosen;
}

std::optional<std::string> BrowserState::option(std::string_view name) const {
  const auto found = options_.find(name);
  if (found == options_.end()) return std::nullopt;
  return found->second;
}

} // namespace x3d::runtime
