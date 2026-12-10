// ProfileFit.hpp — which X3D profile's components cover a scene.
// Part of the authoring runtime: it needs node reflection only. The component
// tables are generated (scripts/gen_profile_tables.py); see ProfileFit.cpp for
// their sources and limits.
#ifndef X3D_RUNTIME_PROFILE_FIT_HPP
#define X3D_RUNTIME_PROFILE_FIT_HPP

#include "X3DDocument.hpp"
#include "X3DHeader.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace x3d::runtime {

/// A component level a scene uses that a profile does not include.
struct ComponentShortfall {
  std::string component;
  int level = 0;
  /// Up to three node types from the scene in that component, then "...".
  std::vector<std::string> nodeTypes;
};

/// The components `scene` uses above what `profile` plus the `declared`
/// <component> statements allow, in component name order.
std::vector<ComponentShortfall> profileShortfalls(const Scene &scene, Profile profile,
                                                  std::span<const Component> declared = {});
std::vector<ComponentShortfall> profileShortfalls(const Scene &scene, Profile profile,
                                                  std::span<const Component> declared,
                                                  std::optional<core::X3DVersion> edition);

/// The first of `candidates` that covers `scene`, or empty. The default order
/// tries Core, Interchange, CADInterchange, Interactive, Immersive,
/// MedicalInterchange and Full. Request MPEG4Interactive explicitly.
/// The components and their highest levels that `profile` includes (§F),
/// ordered by component name.
std::vector<Component> profileComponents(Profile profile);
std::vector<Component> profileComponents(Profile profile, std::optional<core::X3DVersion> edition);

/// X3D 4.x §9.3.2: declarations the referenced model makes above its source
/// document's capabilities. The comparison includes implicit profile levels.
struct ModelCapabilities {
  std::optional<Profile> profile;
  std::optional<core::X3DVersion> version;
  std::span<const Component> components;

  bool limitsReferences() const { return version && version->major >= 4 && profile; }
};

std::vector<Component> modelComponentShortfalls(ModelCapabilities source, ModelCapabilities model);
std::vector<Component> modelComponentShortfalls(const Scene &source, const Scene &model);

/// Capabilities the host actually supplies for the editions it presents.
struct HostCapabilities {
  std::vector<Component> components;
  std::vector<Profile> profiles;
};

/// Model declarations beyond the host's component levels and profile
/// capabilities. A node name identifies a missing annex exception.
std::vector<ComponentShortfall> hostComponentShortfalls(const HostCapabilities &supported,
                                                        ModelCapabilities model);

struct ComponentPrerequisiteShortfall {
  Component claim;
  Component prerequisite;
  bool prerequisiteDefined;
};

/// Audit the advertised component levels, including those from named profiles,
/// against the Part 1 support tables. Includes lower-level prerequisites.
/// Reports an undefined prerequisite even if its number appears in the
/// advertised inventory. Returns nullopt for editions without a table.
std::optional<std::vector<ComponentPrerequisiteShortfall>>
hostPrerequisiteShortfalls(const HostCapabilities &supported, core::X3DVersion edition);

std::optional<Profile> fittingProfile(const Scene &scene,
                                      std::span<const Profile> candidates = {});

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PROFILE_FIT_HPP
