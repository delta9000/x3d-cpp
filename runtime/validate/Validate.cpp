#include "Validate.hpp"

#include "AppearanceFieldTypes.hpp"
#include "x3d/nodes/X3DTexture2DNode.hpp"
#include "x3d/nodes/X3DTextureProjectorNode.hpp"
#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "GeoMetadataSummary.hpp"
#include "GeoNodes.hpp"
#include "HAnimFieldConstraints.hpp"
#include "HAnimJointPlacement.hpp"
#include "HAnimNames.hpp"
#include "InlineRuntimeSystem.hpp"
#include "Layering.hpp"
#include "MaterialSystem.hpp"
#include "NodeBuilder.hpp"
#include "PeriodicWaveCoefficients.hpp"
#include "ProtoNameMaps.hpp"
#include "RouteDiagnostics.hpp"
#include "RuntimeSession.hpp"
#include "SceneNames.hpp"
#include "SoundFieldConstraints.hpp"
#include "TransformSensorTarget.hpp"
#include "UnitConversion.hpp"
#include "Utf8.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DRangeValidate.hpp"
#include "X3DVersionFit.hpp"
#include "io/wav/WavDecoder.hpp"
#include "x3d/core/X3Denums.hpp"
#include "x3d/nodes/Anchor.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/PeriodicWave.hpp"
#include "x3d/nodes/ConeEmitter.hpp"
#include "x3d/nodes/Color.hpp"
#include "x3d/nodes/ColorInterpolator.hpp"
#include "x3d/nodes/ColorRGBA.hpp"
#include "x3d/nodes/ComposedCubeMapTexture.hpp"
#include "x3d/nodes/ComposedTexture3D.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/CoordinateDouble.hpp"
#include "x3d/nodes/CoordinateDamper.hpp"
#include "x3d/nodes/CoordinateInterpolator.hpp"
#include "x3d/nodes/CoordinateInterpolator2D.hpp"
#include "x3d/nodes/Disk2D.hpp"
#include "x3d/nodes/ElevationGrid.hpp"
#include "x3d/nodes/FloatVertexAttribute.hpp"
#include "x3d/nodes/FogCoordinate.hpp"
#include "x3d/nodes/FontStyle.hpp"
#include "x3d/nodes/GeoCoordinate.hpp"
#include "x3d/nodes/GeoElevationGrid.hpp"
#include "x3d/nodes/GeoMetadata.hpp"
#include "x3d/nodes/GeoPositionInterpolator.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/IndexedLineSet.hpp"
#include "x3d/nodes/IndexedQuadSet.hpp"
#include "x3d/nodes/IndexedTriangleFanSet.hpp"
#include "x3d/nodes/IndexedTriangleSet.hpp"
#include "x3d/nodes/IndexedTriangleStripSet.hpp"
#include "x3d/nodes/Layout.hpp"
#include "x3d/nodes/LineSet.hpp"
#include "x3d/nodes/LoadSensor.hpp"
#include "x3d/nodes/LOD.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/nodes/MetadataString.hpp"
#include "x3d/nodes/MultiTextureCoordinate.hpp"
#include "x3d/nodes/NavigationInfo.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/NormalInterpolator.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/PixelTexture.hpp"
#include "x3d/nodes/PixelTexture3D.hpp"
#include "x3d/nodes/PointProperties.hpp"
#include "x3d/nodes/PointSet.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator2D.hpp"
#include "x3d/nodes/QuadSet.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"
#include "x3d/nodes/ScreenFontStyle.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/SliderJoint.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/SplinePositionInterpolator.hpp"
#include "x3d/nodes/SplinePositionInterpolator2D.hpp"
#include "x3d/nodes/SplineScalarInterpolator.hpp"
#include "x3d/nodes/SquadOrientationInterpolator.hpp"
#include "x3d/nodes/StaticGroup.hpp"
#include "x3d/nodes/TexCoordDamper2D.hpp"
#include "x3d/nodes/TextureCoordinate.hpp"
#include "x3d/nodes/TextureCoordinate3D.hpp"
#include "x3d/nodes/TextureCoordinate4D.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/TransformSensor.hpp"
#include "x3d/nodes/TriangleFanSet.hpp"
#include "x3d/nodes/TriangleSet.hpp"
#include "x3d/nodes/TriangleSet2D.hpp"
#include "x3d/nodes/TriangleStripSet.hpp"
#include "x3d/nodes/WindPhysicsModel.hpp"
#include "x3d/nodes/X3DBackgroundNode.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include "x3d/nodes/X3DComposedGeometryNode.hpp"
#include "x3d/nodes/X3DFontStyleNode.hpp"
#include "x3d/nodes/X3DGeometricPropertyNode.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include "x3d/nodes/X3DLayoutNode.hpp"
#include "x3d/nodes/X3DMetadataObject.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"
#include "x3d/nodes/X3DViewportNode.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

using x3d::nodes::X3DNode;
using Category = DiagnosticCategory;
using Severity = DiagnosticSeverity;

std::string_view categoryName(DiagnosticCategory category) {
  switch (category) {
  case Category::Range: return "range";
  case Category::Proto: return "proto";
  case Category::Inline: return "inline";
  case Category::UnknownNode: return "node";
  case Category::Value: return "value";
  case Category::CyclicUse: return "use";
  case Category::Version: return "version";
  case Category::ProfileToken:
  case Category::ProfileExceeded: return "profile";
  case Category::Route: return "route";
  case Category::DuplicateMeta: return "dup-meta";
  case Category::UnusedProto: return "unused-proto";
  case Category::IfsCoordIndex: return "ifs-coord-index";
  case Category::IlsCoordIndex: return "ils-coord-index";
  case Category::HAnim: return "hanim";
  case Category::DefName: return "def";
  case Category::UnknownField: return "field";
  case Category::Syntax: return "syntax";
  }
  return "unknown";
}

std::string_view severityName(DiagnosticSeverity severity) {
  return severity == Severity::Error ? "error" : "warning";
}

namespace {

using Diagnostics = std::vector<Diagnostic>;

void add(Diagnostics &out, Category category, Severity severity, std::string message,
         const extract::ResourceDiagnostic *resource = nullptr) {
  Diagnostic d{category, severity, std::move(message), std::nullopt};
  if (resource && resource->present()) d.resource = *resource;
  out.push_back(std::move(d));
}

template <class Visit>
void visitNodeField(const X3DNode &node, const core::FieldInfo &field, Visit &&visit) {
  if (!field.isNode() || !field.isReadable() || !field.get) return;
  const auto value = field.get(node);
  if (field.type == core::X3DFieldType::SFNode) {
    if (const auto *child = std::any_cast<core::SFNode>(&value); child && *child) visit(*child);
  } else if (const auto *children = std::any_cast<core::MFNode>(&value)) {
    for (const auto &child : *children)
      if (child) visit(child);
  }
}

template <class Visit> void forEachChild(const X3DNode &node, Visit &&visit) {
  for (const auto &field : node.fields()) visitNodeField(node, field, visit);
}

void layoutValues(const nodes::Layout &layout, Diagnostics &out) {
  const auto checkLength = [&](std::string_view name, std::size_t count) {
    if (count < 1 || count > 2)
      add(out, Category::Value, Severity::Error,
          "Layout." + std::string(name) + " requires one or two values");
  };
  const auto &align = layout.getAlign();
  checkLength("align", align.size());
  checkLength("offset", layout.getOffset().size());
  checkLength("offsetUnits", layout.getOffsetUnits().size());
  checkLength("scaleMode", layout.getScaleMode().size());
  checkLength("size", layout.getSize().size());
  checkLength("sizeUnits", layout.getSizeUnits().size());

  using Align = core::LayoutAlignChoices;
  if (align.size() == 1 && align.front() != Align::CENTER)
    add(out, Category::Value, Severity::Error,
        "Layout.align requires CENTER when a single value is supplied");
  if (align.size() == 2 &&
      (align[0] == Align::TOP || align[0] == Align::BOTTOM ||
       align[1] == Align::LEFT || align[1] == Align::RIGHT))
    add(out, Category::Value, Severity::Error,
        "Layout.align requires a horizontal choice followed by a vertical choice");
  if (std::ranges::any_of(layout.getOffset(), [](float value) { return !std::isfinite(value); }))
    add(out, Category::Range, Severity::Error, "Layout.offset requires finite values");
  if (std::ranges::any_of(layout.getSize(), [](float value) { return !std::isfinite(value) || value <= 0; }))
    add(out, Category::Range, Severity::Error, "Layout.size requires positive finite values");
}

// X3D 4.0 §15.2.2.4 references the RFC 3066 §2.1 subtag grammar.
bool fontLanguageSyntax(std::string_view tag) {
  if (tag.empty()) return true; // Unspecified language is the field default.
  bool primary = true;
  for (;;) {
    const auto separator = tag.find('-');
    const auto part = tag.substr(0, separator);
    if (part.empty() || part.size() > 8) return false;
    if (!std::ranges::all_of(part, [primary](char c) {
          return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                 (!primary && c >= '0' && c <= '9');
        }))
      return false;
    if (separator == std::string_view::npos) return true;
    tag.remove_prefix(separator + 1);
    primary = false;
  }
}

template <class Font>
void fontStyleValues(const Font &font, Diagnostics &out) {
  if (font.getJustify().size() > 2)
    add(out, Category::Value, Severity::Error,
        font.nodeTypeName() + ".justify accepts at most two values");
  if (!fontLanguageSyntax(font.getLanguage()))
    add(out, Category::Value, Severity::Error,
        font.nodeTypeName() + ".language requires an RFC 3066 language tag");
}

// --- reader diagnostics ------------------------------------------------------

void readerDiagnostics(const X3DDocument &doc, Diagnostics &out) {
  using Reason = extract::ResourceDiagnostic::Reason;
  const auto authoredError = [&](const auto &warning) {
    if (!warning.resource.isAuthoredDocumentError()) return false;
    const auto category = warning.resource.isAuthoredNameConflict() ? Category::DefName
                        : warning.resource.isAuthoredRouteOrderError() ? Category::Route
                        : warning.resource.isAuthoredProtoFieldNameError() ? Category::Proto
                        : Category::Syntax;
    add(out, category, Severity::Error, warning.detail, &warning.resource);
    return true;
  };
  const bool requireDeclaredProto = parseX3DVersion(doc.version) == core::X3DVersion{4, 0};
  const auto isProtoError = [requireDeclaredProto](const auto &resource) {
    if (resource.reason == Reason::InterfaceMismatch) return true;
    if (resource.nodeType == "ProtoInstance")
      return requireDeclaredProto && resource.reason == Reason::Unresolved;
    if (resource.nodeType == "ProtoDeclare" || resource.nodeType == "ExternProtoDeclare")
      return resource.reason == Reason::Cycle ||
             (resource.reason == Reason::Malformed && resource.field == "name");
    return false;
  };
  for (const auto &w : doc.rangeWarnings) add(out, Category::Range, Severity::Warning, w.message());
  for (const auto &w : doc.protoWarnings) {
    if (w.resource.reason == Reason::CapabilityMismatch) continue;
    if (authoredError(w)) continue;
    const auto severity = isProtoError(w.resource) ? Severity::Error : Severity::Warning;
    add(out, Category::Proto, severity, w.instanceName + ": " + w.detail, &w.resource);
  }
  for (const auto &w : doc.inlineWarnings) {
    if (w.resource.reason == Reason::CapabilityMismatch) continue;
    if (authoredError(w)) continue;
    if (isProtoError(w.resource)) {
      add(out, Category::Proto, Severity::Error, w.resource.nodeDEF + ": " + w.detail, &w.resource);
      continue;
    }
    std::string message = w.detail;
    if (!w.inlineDEF.empty()) message = "Inline DEF=" + w.inlineDEF + ": " + message;
    add(out, Category::Inline, Severity::Warning, std::move(message), &w.resource);
  }
  // Content newer than the declared version is an error, like a profile
  // exceedance: the document is not valid X3D at the version it declares.
  for (const auto &w : doc.readerWarnings) {
    using Kind = ReaderWarning::Kind;
    if (authoredError(w)) continue;
    const Category category = w.kind == Kind::UnknownNode    ? Category::UnknownNode
                              : w.kind == Kind::Value        ? Category::Value
                              : w.kind == Kind::CyclicUse    ? Category::CyclicUse
                              : w.kind == Kind::Version      ? Category::Version
                              : w.kind == Kind::UnknownField ? Category::UnknownField
                              : w.kind == Kind::Syntax       ? Category::Syntax
                                                             : Category::ProfileToken;
    add(out, category, w.kind == Kind::Version ? Severity::Error : Severity::Warning, w.detail);
  }
}

// --- duplicate <meta> --------------------------------------------------------

void duplicateMeta(const X3DDocument &doc, Diagnostics &out) {
  const auto &metas = doc.head.meta;
  for (size_t i = 0; i < metas.size(); ++i)
    for (size_t j = i + 1; j < metas.size(); ++j)
      if (metas[i].name == metas[j].name && metas[i].content == metas[j].content)
        add(out, Category::DuplicateMeta, Severity::Warning,
            "duplicate <meta name='" + metas[i].name + "' content='" + metas[i].content + "'/>");
}

// --- unused PROTO declarations -----------------------------------------------

bool hasNonUnitNormal(std::span<const core::SFVec3f> normals) {
  // Allow decimal rounding in authored unit vectors.
  constexpr double tolerance = 1e-5;
  return std::ranges::any_of(normals, [](const auto &normal) {
    const double length = std::hypot(double(normal.x), double(normal.y), double(normal.z));
    return !(std::abs(length - 1.0) <= tolerance);
  });
}

// §19.3.1 and §19.4: single-value nodes store one value per key. Coordinate
// and normal nodes store rows of equal, positive width.
void interpolatorValues(const std::shared_ptr<X3DNode> &node, const AuthoredScalarFields &authored,
                        const auto &hasInput, Diagnostics &out) {
  if (!dynamic_cast<const nodes::X3DInterpolatorNode *>(node.get())) return;
  const auto waitsForInput = [&](const char *field) {
    return !authored.contains(node, field) || hasInput(field);
  };
  const auto check = [&](const auto *interpolator, bool rows = false) {
    if (!interpolator) return;
    const auto keys = interpolator->getKey().size();
    const auto values = interpolator->getKeyValue().size();
    if (keys == 0 && values == 0) return;
    // An omitted array or an empty array with an incoming route can be
    // initialized before evaluation. Two populated arrays must agree now.
    if ((keys == 0 && waitsForInput("key")) || (values == 0 && waitsForInput("keyValue"))) return;
    const bool match = rows ? keys != 0 && values != 0 && values % keys == 0 : values == keys;
    if (!match)
      add(out, Category::Value, Severity::Error, node->nodeTypeName() +
          (rows ? ".keyValue requires an equal positive number of values per key"
                : ".keyValue requires exactly one value per key"));
  };
  check(dynamic_cast<const nodes::ColorInterpolator *>(node.get()));
  check(dynamic_cast<const nodes::CoordinateInterpolator *>(node.get()), true);
  check(dynamic_cast<const nodes::CoordinateInterpolator2D *>(node.get()), true);
  check(dynamic_cast<const nodes::GeoPositionInterpolator *>(node.get()));
  check(dynamic_cast<const nodes::OrientationInterpolator *>(node.get()));
  check(dynamic_cast<const nodes::PositionInterpolator *>(node.get()));
  check(dynamic_cast<const nodes::PositionInterpolator2D *>(node.get()));
  check(dynamic_cast<const nodes::ScalarInterpolator *>(node.get()));
  // §19.2.4 explicitly defines omitted, endpoint-only and unused velocities.
  // Apply the node clauses' cardinality requirement to the keys and values.
  check(dynamic_cast<const nodes::SplinePositionInterpolator *>(node.get()));
  check(dynamic_cast<const nodes::SplinePositionInterpolator2D *>(node.get()));
  check(dynamic_cast<const nodes::SplineScalarInterpolator *>(node.get()));
  check(dynamic_cast<const nodes::SquadOrientationInterpolator *>(node.get()));
  if (const auto *normals = dynamic_cast<const nodes::NormalInterpolator *>(node.get())) {
    check(normals, true);
    if (hasNonUnitNormal(normals->getKeyValue()))
      add(out, Category::Value, Severity::Error, "NormalInterpolator.keyValue requires unit-length normals");
  }
}

bool hasInterpolatorProfileLimits(Profile profile) {
  return profile == Profile::Interchange || profile == Profile::Interactive ||
         profile == Profile::MPEG4Interactive || profile == Profile::Immersive ||
         profile == Profile::Full;
}

// Annexes B–F specify separate limits for the key count and for the
// coordinate or normal arrays. Only Full lists the 2D and geographic nodes.
void interpolatorProfileLimits(const X3DNode &node, Profile profile, Diagnostics &out) {
  const auto *interpolator = dynamic_cast<const nodes::X3DInterpolatorNode *>(&node);
  if (!interpolator) return;
  const auto &keys = interpolator->getKey();
  const bool full = profile == Profile::Full;
  const auto type = node.nodeTypeName();
  constexpr std::array<std::string_view, 6> sharedKeyLimits{
      "ColorInterpolator", "CoordinateInterpolator", "NormalInterpolator",
      "OrientationInterpolator", "PositionInterpolator", "ScalarInterpolator"};
  const bool hasKeyLimit = std::ranges::find(sharedKeyLimits, type) != sharedKeyLimits.end() ||
      (full && (type == "CoordinateInterpolator2D" || type == "PositionInterpolator2D" ||
                type == "GeoPositionInterpolator"));
  const auto profileName = toString(profile);
  if (hasKeyLimit && keys.size() > 1000)
    add(out, Category::Range, Severity::Error,
        type + ".key allows at most 1,000 key-value pairs in " + profileName);

  const auto checkRow = [&](std::size_t count, std::string_view item) {
    // Cardinality is diagnosed separately. A missing key array may arrive
    // through an event, so its row width is not known during validation.
    if (!keys.empty() && count % keys.size() == 0 && count / keys.size() > 15000)
      add(out, Category::Range, Severity::Error,
          type + ".keyValue allows at most 15,000 " + std::string(item) + " per key in " + profileName);
  };
  if (const auto *coord = dynamic_cast<const nodes::CoordinateInterpolator *>(&node)) {
    checkRow(coord->getKeyValue().size(), "coordinates");
  } else if (const auto *coord = dynamic_cast<const nodes::CoordinateInterpolator2D *>(&node);
             full && coord) {
    checkRow(coord->getKeyValue().size(), "coordinates");
  } else if (const auto *normal = dynamic_cast<const nodes::NormalInterpolator *>(&node)) {
    const auto count = normal->getKeyValue().size();
    if (full || profile == Profile::Immersive) {
      checkRow(count, "normals");
    } else if ((profile == Profile::Interchange || profile == Profile::Interactive) && count > 15000) {
      add(out, Category::Range, Severity::Error,
          type + ".keyValue allows at most 15,000 normals in " + profileName);
    }
  }
}

struct GeometryPropertyLimits {
  std::size_t coordinate = 0;
  std::size_t coordinateDouble = 0;
  std::size_t geoCoordinate = 0;
  std::size_t color = 0;
  std::size_t colorRgba = 0;
  std::size_t normal = 0;
  std::size_t fog = 0;
  std::size_t texture2D = 0;
  std::size_t texture3D = 0;
};

// Node-specific file limits in Tables B.3, C.3, D.3, E.3, F.3, H.3 and M.3.
// Zero leaves extensions that are absent from a profile's node table alone.
GeometryPropertyLimits geometryPropertyLimits(Profile profile) {
  constexpr std::size_t small = 15'000;
  constexpr std::size_t wide = 65'535;
  constexpr std::size_t cad = 5'592'405;
  switch (profile) {
  case Profile::Interchange:
    return {.coordinate = wide, .color = small, .colorRgba = small, .normal = small, .texture2D = wide};
  case Profile::Interactive:
    return {.coordinate = wide, .color = small, .colorRgba = small, .normal = small, .texture2D = small};
  case Profile::MPEG4Interactive:
    return {.coordinate = wide, .color = small, .colorRgba = small, .texture2D = wide};
  case Profile::Immersive:
    return {.coordinate = small, .color = small, .colorRgba = small, .normal = small, .texture2D = small};
  case Profile::Full:
    return {.coordinate = small, .coordinateDouble = small, .geoCoordinate = small,
            .color = small, .colorRgba = small, .normal = small, .fog = small,
            .texture2D = small, .texture3D = small};
  case Profile::CADInterchange:
    return {.coordinate = 16'777'216, .color = cad, .colorRgba = 4'194'304,
            .normal = cad, .texture2D = cad};
  case Profile::MedicalInterchange:
    return {.coordinate = wide, .coordinateDouble = wide, .color = small, .colorRgba = small,
            .normal = small, .texture2D = wide, .texture3D = wide};
  case Profile::Core:
    return {};
  }
  return {};
}

std::string profileArrayLimitMessage(const X3DNode &node, Profile profile, std::string_view field,
                                     std::size_t limit, std::string_view item) {
  auto displayedLimit = std::to_string(limit);
  for (std::size_t position = displayedLimit.size(); position > 3;) {
    position -= 3;
    displayedLimit.insert(position, 1, ',');
  }
  return node.nodeTypeName() + "." + std::string(field) + " allows at most " + displayedLimit +
      " " + std::string(item) + " in " + toString(profile);
}

void profileArrayLimit(const X3DNode &node, Profile profile, std::string_view field,
                       std::uint64_t count, std::size_t limit, std::string_view item, Diagnostics &out) {
  if (limit != 0 && count > limit)
    add(out, Category::Range, Severity::Error, profileArrayLimitMessage(node, profile, field, limit, item));
}

std::size_t coordinatePointCount(const X3DNode *node) {
  if (const auto *coordinate = dynamic_cast<const nodes::Coordinate *>(node))
    return coordinate->getPoint().size();
  if (const auto *coordinate = dynamic_cast<const nodes::CoordinateDouble *>(node))
    return coordinate->getPoint().size();
  if (const auto *coordinate = dynamic_cast<const nodes::GeoCoordinate *>(node))
    return coordinate->getPoint().size();
  return 0;
}

void profileFaceLimits(const nodes::IndexedFaceSet &mesh, bool interchange, Diagnostics &out);

bool interchangeIndexLimits(Profile profile) {
  return profile == Profile::Interchange || profile == Profile::Interactive ||
         profile == Profile::MPEG4Interactive;
}

struct TriangleCounts {
  std::uint64_t total = 0;
  std::size_t largestRun = 0;

  void addRun(std::size_t vertices) {
    if (vertices < 3) return;
    const auto triangles = vertices - 2;
    largestRun = std::max(largestRun, triangles);
    total += triangles;
  }
};

std::uint64_t indexedTriangleCount(std::span<const int> indices) {
  TriangleCounts counts;
  std::size_t run = 0;
  for (const int index : indices) {
    if (index < 0) {
      counts.addRun(run);
      run = 0;
    } else {
      ++run;
    }
  }
  counts.addRun(run);
  return counts.total;
}

// Annexes B–F, H and M distinguish positions in an index buffer from
// triangles represented by its runs. Separator slots count toward the index
// limit. An open final run still defines its triangles.
void profilePrimitiveLimits(const nodes::X3DGeometryNode &node, Profile profile, Diagnostics &out) {
  const bool cad = profile == Profile::CADInterchange;
  const bool coordinateLimits = profile == Profile::Immersive || profile == Profile::Full;
  const std::size_t indexLimit = cad ? 5'592'405 : 15'000;
  const auto check = [&](std::string_view field, std::uint64_t count, std::size_t limit,
                         std::string_view item) {
    profileArrayLimit(node, profile, field, count, limit, item, out);
  };
  if (const auto *points = dynamic_cast<const nodes::PointSet *>(&node)) {
    check("coord", coordinatePointCount(points->getCoord().get()), cad ? 5'592'405 : 5'000, "points");
    return;
  }
  if (const auto *lines = dynamic_cast<const nodes::LineSet *>(&node)) {
    std::size_t vertices = 0;
    for (int count : lines->getVertexCount()) {
      if (count > 0) vertices += static_cast<std::size_t>(count);
      if (vertices > indexLimit) break;
    }
    check("vertexCount", vertices, indexLimit, "vertices");
    return;
  }
  if (const auto *lines = dynamic_cast<const nodes::IndexedLineSet *>(&node)) {
    // Every authored vertex occurrence occupies an index slot, so the index
    // cap also bounds the number of vertices. A USE may share a larger pool.
    check("coordIndex", lines->getCoordIndex().size(), indexLimit, "index entries");
    check("colorIndex", lines->getColorIndex().size(), indexLimit, "index entries");
    return;
  }
  if (const auto *faces = dynamic_cast<const nodes::IndexedFaceSet *>(&node)) {
    if (!cad) profileFaceLimits(*faces, interchangeIndexLimits(profile), out);
    return;
  }
  if (const auto *triangles = dynamic_cast<const nodes::TriangleSet2D *>(&node)) {
    if (coordinateLimits) check("vertices", triangles->getVertices().size(), 15'000, "coordinates");
    return;
  }
  // Annex D's node table omits the triangle and quad sets.
  if (profile == Profile::MPEG4Interactive) return;

  const auto *composed = dynamic_cast<const nodes::X3DComposedGeometryNode *>(&node);
  if (!composed) return;
  const std::size_t faceLimit = cad ? 5'592'405 : 5'000;
  if (const auto *triangles = dynamic_cast<const nodes::IndexedTriangleSet *>(&node)) {
    check("index", triangles->getIndex().size(), indexLimit, "index entries");
    if (!coordinateLimits) check("index", triangles->getIndex().size() / 3, faceLimit, "faces");
    return;
  }
  const auto checkIndexedRuns = [&](std::span<const int> indices) {
    check("index", indices.size(), indexLimit, "index entries");
    if (!coordinateLimits) check("index", indexedTriangleCount(indices), faceLimit, "faces");
  };
  if (const auto *fans = dynamic_cast<const nodes::IndexedTriangleFanSet *>(&node)) {
    checkIndexedRuns(fans->getIndex());
    return;
  }
  if (const auto *strips = dynamic_cast<const nodes::IndexedTriangleStripSet *>(&node)) {
    checkIndexedRuns(strips->getIndex());
    return;
  }
  if (const auto *quads = dynamic_cast<const nodes::IndexedQuadSet *>(&node)) {
    if (cad) {
      check("index", quads->getIndex().size(), indexLimit, "index entries");
      check("index", quads->getIndex().size() / 4, faceLimit, "faces");
    }
    return;
  }
  if (dynamic_cast<const nodes::QuadSet *>(&node)) {
    if (cad)
      check("coord", coordinatePointCount(composed->getCoord().get()) / 4, faceLimit, "faces");
    return;
  }

  const auto totalTriangles = cad ? 5'592'405 : 15'000;
  if (dynamic_cast<const nodes::TriangleSet *>(&node)) {
    const auto vertices = coordinatePointCount(composed->getCoord().get());
    if (coordinateLimits) check("coord", vertices, 15'000, "coordinates");
    else check("coord", vertices / 3, totalTriangles, "triangles");
    return;
  }
  const auto checkRuns = [&](std::span<const int> sizes, std::string_view field) {
    if (coordinateLimits) {
      check("coord", coordinatePointCount(composed->getCoord().get()), 15'000, "coordinates");
      return;
    }
    TriangleCounts counts;
    for (const int size : sizes)
      if (size > 0) counts.addRun(static_cast<std::size_t>(size));
    check(field, counts.largestRun, faceLimit, "triangles per run");
    check(field, counts.total, totalTriangles, "triangles in total");
  };
  if (const auto *fans = dynamic_cast<const nodes::TriangleFanSet *>(&node))
    checkRuns(fans->getFanCount(), "fanCount");
  else if (const auto *strips = dynamic_cast<const nodes::TriangleStripSet *>(&node))
    checkRuns(strips->getStripCount(), "stripCount");
}

// The 4.0 profiles list these Core metadata nodes without node-specific
// overrides for these fields. The general array and string limits apply.
void profileMetadataLimits(const X3DNode &node, Profile profile, Diagnostics &out) {
  const auto *metadata = dynamic_cast<const nodes::X3DMetadataObject *>(&node);
  if (!metadata) return;

  constexpr std::size_t octets = 30'000;
  profileArrayLimit(node, profile, "name", metadata->getName().size(), octets, "UTF-8 octets", out);
  profileArrayLimit(node, profile, "reference", metadata->getReference().size(), octets, "UTF-8 octets", out);
  const auto checkValues = [&](std::size_t count, std::size_t limit) {
    profileArrayLimit(node, profile, "value", count, limit, "values", out);
  };
  if (const auto *values = dynamic_cast<const nodes::MetadataDouble *>(&node))
    checkValues(values->getValue().size(), 1'000);
  else if (const auto *values = dynamic_cast<const nodes::MetadataFloat *>(&node))
    checkValues(values->getValue().size(), 1'000);
  else if (const auto *values = dynamic_cast<const nodes::MetadataInteger *>(&node))
    checkValues(values->getValue().size(), 20'000);
  else if (const auto *values = dynamic_cast<const nodes::MetadataSet *>(&node))
    checkValues(values->getValue().size(), 500);
  else if (const auto *strings = dynamic_cast<const nodes::MetadataString *>(&node)) {
    const auto &values = strings->getValue();
    profileArrayLimit(node, profile, "value", values.size(), 10, "strings", out);
    const auto longest = std::ranges::max_element(values, {}, &std::string::size);
    if (longest != values.end())
      profileArrayLimit(node, profile, "value", longest->size(), octets, "UTF-8 octets per string", out);
  }
}

void profileFieldLimits(const X3DNode &node, Profile profile, Diagnostics &out) {
  profileMetadataLimits(node, profile, out);
  if (profile == Profile::Core) return;
  if (const auto *geometry = dynamic_cast<const nodes::X3DGeometryNode *>(&node)) {
    profilePrimitiveLimits(*geometry, profile, out);
    return;
  }
  if (!dynamic_cast<const nodes::X3DGeometricPropertyNode *>(&node)) {
    if (hasInterpolatorProfileLimits(profile))
      interpolatorProfileLimits(node, profile, out);
    return;
  }

  const auto limits = geometryPropertyLimits(profile);
  const auto check = [&](std::string_view field, std::size_t count, std::size_t limit,
                         std::string_view item) {
    profileArrayLimit(node, profile, field, count, limit, item, out);
  };
  if (const auto *coordinate = dynamic_cast<const nodes::Coordinate *>(&node))
    check("point", coordinate->getPoint().size(), limits.coordinate, "points");
  else if (const auto *coordinate = dynamic_cast<const nodes::CoordinateDouble *>(&node))
    check("point", coordinate->getPoint().size(), limits.coordinateDouble, "points");
  else if (const auto *coordinate = dynamic_cast<const nodes::GeoCoordinate *>(&node))
    check("point", coordinate->getPoint().size(), limits.geoCoordinate, "points");
  else if (const auto *color = dynamic_cast<const nodes::Color *>(&node))
    check("color", color->getColor().size(), limits.color, "colors");
  else if (const auto *color = dynamic_cast<const nodes::ColorRGBA *>(&node))
    check("color", color->getColor().size(), limits.colorRgba, "colors");
  else if (const auto *normal = dynamic_cast<const nodes::Normal *>(&node))
    check("vector", normal->getVector().size(), limits.normal, "normals");
  else if (const auto *fog = dynamic_cast<const nodes::FogCoordinate *>(&node))
    check("depth", fog->getDepth().size(), limits.fog, "coordinates");
  else if (const auto *texture = dynamic_cast<const nodes::TextureCoordinate *>(&node))
    check("point", texture->getPoint().size(), limits.texture2D, "coordinates");
  else if (const auto *texture = dynamic_cast<const nodes::TextureCoordinate3D *>(&node))
    check("point", texture->getPoint().size(), limits.texture3D, "coordinates");
  else if (const auto *texture = dynamic_cast<const nodes::TextureCoordinate4D *>(&node))
    check("point", texture->getPoint().size(), limits.texture3D, "coordinates");
}

bool decimalInRange(std::string_view text, int low, int high) {
  if (text.empty() || text.find_first_not_of("0123456789") != std::string_view::npos) return false;
  int value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  return error == std::errc{} && end == text.data() + text.size() && value >= low && value <= high;
}

bool geoMetadataDate(std::span<const std::string> parts) {
  if (parts.size() != 3 && parts.size() != 4) return false;
  std::string_view year = parts[0];
  if (year.starts_with('-')) year.remove_prefix(1);
  if (year.empty() || year.find_first_not_of("0123456789") != std::string_view::npos ||
      !decimalInRange(parts[1], 1, 12) || !decimalInRange(parts[2], 1, 31))
    return false;
  if (parts.size() == 3) return true;
  const std::string_view time = parts[3];
  return time.size() == 5 && time[2] == ':' && decimalInRange(time.substr(0, 2), 0, 23) &&
         decimalInRange(time.substr(3), 0, 59);
}

void geoMetadataValues(const X3DNode &node, Diagnostics &out) {
  const auto *metadata = dynamic_cast<const nodes::GeoMetadata *>(&node);
  if (!metadata) return;
  if (metadata->getSummary().size() % 2 != 0)
    add(out, Category::Value, Severity::Error, "GeoMetadata.summary requires keyword/value pairs");
  for (const auto &[key, value] : geo::metadataSummary(*metadata)) {
    if (key == "extent") {
      const auto parts = codec::tokenize(value);
      const auto finite = [](std::string_view part) {
        if (part.starts_with('+')) part.remove_prefix(1);
        double coordinate = 0.0;
        const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), coordinate);
        return error == std::errc{} && end == part.data() + part.size() && std::isfinite(coordinate);
      };
      if (parts.size() != 4 || !std::ranges::all_of(parts, finite))
        add(out, Category::Value, Severity::Error,
            "GeoMetadata extent requires four finite coordinates in east, south, west, north order");
    } else if (key == "date") {
      const auto tokens = codec::tokenize(value);
      const std::span parts(tokens);
      const auto separator = std::ranges::find(parts, "-");
      const auto first = parts.first(static_cast<std::size_t>(separator - parts.begin()));
      if (value.find(',') != std::string::npos || !geoMetadataDate(first) ||
          (separator != parts.end() && !geoMetadataDate(parts.subspan(first.size() + 1))))
        add(out, Category::Value, Severity::Error,
            "GeoMetadata date requires YYYY MM DD with optional 24-hour GMT time or a range of two dates");
    }
  }
}

struct ProtoUse {
  std::unordered_set<const ProtoDeclaration *> local;
  std::unordered_set<const ExternProtoDeclaration *> external;
};

void prototypeInterfaceNames(std::span<const ProtoField> fields, const std::string &name,
                             const char *nodeType, const std::string &sourceBase,
                             const std::string &sourceDocument, Diagnostics &out) {
  std::unordered_set<std::string> names{"metadata", "set_metadata", "metadata_changed"};
  for (const auto &field : fields) {
    if (codec::build::claimInterfaceFieldName(names, field.name, field.access)) continue;
    const std::string problem = field.name == "metadata" ? " may not redeclare inherited metadata"
        : " repeats interface field '" + field.name + "'";
    const extract::ResourceDiagnostic resource{extract::ResourceDiagnostic::Reason::Malformed,
        sourceBase, sourceDocument, nodeType, name, "field"};
    add(out, Category::Proto, Severity::Error, std::string(nodeType) + " '" + name + "'" + problem,
        &resource);
  }
}

// IS names belong to the owning declaration, even if no caller instantiates
// it. The descriptor lookups match expansion's handling of event aliases.
template <class BodyType>
void prototypeIsReference(const ProtoDeclaration &declaration, const std::string &nodeField,
                          const std::string &protoField, const std::string &sourceDocument,
                          Diagnostics &out, BodyType bodyType) {
  const auto report = [&](std::string issue) {
    const extract::ResourceDiagnostic resource{extract::ResourceDiagnostic::Reason::InterfaceMismatch,
        declaration.sourceBaseUrl.value_or(""), sourceDocument, "IS", declaration.name, protoField};
    add(out, Category::Proto, Severity::Error, "ProtoDeclare '" + declaration.name + "': " +
        nodeField + " IS " + protoField + " " + std::move(issue), &resource);
  };
  const auto *field = proto_detail::interfaceField(declaration, protoField);
  if (!field) {
    report("references an undeclared prototype field");
    return;
  }
  const auto type = bodyType(*field);
  if (!type) {
    report("names an unknown body field");
  } else if (!sameWireType(*type, field->type)) {
    report("has mismatched types (" +
        std::string(codec::fieldTypeName(wireFieldType(*type))) + " and " +
        std::string(codec::fieldTypeName(wireFieldType(field->type))) + ")");
  }
}

void nestedIsReferences(const ProtoDeclaration &declaration, const ProtoInstance &nested,
                        const std::string &sourceDocument, Diagnostics &out) {
  const auto *fields = nested.externDeclaration ? &nested.externDeclaration->interface
      : nested.declaration ? &nested.declaration->interface : nullptr;
  for (const auto &connection : nested.isConnections)
    prototypeIsReference(declaration, connection.nodeField, connection.protoField, sourceDocument, out,
        [&](const ProtoField &outer) -> std::optional<core::X3DFieldType> {
          // An unresolved instance has its own diagnostic. Its enclosing
          // interface must still declare the field used by this connection.
          if (!fields) return outer.type;
          const auto *field = proto_detail::findNestedIsField(*fields, connection.nodeField, outer.access);
          return field ? std::optional(field->type) : std::nullopt;
        });
}

// Authored instances, including templates in locally authored PROTO bodies. An
// EXTERNPROTO instance can also carry its resolved implementation; its extern
// declaration is the one this document uses.
ProtoUse inspectProtoDeclarations(const Scene &scene, Diagnostics *statements,
                                  Diagnostics *profileLimits, Diagnostics &interfaceNames) {
  ProtoUse used;
  const bool x3d40 = scene.sourceVersion == core::X3DVersion{4, 0};
  struct Pending {
    const ProtoDeclaration *declaration;
    const ProtoDeclaration *externalRoot = nullptr;
  };
  std::vector<Pending> pending;
  std::unordered_set<const ExternProtoDeclaration *> inspectedExterns;
  const auto inspectExtern = [&](const std::shared_ptr<ExternProtoDeclaration> &external) {
    if (external && inspectedExterns.insert(external.get()).second)
      prototypeInterfaceNames(external->interface, external->name, "ExternProtoDeclare",
                              external->sourceBaseUrl.value_or(""), {}, interfaceNames);
  };
  for (const auto &external : scene.externProtoDeclarations) inspectExtern(external);
  const auto recordInstance = [&](const ProtoInstance &instance) {
    if (instance.externDeclaration) {
      used.external.insert(instance.externDeclaration.get());
      inspectExtern(instance.externDeclaration);
    } else if (instance.declaration) {
      used.local.insert(instance.declaration.get());
      pending.push_back({instance.declaration.get()});
    }
  };
  for (const auto &instance : scene.protoInstances) recordInstance(instance);
  // Each external instance may have refetched the same authored declaration.
  std::unordered_map<std::string, std::unordered_set<std::string>> inspectedLibraries;
  for (const auto &[_, instance] : scene.expandedSources) {
    if (!instance.externDeclaration || !instance.declaration) continue;
    const auto &external = *instance.declaration;
    if (external.sourceDocumentUrl.empty() ||
        inspectedLibraries[external.sourceDocumentUrl].insert(external.name).second)
      pending.push_back({&external, &external});
  }

  // Instantiated values are checked from their resolved sources in sceneStructure.
  std::unordered_set<const ProtoDeclaration *> expanded;
  for (const auto &[_, instance] : scene.expandedSources)
    if (instance.declaration) expanded.insert(instance.declaration.get());

  std::unordered_set<const X3DNode *> visitedNodes;
  const auto visitNode = [&](auto &&self, const std::shared_ptr<X3DNode> &node,
                             const ProtoDeclaration *declaration,
                             const ProtoDeclaration *externalRoot) -> void {
    if (!node || !visitedNodes.insert(node.get()).second) return;
    if (!externalRoot && profileLimits)
      profileFieldLimits(*node, *scene.sourceProfile, *profileLimits);
    if (!externalRoot && statements && x3d40) geoMetadataValues(*node, *statements);
    if (!externalRoot && statements && x3d40 && declaration) {
      const auto hasInput = [&](std::string_view field) {
        const std::string setter = "set_" + std::string(field);
        return std::ranges::any_of(declaration->body.isConnections, [&](const auto &connection) {
          return connection.node == node && connection.nodeField == field;
        }) || (!node->getDEF().empty() && std::ranges::any_of(declaration->body.routes, [&](const Route &route) {
          return route.toNode == node->getDEF() && (route.toField == field || route.toField == setter);
        }));
      };
      interpolatorValues(node, declaration->authoredScalarFields, hasInput, *statements);
      if (const auto *spot = dynamic_cast<const nodes::SpotLight *>(node.get());
          spot && !expanded.contains(declaration)) {
        const auto checkAngle = [&](const char *field, float value) {
          const auto connection = std::ranges::find_if(declaration->body.isConnections,
              [&](const auto &entry) { return entry.node == node && entry.nodeField == field; });
          if (connection != declaration->body.isConnections.end()) {
            const auto parameter = std::ranges::find(declaration->interface, connection->protoField,
                                                     &ProtoField::name);
            if (parameter == declaration->interface.end()) return;
            const auto *initial = std::any_cast<float>(&parameter->value);
            if (!initial) return;
            value = *initial;
          } else if (!declaration->authoredScalarFields.contains(node, field)) {
            return;
          }
          const double scale = unit_detail::factor(declaration->sourceUnits, {0, 1});
          if (const auto issue = range_detail::spotAngleIssue(*spot, field, value, scale))
            add(*statements, Category::Range, Severity::Warning, issue->message());
        };
        checkAngle("beamWidth", spot->getBeamWidth());
        checkAngle("cutOffAngle", spot->getCutOffAngle());
      }
    }
    if (auto wrapper = std::dynamic_pointer_cast<ProtoInstanceTemplate>(node)) {
      if (declaration) {
        const auto &source = externalRoot ? externalRoot->sourceDocumentUrl : declaration->sourceDocumentUrl;
        nestedIsReferences(*declaration, wrapper->instance, source, interfaceNames);
      }
      if (!externalRoot) recordInstance(wrapper->instance);
      for (const auto &value : wrapper->instance.fieldValues)
        for (const auto &child : value.nodeValue) self(self, child, declaration, externalRoot);
    }
    const auto visitChild = [&](const auto &child) { self(self, child, declaration, externalRoot); };
    forEachChild(*node, visitChild);
    if (declaration)
      for (const auto &field : declaration->authorFields->authorFields(*node))
        visitNodeField(*node, field, visitChild);
  };
  for (const auto &instance : scene.protoInstances)
    for (const auto &value : instance.fieldValues)
      for (const auto &node : value.nodeValue) visitNode(visitNode, node, nullptr, nullptr);

  std::unordered_set<const ProtoDeclaration *> visited;
  for (const auto &declaration : scene.protoDeclarations)
    if (declaration) pending.push_back({declaration.get()});
  while (!pending.empty()) {
    const auto [declaration, externalRoot] = pending.back();
    pending.pop_back();
    if (!visited.insert(declaration).second) continue;
    const auto &sourceDocument = externalRoot ? externalRoot->sourceDocumentUrl
                                              : declaration->sourceDocumentUrl;
    prototypeInterfaceNames(declaration->interface, declaration->name, "ProtoDeclare",
                            declaration->sourceBaseUrl.value_or(""), sourceDocument, interfaceNames);
    for (const auto &connection : declaration->body.isConnections) {
      if (!connection.node) continue;
      prototypeIsReference(*declaration, connection.nodeField, connection.protoField,
          sourceDocument, interfaceNames, [&](const ProtoField &outer) -> std::optional<core::X3DFieldType> {
            const auto field = proto_detail::findIsBodyField(*connection.node, connection.nodeField,
                outer.access, *declaration->authorFields);
            if (field) return field->type;
            // An extension node can accept an IS value as opaque content.
            if (dynamic_cast<const UnknownNode *>(connection.node.get())) return outer.type;
            return std::nullopt;
          });
    }
    for (const auto &instance : declaration->body.nestedInstances)
      nestedIsReferences(*declaration, instance, sourceDocument, interfaceNames);
    proto_detail::forEachAuthoredStatement(declaration->body, [&](const ProtoBodyStatement &statement) {
      if (statement.kind == ProtoBodyStatement::Kind::Proto && statement.proto)
        pending.push_back({statement.proto.get(), externalRoot});
      else if (statement.kind == ProtoBodyStatement::Kind::ExternProto)
        inspectExtern(statement.externProto);
    });

    // Walk template nodes in either source, using the declaration's own
    // scope. Imported definitions retain their own edition and profile.
    const auto visitTemplate = [&](const auto &node) { visitNode(visitNode, node, declaration, externalRoot); };
    for (const auto &field : declaration->interface)
      for (const auto &node : field.nodeDefault) visitTemplate(node);
    for (const auto &node : declaration->body.nodes) visitTemplate(node);
    for (const auto &instance : declaration->body.nestedInstances) {
      if (!externalRoot) recordInstance(instance);
      for (const auto &value : instance.fieldValues)
        for (const auto &node : value.nodeValue) visitTemplate(node);
    }
  }
  return used;
}

void unusedProtos(const Scene &scene, bool profileLimits, Diagnostics &out) {
  const auto used = inspectProtoDeclarations(scene, &out, profileLimits ? &out : nullptr, out);
  for (const auto &pd : scene.protoDeclarations)
    if (pd && !used.local.contains(pd.get()))
      add(out, Category::UnusedProto, Severity::Warning,
          "ProtoDeclare '" + pd->name + "' has no corresponding ProtoInstance in the scene");
  for (const auto &epd : scene.externProtoDeclarations)
    if (epd && !used.external.contains(epd.get()))
      add(out, Category::UnusedProto, Severity::Warning,
          "ExternProtoDeclare '" + epd->name + "' has no corresponding ProtoInstance in the scene");
}

// --- coordIndex on indexed geometry -------------------------------------------

template <class Geometry>
void coordIndexCheck(const X3DNode &node, Category category, const char *type, Diagnostics &out) {
  const auto *geometry = dynamic_cast<const Geometry *>(&node);
  if (!geometry || !geometry->getCoordIndex().empty()) return;
  // An empty Coordinate (no points) is not an error.
  const auto *coord = dynamic_cast<const x3d::nodes::Coordinate *>(geometry->getCoord().get());
  if (!coord || coord->getPoint().empty()) return;
  add(out, category, Severity::Error,
      std::string(type) + " has Coordinate with " + std::to_string(coord->getPoint().size()) +
          " point(s) but empty coordIndex — coordIndex is required when coord is set");
}

// Checks each indexed geometry node once, however many USEs reach it, with an
// explicit stack (a doubling DAG of USEs made the per-use walk exponential).
void walkCoordIndex(const X3DNode &root, Diagnostics &out,
                    std::unordered_set<const X3DNode *> &seen) {
  std::vector<const X3DNode *> stack{&root};
  while (!stack.empty()) {
    const X3DNode *node = stack.back();
    stack.pop_back();
    if (!seen.insert(node).second) continue;
    const std::string type = node->nodeTypeName();
    if (type == "IndexedFaceSet")
      coordIndexCheck<x3d::nodes::IndexedFaceSet>(*node, Category::IfsCoordIndex, "IndexedFaceSet", out);
    else if (type == "IndexedLineSet")
      coordIndexCheck<x3d::nodes::IndexedLineSet>(*node, Category::IlsCoordIndex, "IndexedLineSet", out);
    forEachChild(*node, [&](const auto &child) { stack.push_back(child.get()); });
  }
}

// X3D 4.0 requires coordIndex when coord is set; in older versions an empty
// coordIndex renders nothing. The readers turn a missing attribute into an
// empty array, so older files cannot be told apart and are not checked.
void indexedGeometry(const X3DDocument &doc, Diagnostics &out) {
  if (doc.version.empty() || doc.version < "4.0") return;
  std::unordered_set<const X3DNode *> seen;
  for (const auto &root : doc.scene.rootNodes)
    if (root) walkCoordIndex(*root, out, seen);
  // Expanded PROTO bodies keep their non-primary nodes beside the scene.
  for (const auto &peer : doc.scene.protoPeerNodes)
    if (peer) walkCoordIndex(*peer, out, seen);
}

// §34.2.2. Authored pixels are available to the validator without a host
// resolver. URL textures and generated frames require host-side checks.
void cubePixelDimensions(const nodes::ComposedCubeMapTexture &cube, Diagnostics &out) {
  int side = 0;
  for (const auto &face : {cube.getFrontTexture(), cube.getBackTexture(), cube.getLeftTexture(),
                           cube.getRightTexture(), cube.getTopTexture(), cube.getBottomTexture()}) {
    const auto *texture = dynamic_cast<const nodes::PixelTexture *>(face.get());
    if (!texture) continue;
    const auto &image = texture->getImage();
    if (image.width == 0 && image.height == 0) continue; // no source image
    if (image.width != image.height || image.width <= 0 ||
        !std::has_single_bit(static_cast<unsigned>(image.width))) {
      add(out, Category::Range, Severity::Error,
          "ComposedCubeMapTexture PixelTexture faces must be square and power-of-two");
      continue;
    }
    if (side == 0) side = image.width;
    if (image.width != side)
      add(out, Category::Range, Severity::Error,
          "ComposedCubeMapTexture PixelTexture faces must have identical dimensions");
  }
}

std::string sfImageProfileIssue(Profile profile, std::string_view field, const core::SFImage &image,
                                bool pixelTexture = false) {
  const int limit = profile == Profile::Core ||
      (profile == Profile::MPEG4Interactive && !pixelTexture) ? 256 : 512;
  if (image.width <= limit && image.height <= limit) return {};
  return toString(profile) + " " + std::string(field) +
      " requires SFImage dimensions no greater than " + std::to_string(limit) + " per axis";
}

std::string pixelTexture3DProfileIssue(Profile profile, const core::MFInt32 &image) {
  if (profile != Profile::MedicalInterchange || image.size() < 4 ||
      std::max({image[1], image[2], image[3]}) <= 256)
    return {};
  return "MedicalInterchange PixelTexture3D.image requires dimensions no greater than 256 per axis";
}

std::string textureImageProfileIssue(Profile profile, const X3DNode &node) {
  if (const auto *texture = dynamic_cast<const nodes::PixelTexture *>(&node))
    return sfImageProfileIssue(profile, "PixelTexture.image", texture->getImage(), true);
  if (const auto *texture = dynamic_cast<const nodes::PixelTexture3D *>(&node))
    return pixelTexture3DProfileIssue(profile, texture->getImage());
  return {};
}

// Tables E.3 and F.3 describe the source asset, so pitch, loop and load
// cannot waive the file limit. Use the first PCM WAV the browser can read.
void audioClipFileLimits(const extract::ResourceResolver &resolver, Profile profile,
                         const X3DNode &clip, const core::MFString &urls,
                         const std::string &base, Diagnostics &out) {
  if (!resolver || (profile != Profile::Full && profile != Profile::Immersive)) return;
  using Reason = extract::ResourceDiagnostic::Reason;
  extract::ResourceRequest request{{}, base, extract::AssetKind::Audio, &clip, "url", 0, urls.size()};
  const std::string label = toString(profile) + " AudioClip.url" +
      (clip.getDEF().empty() ? "" : " (DEF '" + clip.getDEF() + "')");
  const auto report = [&](Reason reason, Severity severity, const std::string &url, std::string message) {
    const extract::ResourceDiagnostic resource{reason, base, url, "AudioClip", clip.getDEF(), "url"};
    // An instantiated PROTO may expose the same default as its declaration.
    if (std::ranges::any_of(out, [&](const Diagnostic &d) {
          return d.message == message && d.resource && d.resource->sourceUrl == base &&
                 d.resource->url == url && d.resource->reason == reason;
        }))
      return;
    add(out, Category::ProfileExceeded, severity, std::move(message), &resource);
  };

  const std::string *firstUrl = nullptr;
  const std::string *firstNonPcm = nullptr;
  for (std::size_t i = 0; i < urls.size(); ++i) {
    const auto &url = urls[i];
    if (url.empty()) continue;
    if (!firstUrl) firstUrl = &url;
    request.url = url;
    request.candidate = i;
    const auto asset = resolver(request);
    if (asset.pending()) {
      report(Reason::Pending, Severity::Warning, url, label + " asset is pending validation");
      return;
    }
    if (!asset.ready()) continue;
    const auto wave = io::wav::inspectPcmWav(asset.bytes);
    if (!wave) {
      if (!firstNonPcm) firstNonPcm = &url;
      continue;
    }
    if (wave->frames > std::uint64_t{30} * wave->sampleRate)
      report(Reason::CapabilityMismatch, Severity::Error, url,
             label + " exceeds the 30-second PCM WAV file limit");
    return;
  }
  if (firstNonPcm)
    report(Reason::Unsupported, Severity::Error, *firstNonPcm,
           label + " has no resolvable uncompressed PCM WAV candidate");
  else if (firstUrl)
    report(Reason::Unresolved, Severity::Error, *firstUrl, label + " asset could not be resolved");
}

std::string assetBase(const Scene &scene, const core::SFNode &node, const std::string &fallback = {}) {
  const auto origin = scene.nodeBaseUrls.find(node);
  return origin == scene.nodeBaseUrls.end() ? fallback : origin->second;
}

bool isUrlListField(std::string_view name) {
  // Standard URL-list fields are named url, or end in Url (Background and GeoLOD).
  return name == "url" || name.ends_with("Url");
}

std::string urlListProfileIssue(Profile profile, std::string_view field, const core::MFString &urls) {
  // Annex A's Core profile has no URL-list capacity row.
  if (profile == Profile::Core || urls.size() <= 10) return {};
  return toString(profile) + " " + std::string(field) + " allows at most 10 URL candidates";
}

template <class Report>
void visitProfileUrlLists(Profile profile, const X3DNode &node, Report &&report) {
  if (profile == Profile::Core) return;
  for (const auto &field : node.fields()) {
    if (field.type != core::X3DFieldType::MFString || !isUrlListField(field.x3dName) ||
        !field.isReadable() || !field.get)
      continue;
    const auto urls = field.get(node);
    if (const auto *list = std::any_cast<core::MFString>(&urls))
      if (auto issue = urlListProfileIssue(profile, node.nodeTypeName() + "." + field.x3dName, *list);
          !issue.empty())
        report(std::move(issue));
  }
}

bool listedAnnexNode(Profile profile, std::string_view type) {
  static const std::map<Profile, std::vector<std::string_view>> nodes{
#include "profile_nodes_4_0.gen.inc"
  };
  const auto table = nodes.find(profile);
  return table != nodes.end() && std::ranges::binary_search(table->second, type);
}

template <class Report>
void visitAnnexStringLimits(Profile profile, const X3DNode &node, std::string_view field,
                           const std::any &value, bool authorField, Report &&report) {
  const auto check = [&](std::size_t actual, std::size_t limit, std::string_view item) {
    if (actual > limit) report(profileArrayLimitMessage(node, profile, field, limit, item));
  };
  if (const auto *string = std::any_cast<core::SFString>(&value)) {
    // DEF/USE and the representation of an inline Script have their own rules.
    if (!authorField && (field == "DEF" || field == "USE" || field == "class" ||
                         field == "id" || field == "style" || field == "sourceCode"))
      return;
    check(string->size(), 30'000, "UTF-8 octets");
  } else if (const auto *strings = std::any_cast<core::MFString>(&value)) {
    const bool text = !authorField && node.nodeTypeName() == "Text" && field == "string";
    const bool url = !authorField && isUrlListField(field);
    if (!url) check(strings->size(), text ? 100 : 10, "strings");
    std::size_t longest = 0;
    for (const auto &entry : *strings)
      longest = std::max(longest, text ? codec::utf8::codepointCount(entry) : entry.size());
    check(longest, text ? 100 : 30'000,
          text ? "characters per string" : "UTF-8 octets per string");
  }
}

std::size_t annexGroupChildLimit(Profile profile, const X3DNode &node, std::string_view field) {
  if (field != "children" || !dynamic_cast<const nodes::X3DGroupingNode *>(&node)) return 0;
  return profile == Profile::CADInterchange ? 16'777'216 : 500;
}

struct AnnexArrayLimit {
  std::size_t count = 0;
  std::string_view unit = "values";
};

AnnexArrayLimit annexArrayLimit(Profile profile, const X3DNode &node,
                                std::string_view field, core::X3DFieldType kind,
                                bool authorField) {
  using enum core::X3DFieldType;
  const auto type = node.nodeTypeName();
  const bool full = profile == Profile::Full;
  const bool cad = profile == Profile::CADInterchange;

  if (!authorField) {
    // Node tables override field-type counts for structured rows, geometry
    // payloads, and fields with their own capacity rules.
    const bool splineOrSquad = type == "SplinePositionInterpolator" ||
        type == "SplinePositionInterpolator2D" || type == "SplineScalarInterpolator" ||
        type == "SquadOrientationInterpolator";
    if ((field == "key" && hasInterpolatorProfileLimits(profile) &&
         dynamic_cast<const nodes::X3DInterpolatorNode *>(&node)) ||
        (splineOrSquad && (field == "keyValue" || field == "keyVelocity")) ||
        (type == "EaseInEaseOut" && (field == "key" || field == "easeInEaseOut")) ||
        (field == "keyValue" && hasInterpolatorProfileLimits(profile) &&
         (type == "CoordinateInterpolator" || type == "CoordinateInterpolator2D" ||
          (type == "NormalInterpolator" && profile != Profile::MPEG4Interactive))))
      return {};

    // Geometry payloads and index/face rows are checked by profileFieldLimits.
    if ((field == "point" && (type == "Coordinate" || type == "CoordinateDouble" ||
          type == "GeoCoordinate" || type == "TextureCoordinate" ||
          type == "TextureCoordinate3D" || type == "TextureCoordinate4D")) ||
        (field == "color" && (type == "Color" || type == "ColorRGBA")) ||
        (field == "vector" && type == "Normal") ||
        (field == "depth" && type == "FogCoordinate") ||
        (field == "vertices" && type == "TriangleSet2D"))
      return {};
    if (kind == MFInt32 &&
        ((field == "index" && (type == "IndexedTriangleSet" ||
           type == "IndexedTriangleFanSet" || type == "IndexedTriangleStripSet" ||
           type == "IndexedQuadSet")) ||
         (field.ends_with("Index") && (type == "IndexedFaceSet" || type == "IndexedLineSet")) ||
         (cad && ((field == "vertexCount" && type == "LineSet") ||
                  (field == "fanCount" && type == "TriangleFanSet") ||
                  (field == "stripCount" && type == "TriangleStripSet")))))
      return {};
    if (profile == Profile::MedicalInterchange &&
        ((kind == MFNode && field == "texture" && type == "ComposedTexture3D") ||
         (kind == MFInt32 && field == "image" && type == "PixelTexture3D")))
      return {}; // Table M.3 supplies separate texture and voxel dimensions.
    if (kind == MFNode)
      if (const auto limit = annexGroupChildLimit(profile, node, field))
        return {limit};
    if (kind == MFFloat && field == "height" && type == "ElevationGrid" &&
        (full || profile == Profile::Immersive))
      return {16'000};
    if (kind == MFDouble && field == "height" && type == "GeoElevationGrid" && full)
      return {16'000};
    if (kind == MFVec2f &&
        ((field == "point" && type == "Polypoint2D") ||
         (field == "lineSegments" && type == "Polyline2D" &&
          (profile == Profile::Immersive || profile == Profile::MedicalInterchange))))
      return {5'000};
    if (type == "NurbsTrimmedSurface" && kind == MFNode && field == "trimmingContour")
      return {10};
    if (kind == MFDouble && (type == "NurbsCurve" || type == "NurbsCurve2D" ||
        type == "NurbsPatchSurface" || type == "NurbsTrimmedSurface" || type == "NurbsTextureCoordinate")) {
      if (field == "weight") return {1'500};
      if (field == "knot" || field == "uKnot" || field == "vKnot")
        return {}; // The concrete node supplies the net dimensions and order.
    }
    if ((kind == MFVec2f || kind == MFVec2d) && field == "controlPoint" &&
        (type == "NurbsCurve2D" || type == "NurbsTextureCoordinate" || type == "ContourPolyline2D"))
      return {1'500, "points"};
  }

  switch (kind) {
  case MFDouble:
  case MFFloat:
  case MFRotation:
  case MFTime: return {1'000};
  case MFInt32: return {20'000};
  case MFNode: return {500};
  case MFColor:
  case MFColorRGBA:
  case MFVec2d:
  case MFVec2f:
  case MFVec3d:
  case MFVec3f: return {15'000};
  case MFVec4d:
  case MFVec4f: return {full || profile == Profile::MedicalInterchange ? 15'000u : 0u};
  case MFMatrix3d:
  case MFMatrix3f:
  case MFMatrix4d:
  case MFMatrix4f: return {full ? 256u : 0u};
  default: return {};
  }
}

std::size_t annexArraySize(core::X3DFieldType kind, const std::any &value) {
  const auto count = [&]<class Array>() -> std::size_t {
    if (const auto *array = std::any_cast<Array>(&value)) return array->size();
    return 0;
  };
  using enum core::X3DFieldType;
  switch (kind) {
  case MFDouble: return count.template operator()<core::MFDouble>();
  case MFFloat: return count.template operator()<core::MFFloat>();
  case MFInt32: return count.template operator()<core::MFInt32>();
  case MFNode: return count.template operator()<core::MFNode>();
  case MFColor: return count.template operator()<core::MFColor>();
  case MFColorRGBA: return count.template operator()<core::MFColorRGBA>();
  case MFMatrix3d: return count.template operator()<core::MFMatrix3d>();
  case MFMatrix3f: return count.template operator()<core::MFMatrix3f>();
  case MFMatrix4d: return count.template operator()<core::MFMatrix4d>();
  case MFMatrix4f: return count.template operator()<core::MFMatrix4f>();
  case MFRotation: return count.template operator()<core::MFRotation>();
  case MFTime: return count.template operator()<core::MFTime>();
  case MFVec2d: return count.template operator()<core::MFVec2d>();
  case MFVec2f: return count.template operator()<core::MFVec2f>();
  case MFVec3d: return count.template operator()<core::MFVec3d>();
  case MFVec3f: return count.template operator()<core::MFVec3f>();
  case MFVec4d: return count.template operator()<core::MFVec4d>();
  case MFVec4f: return count.template operator()<core::MFVec4f>();
  default: return 0;
  }
}

template <class Report>
void visitAnnexAuthoredFieldLimits(Profile profile, const X3DNode &node,
                                  const DynamicFieldStore &fields, Report &&report) {
  const auto type = node.nodeTypeName();
  if (!listedAnnexNode(profile, type)) return;

  constexpr std::size_t nurbsPointLimit = 1'500;
  const bool nurbsCurve = type == "NurbsCurve" || type == "NurbsCurve2D";
  const bool nurbsSurface = type == "NurbsPatchSurface" || type == "NurbsTrimmedSurface" ||
      type == "NurbsTextureCoordinate";
  const bool nurbsControlPointLimit = nurbsCurve || nurbsSurface || type == "ContourPolyline2D";
  const auto nurbsSize = [&](std::string_view field) -> std::size_t {
    const auto *info = findField(node, field);
    if (!info) return 0;
    const FieldRef<core::SFInt32> value(node, *info);
    return value ? static_cast<std::size_t>(std::clamp(*value, 0, 1'501)) : 0;
  };
  const auto nurbsGridSize = [&] {
    return nurbsSize("uDimension") * nurbsSize("vDimension");
  };
  const auto check = [&](const core::FieldInfo &field, bool authorField) {
    if (!field.get || (field.access != core::AccessType::InitializeOnly &&
                       field.access != core::AccessType::InputOutput))
      return;
    const auto name = field.x3dName;
    const auto checkSize = [&](std::size_t actual, AnnexArrayLimit limit) {
      if (limit.count && actual > limit.count)
        report(profileArrayLimitMessage(node, profile, name, limit.count, limit.unit));
    };
    using enum core::X3DFieldType;
    if (field.type == SFString || field.type == MFString) {
      visitAnnexStringLimits(profile, node, name, field.get(node), authorField, report);
      return;
    }
    if (!authorField && nurbsControlPointLimit && name == "controlPoint") {
      std::size_t count = 0;
      if (field.type == SFNode) {
        if (const FieldRef<core::SFNode> points(node, field); points)
          count = coordinatePointCount(points->get());
      } else {
        count = annexArraySize(field.type, field.get(node));
      }
      if (nurbsSurface) count = std::max(count, nurbsGridSize());
      checkSize(count, {nurbsPointLimit, "points"});
      return;
    }
    auto limit = annexArrayLimit(profile, node, name, field.type, authorField);
    if (!authorField && field.type == MFDouble && (nurbsCurve || nurbsSurface)) {
      // Dependent NURBS arrays follow the control net and its orders.
      if (name == "knot")
        limit = {nurbsPointLimit + std::min(nurbsSize("order"), nurbsPointLimit)};
      else if (name == "uKnot" || name == "vKnot") {
        const bool u = name == "uKnot";
        const auto axis = std::min(nurbsSize(u ? "uDimension" : "vDimension"), nurbsPointLimit);
        limit = {std::max<std::size_t>(1'000, axis + std::min(nurbsSize(u ? "uOrder" : "vOrder"), axis))};
      }
    }
    if (limit.count)
      checkSize(annexArraySize(field.type, field.get(node)), limit);
  };
  for (const auto &field : node.fields()) check(field, false);
  for (const auto &field : fields.authorFields(node)) check(field, true);
}

void addProfileValueIssue(Diagnostics &out, std::string issue) {
  if (!issue.empty() && std::ranges::none_of(out, [&](const auto &diagnostic) {
        return diagnostic.category == Category::Range && diagnostic.message == issue;
      }))
    add(out, Category::Range, Severity::Error, std::move(issue));
}

void pixelTexture3DImage(const nodes::PixelTexture3D &texture, Diagnostics &out) {
  const auto &image = texture.getImage();
  if (image.size() < 4) {
    add(out, Category::Value, Severity::Error,
        "PixelTexture3D.image requires a component count and three dimensions");
    return;
  }
  if (image.size() == 4 && std::ranges::all_of(image, [](int value) { return value == 0; }))
    return; // The declared default describes an empty image.

  if (image[0] < 0 || image[0] > 4)
    add(out, Category::Range, Severity::Error,
        "PixelTexture3D.image component count must be between 0 and 4");
  std::size_t available = image.size() - 4;
  for (std::size_t axis = 1; axis <= 3; ++axis) {
    const int dimension = image[axis];
    if (dimension <= 0 || !std::has_single_bit(static_cast<unsigned>(dimension))) {
      add(out, Category::Range, Severity::Error,
          "PixelTexture3D.image requires positive power-of-two dimensions");
      return;
    }
    // Division checks the product against the payload without overflowing it.
    available /= static_cast<std::size_t>(dimension);
  }
  if (available == 0)
    add(out, Category::Value, Severity::Error,
        "PixelTexture3D.image has fewer pixels than its dimensions require");
}

// §12.2.4.1 permits repeated empty labels and requires distinct named sets.
void indexedFaceSetValues(const nodes::IndexedFaceSet &mesh, Diagnostics &out);

void textureCoordinateMappings(const nodes::MultiTextureCoordinate &multi,
                               Diagnostics &out) {
  std::unordered_set<core::SFString> mappings;
  for (const auto &child : multi.getTexCoord()) {
    if (!child) continue;
    const auto *field = findField(*child, "mapping");
    if (!field || field->type != core::X3DFieldType::SFString) continue;
    const FieldRef<core::SFString> mapping(*child, *field);
    if (mapping && !mapping->empty() && !mappings.insert(*mapping).second)
      add(out, Category::Value, Severity::Error,
          "MultiTextureCoordinate.texCoord repeats mapping '" + *mapping + "'");
  }
}

bool hasInterpolatorArrayInput(const Scene &scene, const X3DNode *node, std::string_view field) {
  const std::string setter = "set_" + std::string(field);
  const auto accepts = [&](const auto &route) {
    return route.toField == field || route.toField == setter;
  };
  const auto targets = [&](const ResolvedProtoRoute &route) {
    return route.to.get() == node && accepts(route);
  };
  return std::ranges::any_of(scene.routes, [&](const Route &route) {
    if (!accepts(route)) return false;
    const auto to = route.binding == Route::Binding::DirectNodes ? route.to.lock() : scene.resolve(route.toNode);
    return to.get() == node;
  }) || std::ranges::any_of(scene.resolvedProtoRoutes, targets) ||
      std::ranges::any_of(scene.resolvedInlineRoutes, targets);
}

void validateHumanoidBinding(const nodes::HAnimHumanoid &human, Diagnostics &out) {
  const auto &positions = human.getJointBindingPositions();
  const auto &rotations = human.getJointBindingRotations();
  const auto &scales = human.getJointBindingScales();
  const bool hasBinding = !positions.empty() || !rotations.empty() || !scales.empty() ||
                          human.getSkinBindingCoords() || human.getSkinBindingNormals();
  if (human.getSkeletalConfiguration() == "BASIC") {
    if (hasBinding)
      add(out, Category::Value, Severity::Error,
          "HAnimHumanoid with BASIC skeletalConfiguration cannot specify bind-pose fields");
  } else if (!hasBinding) {
    add(out, Category::Value, Severity::Error,
        "HAnimHumanoid with a custom skeletalConfiguration requires a bind-pose field");
  }
  for (const auto &[field, count] : {std::pair{"jointBindingPositions", positions.size()},
                                     {"jointBindingRotations", rotations.size()},
                                     {"jointBindingScales", scales.size()}})
    if (!hanim::validJointBindingCount(count, human.getJoints().size()))
      add(out, Category::Value, Severity::Error,
          "HAnimHumanoid." + std::string(field) + " requires one value or one per joint");
  if (!hanim::validJointBindingScales(scales))
    add(out, Category::Range, Severity::Error,
        "HAnimHumanoid.jointBindingScales requires positive finite scale components");
}

void validateExpandedSpotAngles(const Scene &scene, const std::shared_ptr<X3DNode> &node,
                                Diagnostics &out) {
  const auto *spot = dynamic_cast<const nodes::SpotLight *>(node.get());
  if (!spot) return;
  const auto source = scene.unitFieldSources.find(node);
  if (source == scene.unitFieldSources.end()) return;
  // The reader's pre-expansion pass already checks ordinary authored nodes.
  // A template literal or an IS initializer carries its value's source units.
  const auto check = [&](const char *field, float value) {
    const auto units = source->second.find(field);
    if (units == source->second.end()) return;
    const double scale = scene.normalizedUnitFields.contains(node, field)
        ? 1.0 : unit_detail::factor(units->second, {0, 1});
    if (const auto issue = range_detail::spotAngleIssue(*spot, field, value, scale))
      add(out, Category::Range, Severity::Warning, issue->message());
  };
  check("beamWidth", spot->getBeamWidth());
  check("cutOffAngle", spot->getCutOffAngle());
}

// Annex file limits count enabled placements in an authored presentation
// scene. Each layer has an independent lighting pass. This check can prove an
// excess without evaluating ROUTEs or assuming a viewer position for an LOD.
bool exceedsAuthoredLightCapacity(const Scene &scene, Profile profile,
                                  const ProtoPeersByPrimary &peers) {
  constexpr unsigned limit = 8;
  std::unordered_set<const X3DNode *> inlines;
  for (const auto &[placement, original] : scene.expandedInlines) inlines.insert(placement);
  std::unordered_map<const X3DNode *, unsigned> counts;
  const auto count = [&](auto &self, const X3DNode *node, std::size_t depth) -> unsigned {
    if (!node || depth >= kMaxNestingDepth) return 0;
    const auto [entry, firstVisit] = counts.try_emplace(node, 0);
    if (!firstVisit) return entry->second;

    unsigned total = 0;
    std::unordered_set<const X3DNode *> placements;
    const auto append = [&](const X3DNode *child) {
      if (child && total <= limit && placements.insert(child).second)
        total += self(self, child, depth + 1);
    };
    // The spliced contents of a loaded Inline belong to their own file.
    if (!inlines.contains(node)) {
      if (const auto *light = dynamic_cast<const nodes::X3DLightNode *>(node)) {
        total = light->getOn() && listedAnnexNode(profile, light->nodeTypeName()) ? 1u : 0u;
      } else if (const auto *selection = dynamic_cast<const nodes::Switch *>(node)) {
        const int choice = selection->getWhichChoice();
        const auto &children = selection->getChildren();
        if (choice >= 0 && static_cast<std::size_t>(choice) < children.size())
          append(children[choice].get());
      } else if (const auto *lod = dynamic_cast<const nodes::LOD *>(node)) {
        const auto &children = lod->getChildren();
        if (!children.empty()) {
          total = limit + 1;
          for (const auto &child : children) {
            total = std::min(total, self(self, child.get(), depth + 1));
            if (total == 0) break;
          }
        }
      } else if (node->nodeTypeName() != "GeoLOD" && node->nodeTypeName() != "LoadSensor") {
        forEachChildNode(*node, [&](const core::FieldInfo &field, const auto &child) {
          const auto &name = field.x3dName;
          if (name == "children" || name == "skeleton" || name == "skin" || name == "shape")
            append(child.get());
        });
      }
    }
    if (const auto siblings = peers.find(node); siblings != peers.end())
      for (const X3DNode *peer : siblings->second) append(peer);
    // Recursion may have rehashed the memo table.
    total = std::min(total, limit + 1);
    counts.at(node) = total;
    return total;
  };

  const auto layerRoot = std::ranges::find_if(scene.rootNodes, [](const auto &node) {
    return layering::isLayerSet(node.get());
  });
  const auto *layers = layerRoot == scene.rootNodes.end() ? nullptr : layerRoot->get();
  if (layers) {
    for (const auto &layer : layering::read<layering::NodeList>(*layers, "layers", {}))
      if (layer && layering::rendered(layers, layer.get()) && count(count, layer.get(), 0) > limit)
        return true;
  }
  if (!layering::rendered(layers, nullptr)) return false;
  unsigned total = 0;
  std::unordered_set<const X3DNode *> roots;
  for (const auto &root : scene.rootNodes) {
    if (!root || root.get() == layers || !roots.insert(root.get()).second) continue;
    total += count(count, root.get(), 0);
    if (total > limit) return true;
  }
  return false;
}

// A loaded Inline has its own scene roots, which are also exposed
// through a synthetic Group in the caller. Check those roots in their scope.
void sceneStructure(const Scene &rootScene, const ValidateOptions &options,
                    std::optional<Profile> apiProfile, Diagnostics &out) {
  const bool checkProfile = options.profile;
  std::vector<const Scene *> scopes{&rootScene};
  std::unordered_set<const Scene *> checked;
  for (std::size_t i = 0; i < scopes.size(); ++i) {
    const Scene &scene = *scopes[i];
    if (!checked.insert(&scene).second) continue;
    for (const auto &[_, child] : scene.expandedInlineScenes)
      if (child) scopes.push_back(child.get());

    if (std::ranges::count_if(scene.rootNodes, [](const auto &node) {
          return layering::isLayerSet(node.get());
        }) > 1)
      add(out, Category::Syntax, Severity::Error, "a scene can have at most one root LayerSet");

    std::unordered_set<const X3DNode *> misplacedLayerSets;
    using Placement = std::pair<std::shared_ptr<X3DNode>, const X3DNode *>;
    std::vector<Placement> children;
    std::unordered_map<const X3DNode *, const X3DNode *> staticScope;
    std::unordered_set<const X3DNode *> crossedStaticScope;
    std::unordered_multimap<const X3DNode *, std::shared_ptr<X3DNode>> prototypePeers;
    for (const auto &placement : scene.protoPeerPlacements) {
      const auto primary = placement.primary.lock();
      const auto peer = placement.peer.lock();
      if (primary && peer) prototypePeers.emplace(primary.get(), peer);
    }
    const bool x3d40 = scene.sourceVersion == core::X3DVersion{4, 0};
    const auto profile = x3d40 ? scene.sourceProfile :
        (&scene == &rootScene && !scene.sourceVersion ? apiProfile : std::nullopt);
    const bool profileLimits = checkProfile && profile.has_value();
    bool hasEnabledLights = false;
    if (&scene == &rootScene)
      unusedProtos(scene, profileLimits, out);
    else
      inspectProtoDeclarations(scene, nullptr, profileLimits ? &out : nullptr, out);
    if (x3d40) {
      for (const auto &entry : scene.exports)
        if (scene_names::isImportAlias(scene, entry.localDEF))
          add(out, Category::Syntax, Severity::Error,
              "EXPORT cannot re-export imported name '" + entry.localDEF + "'");
    }
    const auto scan = [&](const std::shared_ptr<X3DNode> &ownedNode, const X3DNode *scope) {
      X3DNode *node = ownedNode.get();
      if (const auto found = scene.expandedInlines.find(node); found != scene.expandedInlines.end())
        node = found->second.get();
      const auto [first, fresh] = staticScope.try_emplace(node, scope);
      if (!fresh) {
        if (first->second != scope && crossedStaticScope.insert(node).second)
          add(out, Category::Syntax, Severity::Error, node->nodeTypeName() +
              (node->getDEF().empty() ? "" : " '" + node->getDEF() + "'") +
              " crosses a StaticGroup boundary");
        return;
      }
      const auto [peerFirst, peerLast] = prototypePeers.equal_range(node);
      for (auto peer = peerFirst; peer != peerLast; ++peer)
        children.emplace_back(peer->second, scope);
      if (const auto *metadata = dynamic_cast<const nodes::X3DMetadataObject *>(node);
          metadata && metadata->getName().empty())
        add(out, Category::Value, Severity::Error, node->nodeTypeName() + ".name must be nonempty");
      if (!scene.unitFieldSources.empty()) validateExpandedSpotAngles(scene, ownedNode, out);
      if (profileLimits && !hasEnabledLights)
        if (const auto *light = dynamic_cast<const nodes::X3DLightNode *>(node))
          hasEnabledLights = light->getOn() && listedAnnexNode(*profile, light->nodeTypeName());
      if (profileLimits) profileFieldLimits(*node, *profile, out);
      if (checkProfile && !scene.protoInitialValueProfiles.empty()) {
        const auto source = scene.protoInitialValueProfiles.find(ownedNode);
        if (source != scene.protoInitialValueProfiles.end()) {
          if (const auto *clip = dynamic_cast<const nodes::AudioClip *>(node);
              clip && options.resourceResolver && scene.authoredScalarFields.contains(ownedNode, "url"))
            audioClipFileLimits(options.resourceResolver, source->second, *clip, clip->getUrl(),
                                assetBase(scene, ownedNode), out);
          addProfileValueIssue(out, textureImageProfileIssue(source->second, *node));
          visitProfileUrlLists(source->second, *node, [&](std::string issue) {
            addProfileValueIssue(out, std::move(issue));
          });
          visitAnnexAuthoredFieldLimits(source->second, *node, *scene.authorFields, [&](std::string issue) {
            addProfileValueIssue(out, std::move(issue));
          });
        }
      }
      if (x3d40) {
        geoMetadataValues(*node, out);
        if (const auto *processor = fixedZeroTailProcessor(*node);
            processor && processor->getTailTime() != 0)
          add(out, Category::Range, Severity::Error, node->nodeTypeName() + ".tailTime must be zero");
        if (const auto *wave = dynamic_cast<const nodes::PeriodicWave *>(node);
            wave && wave->getType() == core::PeriodicWaveTypeChoices::CUSTOM &&
            !validPeriodicWaveLengths(wave->getOptionsReal().size(), wave->getOptionsImag().size()))
          add(out, Category::Range, Severity::Error,
              "PeriodicWave CUSTOM requires equally sized supplied coefficient arrays of at least two entries");
        interpolatorValues(ownedNode, scene.authoredScalarFields, [&](std::string_view field) {
          return hasInterpolatorArrayInput(scene, ownedNode.get(), field);
        }, out);
        // A concrete node may store bboxSize separately from its abstract
        // interfaces. Read the same field that the document reader writes.
        const auto *field = findField(*node, "bboxSize");
        if (field && field->type == core::X3DFieldType::SFVec3f) {
          const FieldRef<core::SFVec3f> size(*node, *field);
          if (size && *size != core::SFVec3f{-1, -1, -1} &&
              (size->x < 0 || size->y < 0 || size->z < 0))
            add(out, Category::Range, Severity::Error,
                node->nodeTypeName() + ".bboxSize requires nonnegative dimensions or -1 -1 -1");
        }
        if (const auto *anchor = dynamic_cast<const nodes::Anchor *>(node))
          for (const auto &parameter : anchor->getParameter()) {
            const auto separator = parameter.find('=');
            if (separator == std::string::npos || separator == 0 ||
                parameter.find_first_of(" \t\r\n\v\f") < separator)
              add(out, Category::Value, Severity::Error,
                  "Anchor.parameter requires keyword=value pairs");
          }
        if (const auto *appearance = dynamic_cast<const nodes::Appearance *>(node)) {
          const auto &front = appearance->getMaterial();
          const auto &back = appearance->getBackMaterial();
          const auto checkable = [](std::string_view field, const core::SFNode &child) {
            return !child || (incompatibleAppearanceChild(field, *child).empty() &&
                              !dynamic_cast<const UnknownNode *>(child.get()) &&
                              !dynamic_cast<const ProtoInstanceTemplate *>(child.get()));
          };
          // Type errors are diagnosed on the individual fields below.
          if (checkable("material", front) && checkable("backMaterial", back)) {
            const auto issue = extract::matsys::backMaterialIssue(front.get(), back.get());
            if (!issue.empty())
              add(out, Category::Value, Severity::Error, "Appearance.backMaterial " + issue);
          }
        }
        if (const auto *mesh = dynamic_cast<const nodes::IndexedFaceSet *>(node))
          indexedFaceSetValues(*mesh, out);
        if (const auto *normals = dynamic_cast<const nodes::Normal *>(node);
            normals && hasNonUnitNormal(normals->getVector()))
          add(out, Category::Value, Severity::Error, "Normal.vector requires unit-length normals");
        if (const auto *multi = dynamic_cast<const nodes::MultiTextureCoordinate *>(node))
          textureCoordinateMappings(*multi, out);
        if (const auto *layout = dynamic_cast<const nodes::Layout *>(node))
          layoutValues(*layout, out);
        const auto checkDamperLengths = [&]<class Damper>(const Damper *damper) {
          if (!damper) return;
          const auto &value = damper->getInitialValue();
          const auto &destination = damper->getInitialDestination();
          if (!value.empty() && !destination.empty() && value.size() != destination.size())
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() +
                    " initialValue and initialDestination must have equal lengths when both are nonempty");
        };
        checkDamperLengths(dynamic_cast<const nodes::CoordinateDamper *>(node));
        checkDamperLengths(dynamic_cast<const nodes::TexCoordDamper2D *>(node));
        if (const auto *cube = dynamic_cast<const nodes::ComposedCubeMapTexture *>(node))
          cubePixelDimensions(*cube, out);
        if (const auto *texture = dynamic_cast<const nodes::PixelTexture3D *>(node))
          pixelTexture3DImage(*texture, out);
        if (const auto *texture = dynamic_cast<const nodes::ComposedTexture3D *>(node);
            texture && !texture->getTexture().empty() && !std::has_single_bit(texture->getTexture().size()))
          add(out, Category::Value, Severity::Error,
              "ComposedTexture3D.texture requires a power-of-two number of slices");
        if (const auto *font = dynamic_cast<const nodes::FontStyle *>(node))
          fontStyleValues(*font, out);
        if (const auto *font = dynamic_cast<const nodes::ScreenFontStyle *>(node))
          fontStyleValues(*font, out);
        if (const auto *disk = dynamic_cast<const nodes::Disk2D *>(node);
            disk && disk->getInnerRadius() > disk->getOuterRadius())
          add(out, Category::Range, Severity::Error,
              "Disk2D.innerRadius must not exceed outerRadius");
        const auto checkGridHeights = [&]<class Grid>(const Grid *grid) {
          if (!grid) return;
          const int x = grid->getXDimension();
          const int z = grid->getZDimension();
          // GeoElevationGrid's empty default has two heights and zero dimensions.
          if (x > 0 && z > 0 &&
              grid->getHeight().size() != static_cast<std::uint64_t>(x) * z)
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + ".height requires xDimension × zDimension values");
        };
        checkGridHeights(dynamic_cast<const nodes::ElevationGrid *>(node));
        checkGridHeights(dynamic_cast<const nodes::GeoElevationGrid *>(node));
        if (const auto *attribute = dynamic_cast<const nodes::FloatVertexAttribute *>(node)) {
          const int components = attribute->getNumComponents();
          if (components >= 1 && components <= 4 && attribute->getValue().size() % components != 0)
            add(out, Category::Value, Severity::Error,
                "FloatVertexAttribute.value length must be a multiple of numComponents");
        }
        if (const auto *emitter = dynamic_cast<const nodes::ConeEmitter *>(node);
            emitter && emitter->getDirection() == core::SFVec3f{0, 0, 0})
          add(out, Category::Value, Severity::Error, "ConeEmitter.direction must be nonzero");
        if (const auto *wind = dynamic_cast<const nodes::WindPhysicsModel *>(node);
            wind && wind->getDirection() == core::SFVec3f{0, 0, 0})
          add(out, Category::Value, Severity::Error, "WindPhysicsModel.direction must be nonzero");
        if (const auto *joint = dynamic_cast<const nodes::SliderJoint *>(node);
            joint && joint->getAxis() == core::SFVec3f{0, 0, 0})
          add(out, Category::Value, Severity::Error, "SliderJoint.axis must be nonzero");
        if (const auto *points = dynamic_cast<const nodes::PointProperties *>(node);
            points && points->getPointSizeMinValue() > points->getPointSizeMaxValue())
          add(out, Category::Range, Severity::Error,
              "PointProperties.pointSizeMinValue must not exceed pointSizeMaxValue");
        if (const auto *viewpoint = dynamic_cast<const nodes::X3DViewpointNode *>(node)) {
          const float near = viewpoint->getNearDistance();
          const float far = viewpoint->getFarDistance();
          if (near > 0.0f && far > 0.0f && std::isfinite(near) && std::isfinite(far) && near >= far)
            add(out, Category::Range, Severity::Error,
                node->nodeTypeName() + ".nearDistance must be less than farDistance");
          if (near > 0.0f && std::isfinite(near) && far == -1.0f) {
            const auto *nav =
                dynamic_cast<const nodes::NavigationInfo *>(viewpoint->getNavigationInfo().get());
            if (nav && nav->getVisibilityLimit() > 0.0f && near >= nav->getVisibilityLimit())
              add(out, Category::Range, Severity::Error,
                  node->nodeTypeName() + ".nearDistance must be less than its NavigationInfo.visibilityLimit");
          }
        }
        if (const auto *lod = dynamic_cast<const nodes::LOD *>(node); lod && !lod->getRange().empty()) {
          const auto &ranges = lod->getRange();
          if (std::ranges::any_of(ranges, [](float distance) { return !(distance > 0); }) ||
              std::ranges::adjacent_find(ranges, std::greater_equal{}) != ranges.end())
            add(out, Category::Range, Severity::Error, "LOD.range must be positive and strictly increasing");
          if (lod->getChildren().size() != ranges.size() + 1)
            add(out, Category::Value, Severity::Error, "LOD.children requires one more node than LOD.range values");
        }
        if (const auto *sound = dynamic_cast<const nodes::Sound *>(node)) {
          if (const auto &source = sound->getSource(); source && !isClassicSoundSource(*source))
            add(out, Category::Value, Severity::Error, "Sound.source must be an AudioClip or MovieTexture");
          if (sound->getMinFront() > sound->getMaxFront())
            add(out, Category::Range, Severity::Error, "Sound.minFront must not exceed maxFront");
          if (sound->getMinBack() > sound->getMaxBack())
            add(out, Category::Range, Severity::Error, "Sound.minBack must not exceed maxBack");
        }
        if (const auto *sound = dynamic_cast<const nodes::SpatialSound *>(node);
            sound && sound->getConeInnerAngle() > sound->getConeOuterAngle())
          add(out, Category::Range, Severity::Error,
              "SpatialSound.coneInnerAngle must not exceed coneOuterAngle");
        const auto checkCounts = [&](const auto &counts, std::string_view field, int minimum) {
          if (std::ranges::any_of(counts, [minimum](int count) { return count < minimum; }))
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + "." + std::string(field) +
                    " requires each count to be at least " + std::to_string(minimum));
        };
        if (const auto *line = dynamic_cast<const nodes::LineSet *>(node))
          checkCounts(line->getVertexCount(), "vertexCount", 2);
        if (const auto *fan = dynamic_cast<const nodes::TriangleFanSet *>(node))
          checkCounts(fan->getFanCount(), "fanCount", 3);
        if (const auto *strip = dynamic_cast<const nodes::TriangleStripSet *>(node))
          checkCounts(strip->getStripCount(), "stripCount", 3);
        if (const auto *joint = dynamic_cast<const nodes::HAnimJoint *>(node)) {
          const auto checkTriplet = [&](std::string_view field, const core::MFFloat &values) {
            if (!hanim::validJointHintLength(values))
              add(out, Category::Value, Severity::Error,
                  "HAnimJoint." + std::string(field) + " requires three values or an empty array");
          };
          checkTriplet("llimit", joint->getLlimit());
          checkTriplet("ulimit", joint->getUlimit());
          checkTriplet("stiffness", joint->getStiffness());
          if (!hanim::validJointUnitValues(joint->getSkinCoordWeight()))
            add(out, Category::Range, Severity::Error, "HAnimJoint.skinCoordWeight requires values in [0, 1]");
        }
        if (const auto *segment = dynamic_cast<const nodes::HAnimSegment *>(node);
            segment && !hanim::validSegmentInertiaSize(segment->getMomentsOfInertia()))
          add(out, Category::Value, Severity::Error, "HAnimSegment.momentsOfInertia requires nine values");
        if (const auto *displacer = dynamic_cast<const nodes::HAnimDisplacer *>(node);
            displacer && !hanim::validCoordinateIndices(displacer->getCoordIndex()))
          add(out, Category::Range, Severity::Error, "HAnimDisplacer.coordIndex requires nonnegative indices");
        if (const auto *motion = dynamic_cast<const nodes::HAnimMotion *>(node);
            motion && motion->getLoa() > hanim::maxLoa40)
          add(out, Category::Range, Severity::Error, "HAnimMotion.loa exceeds the X3D 4.0 maximum of 4");
        if (const auto *human = dynamic_cast<const nodes::HAnimHumanoid *>(node)) {
          if (human->getVersion() != core::HanimVersionChoices::_2_0)
            add(out, Category::Value, Severity::Error, "X3D 4.0 requires HAnimHumanoid.version 2.0");
          validateHumanoidBinding(*human, out);
        }
        if (const auto *background = dynamic_cast<const nodes::X3DBackgroundNode *>(node)) {
          if (background->getSkyColor().size() != background->getSkyAngle().size() + 1)
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + ".skyColor requires one more value than skyAngle");
          const auto &ground = background->getGroundColor();
          const auto &angles = background->getGroundAngle();
          if ((!ground.empty() || !angles.empty()) && ground.size() != angles.size() + 1)
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + ".groundColor requires one more value than groundAngle");
        }
      }
      const bool staticGroup = x3d40 && dynamic_cast<const nodes::StaticGroup *>(node);
      const bool grouping = x3d40 && (dynamic_cast<const nodes::X3DGroupingNode *>(node) || staticGroup);
      const bool loadSensor = x3d40 && dynamic_cast<const nodes::LoadSensor *>(node);
      const bool humanoid = x3d40 && dynamic_cast<const nodes::HAnimHumanoid *>(node);
      const bool layoutContainer = x3d40 &&
          (node->nodeTypeName() == "LayoutGroup" || node->nodeTypeName() == "LayoutLayer");
      const bool appearance = x3d40 && dynamic_cast<const nodes::Appearance *>(node);
      std::unordered_set<const X3DNode *> childPlacements;
      forEachChildNode(*node, [&](const auto &field, const auto &child) {
        if (field.access == core::AccessType::OutputOnly) return;
        if (appearance && field.x3dName != "metadata" &&
            !dynamic_cast<const UnknownNode *>(child.get()) &&
            !dynamic_cast<const ProtoInstanceTemplate *>(child.get())) {
          const auto required = incompatibleAppearanceChild(field.x3dName, *child);
          if (!required.empty())
            add(out, Category::Value, Severity::Error,
                "Appearance." + field.x3dName + " requires " + std::string(required) +
                    ", got " + child->nodeTypeName());
        }
        if (field.x3dName == "texture" &&
            dynamic_cast<const nodes::X3DTextureProjectorNode *>(node) &&
            !dynamic_cast<const nodes::X3DTexture2DNode *>(child.get()) &&
            !dynamic_cast<const UnknownNode *>(child.get()) &&
            !dynamic_cast<const ProtoInstanceTemplate *>(child.get()))
          add(out, Category::Value, Severity::Error,
              node->nodeTypeName() + ".texture requires X3DTexture2DNode, got " +
                  child->nodeTypeName());
        if (x3d40 && field.x3dName == "targetObject" &&
            dynamic_cast<const nodes::TransformSensor *>(node) &&
            !dynamic_cast<const UnknownNode *>(child.get()) &&
            !dynamic_cast<const ProtoInstanceTemplate *>(child.get()) &&
            !isTransformSensorTarget(*child))
          add(out, Category::Value, Severity::Error,
              "TransformSensor.targetObject requires X3DGroupingNode or X3DShapeNode, got " +
                  child->nodeTypeName());
        if (x3d40 && child->nodeTypeName() == "LayoutGroup" &&
            (field.x3dName != "children" ||
             (node->nodeTypeName() != "LayoutGroup" && node->nodeTypeName() != "LayoutLayer")))
          add(out, Category::Syntax, Severity::Error,
              "LayoutGroup must be a child of LayoutLayer or LayoutGroup");
        if (layoutContainer &&
            !dynamic_cast<const UnknownNode *>(child.get()) &&
            !dynamic_cast<const ProtoInstanceTemplate *>(child.get())) {
          if (field.x3dName == "layout" && !dynamic_cast<const nodes::X3DLayoutNode *>(child.get()))
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + ".layout requires X3DLayoutNode, got " + child->nodeTypeName());
          if (field.x3dName == "viewport" && !dynamic_cast<const nodes::X3DViewportNode *>(child.get()))
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + ".viewport requires X3DViewportNode, got " + child->nodeTypeName());
        }
        if (x3d40 && field.x3dName == "fontStyle" && dynamic_cast<const nodes::Text *>(node) &&
            !dynamic_cast<const nodes::X3DFontStyleNode *>(child.get()) &&
            !dynamic_cast<const UnknownNode *>(child.get()) &&
            !dynamic_cast<const ProtoInstanceTemplate *>(child.get()))
          add(out, Category::Value, Severity::Error,
              "Text.fontStyle requires X3DFontStyleNode, got " + child->nodeTypeName());
        if ((field.x3dName == "metadata" ||
             (field.x3dName == "value" && node->nodeTypeName() == "MetadataSet")) &&
            !dynamic_cast<const nodes::X3DMetadataObject *>(child.get()))
          add(out, Category::Value, Severity::Error,
              node->nodeTypeName() + "." + field.x3dName + " requires X3DMetadataObject");
        const bool jointChild = x3d40 && dynamic_cast<const nodes::HAnimJoint *>(child.get());
        if (humanoid && !hanim::validHumanoidReference(field.x3dName, *child) &&
            !dynamic_cast<const UnknownNode *>(child.get()) &&
            !dynamic_cast<const ProtoInstanceTemplate *>(child.get()))
          add(out, Category::Value, Severity::Error,
              "HAnimHumanoid." + field.x3dName + " cannot reference " + child->nodeTypeName());
        if (jointChild && !hanim::allowsJointInField(*node, field.x3dName))
          add(out, Category::Syntax, Severity::Error, std::string(hanim::jointPlacementDiagnostic));
        if (grouping && field.x3dName == "children") {
          const auto *jointParent = dynamic_cast<const nodes::HAnimJoint *>(node);
          if (jointParent && !jointChild &&
              !dynamic_cast<const nodes::HAnimSegment *>(child.get()) &&
              !dynamic_cast<const UnknownNode *>(child.get()) &&
              !dynamic_cast<const ProtoInstanceTemplate *>(child.get()))
            add(out, Category::Value, Severity::Error,
                "HAnimJoint.children requires HAnimJoint or HAnimSegment");
          if (!childPlacements.insert(child.get()).second)
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + ".children repeats the same node");
          if (!dynamic_cast<const nodes::X3DChildNode *>(child.get()) &&
              !dynamic_cast<const UnknownNode *>(child.get()) &&
              !dynamic_cast<const ProtoInstanceTemplate *>(child.get()) &&
              !layering::isLayerSet(child.get()))
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + ".children requires X3DChildNode, got " + child->nodeTypeName());
        }
        if (loadSensor && field.x3dName == "children") {
          const X3DNode *watched = child.get();
          if (const auto original = scene.expandedInlines.find(child.get());
              original != scene.expandedInlines.end())
            watched = original->second.get();
          if (!dynamic_cast<const nodes::X3DUrlObject *>(watched) &&
              !dynamic_cast<const UnknownNode *>(watched) &&
              !dynamic_cast<const ProtoInstanceTemplate *>(watched))
            add(out, Category::Value, Severity::Error,
                "LoadSensor.children requires X3DUrlObject, got " + watched->nodeTypeName());
        }
        children.emplace_back(child, staticGroup && field.x3dName == "children" ? node : scope);
      });
    };
    for (const auto &root : scene.rootNodes) {
      if (!root) continue;
      if (x3d40 && dynamic_cast<const nodes::HAnimJoint *>(root.get()))
        add(out, Category::Syntax, Severity::Error, std::string(hanim::jointPlacementDiagnostic));
      if (x3d40 && root->nodeTypeName() == "LayoutGroup")
        add(out, Category::Syntax, Severity::Error,
            "LayoutGroup must be a child of LayoutLayer or LayoutGroup");
      // §4.3.2. Unknown nodes and unresolved PROTOs already have reader
      // diagnostics, and their eventual interfaces cannot be checked here.
      if (x3d40 &&
          !dynamic_cast<const nodes::X3DChildNode *>(root.get()) &&
          !dynamic_cast<const nodes::X3DMetadataObject *>(root.get()) &&
          !dynamic_cast<const UnknownNode *>(root.get()) &&
          !dynamic_cast<const ProtoInstanceTemplate *>(root.get()) &&
          !layering::isLayerSet(root.get()) && root->nodeTypeName() != "GeoOrigin")
        add(out, Category::Syntax, Severity::Error,
            root->nodeTypeName() + " cannot be a root node in X3D 4.0");
      scan(root, nullptr);
    }
    const auto scanChildren = [&] {
      while (!children.empty()) {
        auto [node, scope] = std::move(children.back());
        children.pop_back();
        if (layering::isLayerSet(node.get()) && misplacedLayerSets.insert(node.get()).second)
          add(out, Category::Syntax, Severity::Error, "LayerSet must be a root node");
        scan(node, scope);
      }
    };
    scanChildren();
    for (const auto &peer : scene.protoPeerNodes) {
      if (!peer) continue;
      const auto found = scene.expandedInlines.find(peer.get());
      const auto *authored = found == scene.expandedInlines.end() ? peer.get() : found->second.get();
      if (!staticScope.contains(authored)) scan(peer, nullptr);
      scanChildren();
    }
    if (hasEnabledLights && exceedsAuthoredLightCapacity(scene, *profile, protoPeersInSceneOrder(scene)))
      add(out, Category::Range, Severity::Error,
          toString(*profile) + " allows at most eight simultaneous authored lights per presentation layer");
  }
}

// --- routes ---------------------------------------------------------------------

void routes(const X3DDocument &doc, Diagnostics &out) {
  const Scene &scene = doc.scene;
  if (scene.routes.empty() && scene.resolvedProtoRoutes.empty() &&
      scene.resolvedInlineRoutes.empty())
    return;
  // Binding writes the route endpoints, so it runs on a copy.
  Scene copy = scene;
  for (auto &message : routeDiagnostics(copy))
    add(out, Category::Route, Severity::Error, std::move(message));
}

// --- HAnim ---------------------------------------------------------------------

void humanoids(const X3DDocument &doc, Diagnostics &out) {
  const auto edition = parseX3DVersion(doc.version);
  const bool legacy = edition && edition->major < 4;
  auto check = [&](const std::shared_ptr<X3DNode> &node) {
    const auto *humanoid = dynamic_cast<const x3d::nodes::HAnimHumanoid *>(node.get());
    if (!humanoid) return;
    // X3D 3.x defaults to HAnim 1.0. The generated enum can only store 2.x,
    // so check whether the reader accepted an explicit version.
    if (legacy && !doc.scene.authoredScalarFields.contains(node, "version")) return;
    const auto &label = humanoid->getDEF().empty() ? humanoid->getName() : humanoid->getDEF();
    for (const auto &d : hanim::validateHAnim(*humanoid)) {
      using Kind = hanim::HAnimDiagnostic::Kind;
      const bool customName = d.kind == Kind::NonStandardJointName ||
                              d.kind == Kind::NonStandardSegmentName ||
                              d.kind == Kind::NonStandardSiteName;
      add(out, Category::HAnim, customName ? Severity::Warning : Severity::Error,
          "HAnimHumanoid" + (label.empty() ? "" : " '" + label + "'") + ": " + d.detail);
    }
  };
  std::unordered_set<const X3DNode *> seen;
  auto visit = [&](auto &&self, const std::shared_ptr<X3DNode> &node) -> void {
    if (!node || !seen.insert(node.get()).second) return;
    check(node);
    forEachChildNode(*node, [&](const auto &, const auto &child) { self(self, child); });
  };
  for (const auto &root : doc.scene.rootNodes) visit(visit, root);
  for (const auto &peer : doc.scene.protoPeerNodes) visit(visit, peer);
}

// --- profile --------------------------------------------------------------------

// §7.2.5.4. Readers retain these declarations for repair and round-tripping.
void componentDeclarations(const X3DDocument &doc, Diagnostics &out) {
  for (const auto &component : doc.head.components) {
    if (component.name.empty() || component.name.find_first_of(" \t\r\n\v\f") != std::string::npos) {
      add(out, Category::Syntax, Severity::Error, "COMPONENT requires a nonempty name without whitespace");
    }
    if (component.level < 1)
      add(out, Category::Syntax, Severity::Error,
          "COMPONENT '" + component.name + "' requires a positive level");
  }
}

// §7.2.5.3. The reader preserves an absent profile and still builds the scene
// with its fallback. Hand-built documents and unversioned fragments can use
// the authoring defaults.
void profileDeclaration(const X3DDocument &doc, bool fileHeader, Diagnostics &out) {
  const auto edition = doc.scene.sourceVersion;
  if (!doc.versionDeclared || !edition || (!fileHeader && edition->major < 4) || !doc.profileRaw.empty()) return;
  if (std::ranges::none_of(doc.readerWarnings, [](const auto &warning) {
        return warning.kind == ReaderWarning::Kind::ProfileCoerced;
      }))
    add(out, Category::ProfileToken, Severity::Error, "X3D document requires a PROFILE declaration");
}

void fileHeaderDeclaration(const X3DDocument &doc, Diagnostics &out) {
  if (!doc.fileHeaderError.empty()) {
    add(out, Category::Syntax, Severity::Error, doc.fileHeaderError);
  } else if (doc.versionDeclared) {
    constexpr auto &versions = core::EnumTokens<core::X3dVersionChoices>::values;
    if (std::ranges::find(versions, doc.version) == std::end(versions))
      add(out, Category::Version, Severity::Error, "Unsupported X3D header version '" + doc.version + "'");
  }
}

// Use the authored precision to test coincidence. Geospatial
// coordinates are compared in geocentric metres, where planes and crossings
// are preserved by the translation and rotation of GeoOrigin.
std::vector<core::SFVec3d> indexedFacePoints(const nodes::IndexedFaceSet &mesh) {
  const auto *coordinates = mesh.getCoord().get();
  if (const auto *d = dynamic_cast<const nodes::CoordinateDouble *>(coordinates))
    return d->getPoint();
  std::vector<core::SFVec3d> points;
  if (const auto *f = dynamic_cast<const nodes::Coordinate *>(coordinates)) {
    points.reserve(f->getPoint().size());
    for (const auto &p : f->getPoint()) points.push_back({p.x, p.y, p.z});
  } else if (const auto *g = dynamic_cast<const nodes::GeoCoordinate *>(coordinates)) {
    const auto system = geo::systemOf(*g);
    points.reserve(g->getPoint().size());
    for (const auto &p : g->getPoint()) {
      core::SFVec3d point;
      if (!geo::toGeocentric(system, p, point, geo::builtinProjection()))
        point = {std::numeric_limits<double>::quiet_NaN(), 0, 0};
      points.push_back(point);
    }
  }
  return points;
}

using FacePoint = std::array<long double, 3>;

long double faceDot(const FacePoint &a, const FacePoint &b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

FacePoint faceCross(const FacePoint &a, const FacePoint &b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
          a[0] * b[1] - a[1] * b[0]};
}

bool faceEdgesCross(const std::vector<FacePoint> &points, const FacePoint &normal) {
  const auto dominant = std::max_element(normal.begin(), normal.end(),
      [](long double a, long double b) { return std::abs(a) < std::abs(b); });
  const auto axis = static_cast<std::size_t>(dominant - normal.begin());
  const auto u = (axis + 1) % 3;
  const auto v = (axis + 2) % 3;
  const auto orient = [u, v](const FacePoint &a, const FacePoint &b, const FacePoint &c) {
    const auto area = (b[u] - a[u]) * (c[v] - a[v]) - (b[v] - a[v]) * (c[u] - a[u]);
    return (area > 0) - (area < 0);
  };
  struct Edge {
    std::size_t a, b;
    long double u0, u1, v0, v1;
  };
  std::vector<Edge> edges;
  edges.reserve(points.size());
  for (std::size_t i = 0; i < points.size(); ++i) {
    const auto j = (i + 1) % points.size();
    const auto [u0, u1] = std::minmax(points[i][u], points[j][u]);
    const auto [v0, v1] = std::minmax(points[i][v], points[j][v]);
    edges.push_back({i, j, u0, u1, v0, v1});
  }
  std::ranges::sort(edges, {}, &Edge::u0);
  for (std::size_t i = 0; i < edges.size(); ++i) {
    const auto &a = edges[i];
    for (std::size_t j = i + 1; j < edges.size() && edges[j].u0 <= a.u1; ++j) {
      const auto &b = edges[j];
      if (a.v1 < b.v0 || b.v1 < a.v0) continue;
      const auto o1 = orient(points[a.a], points[a.b], points[b.a]);
      const auto o2 = orient(points[a.a], points[a.b], points[b.b]);
      if (a.b == b.a || b.b == a.a) {
        // Neighbours share an endpoint, but a backtracking overlap is invalid.
        if (o1 == 0 && o2 == 0 &&
            (std::max(a.u0, b.u0) < std::min(a.u1, b.u1) ||
             std::max(a.v0, b.v0) < std::min(a.v1, b.v1)))
          return true;
        continue;
      }
      const auto o3 = orient(points[b.a], points[b.b], points[a.a]);
      const auto o4 = orient(points[b.a], points[b.b], points[a.b]);
      if (o1 * o2 <= 0 && o3 * o4 <= 0) return true;
    }
  }
  return false;
}

std::size_t indexedAttributeCount(std::span<const int> indices) {
  const int maxIndex = indices.empty() ? -1 : std::ranges::max(indices);
  return maxIndex < 0 ? 0 : static_cast<std::size_t>(maxIndex) + 1;
}

// §13.3.6. Parallel vertex indices have the same separator positions as
// coordIndex. An unused tail may contain additional nonnegative indices.
std::size_t indexedFaceAttribute(std::string_view field, std::span<const int> indices,
                                 std::span<const int> coordinates, std::size_t faces,
                                 bool perVertex, Diagnostics &out) {
  if (indices.empty()) return perVertex ? indexedAttributeCount(coordinates) : faces;
  const auto minimum = perVertex ? coordinates.size() : faces;
  bool valid = indices.size() >= minimum;
  for (std::size_t i = 0; valid && i < indices.size(); ++i) {
    const bool separator = perVertex && i < coordinates.size() && coordinates[i] == -1;
    valid = separator ? indices[i] == -1 : indices[i] >= 0;
  }
  if (!valid)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet." + std::string(field) +
        (perVertex ? " requires enough indices and the same face separators as coordIndex"
                   : " requires at least one nonnegative index per face and no negative indices"));
  return indexedAttributeCount(indices);
}

void indexedFaceAttributeValues(std::string_view field, std::size_t count,
                                std::size_t required, Diagnostics &out) {
  if (count < required)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet." + std::string(field) +
        " requires at least " + std::to_string(required) + " values for the selected indices");
}

void indexedFaceTextureValues(const X3DNode &node, std::size_t required, Diagnostics &out) {
  if (const auto *tex = dynamic_cast<const nodes::TextureCoordinate *>(&node))
    indexedFaceAttributeValues("texCoord", tex->getPoint().size(), required, out);
  else if (const auto *tex = dynamic_cast<const nodes::TextureCoordinate3D *>(&node))
    indexedFaceAttributeValues("texCoord", tex->getPoint().size(), required, out);
  else if (const auto *tex = dynamic_cast<const nodes::TextureCoordinate4D *>(&node))
    indexedFaceAttributeValues("texCoord", tex->getPoint().size(), required, out);
}

void indexedFaceAttributes(const nodes::IndexedFaceSet &mesh, std::span<const int> indices,
                           std::size_t faces, Diagnostics &out) {
  if (const auto &color = mesh.getColor()) {
    const auto required = indexedFaceAttribute("colorIndex", mesh.getColorIndex(), indices,
                                               faces, mesh.getColorPerVertex(), out);
    if (const auto *rgb = dynamic_cast<const nodes::Color *>(color.get()))
      indexedFaceAttributeValues("color", rgb->getColor().size(), required, out);
    else if (const auto *rgba = dynamic_cast<const nodes::ColorRGBA *>(color.get()))
      indexedFaceAttributeValues("color", rgba->getColor().size(), required, out);
  }
  if (const auto &normal = mesh.getNormal()) {
    const auto required = indexedFaceAttribute("normalIndex", mesh.getNormalIndex(), indices,
                                               faces, mesh.getNormalPerVertex(), out);
    if (const auto *values = dynamic_cast<const nodes::Normal *>(normal.get()))
      indexedFaceAttributeValues("normal", values->getVector().size(), required, out);
  }
  if (const auto &texture = mesh.getTexCoord()) {
    const auto required = indexedFaceAttribute("texCoordIndex", mesh.getTexCoordIndex(), indices,
                                               faces, true, out);
    if (const auto *multi = dynamic_cast<const nodes::MultiTextureCoordinate *>(texture.get())) {
      for (const auto &child : multi->getTexCoord())
        if (child) indexedFaceTextureValues(*child, required, out);
    } else {
      indexedFaceTextureValues(*texture, required, out);
    }
  }
}

void indexedFaceSetValues(const nodes::IndexedFaceSet &mesh, Diagnostics &out) {
  const auto indices = std::span<const int>(mesh.getCoordIndex());
  if (indices.empty()) return;
  const auto coordinates = indexedFacePoints(mesh);
  bool coincident = false;
  const bool outOfBounds = indexedAttributeCount(indices) > coordinates.size() ||
      std::ranges::any_of(indices, [](int index) { return index < -1; });
  bool nonPlanar = false;
  bool crossed = false;
  const auto inspect = [&](std::span<const int> face) {
    if (face.size() < 3) {
      coincident = true;
      return;
    }
    std::vector<FacePoint> points;
    points.reserve(face.size());
    for (int index : face) {
      if (index < 0 || static_cast<std::size_t>(index) >= coordinates.size()) return;
      const auto &p = coordinates[index];
      if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
        nonPlanar = true;
        return;
      }
      points.push_back({p.x, p.y, p.z});
    }
    const auto second = std::ranges::find_if(points, [&](const auto &p) {
      return p != points.front();
    });
    if (second == points.end() ||
        std::none_of(std::next(second), points.end(), [&](const auto &p) {
          return p != points.front() && p != *second;
        })) {
      coincident = true;
      return;
    }

    // Work in units of the face extent, so the planarity tolerance does not
    // depend on world translation, model size or the chosen UNIT.
    const auto origin = points.front();
    long double extent = 0;
    for (auto &p : points)
      for (std::size_t i = 0; i < p.size(); ++i) {
        p[i] -= origin[i];
        extent = std::max(extent, std::abs(p[i]));
      }
    for (auto &p : points)
      for (auto &component : p) component /= extent;

    const auto axis = *std::ranges::max_element(points, {}, [](const auto &p) { return faceDot(p, p); });
    FacePoint normal{};
    for (const auto &p : points) {
      const auto candidate = faceCross(axis, p);
      if (faceDot(candidate, candidate) > faceDot(normal, normal)) normal = candidate;
    }
    const auto length = std::sqrt(faceDot(normal, normal));
    if (length == 0 || std::ranges::any_of(points, [&](const auto &p) {
          return std::abs(faceDot(normal, p)) > 1.0e-6L * length;
        })) {
      nonPlanar = true;
      return;
    }
    if (!crossed) crossed = faceEdgesCross(points, normal);
  };
  std::size_t first = 0;
  for (std::size_t i = 0; i < indices.size(); ++i) {
    if (indices[i] != -1) continue;
    inspect(indices.subspan(first, i - first));
    first = i + 1;
  }
  if (first < indices.size()) inspect(indices.subspan(first));
  if (outOfBounds)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet coordIndex refers to a missing coordinate");
  if (coincident)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet face requires three non-coincident vertices");
  if (nonPlanar)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet face must define a planar polygon");
  if (crossed)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet face must be non-self-intersecting");
  indexedFaceAttributes(mesh, indices,
      static_cast<std::size_t>(std::ranges::count(indices, -1)) + (indices.back() != -1), out);
}

// Table 13.2 adds two file restrictions to the general face definition.
void restrictedIndexedFaces(const nodes::IndexedFaceSet &mesh, Diagnostics &out) {
  const auto &indices = mesh.getCoordIndex();
  if (indices.empty()) return;
  if (indices.back() != -1)
    add(out, Category::Value, Severity::Error,
        "IndexedFaceSet profile requires the last face to end with -1");
  std::unordered_set<int> face;
  for (const int index : indices) {
    if (index == -1) {
      face.clear();
    } else if (!face.insert(index).second) {
      add(out, Category::Value, Severity::Error,
          "IndexedFaceSet profile face permits no repeated coordIndex");
      break;
    }
  }
}

// Tables B.3, C.3, D.3, E.3, F.3 and M.3 specify profile-specific file limits.
void profileFaceLimits(const nodes::IndexedFaceSet &mesh, bool interchange, Diagnostics &out) {
  const auto &indices = mesh.getCoordIndex();
  for (const auto &[field, count] : {
           std::pair{"coordIndex", indices.size()},
           std::pair{"colorIndex", mesh.getColorIndex().size()},
           std::pair{"normalIndex", mesh.getNormalIndex().size()},
           std::pair{"texCoordIndex", mesh.getTexCoordIndex().size()}}) {
    if (count >= (interchange ? 65535u : 15000u))
      add(out, Category::Range, Severity::Error,
          std::string("IndexedFaceSet profile limit requires fewer than ") +
          (interchange ? "65,535 " : "15,000 ") + field + " entries");
  }
  constexpr std::size_t maxVertices = 10;
  std::size_t size = 0;
  std::size_t faces = 0;
  bool tooManyVertices = false;
  for (const int index : indices) {
    if (index == -1) {
      ++faces;
      size = 0;
    } else {
      tooManyVertices |= ++size > maxVertices;
    }
  }
  if (faces + (size != 0) > 5000)
    add(out, Category::Range, Severity::Error,
        "IndexedFaceSet profile limit allows at most 5,000 faces");
  if (tooManyVertices)
    add(out, Category::Range, Severity::Error,
        "IndexedFaceSet profile limit allows at most 10 vertices per face");
}

void restrictedFaceListLimits(const Scene &scene, Profile profile,
                              std::span<const Component> declared, Diagnostics &out) {
  if (scene.sourceVersion != core::X3DVersion{4, 0}) return;
  int geometryLevel = 0;
  for (const auto &component : profileComponents(profile, scene.sourceVersion))
    if (component.name == "Geometry3D") geometryLevel = component.level;
  for (const auto &component : declared)
    if (component.name == "Geometry3D") geometryLevel = std::max(geometryLevel, component.level);

  // Level 3 inherits Level 2's restricted support. Retain the separate
  // Interchange-family face-list rules even with an added component level.
  if (!interchangeIndexLimits(profile) && geometryLevel != 2 && geometryLevel != 3) return;
  std::vector<X3DNode *> pending;
  for (const auto &root : scene.rootNodes)
    if (root) pending.push_back(root.get());
  for (const auto &peer : scene.protoPeerNodes)
    if (peer) pending.push_back(peer.get());
  std::unordered_set<const X3DNode *> seen;
  while (!pending.empty()) {
    X3DNode *node = pending.back();
    pending.pop_back();
    // An Inline's contents belong to its own document and profile.
    if (!seen.insert(node).second || scene.expandedInlines.contains(node)) continue;
    if (const auto *mesh = dynamic_cast<const nodes::IndexedFaceSet *>(node))
      restrictedIndexedFaces(*mesh, out);
    forEachChild(*node, [&](const auto &child) { pending.push_back(child.get()); });
  }
}

// Inspect authored values before PROTO expansion duplicates them or moves
// them into a different profile. Inline documents are checked separately.
void profileAuthoredLimits(const Scene &scene, const extract::ResourceResolver &resolver,
                           Diagnostics &out, std::optional<Profile> apiProfile = {}) {
  const auto profileOf = [](const auto &source) -> std::optional<Profile> {
    if (source.sourceVersion == core::X3DVersion{4, 0}) return source.sourceProfile;
    return std::nullopt;
  };
  std::set<std::tuple<Profile, std::string_view, std::string>> oversized;
  // ROUTE aliases (set_ and _changed) derive from the declared field name.
  const auto check = [&](Profile profile, std::string_view kind, const std::string &name) {
    if (name.size() > 50) oversized.emplace(profile, kind, name);
  };
  // Expanded instances can expose a second copy of a fieldValue already
  // present in their authored placement. Emit each diagnostic once per scene.
  std::set<std::string> oversizedValues = scene.externalProtoDefinitionDepthIssues;
  const auto checkInterfaceCapacity = [&](Profile profile, std::string_view nodeType,
                                          const auto &fields, std::size_t limit) {
    if (profile != Profile::Full && profile != Profile::Immersive) return;
    for (const auto mode : {core::AccessType::InitializeOnly, core::AccessType::InputOnly,
                            core::AccessType::OutputOnly, core::AccessType::InputOutput}) {
      const auto count = std::ranges::count(fields, mode, [](const auto &field) { return field.access; });
      if (static_cast<std::size_t>(count) > limit)
        oversizedValues.insert(std::string(nodeType) + " allows at most " + std::to_string(limit) +
                               " " + codec::accessTypeName(mode) + " fields in " + toString(profile));
    }
  };
  const auto checkImageValue = [&](Profile profile, const std::string &field, const std::any &value) {
    if (const auto *image = std::any_cast<core::SFImage>(&value))
      if (auto issue = sfImageProfileIssue(profile, field, *image); !issue.empty())
        oversizedValues.insert(std::move(issue));
  };
  const auto checkInterface = [&](Profile profile, const auto &declaration) {
    constexpr bool external = requires { declaration.url; };
    checkInterfaceCapacity(profile, external ? "ExternProtoDeclare" : "ProtoDeclare",
                           declaration.interface, 30);
    if (profile == Profile::Full || profile == Profile::Immersive)
      check(profile, "PROTO", declaration.name);
    if constexpr (external)
      if (auto issue = urlListProfileIssue(profile, "ExternProtoDeclare.url", declaration.url);
          !issue.empty())
        oversizedValues.insert(std::move(issue));
    for (const auto &field : declaration.interface) {
      check(profile, "field", field.name);
      checkImageValue(profile, field.name, field.value);
    }
  };

  std::vector<std::pair<const ProtoDeclaration *, Profile>> declarations;
  const auto enqueue = [&](const std::shared_ptr<ProtoDeclaration> &decl, Profile profile) {
    if (decl) declarations.emplace_back(decl.get(), profile);
  };
  const auto appendInstanceValues = [&](const ProtoInstance &instance, Profile profile,
                                        std::vector<core::SFNode> &nodes) {
    check(profile, "DEF", instance.DEF);
    if (!instance.externDeclaration) enqueue(instance.declaration, profile);
    for (const auto &value : instance.fieldValues) {
      checkImageValue(profile, value.name, value.value);
      nodes.insert(nodes.end(), value.nodeValue.begin(), value.nodeValue.end());
    }
  };
  std::unordered_set<const X3DNode *> visitedNodes;
  const auto visitNodes = [&](std::vector<core::SFNode> nodes, const DynamicFieldStore &fields,
                              Profile profile, bool expandedScene, const std::string &base = {}) {
    const auto child = [&](const auto &value) { nodes.push_back(value); };
    while (!nodes.empty()) {
      const auto node = std::move(nodes.back());
      nodes.pop_back();
      if (!node || !visitedNodes.insert(node.get()).second) continue;
      if (expandedScene) {
        if (auto expanded = scene.expandedSources.find(node.get());
            expanded != scene.expandedSources.end()) {
          appendInstanceValues(expanded->second, profile, nodes);
          continue;
        }
        if (auto inlined = scene.expandedInlines.find(node.get());
            inlined != scene.expandedInlines.end()) {
          child(inlined->second);
          continue;
        }
      }
      if (const auto *clip = dynamic_cast<const nodes::AudioClip *>(node.get()); clip && resolver)
        audioClipFileLimits(resolver, profile, *clip, clip->getUrl(), assetBase(scene, node, base), out);
      check(profile, "DEF", node->getDEF());
      if (const auto *wrapper = dynamic_cast<const ProtoInstanceTemplate *>(node.get()))
        appendInstanceValues(wrapper->instance, profile, nodes);
      if (auto issue = textureImageProfileIssue(profile, *node); !issue.empty())
        oversizedValues.insert(std::move(issue));
      visitProfileUrlLists(profile, *node, [&](std::string issue) {
        oversizedValues.insert(std::move(issue));
      });
      visitAnnexAuthoredFieldLimits(profile, *node, fields, [&](std::string issue) {
        oversizedValues.insert(std::move(issue));
      });
      forEachChild(*node, child);
      const auto interface = fields.authorFields(*node);
      if (dynamic_cast<const nodes::Script *>(node.get()))
        checkInterfaceCapacity(profile, "Script", interface, 25);
      for (const auto &field : interface) {
        check(profile, "field", field.x3dName);
        if (field.type == core::X3DFieldType::SFImage && field.isReadable() && field.get)
          checkImageValue(profile, field.x3dName, field.get(*node));
        visitNodeField(*node, field, child);
      }
    }
  };

  if (const auto profile = scene.sourceVersion ? profileOf(scene) : apiProfile) {
    auto nodes = scene.rootNodes;
    for (const auto &[name, node] : scene.defs)
      if (node && name == node->getDEF()) check(*profile, "DEF", name);
    for (const auto &decl : scene.protoDeclarations) {
      if (decl) proto_detail::collectDefinitionDepthIssues(*decl, *profile, oversizedValues);
      enqueue(decl, *profile);
    }
    for (const auto &external : scene.externProtoDeclarations)
      if (external) checkInterface(*profile, *external);
    for (const auto &instance : scene.protoInstances) appendInstanceValues(instance, *profile, nodes);
    visitNodes(std::move(nodes), *scene.authorFields, *profile, true);
  }
  // Expanded external implementations can have a different edition or profile.
  for (const auto &[_, instance] : scene.expandedSources)
    if (instance.externDeclaration && instance.declaration)
      if (const auto profile = profileOf(*instance.declaration)) enqueue(instance.declaration, *profile);

  std::unordered_set<const ProtoDeclaration *> visitedDeclarations;
  while (!declarations.empty()) {
    const auto [decl, profile] = declarations.back();
    declarations.pop_back();
    if (!visitedDeclarations.insert(decl).second) continue;
    checkInterface(profile, *decl);
    for (const auto &connection : decl->body.isConnections) {
      if (!connection.node) continue;
      const auto field = std::ranges::find(decl->interface, connection.protoField, &ProtoField::name);
      if (field == decl->interface.end()) continue;
      if (listedAnnexNode(profile, connection.node->nodeTypeName())) {
        if (field->type == core::X3DFieldType::SFString || field->type == core::X3DFieldType::MFString)
          visitAnnexStringLimits(profile, *connection.node, connection.nodeField, field->value, false,
                                [&](std::string issue) { oversizedValues.insert(std::move(issue)); });
        const auto limit = annexArrayLimit(profile, *connection.node, connection.nodeField,
                                           field->type, false);
        if (limit.count) {
          const auto count = field->type == core::X3DFieldType::MFNode
              ? field->nodeDefault.size() : annexArraySize(field->type, field->value);
          if (count > limit.count)
            oversizedValues.insert(profileArrayLimitMessage(
                *connection.node, profile, connection.nodeField, limit.count, limit.unit));
        }
      }
      if (connection.nodeField != "image" && !isUrlListField(connection.nodeField)) continue;
      std::string issue;
      if (isUrlListField(connection.nodeField)) {
        const auto *target = findField(*connection.node, connection.nodeField);
        if (target && target->type == core::X3DFieldType::MFString) {
          if (const auto *urls = std::any_cast<core::MFString>(&field->value)) {
            issue = urlListProfileIssue(profile, connection.node->nodeTypeName() + "." +
                connection.nodeField, *urls);
            if (connection.nodeField == "url" && dynamic_cast<const nodes::AudioClip *>(connection.node.get()))
              audioClipFileLimits(resolver, profile, *connection.node, *urls,
                                  decl->sourceBaseUrl.value_or(""), out);
          }
        }
      } else if (dynamic_cast<const nodes::PixelTexture3D *>(connection.node.get())) {
        if (const auto *image = std::any_cast<core::MFInt32>(&field->value))
          issue = pixelTexture3DProfileIssue(profile, *image);
      } else if (dynamic_cast<const nodes::PixelTexture *>(connection.node.get())) {
        if (const auto *image = std::any_cast<core::SFImage>(&field->value))
          issue = sfImageProfileIssue(profile, "PixelTexture.image", *image, true);
      }
      if (!issue.empty()) oversizedValues.insert(std::move(issue));
    }
    auto nodes = decl->body.nodes;
    for (const auto &field : decl->interface)
      nodes.insert(nodes.end(), field.nodeDefault.begin(), field.nodeDefault.end());
    for (const auto &instance : decl->body.nestedInstances) appendInstanceValues(instance, profile, nodes);
    proto_detail::forEachAuthoredStatement(decl->body, [&](const ProtoBodyStatement &statement) {
      if (statement.proto) enqueue(statement.proto, profile);
      if (statement.externProto) checkInterface(profile, *statement.externProto);
    });
    visitNodes(std::move(nodes), *decl->authorFields, profile, false, decl->sourceBaseUrl.value_or(""));
  }
  for (const auto &message : oversizedValues)
    addProfileValueIssue(out, message);
  for (const auto &[profile, kind, name] : oversized)
    add(out, Category::Range, Severity::Error,
        toString(profile) + " " + std::string(kind) + " '" + name + "' exceeds 50 UTF-8 octets");
}

void profileExceedances(const X3DDocument &doc, const extract::ResourceResolver &resolver,
                        std::optional<Profile> apiProfile, Diagnostics &out) {
  const std::string declared = toString(doc.profile);
  for (const auto &s : profileShortfalls(doc.scene, doc.profile, doc.head.components,
                                         parseX3DVersion(doc.version))) {
    std::string message = "component " + s.component + ":" + std::to_string(s.level) +
                          " exceeds declared profile " + declared;
    if (!s.nodeTypes.empty()) {
      message += " (nodes: ";
      for (size_t i = 0; i < s.nodeTypes.size(); ++i) message += (i ? ", " : "") + s.nodeTypes[i];
      message += ")";
    }
    add(out, Category::ProfileExceeded, Severity::Error, std::move(message));
  }
  for (const auto &warning : doc.inlineWarnings) {
    if (warning.resource.reason == extract::ResourceDiagnostic::Reason::CapabilityMismatch)
      add(out, Category::ProfileExceeded, Severity::Error, warning.detail, &warning.resource);
  }
  for (const auto &warning : doc.protoWarnings)
    if (warning.resource.reason == extract::ResourceDiagnostic::Reason::CapabilityMismatch)
      add(out, Category::ProfileExceeded, Severity::Error, warning.detail, &warning.resource);
  restrictedFaceListLimits(doc.scene, doc.profile, doc.head.components, out);
  profileAuthoredLimits(doc.scene, resolver, out, apiProfile);
  // Each loaded document has its own profile. Accumulate Inline diagnostics
  // in message order because the source scene index is unordered.
  std::vector<const Scene *> inlineScopes;
  for (const auto &[_, child] : doc.scene.expandedInlineScenes)
    if (child) inlineScopes.push_back(child.get());
  std::unordered_set<const Scene *> checked{&doc.scene};
  const auto firstInlineIssue = out.size();
  while (!inlineScopes.empty()) {
    const Scene *scene = inlineScopes.back();
    inlineScopes.pop_back();
    if (!checked.insert(scene).second) continue;
    if (scene->sourceProfile)
      restrictedFaceListLimits(*scene, *scene->sourceProfile, scene->sourceComponents, out);
    profileAuthoredLimits(*scene, resolver, out);
    for (const auto &[_, child] : scene->expandedInlineScenes)
      if (child) inlineScopes.push_back(child.get());
  }
  std::sort(out.begin() + static_cast<std::ptrdiff_t>(firstInlineIssue), out.end(),
            [](const auto &a, const auto &b) { return a.message < b.message; });
}

// --- DEF names ------------------------------------------------------------------

void defNames(const X3DDocument &doc, Diagnostics &out) {
  std::vector<std::string> bad;
  for (const auto &[name, node] : doc.scene.defs)
    if (!isValidDefName(name)) bad.push_back(name);
  std::sort(bad.begin(), bad.end());
  for (const auto &name : bad)
    add(out, Category::DefName, Severity::Warning,
        "DEF '" + name + "' is not an XML Name (start with a letter or '_'; then letters, "
        "digits, '_', '.', '-')");
}

} // namespace

ValidationReport validate(const X3DDocument &doc, const ValidateOptions &options) {
  ValidationReport report;
  auto &out = report.diagnostics;
  readerDiagnostics(doc, out);
  if (options.fileHeader) fileHeaderDeclaration(doc, out);
  profileDeclaration(doc, options.fileHeader, out);
  componentDeclarations(doc, out);
  duplicateMeta(doc, out);
  indexedGeometry(doc, out);
  const auto apiProfile = parseX3DVersion(doc.version) == core::X3DVersion{4, 0}
      ? std::optional{doc.profile} : std::nullopt;
  sceneStructure(doc.scene, options, apiProfile, out);
  if (options.routes) routes(doc, out);
  if (options.hanim) humanoids(doc, out);
  if (options.profile) profileExceedances(doc, options.resourceResolver, apiProfile, out);
  if (options.defNames) defNames(doc, out);
  report.profileFit = fittingProfile(doc.scene);
  report.versionFit = requiredVersion(doc.scene);
  return report;
}

std::vector<Diagnostic> validateActiveLighting(const RuntimeSession &session) {
  const auto &doc = session.document();
  const auto applicableProfile = [](std::optional<core::X3DVersion> version,
                                    std::optional<Profile> profile) -> std::optional<Profile> {
    if (version == core::X3DVersion{4, 0} && profile != Profile::Core) return profile;
    return std::nullopt;
  };
  const auto rootProfile = applicableProfile(parseX3DVersion(doc.version), doc.profile);
  std::unordered_map<const X3DNode *, std::optional<Profile>> sources;
  const auto addInlines = [&](const Scene &scene) {
    for (const auto &[group, original] : scene.expandedInlines) {
      const auto child = scene.expandedInlineScenes.find(original.get());
      if (child != scene.expandedInlineScenes.end() && child->second)
        sources.emplace(group, applicableProfile(child->second->sourceVersion, child->second->sourceProfile));
    }
  };
  addInlines(doc.scene);
  if (const auto *inlines = session.context().findSystem<InlineRuntimeSystem>())
    inlines->visitActiveGeoLodTiles([&](const auto *group, const Scene &tile) {
      sources.emplace(group, applicableProfile(tile.sourceVersion, tile.sourceProfile));
      addInlines(tile);
    });
  if (!rootProfile && std::ranges::none_of(sources, [](const auto &source) { return source.second.has_value(); }))
    return {};

  struct Count {
    Profile profile;
    std::size_t enabled = 0;
  };
  std::vector<Count> counts;
  std::unordered_map<extract::PathKey, std::size_t, extract::PathKeyHash> bySourcePlacement;
  const bool complete = session.extractor().visitVisiblePlacements(
      [&](const extract::PathKey &path, const auto &, const X3DNode *layer, bool) {
        const auto *light = dynamic_cast<const nodes::X3DLightNode *>(path.back());
        if (!light) return true;
        if (!light->getOn()) return false;
        auto profile = rootProfile;
        auto scopeEnd = path.begin();
        for (auto node = path.rbegin(); node != path.rend(); ++node)
          if (const auto source = sources.find(*node); source != sources.end()) {
            profile = source->second;
            scopeEnd = node.base();
            break;
          }
        if (!profile || !listedAnnexNode(*profile, light->nodeTypeName())) return false;
        extract::PathKey scope{layer};
        // A USE of a loaded Inline under another parent presents an independent
        // placement of that source in the same layer.
        scope.insert(scope.end(), path.begin(), scopeEnd);
        const auto [entry, inserted] = bySourcePlacement.try_emplace(std::move(scope), counts.size());
        if (inserted) counts.push_back({*profile});
        ++counts[entry->second].enabled;
        return false;
      });

  std::vector<Diagnostic> issues;
  for (const auto &count : counts)
    if (count.enabled > 8)
      add(issues, Category::Range, Severity::Error, toString(count.profile) +
          " allows eight simultaneous lights per presentation layer, found " + std::to_string(count.enabled));
  if (!complete)
    add(issues, Category::Range, Severity::Warning,
        "Active lighting validation was incomplete because the placement traversal budget was exhausted");
  return issues;
}

} // namespace x3d::runtime
