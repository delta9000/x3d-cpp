#ifndef X3D_RUNTIME_HANIM_NAMES_HPP
#define X3D_RUNTIME_HANIM_NAMES_HPP

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::nodes { class HAnimHumanoid; }

namespace x3d::runtime::hanim {

/// A canonical HAnim 2.0 name, its parent in the full hierarchy, and the
/// first level of articulation that includes it.
struct HAnimName {
  std::string_view name;
  std::string_view parent;
  int loa;
};

std::span<const HAnimName> standardJointNames();
std::span<const HAnimName> standardSegmentNames();
/// Feature-point base names. A Site name appends _pt, _tip, or _view.
std::span<const HAnimName> standardSiteNames();

struct HAnimDiagnostic {
  enum class Kind {
    NonStandardJointName,
    NonStandardSegmentName,
    NonStandardSiteName,
    DuplicateJointName,
    InvalidLoa,
    MissingRequiredJoint,
    UnexpectedJointParent
  };

  Kind kind;
  std::string name;
  std::string detail;
};

/// Check skeleton placements and the humanoid's joint, segment and site
/// references against the HAnim 2.0 tables. loa=-1 skips completeness checks.
std::vector<HAnimDiagnostic> validateHAnim(const x3d::nodes::HAnimHumanoid &humanoid);

} // namespace x3d::runtime::hanim

#endif
