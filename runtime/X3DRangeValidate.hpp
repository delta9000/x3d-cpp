// X3DRangeValidate.hpp — collect out-of-range values kept by the lenient read
// path. Node-agnostic: walks the graph via reflection and aggregates each
// node's validateRanges(). Range constraints only (SFColor/SFColorRGBA [0,1],
// numeric minInclusive/maxInclusive) — enum/required/type/structural
// validation is out of scope here.
#ifndef X3D_RANGE_VALIDATE_HPP
#define X3D_RANGE_VALIDATE_HPP

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/SpotLight.hpp"
#include "x3d/nodes/PointProperties.hpp"
#include "x3d/nodes/X3DBackgroundNode.hpp"
#include "x3d/nodes/TextureProjector.hpp"
#include "x3d/nodes/TextureProjectorParallel.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/X3DInterpolatorNode.hpp"
#include "x3d/nodes/X3DSequencerNode.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"
#include "FieldRead.hpp"
#include "GeoProjection.hpp"
#include "X3DAuthoredScalarFields.hpp"
#include "NodeTypeChecks.hpp"

#include <any>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

namespace range_detail {

/// Fixed-tuple view of the legacy MFFloat OrthoViewpoint field; absent if malformed.
std::optional<x3d::core::SFVec4f> orthoFieldOfView4(
    const x3d::nodes::OrthoViewpoint &node);

void add(const x3d::nodes::X3DNode &node, const std::string &field,
         const std::string &code, const std::string &detail,
         std::vector<x3d::core::RangeDiagnostic> &out);

std::optional<x3d::core::RangeDiagnostic> spotAngleIssue(
    const x3d::nodes::SpotLight &node, std::string_view field, float value, double radiansPerUnit);

using SpecialChecks = validation_detail::NodeTypeChecks<
    nodes::TimeSensor, nodes::X3DSequencerNode, nodes::X3DInterpolatorNode,
    nodes::X3DViewpointNode, nodes::PointProperties, nodes::SpotLight,
    nodes::X3DTextureProjectorNode, nodes::TextureProjector, nodes::X3DBackgroundNode,
    nodes::OrthoViewpoint, nodes::TextureProjectorParallel>;

inline void validateSpecial(SpecialChecks::Match match,
                            std::vector<x3d::core::RangeDiagnostic> &out,
                            std::size_t firstWarning, const auto &angleScaleOf) {
  namespace core = x3d::core;
  namespace nodes = x3d::nodes;
  namespace runtime = x3d::runtime;
  const auto &node = match.node;
  if (const auto *sensor = match.as<nodes::TimeSensor>();
      sensor && sensor->getCycleInterval() == 0) {
    // The generated lower bound includes zero. §8.4.1 excludes it.
    add(node, "cycleInterval", "TIME_CYCLE_INTERVAL", "cycle interval must be greater than zero", out);
  }
  if (const auto *sequencer = match.as<nodes::X3DSequencerNode>()) {
    const auto &keys = sequencer->getKey();
    if (!std::is_sorted(keys.begin(), keys.end()))
      add(node, "key", "SEQUENCER_KEY_ORDER", "keys must be nondecreasing", out);
  }
  if (const auto *interpolator = match.as<nodes::X3DInterpolatorNode>()) {
    const auto &keys = interpolator->getKey();
    if (!std::is_sorted(keys.begin(), keys.end()))
      add(node, "key", "INTERPOLATOR_KEY_ORDER", "keys must be nondecreasing", out);
  }
  if (const auto *viewpoint = match.as<nodes::X3DViewpointNode>()) {
    const auto checkDistance = [&](const char *field, float value) {
      if (value != -1.0f && (!(value > 0.0f) || !std::isfinite(value)))
        add(node, field, "VIEWPOINT_CLIP_DISTANCE", "expected -1 or a positive finite distance", out);
    };
    checkDistance("nearDistance", viewpoint->getNearDistance());
    checkDistance("farDistance", viewpoint->getFarDistance());
    const double viewpointAngleScale = angleScaleOf("fieldOfView");
    for (const auto &field : node.fields()) {
      if (field.x3dName != "fieldOfView" || field.type != core::X3DFieldType::SFFloat) continue;
      const float authored = std::any_cast<float>(field.get(node));
      bool invalid = std::isnan(authored) ||
                     (authored >= std::numbers::pi_v<float> && authored < 3.1416f);
      if (viewpointAngleScale != 1.0) {
        // Generated range warnings compare the raw value with a radian bound.
        const auto first = out.begin() + firstWarning;
        out.erase(std::remove_if(first, out.end(), [](const auto &warning) {
          return warning.fieldName == "fieldOfView";
        }), out.end());
        const float radians = static_cast<float>(authored * viewpointAngleScale);
        invalid = !(radians > 0.0f && radians < std::numbers::pi_v<float>);
      }
      if (invalid)
        add(node, "fieldOfView", "VIEWPOINT_FIELD_OF_VIEW", "expected an angle between zero and pi", out);
      break;
    }
  }
  if (const auto *point = match.as<nodes::PointProperties>()) {
    const auto &attenuation = point->getAttenuation();
    if (!(attenuation.x >= 0.0f && attenuation.y >= 0.0f && attenuation.z >= 0.0f) ||
        !std::isfinite(attenuation.x) || !std::isfinite(attenuation.y) || !std::isfinite(attenuation.z))
      add(node, "attenuation", "POINT_ATTENUATION", "expected nonnegative finite attenuation coefficients", out);
  }
  if (const auto *spot = match.as<nodes::SpotLight>()) {
    // §17.4.3 uses an exact half-pi bound in the initial angle unit. Generated
    // UOM checks use a truncated bound and see the raw authored values.
    const auto spotAngle = [](const auto &warning) {
      return warning.fieldName == "beamWidth" || warning.fieldName == "cutOffAngle";
    };
    const auto first = out.begin() + firstWarning;
    out.erase(std::remove_if(first, out.end(), spotAngle), out.end());
    const auto check = [&](const char *field, float authoredValue) {
      if (auto issue = spotAngleIssue(*spot, field, authoredValue, angleScaleOf(field)))
        out.push_back(std::move(*issue));
    };
    check("beamWidth", spot->getBeamWidth());
    check("cutOffAngle", spot->getCutOffAngle());
  }
  if (const auto *projector = match.as<nodes::X3DTextureProjectorNode>()) {
    // §42.3.1 allows the -1 sentinel or a positive distance. The generated
    // lower bound already handles values below -1.
    if (projector->getNearDistance() > -1.0f && projector->getNearDistance() <= 0.0f)
      add(node, "nearDistance", "PROJECTOR_DISTANCE", "expected -1 or a positive distance", out);
    if (projector->getFarDistance() > -1.0f && projector->getFarDistance() <= 0.0f)
      add(node, "farDistance", "PROJECTOR_DISTANCE", "expected -1 or a positive distance", out);
  }
  if (const auto *projector = match.as<nodes::TextureProjector>()) {
    const auto angle = static_cast<float>(projector->getFieldOfView() * angleScaleOf("fieldOfView"));
    // §42.4.1 specifies an open interval. The generated bounds include zero
    // and round the upper limit up to 3.1416.
    if (angle == 0.0f || (angle >= std::numbers::pi_v<float> && angle <= 3.1416f))
      add(node, "fieldOfView", "PROJECTOR_FIELD_OF_VIEW", "expected an angle between zero and pi", out);
  }
  if (const auto *bg = match.as<nodes::X3DBackgroundNode>()) {
    // §4.3.6, §24.3.1: generated checks compare raw values to radian
    // limits. Replace just this node's angle warnings, keeping the UOM's
    // rounded limits: files write 1.5708, or 90 in a unit of 0.0174533.
    const auto first = out.begin() + firstWarning;
    out.erase(std::remove_if(first, out.end(), [](const auto &warning) {
      return warning.fieldName == "groundAngle" || warning.fieldName == "skyAngle";
    }), out.end());
    const auto check = [&](const char *field, const core::MFFloat &angles,
                           float limit, const char *rule) {
      const double scale = angleScaleOf(field);
      for (const float value : angles) {
        const float radians = static_cast<float>(value * scale);
        if (!(radians >= 0.0f && radians <= limit))
          out.push_back({node.nodeTypeName(), node.getDEF(), field, core::rangeDetail(field, value, rule)});
      }
    };
    check("groundAngle", bg->getGroundAngle(), 1.5708f,
          "expected an angle in [0, pi/2] radians");
    check("skyAngle", bg->getSkyAngle(), 3.1416f,
          "expected an angle in [0, pi] radians");

    // §24.2.1: sky and ground angles must be non-decreasing.
    if (!std::is_sorted(bg->getSkyAngle().begin(), bg->getSkyAngle().end()))
      add(node, "skyAngle", "BACKGROUND_ANGLE_ORDER", "angles must be non-decreasing", out);
    if (!std::is_sorted(bg->getGroundAngle().begin(), bg->getGroundAngle().end()))
      add(node, "groundAngle", "BACKGROUND_ANGLE_ORDER", "angles must be non-decreasing", out);
  }
  if (match.is<nodes::OrthoViewpoint>() || match.is<nodes::TextureProjectorParallel>()) {
    for (const core::FieldInfo &f : node.fields()) {
      if (f.x3dName != "fieldOfView") continue;
      auto v = f.get(node);
      std::vector<float> xy;
      if (f.type == core::X3DFieldType::MFFloat) xy = std::any_cast<std::vector<float>>(v);
      else {
        auto q = std::any_cast<core::SFVec4f>(v);
        xy = {q.x, q.y, q.z, q.w};
      }
      if (xy.size() != 4) {
        add(node, "fieldOfView", "FOV_TUPLE_ARITY", "expected exactly 4 values", out);
      } else if (!(xy[0] < xy[2]) || !(xy[1] < xy[3])) {
        add(node, "fieldOfView", "FOV_EXTENT_ORDER", "minimum extents must be less than maximum extents", out);
      }
    }
  }
  for (const core::FieldInfo &f : node.fields()) {
    if (f.x3dName != "geoSystem") continue;
    const auto tokens = std::any_cast<std::vector<std::string>>(f.get(node));
    auto bad = [&](const std::string &why) { add(node, "geoSystem", "GEOSYSTEM_TOKEN", why, out); };
    if (tokens.empty()) { bad("missing spatial reference frame"); continue; }
    const auto &frame = tokens.front();
    if (frame != "GD" && frame != "GDC" && frame != "GC" && frame != "GCC" &&
        frame != "UTM" && frame != "WM") {
      bad("unknown spatial reference frame '" + frame + "'");
      continue;
    }
    const auto system = runtime::geo::parseGeoSystem(tokens);
    const bool utm = system.frame == runtime::geo::GeoSystem::Frame::UTM;
    const bool gd = system.frame == runtime::geo::GeoSystem::Frame::GD;
    bool zone = false, south = false, ellipsoid = false, geoid = false;
    for (std::size_t i = 1; i < tokens.size(); ++i) {
      const auto &t = tokens[i];
      runtime::geo::Ellipsoid e;
      if (t == "N") {
        bad("'N' is undefined; northern hemisphere is the default");
      } else if (utm && t.size() > 1 && t[0] == 'Z') {
        unsigned n = 0;
        const auto [end, ec] = std::from_chars(t.data() + 1, t.data() + t.size(), n);
        if (zone || ec != std::errc{} || end != t.data() + t.size() ||
            n < 1 || n > 60 || system.zone != static_cast<int>(n))
          bad("invalid or repeated UTM zone '" + t + "'");
        else zone = true;
      } else if (utm && t == "S") {
        if (south) bad("repeated UTM hemisphere token 'S'");
        else south = true;
      } else if ((gd && (t == "latitude_first" || t == "longitude_first")) ||
                 (utm && (t == "northing_first" || t == "easting_first"))) {
        // Ordering is interpreted by parseGeoSystem above.
      } else if ((gd || utm) && t == "WGS84") {
        if (geoid) bad("repeated geoid token 'WGS84'");
        else geoid = true;
      } else if ((gd || utm) && runtime::geo::ellipsoidByCode(t, e)) {
        if (ellipsoid) bad("repeated ellipsoid token '" + t + "'");
        else ellipsoid = true;
      } else {
        bad("unsupported token '" + t + "'");
      }
    }
    if (utm && !zone) bad("UTM requires a Z1 through Z60 zone token");
  }
}

struct Walk {
  SpecialChecks checks;
  std::unordered_set<const nodes::X3DNode *> seen;
  std::vector<core::SFNode> stack;
  struct Child {
    core::SFNode node;
    bool shared;
  };
  std::vector<Child> children;
};

/// Range diagnostics carry no path, so each node is checked once however many
/// USE sites reach it. The walk is iterative and visit-once: a USE of an
/// ancestor (a cycle) or of a shared subtree (a DAG that doubles per level)
/// costs nothing extra, and deep chains do not grow the native stack.
void collect(Walk &walk, const nodes::X3DNode &root, std::vector<core::RangeDiagnostic> &out,
             const core::SFNode &rootOwner = {},
             const AuthoredScalarFields *authored = nullptr, double angleScale = 1.0);

} // namespace range_detail

/// Append every node's range diagnostics, over SFNode/MFNode fields. A
/// DEF/USE-shared node is checked once, and a cyclic graph (USE of an
/// ancestor) terminates (see range_detail::collect).
void collectRangeWarnings(const x3d::nodes::X3DNode &node,
                          std::vector<x3d::core::RangeDiagnostic> &out);

/// Every root's diagnostics, each node checked once across all roots.
void collectRangeWarnings(const std::vector<std::shared_ptr<x3d::nodes::X3DNode>> &roots,
                          std::vector<x3d::core::RangeDiagnostic> &out,
                          const AuthoredScalarFields *authored = nullptr,
                          double angleScale = 1.0);

/// Convenience overload returning a fresh vector.
std::vector<x3d::core::RangeDiagnostic> collectRangeWarnings(const x3d::nodes::X3DNode &root);

} // namespace x3d::runtime

#endif // X3D_RANGE_VALIDATE_HPP
