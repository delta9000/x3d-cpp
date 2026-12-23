#include "ValidateInternal.hpp"
#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "NodeBuilder.hpp"
#include "ProtoNameMaps.hpp"
#include "SceneNames.hpp"
#include "UnitConversion.hpp"
#include "Utf8.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DVersionFit.hpp"
#include "io/wav/WavDecoder.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/Color.hpp"
#include "x3d/nodes/ColorInterpolator.hpp"
#include "x3d/nodes/ColorRGBA.hpp"
#include "x3d/nodes/ComposedTexture3D.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/CoordinateDouble.hpp"
#include "x3d/nodes/CoordinateInterpolator.hpp"
#include "x3d/nodes/CoordinateInterpolator2D.hpp"
#include "x3d/nodes/ElevationGrid.hpp"
#include "x3d/nodes/Extrusion.hpp"
#include "x3d/nodes/FogCoordinate.hpp"
#include "x3d/nodes/GeoCoordinate.hpp"
#include "x3d/nodes/GeoElevationGrid.hpp"
#include "x3d/nodes/GeoPositionInterpolator.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/IndexedLineSet.hpp"
#include "x3d/nodes/IndexedQuadSet.hpp"
#include "x3d/nodes/IndexedTriangleFanSet.hpp"
#include "x3d/nodes/IndexedTriangleSet.hpp"
#include "x3d/nodes/IndexedTriangleStripSet.hpp"
#include "x3d/nodes/LineSet.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/nodes/MetadataString.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/NormalInterpolator.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/PixelTexture.hpp"
#include "x3d/nodes/PixelTexture3D.hpp"
#include "x3d/nodes/PointSet.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator2D.hpp"
#include "x3d/nodes/QuadSet.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/SplinePositionInterpolator.hpp"
#include "x3d/nodes/SplinePositionInterpolator2D.hpp"
#include "x3d/nodes/SplineScalarInterpolator.hpp"
#include "x3d/nodes/SquadOrientationInterpolator.hpp"
#include "x3d/nodes/TextureCoordinate.hpp"
#include "x3d/nodes/TextureCoordinate3D.hpp"
#include "x3d/nodes/TextureCoordinate4D.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/TriangleFanSet.hpp"
#include "x3d/nodes/TriangleSet.hpp"
#include "x3d/nodes/TriangleSet2D.hpp"
#include "x3d/nodes/TriangleStripSet.hpp"
#include "x3d/nodes/X3DComposedGeometryNode.hpp"
#include "x3d/nodes/X3DGeometricPropertyNode.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include "x3d/nodes/X3DMetadataObject.hpp"

#include <algorithm>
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
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime::validation_detail {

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
  // Tables E.3 and F.3: (# crossSection points) x (# spine points) <= 2,500.
  if (const auto *extrusion = dynamic_cast<const nodes::Extrusion *>(&node)) {
    if (coordinateLimits)
      check("crossSection", std::uint64_t{extrusion->getCrossSection().size()} * extrusion->getSpine().size(),
            2'500, "crossSection points times spine points");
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

void profileFieldLimits(ProfileFieldChecks::Match match, Profile profile, Diagnostics &out) {
  const auto &node = match.node;
  if (match.is<nodes::X3DMetadataObject>()) profileMetadataLimits(node, profile, out);
  if (profile == Profile::Core) return;
  if (const auto *geometry = match.as<nodes::X3DGeometryNode>()) {
    profilePrimitiveLimits(*geometry, profile, out);
    return;
  }
  if (!match.is<nodes::X3DGeometricPropertyNode>()) {
    if (match.is<nodes::X3DInterpolatorNode>() && hasInterpolatorProfileLimits(profile))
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
          return d.message.starts_with(message) && d.resource && d.resource->sourceUrl == base &&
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

// DEF/USE and the representation of an inline Script have their own rules.
// Exclude these before reading (and boxing) the string on every node.
bool hasAnnexStringLimit(core::X3DFieldType type, std::string_view field, bool authorField) {
  if (type == core::X3DFieldType::MFString) return true;
  if (type != core::X3DFieldType::SFString) return false;
  return authorField || (field != "DEF" && field != "USE" && field != "class" &&
                         field != "id" && field != "style" && field != "sourceCode");
}

template <class Report>
void visitAnnexStringLimits(Profile profile, const X3DNode &node, std::string_view field,
                           const std::any &value, bool authorField, Report &&report) {
  const auto check = [&](std::size_t actual, std::size_t limit, std::string_view item) {
    if (actual > limit) report(profileArrayLimitMessage(node, profile, field, limit, item));
  };
  if (const auto *string = std::any_cast<core::SFString>(&value)) {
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
    const std::string_view name = field.x3dName;
    const auto checkSize = [&](std::size_t actual, AnnexArrayLimit limit) {
      if (limit.count && actual > limit.count)
        report(profileArrayLimitMessage(node, profile, name, limit.count, limit.unit));
    };
    using enum core::X3DFieldType;
    if (hasAnnexStringLimit(field.type, name, authorField)) {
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
    // The value codec excludes node fields, which also have array limits.
    if (field.type != MFNode && !codec::isMF(field.type)) return;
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
    if (limit.count && field.type == MFNode) {
      const FieldRef<core::MFNode> children(node, field);
      if (children) checkSize(children->size(), limit);
    } else if (limit.count) {
      checkSize(annexArraySize(field.type, field.get(node)), limit);
    }
  };
  for (const auto &field : node.fields()) check(field, false);
  for (const auto &field : fields.authorFields(node)) check(field, true);
}

void addProfileValueIssue(Diagnostics &out, std::string issue) {
  if (!issue.empty() && std::ranges::none_of(out, [&](const auto &diagnostic) {
        return diagnostic.category == Category::Range && diagnostic.message.starts_with(issue);
      }))
    add(out, Category::Range, Severity::Error, std::move(issue));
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
  NodeTypeChecks<nodes::AudioClip, ProtoInstanceTemplate, nodes::PixelTexture,
                 nodes::PixelTexture3D, nodes::Script> checks;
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
      const auto match = checks(*node);
      if (const auto *clip = match.as<nodes::AudioClip>(); clip && resolver)
        audioClipFileLimits(resolver, profile, *clip, clip->getUrl(), assetBase(scene, node, base), out);
      check(profile, "DEF", node->getDEF());
      if (const auto *wrapper = match.as<ProtoInstanceTemplate>())
        appendInstanceValues(wrapper->instance, profile, nodes);
      if (match.is<nodes::PixelTexture>() || match.is<nodes::PixelTexture3D>())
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
      if (match.is<nodes::Script>())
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
    // Not a structured binding: lambdas below capture both (clang 14).
    const auto decl = declarations.back().first;
    const auto profile = declarations.back().second;
    declarations.pop_back();
    if (!visitedDeclarations.insert(decl).second) continue;
    checkInterface(profile, *decl);
    for (const auto &connection : decl->body.isConnections) {
      if (!connection.node) continue;
      const auto field = std::ranges::find(decl->interface, connection.protoField, &ProtoField::name);
      if (field == decl->interface.end()) continue;
      if (listedAnnexNode(profile, connection.node->nodeTypeName())) {
        if (hasAnnexStringLimit(field->type, connection.nodeField, false))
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

void checkProfileInitialValues(const Scene &scene, const core::SFNode &node, Profile profile,
                               const extract::ResourceResolver &resolver, Diagnostics &out) {
  if (const auto *clip = dynamic_cast<const nodes::AudioClip *>(node.get());
      clip && resolver && scene.authoredScalarFields.contains(node, "url"))
    audioClipFileLimits(resolver, profile, *clip, clip->getUrl(), assetBase(scene, node), out);
  addProfileValueIssue(out, textureImageProfileIssue(profile, *node));
  const auto report = [&](std::string issue) { addProfileValueIssue(out, std::move(issue)); };
  visitProfileUrlLists(profile, *node, report);
  visitAnnexAuthoredFieldLimits(profile, *node, *scene.authorFields, report);
}

} // namespace x3d::runtime::validation_detail
