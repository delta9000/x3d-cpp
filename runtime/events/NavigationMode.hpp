// NavigationMode.hpp — the navigation paradigm selected by the bound
// NavigationInfo (ISO/IEC 19775-1:2023 §23.4.4) and the pointer modifier bits
// the paradigms read. Shared by NavigationSystem and the pointer systems, which
// yield the pointer to EXPLORE navigation while Shift is held.
#ifndef X3D_RUNTIME_NAVIGATION_MODE_HPP
#define X3D_RUNTIME_NAVIGATION_MODE_HPP

#include "x3d/nodes/NavigationInfo.hpp"

#include <string>

namespace x3d::runtime {

/// The navigation paradigm. `ANY` resolves to Examine.
enum class NavigationMode { None, Examine, Fly, Walk, Lookat, Explore };

/// Pointer modifier bits (PointerState::modifiers). EXPLORE reads them as
/// §23.4.4 describes: Ctrl drag zooms, Alt drag pans, Shift click sets the
/// point of rotation and overrides pointing-device sensors.
inline constexpr unsigned kModifierShift = 1u;
inline constexpr unsigned kModifierCtrl = 2u;
inline constexpr unsigned kModifierAlt = 4u;

/// First recognized NavigationInfo.type wins (§23.4.4). `ANY`, an empty list
/// and no bound NavigationInfo give Examine; unrecognized values are skipped.
inline NavigationMode resolveNavigationMode(const x3d::nodes::NavigationInfo *nav) {
  if (!nav) return NavigationMode::Examine;
  for (const std::string &t : nav->getType()) {
    if (t == "NONE") return NavigationMode::None;
    if (t == "EXAMINE") return NavigationMode::Examine;
    if (t == "FLY") return NavigationMode::Fly;
    if (t == "WALK") return NavigationMode::Walk;
    if (t == "LOOKAT") return NavigationMode::Lookat;
    if (t == "EXPLORE") return NavigationMode::Explore;
    if (t == "ANY") return NavigationMode::Examine;
  }
  return NavigationMode::Examine;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_NAVIGATION_MODE_HPP
