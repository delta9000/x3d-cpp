// NavigationMode.hpp — the navigation paradigm selected by the bound
// NavigationInfo (ISO/IEC 19775-1:2023 §23.4.4) and the pointer modifier bits
// the paradigms read. Shared by NavigationSystem and the pointer systems, which
// yield the pointer to EXPLORE navigation while Shift is held.
#ifndef X3D_RUNTIME_NAVIGATION_MODE_HPP
#define X3D_RUNTIME_NAVIGATION_MODE_HPP

#include "x3d/nodes/NavigationInfo.hpp"

#include <array>
#include <optional>
#include <string_view>

namespace x3d::runtime {

/// The navigation paradigm. `ANY` resolves to Examine.
enum class NavigationMode { None, Examine, Fly, Walk, Lookat, Explore };

inline constexpr std::array kNavigationModes{
    NavigationMode::None, NavigationMode::Examine, NavigationMode::Fly,
    NavigationMode::Walk, NavigationMode::Lookat, NavigationMode::Explore,
};

inline constexpr unsigned navigationModeBit(NavigationMode mode) {
  return 1u << static_cast<unsigned>(mode);
}

/// Pointer modifier bits (PointerState::modifiers). EXPLORE reads them as
/// §23.4.4 describes: Ctrl drag zooms, Alt drag pans, Shift click sets the
/// point of rotation and overrides pointing-device sensors.
inline constexpr unsigned kModifierShift = 1u;
inline constexpr unsigned kModifierCtrl = 2u;
inline constexpr unsigned kModifierAlt = 4u;

inline std::optional<NavigationMode> concreteNavigationMode(std::string_view type) {
  if (type == "NONE") return NavigationMode::None;
  if (type == "EXAMINE") return NavigationMode::Examine;
  if (type == "FLY") return NavigationMode::Fly;
  if (type == "WALK") return NavigationMode::Walk;
  if (type == "LOOKAT") return NavigationMode::Lookat;
  if (type == "EXPLORE") return NavigationMode::Explore;
  return std::nullopt;
}

/// First recognized NavigationInfo.type wins (§23.4.4). The SDK's choice
/// for ANY is EXAMINE.
inline NavigationMode resolveNavigationMode(const x3d::nodes::NavigationInfo *nav) {
  if (nav) {
    for (const auto &type : nav->getType()) {
      if (type == "ANY") return NavigationMode::Examine;
      if (const auto mode = concreteNavigationMode(type)) return *mode;
    }
  }
  return NavigationMode::Examine;
}

/// Hosts use this mask for mode selection. An absent NavigationInfo or a
/// list without a recognized type has the same choices as ANY (§23.4.4).
inline unsigned offeredNavigationModes(const x3d::nodes::NavigationInfo *nav) {
  constexpr unsigned all = [] {
    unsigned mask = 0;
    for (const auto mode : kNavigationModes) mask |= navigationModeBit(mode);
    return mask;
  }();
  unsigned offered = 0;
  if (nav) {
    for (const auto &type : nav->getType()) {
      if (type == "ANY") return all;
      if (const auto mode = concreteNavigationMode(type)) offered |= navigationModeBit(*mode);
    }
  }
  return offered ? offered : all;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_NAVIGATION_MODE_HPP
