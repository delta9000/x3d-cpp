// What a browser says about itself while a world runs (ISO/IEC 19775-2 6.3.15,
// 6.3.21, 6.3.22 and 6.3.26): the world's description, the renderer's
// properties and the browser options of ISO/IEC 19775-1 Table 9.2. The
// execution context holds one, which Scripts and the host share.
#ifndef X3D_RUNTIME_EVENTS_BROWSER_STATE_HPP
#define X3D_RUNTIME_EVENTS_BROWSER_STATE_HPP

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime {

/// One entry of a property list, with its value as text.
struct BrowserProperty {
  enum class Type { String, Boolean, Integer, Float };
  std::string name;
  Type type = Type::String;
  std::string value; ///< Boolean: "true" or "false"
};

/// The properties a renderer reports (ISO/IEC 19775-2 Table 6.5).
struct RenderingProperties {
  std::string shading = "Phong";    ///< or Flat, Gouraud, Wireframe
  std::int32_t maxTextureWidth = 0; ///< pixels
  std::int32_t maxTextureHeight = 0;
  std::int32_t textureUnits = 0;    ///< textures one Shape can combine
  bool antialiased = false;
  std::int32_t colorDepth = 0;      ///< bits per pixel
  float textureMemory = 0;          ///< megabytes
};

/// The standard properties of the browser a Script talks to (Table 6.6).
const std::vector<BrowserProperty> &browserProperties();

class BrowserState {
public:
  static constexpr std::size_t kMaxDescription = std::size_t{64} << 10;

  /// The text a Script or the host gave the running world. Empty at first.
  const std::string &description() const { return description_; }
  /// Throws std::length_error past kMaxDescription bytes.
  void setDescription(std::string text);

  /// Empty until the host has said what it draws with.
  const std::vector<BrowserProperty> &renderingProperties() const { return rendering_; }
  void setRenderingProperties(const RenderingProperties &properties);

  /**
   * @brief The host honours this option of Table 9.2, at this value.
   * @details From then on a Script can change it, and the host reads the
   *          value back with option(). Names are spelled as in the table;
   *          values are matched without regard to case. Returns false, and
   *          changes nothing, for a name or a value the table lacks.
   *          EnableInlineViewpoints and PrimitiveQuality are honoured by the
   *          runtime itself, so every host offers them.
   */
  bool offerOption(std::string_view name, std::string_view value);
  /// A Script's change. Also false for an option nobody honours.
  bool setOption(std::string_view name, std::string_view value);
  /// The value in the table's spelling, "TRUE" or "FALSE" for a Boolean.
  /// Nothing for an option nobody honours.
  std::optional<std::string> option(std::string_view name) const;

  /// Whether the viewpoints Inline nodes bring in are in the viewpoint lists.
  bool inlineViewpoints() const { return options_.find("EnableInlineViewpoints")->second == "TRUE"; }
  /// The faces of a Sphere, Cone or Cylinder in each direction, for the count the
  /// host chose: that at Medium, half at Low and twice as many at High.
  int primitiveFaces(int chosen) const;

private:
  std::string description_;
  std::vector<BrowserProperty> rendering_;
  std::map<std::string, std::string, std::less<>> options_{{"EnableInlineViewpoints", "TRUE"},
                                                             {"PrimitiveQuality", "Medium"}};
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EVENTS_BROWSER_STATE_HPP
