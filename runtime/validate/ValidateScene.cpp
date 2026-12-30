#include "ValidateInternal.hpp"
#include "AppearanceFieldTypes.hpp"
#include "FieldRead.hpp"
#include "FieldTypeMatch.hpp"
#include "FieldValueIO.hpp"
#include "FromChars.hpp"
#include "GeoMetadataSummary.hpp"
#include "HAnimFieldConstraints.hpp"
#include "HAnimJointPlacement.hpp"
#include "HAnimNames.hpp"
#include "InlineRuntimeSystem.hpp"
#include "Layering.hpp"
#include "MaterialSystem.hpp"
#include "MeshBuilder.hpp"
#include "NodeBuilder.hpp"
#include "NodeTypeChecks.hpp"
#include "PeriodicWaveCoefficients.hpp"
#include "ProtoNameMaps.hpp"
#include "RuntimeSession.hpp"
#include "SceneNames.hpp"
#include "SoundFieldConstraints.hpp"
#include "TransformSensorTarget.hpp"
#include "UnitConversion.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DRangeValidate.hpp"
#include "X3DVersionFit.hpp"
#include "x3d/nodes/X3DTexture2DNode.hpp"
#include "x3d/nodes/X3DTextureProjectorNode.hpp"
#include "x3d/nodes/Anchor.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/PeriodicWave.hpp"
#include "x3d/nodes/CADFace.hpp"
#include "x3d/nodes/ConeEmitter.hpp"
#include "x3d/nodes/Contour2D.hpp"
#include "x3d/nodes/ColorInterpolator.hpp"
#include "x3d/nodes/ComposedCubeMapTexture.hpp"
#include "x3d/nodes/ComposedTexture3D.hpp"
#include "x3d/nodes/CoordinateDamper.hpp"
#include "x3d/nodes/CoordinateInterpolator.hpp"
#include "x3d/nodes/CoordinateInterpolator2D.hpp"
#include "x3d/nodes/Disk2D.hpp"
#include "x3d/nodes/ElevationGrid.hpp"
#include "x3d/nodes/FloatVertexAttribute.hpp"
#include "x3d/nodes/FontStyle.hpp"
#include "x3d/nodes/GeoElevationGrid.hpp"
#include "x3d/nodes/GeoMetadata.hpp"
#include "x3d/nodes/GeoPositionInterpolator.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/Layout.hpp"
#include "x3d/nodes/LineSet.hpp"
#include "x3d/nodes/LoadSensor.hpp"
#include "x3d/nodes/LOD.hpp"
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/nodes/MultiTextureCoordinate.hpp"
#include "x3d/nodes/NavigationInfo.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/NormalInterpolator.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/PixelTexture.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/PixelTexture3D.hpp"
#include "x3d/nodes/PointProperties.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator2D.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"
#include "x3d/nodes/ScreenFontStyle.hpp"
#include "x3d/nodes/SliderJoint.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/SpotLight.hpp"
#include "x3d/nodes/SplinePositionInterpolator.hpp"
#include "x3d/nodes/SplinePositionInterpolator2D.hpp"
#include "x3d/nodes/SplineScalarInterpolator.hpp"
#include "x3d/nodes/SquadOrientationInterpolator.hpp"
#include "x3d/nodes/StaticGroup.hpp"
#include "x3d/nodes/TexCoordDamper2D.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/TransformSensor.hpp"
#include "x3d/nodes/TriangleFanSet.hpp"
#include "x3d/nodes/TriangleStripSet.hpp"
#include "x3d/nodes/WindPhysicsModel.hpp"
#include "x3d/nodes/X3DBackgroundNode.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include "x3d/nodes/X3DFontStyleNode.hpp"
#include "x3d/nodes/X3DGeometricPropertyNode.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include "x3d/nodes/X3DInterpolatorNode.hpp"
#include "x3d/nodes/X3DLayoutNode.hpp"
#include "x3d/nodes/X3DLightNode.hpp"
#include "x3d/nodes/X3DMetadataObject.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"
#include "x3d/nodes/X3DViewportNode.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {
namespace validation_detail {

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
                : ".keyValue requires exactly one value per key") +
          ", got " + std::to_string(keys) + (keys == 1 ? " key and " : " keys and ") +
          std::to_string(values) + (values == 1 ? " value" : " values"));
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
        const auto [end, error] = codec::fromChars(part.data(), part.data() + part.size(), coordinate);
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

bool declaresX3D4(const Scene &scene) {
  return scene.sourceVersion && *scene.sourceVersion >= core::X3DVersion{4, 0};
}

struct ProtoUse {
  std::unordered_set<const ProtoDeclaration *> local;
  std::unordered_set<const ExternProtoDeclaration *> external;
};

void prototypeInterfaceNames(std::span<const ProtoField> fields, const std::string &name,
                             const char *nodeType, const std::string &sourceBase,
                             const std::string &sourceDocument, std::uint32_t line,
                             Diagnostics &out) {
  std::unordered_set<std::string> names{"metadata", "set_metadata", "metadata_changed"};
  for (const auto &field : fields) {
    if (codec::build::claimInterfaceFieldName(names, field.name, field.access)) continue;
    const std::string problem = field.name == "metadata" ? " may not redeclare inherited metadata"
        : " repeats interface field '" + field.name + "'";
    const extract::ResourceDiagnostic resource{extract::ResourceDiagnostic::Reason::Malformed,
        sourceBase, sourceDocument, nodeType, name, "field"};
    addAt(out, line, Category::Proto, Severity::Error, std::string(nodeType) + " '" + name + "'" + problem,
          &resource);
  }
}

// IS names belong to the owning declaration, even if no caller instantiates
// it. The descriptor lookups match expansion's handling of event aliases.
template <class BodyType>
void prototypeIsReference(const ProtoDeclaration &declaration, const std::string &nodeField,
                          const std::string &protoField, const std::string &sourceDocument,
                          std::uint32_t line, Diagnostics &out, BodyType bodyType) {
  const auto report = [&](std::string issue) {
    const extract::ResourceDiagnostic resource{extract::ResourceDiagnostic::Reason::InterfaceMismatch,
        declaration.sourceBaseUrl.value_or(""), sourceDocument, "IS", declaration.name, protoField};
    addAt(out, line, Category::Proto, Severity::Error, "ProtoDeclare '" + declaration.name + "': " +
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
    prototypeIsReference(declaration, connection.nodeField, connection.protoField, sourceDocument,
        nested.sourceLine, out,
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
  const bool x3d4 = declaresX3D4(scene);
  struct Pending {
    const ProtoDeclaration *declaration;
    const ProtoDeclaration *externalRoot = nullptr;
  };
  std::vector<Pending> pending;
  std::unordered_set<const ExternProtoDeclaration *> inspectedExterns;
  const auto inspectExtern = [&](const std::shared_ptr<ExternProtoDeclaration> &external) {
    if (external && inspectedExterns.insert(external.get()).second)
      prototypeInterfaceNames(external->interface, external->name, "ExternProtoDeclare",
                              external->sourceBaseUrl.value_or(""), {}, external->sourceLine, interfaceNames);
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

  ProfileFieldChecks fieldChecks;
  std::unordered_map<const ProtoDeclaration *, Surroundings> bodies;
  std::unordered_set<const X3DNode *> visitedNodes;
  const auto visitNode = [&](auto &&self, const std::shared_ptr<X3DNode> &node,
                             const ProtoDeclaration *declaration,
                             const ProtoDeclaration *externalRoot) -> void {
    if (!node || !visitedNodes.insert(node.get()).second) return;
    const auto firstStatement = statements ? statements->size() : 0;
    const auto firstLimit = profileLimits ? profileLimits->size() : 0;
    if (!externalRoot && profileLimits)
      profileFieldLimits(fieldChecks(*node), *scene.sourceProfile, *profileLimits);
    if (!externalRoot && statements && x3d4) geoMetadataValues(*node, *statements);
    if (!externalRoot && statements && x3d4 && declaration) {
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
          if (auto issue = range_detail::spotAngleIssue(*spot, field, value, scale)) {
            issue->line = spot->sourceLine();
            add(*statements, Category::Range, Severity::Warning, issue->message(), nullptr, issue->line);
          }
        };
        checkAngle("beamWidth", spot->getBeamWidth());
        checkAngle("cutOffAngle", spot->getCutOffAngle());
      }
    }
    auto *around = declaration ? &bodies.try_emplace(declaration, *declaration).first->second : nullptr;
    if (statements) locate(*statements, firstStatement, *node, around);
    if (profileLimits) locate(*profileLimits, firstLimit, *node, around);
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
    // Not a structured binding: lambdas below capture both (clang 14).
    const auto *declaration = pending.back().declaration;
    const auto *externalRoot = pending.back().externalRoot;
    pending.pop_back();
    if (!visited.insert(declaration).second) continue;
    const auto &sourceDocument = externalRoot ? externalRoot->sourceDocumentUrl
                                              : declaration->sourceDocumentUrl;
    prototypeInterfaceNames(declaration->interface, declaration->name, "ProtoDeclare",
                            declaration->sourceBaseUrl.value_or(""), sourceDocument,
                            declaration->sourceLine, interfaceNames);
    for (const auto &connection : declaration->body.isConnections) {
      if (!connection.node) continue;
      prototypeIsReference(*declaration, connection.nodeField, connection.protoField,
          sourceDocument, connection.node->sourceLine(), interfaceNames,
          [&](const ProtoField &outer) -> std::optional<core::X3DFieldType> {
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
      addAt(out, pd->sourceLine, Category::UnusedProto, Severity::Warning,
            "ProtoDeclare '" + pd->name + "' has no corresponding ProtoInstance in the scene");
  for (const auto &epd : scene.externProtoDeclarations)
    if (epd && !used.external.contains(epd.get()))
      addAt(out, epd->sourceLine, Category::UnusedProto, Severity::Warning,
            "ExternProtoDeclare '" + epd->name + "' has no corresponding ProtoInstance in the scene");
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

// §27.4.1: consecutive segments join, and the last ends where the first
// begins. Surface tessellation drops a contour that does not.
void contourLoop(const nodes::Contour2D &contour, Diagnostics &out) {
  std::vector<std::pair<core::SFVec2d, core::SFVec2d>> segments;
  for (const auto &child : contour.getChildren()) {
    if (!child) continue;
    const auto ends = extract::contourSegmentEnds(*child);
    if (!ends) return; // no points yet, or a node that is diagnosed elsewhere
    segments.push_back(*ends);
  }
  for (std::size_t i = 0; i < segments.size(); ++i) {
    const auto &next = segments[(i + 1) % segments.size()].first;
    if (extract::contourPointsJoin(segments[i].second, next)) continue;
    add(out, Category::Value, Severity::Error,
        i + 1 == segments.size()
            ? std::string("Contour2D.children must form a closed loop: the last point must repeat the first")
            : "Contour2D.children segment " + std::to_string(i + 2) + " must begin where segment " +
                  std::to_string(i + 1) + " ends");
    return;
  }
}

// §32.4.2: the levels of a CADFace are single Shapes or Transforms, and its
// Transforms hold Shapes, Transforms or LODs. Visits each node once.
void cadFaceShape(const nodes::CADFace &face, Diagnostics &out) {
  std::vector<const X3DNode *> pending{face.getShape().get()};
  std::unordered_set<const X3DNode *> seen;
  while (!pending.empty()) {
    const X3DNode *node = pending.back();
    pending.pop_back();
    if (!node || !seen.insert(node).second) continue;
    const auto *lod = dynamic_cast<const nodes::LOD *>(node);
    const auto *transform = dynamic_cast<const nodes::Transform *>(node);
    if (!lod && !transform) continue;
    for (const auto &child : lod ? lod->getChildren() : transform->getChildren()) {
      if (!child || dynamic_cast<const UnknownNode *>(child.get()) ||
          dynamic_cast<const ProtoInstanceTemplate *>(child.get()))
        continue;
      const bool allowed = dynamic_cast<const nodes::Shape *>(child.get()) ||
                           dynamic_cast<const nodes::Transform *>(child.get()) ||
                           (transform && dynamic_cast<const nodes::LOD *>(child.get()));
      if (allowed) pending.push_back(child.get());
      else
        add(out, Category::Value, Severity::Error,
            std::string("CADFace.shape ") + (lod ? "LOD.children requires Shape or Transform"
                                                 : "Transform.children requires Shape, Transform or LOD") +
                ", got " + child->nodeTypeName());
    }
  }
}

bool hasArrayInput(const Scene &scene, const X3DNode *node, std::string_view field) {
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
          "HAnimHumanoid." + std::string(field) + " requires one value or one per joint (" +
              std::to_string(human.getJoints().size()) + "), got " + std::to_string(count));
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
    if (auto issue = range_detail::spotAngleIssue(*spot, field, value, scale)) {
      issue->line = spot->sourceLine();
      add(out, Category::Range, Severity::Warning, issue->message(), nullptr, issue->line);
    }
  };
  check("beamWidth", spot->getBeamWidth());
  check("cutOffAngle", spot->getCutOffAngle());
}

/// Radians per unit of an angle field. An authored value stays in its file's
/// unit until a session normalizes it; a default is always in radians.
double angleScale(const Scene &root, const SFNode &node, const std::string &field) {
  const Scene &scene = inline_detail::containingScene(root, node);
  if (!scene.authoredScalarFields.contains(node, field) ||
      scene.normalizedUnitFields.contains(node, field))
    return 1.0;
  const auto source = scene.unitFieldSources.find(node);
  if (source != scene.unitFieldSources.end())
    if (const auto units = source->second.find(field); units != source->second.end())
      return unit_detail::factor(units->second, {0, 1});
  return unit_detail::factor(scene.sourceUnits, {0, 1});
}

/// Points held by a Coordinate, CoordinateDouble or GeoCoordinate, or nullopt
/// for anything else.
std::optional<std::size_t> pointCount(const X3DNode *coordinate) {
  const auto *field = coordinate ? findField(*coordinate, "point") : nullptr;
  if (!field || !field->get) return std::nullopt;
  const std::any value = field->get(*coordinate);
  if (const auto *points = std::any_cast<core::MFVec3f>(&value)) return points->size();
  if (const auto *points = std::any_cast<core::MFVec3d>(&value)) return points->size();
  return std::nullopt;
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
  NodeTypeChecks<
      nodes::X3DMetadataObject, nodes::X3DLightNode, nodes::GeoMetadata, nodes::X3DSoundProcessingNode,
      nodes::PeriodicWave, nodes::X3DInterpolatorNode, nodes::Anchor, nodes::Appearance,
      nodes::IndexedFaceSet, nodes::Normal, nodes::MultiTextureCoordinate, nodes::Layout,
      nodes::CoordinateDamper, nodes::TexCoordDamper2D, nodes::ComposedCubeMapTexture,
      nodes::PixelTexture3D, nodes::ComposedTexture3D, nodes::FontStyle, nodes::ScreenFontStyle,
      nodes::Disk2D, nodes::ElevationGrid, nodes::GeoElevationGrid, nodes::FloatVertexAttribute,
      nodes::ConeEmitter, nodes::WindPhysicsModel, nodes::SliderJoint, nodes::PointProperties,
      nodes::X3DViewpointNode, nodes::LOD, nodes::Sound, nodes::SpatialSound, nodes::LineSet,
      nodes::TriangleFanSet, nodes::TriangleStripSet, nodes::HAnimJoint, nodes::HAnimSegment,
      nodes::HAnimDisplacer, nodes::HAnimMotion, nodes::HAnimHumanoid, nodes::X3DBackgroundNode,
      nodes::StaticGroup, nodes::X3DGroupingNode, nodes::LoadSensor, nodes::X3DChildNode,
      nodes::Contour2D, nodes::CADFace> checks;
  ProfileFieldChecks fieldChecks;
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

    Surroundings around(scene);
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
    // The node rules hold from 4.0 on. The profile limits are the 4.0 annexes',
    // and 4.1 relaxes a few H-Anim rules.
    const bool x3d4 = declaresX3D4(scene);
    const bool x3d40 = scene.sourceVersion == core::X3DVersion{4, 0};
    const auto profile = x3d40 ? scene.sourceProfile :
        (&scene == &rootScene && !scene.sourceVersion ? apiProfile : std::nullopt);
    const bool profileLimits = checkProfile && profile.has_value();
    bool hasEnabledLights = false;
    if (&scene == &rootScene)
      unusedProtos(scene, profileLimits, out);
    else
      inspectProtoDeclarations(scene, nullptr, profileLimits ? &out : nullptr, out);
    if (x3d4) {
      for (const auto &entry : scene.exports)
        if (scene_names::isImportAlias(scene, entry.localDEF))
          addAt(out, entry.sourceLine, Category::Syntax, Severity::Error,
                "EXPORT cannot re-export imported name '" + entry.localDEF + "'");
    }
    const auto scan = [&](const std::shared_ptr<X3DNode> &ownedNode, const X3DNode *scope) {
      X3DNode *node = ownedNode.get();
      if (const auto found = scene.expandedInlines.find(node); found != scene.expandedInlines.end())
        node = found->second.get();
      const auto [first, fresh] = staticScope.try_emplace(node, scope);
      if (!fresh) {
        if (first->second != scope && crossedStaticScope.insert(node).second)
          addAt(out, node->sourceLine(), Category::Syntax, Severity::Error, node->nodeTypeName() +
                (node->getDEF().empty() ? "" : " '" + node->getDEF() + "'") +
                " crosses a StaticGroup boundary");
        return;
      }
      const auto firstIssue = out.size();
      const auto [peerFirst, peerLast] = prototypePeers.equal_range(node);
      for (auto peer = peerFirst; peer != peerLast; ++peer)
        children.emplace_back(peer->second, scope);
      const auto match = checks(*node);
      if (const auto *metadata = match.as<nodes::X3DMetadataObject>();
          metadata && metadata->getName().empty())
        add(out, Category::Value, Severity::Error, node->nodeTypeName() + ".name must be nonempty");
      if (!scene.unitFieldSources.empty()) validateExpandedSpotAngles(scene, ownedNode, out);
      if (profileLimits && !hasEnabledLights)
        if (const auto *light = match.as<nodes::X3DLightNode>())
          hasEnabledLights = light->getOn() && listedAnnexNode(*profile, light->nodeTypeName());
      if (profileLimits) profileFieldLimits(fieldChecks(*node), *profile, out);
      if (checkProfile && !scene.protoInitialValueProfiles.empty()) {
        const auto source = scene.protoInitialValueProfiles.find(ownedNode);
        if (source != scene.protoInitialValueProfiles.end())
          checkProfileInitialValues(scene, ownedNode, source->second, options.resourceResolver, out);
      }
      if (x3d4) {
        if (match.is<nodes::GeoMetadata>()) geoMetadataValues(*node, out);
        if (match.is<nodes::X3DSoundProcessingNode>())
          if (const auto *processor = fixedZeroTailProcessor(*node);
              processor && processor->getTailTime() != 0)
            add(out, Category::Range, Severity::Error, node->nodeTypeName() + ".tailTime must be zero");
        if (const auto *wave = match.as<nodes::PeriodicWave>();
            wave && wave->getType() == core::PeriodicWaveTypeChoices::CUSTOM &&
            !validPeriodicWaveLengths(wave->getOptionsReal().size(), wave->getOptionsImag().size()))
          add(out, Category::Range, Severity::Error,
              "PeriodicWave CUSTOM requires equally sized supplied coefficient arrays of at least two entries");
        if (match.is<nodes::X3DInterpolatorNode>())
          interpolatorValues(ownedNode, scene.authoredScalarFields, [&](std::string_view field) {
            return hasArrayInput(scene, ownedNode.get(), field);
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
        if (const auto *anchor = match.as<nodes::Anchor>())
          for (const auto &parameter : anchor->getParameter()) {
            const auto separator = parameter.find('=');
            if (separator == std::string::npos || separator == 0 ||
                parameter.find_first_of(" \t\r\n\v\f") < separator)
              add(out, Category::Value, Severity::Error,
                  "Anchor.parameter requires keyword=value pairs, got '" + parameter + "'");
          }
        if (const auto *appearance = match.as<nodes::Appearance>()) {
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
        if (const auto *mesh = match.as<nodes::IndexedFaceSet>())
          indexedFaceSetValues(*mesh, out);
        if (const auto *normals = match.as<nodes::Normal>();
            normals && hasNonUnitNormal(normals->getVector()))
          add(out, Category::Value, Severity::Error, "Normal.vector requires unit-length normals");
        if (const auto *multi = match.as<nodes::MultiTextureCoordinate>())
          textureCoordinateMappings(*multi, out);
        if (const auto *contour = match.as<nodes::Contour2D>())
          contourLoop(*contour, out);
        if (const auto *face = match.as<nodes::CADFace>())
          cadFaceShape(*face, out);
        if (const auto *layout = match.as<nodes::Layout>())
          layoutValues(*layout, out);
        const auto checkDamperLengths = [&]<class Damper>(const Damper *damper) {
          if (!damper) return;
          const auto &value = damper->getInitialValue();
          const auto &destination = damper->getInitialDestination();
          if (!value.empty() && !destination.empty() && value.size() != destination.size())
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() +
                    " initialValue and initialDestination must have equal lengths when both are nonempty, got " +
                    std::to_string(value.size()) + " and " + std::to_string(destination.size()));
        };
        checkDamperLengths(match.as<nodes::CoordinateDamper>());
        checkDamperLengths(match.as<nodes::TexCoordDamper2D>());
        if (const auto *cube = match.as<nodes::ComposedCubeMapTexture>())
          cubePixelDimensions(*cube, out);
        if (const auto *texture = match.as<nodes::PixelTexture3D>())
          pixelTexture3DImage(*texture, out);
        if (const auto *texture = match.as<nodes::ComposedTexture3D>();
            texture && !texture->getTexture().empty() && !std::has_single_bit(texture->getTexture().size()))
          add(out, Category::Value, Severity::Error,
              "ComposedTexture3D.texture requires a power-of-two number of slices, got " +
                  std::to_string(texture->getTexture().size()));
        if (const auto *font = match.as<nodes::FontStyle>())
          fontStyleValues(*font, out);
        if (const auto *font = match.as<nodes::ScreenFontStyle>())
          fontStyleValues(*font, out);
        if (const auto *disk = match.as<nodes::Disk2D>();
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
                node->nodeTypeName() + ".height requires xDimension × zDimension values: " +
                    std::to_string(static_cast<std::uint64_t>(x) * z) + ", got " +
                    std::to_string(grid->getHeight().size()));
        };
        checkGridHeights(match.as<nodes::ElevationGrid>());
        checkGridHeights(match.as<nodes::GeoElevationGrid>());
        if (const auto *attribute = match.as<nodes::FloatVertexAttribute>()) {
          const int components = attribute->getNumComponents();
          if (components >= 1 && components <= 4 && attribute->getValue().size() % components != 0)
            add(out, Category::Value, Severity::Error,
                "FloatVertexAttribute.value length must be a multiple of numComponents");
        }
        if (const auto *emitter = match.as<nodes::ConeEmitter>();
            emitter && emitter->getDirection() == core::SFVec3f{0, 0, 0})
          add(out, Category::Value, Severity::Error, "ConeEmitter.direction must be nonzero");
        if (const auto *wind = match.as<nodes::WindPhysicsModel>();
            wind && wind->getDirection() == core::SFVec3f{0, 0, 0})
          add(out, Category::Value, Severity::Error, "WindPhysicsModel.direction must be nonzero");
        if (const auto *joint = match.as<nodes::SliderJoint>();
            joint && joint->getAxis() == core::SFVec3f{0, 0, 0})
          add(out, Category::Value, Severity::Error, "SliderJoint.axis must be nonzero");
        if (const auto *points = match.as<nodes::PointProperties>();
            points && points->getPointSizeMinValue() > points->getPointSizeMaxValue())
          add(out, Category::Range, Severity::Error,
              "PointProperties.pointSizeMinValue must not exceed pointSizeMaxValue");
        if (const auto *viewpoint = match.as<nodes::X3DViewpointNode>()) {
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
        if (const auto *lod = match.as<nodes::LOD>(); lod && !lod->getRange().empty()) {
          const auto &ranges = lod->getRange();
          if (std::ranges::any_of(ranges, [](float distance) { return !(distance > 0); }) ||
              std::ranges::adjacent_find(ranges, std::greater_equal{}) != ranges.end())
            add(out, Category::Range, Severity::Error, "LOD.range must be positive and strictly increasing");
          if (lod->getChildren().size() != ranges.size() + 1)
            add(out, Category::Value, Severity::Error, "LOD.children requires one more node than LOD.range values: " +
                std::to_string(lod->getChildren().size()) + " child node(s), " +
                std::to_string(ranges.size()) + " range(s)");
        }
        if (const auto *sound = match.as<nodes::Sound>()) {
          if (const auto &source = sound->getSource(); source && !isClassicSoundSource(*source))
            add(out, Category::Value, Severity::Error, "Sound.source must be an AudioClip or MovieTexture");
          if (sound->getMinFront() > sound->getMaxFront())
            add(out, Category::Range, Severity::Error, "Sound.minFront must not exceed maxFront");
          if (sound->getMinBack() > sound->getMaxBack())
            add(out, Category::Range, Severity::Error, "Sound.minBack must not exceed maxBack");
        }
        if (const auto *sound = match.as<nodes::SpatialSound>();
            sound && static_cast<float>(sound->getConeInnerAngle() * angleScale(scene, ownedNode, "coneInnerAngle")) >
                         static_cast<float>(sound->getConeOuterAngle() * angleScale(scene, ownedNode, "coneOuterAngle")))
          add(out, Category::Range, Severity::Error,
              "SpatialSound.coneInnerAngle must not exceed coneOuterAngle");
        const auto checkCounts = [&](const auto &counts, std::string_view field, int minimum,
                                     const core::SFNode &coordinate) {
          if (std::ranges::any_of(counts, [minimum](int count) { return count < minimum; })) {
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + "." + std::string(field) +
                    " requires each count to be at least " + std::to_string(minimum));
            return;
          }
          std::uint64_t vertices = 0;
          for (const int count : counts) vertices += static_cast<std::uint64_t>(count);
          // An empty point field, or a ROUTE into either array, can be filled at run time.
          const auto points = pointCount(coordinate.get());
          if (!points || *points == 0 || vertices <= *points ||
              hasArrayInput(scene, node, field) || hasArrayInput(scene, coordinate.get(), "point"))
            return;
          add(out, Category::Value, Severity::Error,
              node->nodeTypeName() + "." + std::string(field) + " asks for " + std::to_string(vertices) +
                  " vertices, but its coord has " + std::to_string(*points) + " point(s)");
        };
        if (const auto *line = match.as<nodes::LineSet>())
          checkCounts(line->getVertexCount(), "vertexCount", 2, line->getCoord());
        if (const auto *fan = match.as<nodes::TriangleFanSet>())
          checkCounts(fan->getFanCount(), "fanCount", 3, fan->getCoord());
        if (const auto *strip = match.as<nodes::TriangleStripSet>())
          checkCounts(strip->getStripCount(), "stripCount", 3, strip->getCoord());
        if (const auto *joint = match.as<nodes::HAnimJoint>()) {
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
        if (const auto *segment = match.as<nodes::HAnimSegment>();
            segment && !hanim::validSegmentInertiaSize(segment->getMomentsOfInertia()))
          add(out, Category::Value, Severity::Error, "HAnimSegment.momentsOfInertia requires nine values, got " +
              std::to_string(segment->getMomentsOfInertia().size()));
        if (const auto *displacer = match.as<nodes::HAnimDisplacer>();
            displacer && !hanim::validCoordinateIndices(displacer->getCoordIndex()))
          add(out, Category::Range, Severity::Error, "HAnimDisplacer.coordIndex requires nonnegative indices");
        if (const auto *motion = match.as<nodes::HAnimMotion>();
            x3d40 && motion && motion->getLoa() > hanim::maxLoa40)
          add(out, Category::Range, Severity::Error, "HAnimMotion.loa exceeds the X3D 4.0 maximum of 4");
        if (const auto *human = match.as<nodes::HAnimHumanoid>()) {
          if (x3d40 && human->getVersion() != core::HanimVersionChoices::_2_0)
            add(out, Category::Value, Severity::Error, "X3D 4.0 requires HAnimHumanoid.version 2.0");
          validateHumanoidBinding(*human, out);
        }
        if (const auto *background = match.as<nodes::X3DBackgroundNode>()) {
          if (background->getSkyColor().size() != background->getSkyAngle().size() + 1)
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + ".skyColor requires one more value than skyAngle: " +
                    std::to_string(background->getSkyColor().size()) + " color(s), " +
                    std::to_string(background->getSkyAngle().size()) + " angle(s)");
          const auto &ground = background->getGroundColor();
          const auto &angles = background->getGroundAngle();
          if ((!ground.empty() || !angles.empty()) && ground.size() != angles.size() + 1)
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + ".groundColor requires one more value than groundAngle: " +
                    std::to_string(ground.size()) + " color(s), " + std::to_string(angles.size()) +
                    " angle(s)");
        }
      }
      const bool staticGroup = x3d4 && match.is<nodes::StaticGroup>();
      const bool grouping = x3d4 && (match.is<nodes::X3DGroupingNode>() || staticGroup);
      const bool loadSensor = x3d4 && match.is<nodes::LoadSensor>();
      const bool humanoid = x3d4 && match.is<nodes::HAnimHumanoid>();
      const bool layoutContainer = x3d4 &&
          (node->nodeTypeName() == "LayoutGroup" || node->nodeTypeName() == "LayoutLayer");
      const bool appearance = x3d4 && match.is<nodes::Appearance>();
      std::unordered_set<const X3DNode *> childPlacements;
      forEachChildNode(*node, [&](const auto &field, const core::SFNode &child) {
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
        if (x3d4 && field.x3dName == "targetObject" &&
            dynamic_cast<const nodes::TransformSensor *>(node) &&
            !dynamic_cast<const UnknownNode *>(child.get()) &&
            !dynamic_cast<const ProtoInstanceTemplate *>(child.get()) &&
            !isTransformSensorTarget(*child))
          add(out, Category::Value, Severity::Error,
              "TransformSensor.targetObject requires X3DGroupingNode or X3DShapeNode, got " +
                  child->nodeTypeName());
        if (x3d4 && child->nodeTypeName() == "LayoutGroup" &&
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
        if (x3d4 && field.x3dName == "fontStyle" && dynamic_cast<const nodes::Text *>(node) &&
            !dynamic_cast<const nodes::X3DFontStyleNode *>(child.get()) &&
            !dynamic_cast<const UnknownNode *>(child.get()) &&
            !dynamic_cast<const ProtoInstanceTemplate *>(child.get()))
          add(out, Category::Value, Severity::Error,
              "Text.fontStyle requires X3DFontStyleNode, got " + child->nodeTypeName());
        if ((field.x3dName == "metadata" ||
             (field.x3dName == "value" && node->nodeTypeName() == "MetadataSet")) &&
            !checks(*child).is<nodes::X3DMetadataObject>())
          add(out, Category::Value, Severity::Error,
              node->nodeTypeName() + "." + field.x3dName + " requires X3DMetadataObject");
        const bool jointChild = x3d4 && checks(*child).is<nodes::HAnimJoint>();
        if (humanoid && !hanim::validHumanoidReference(field.x3dName, *child) &&
            !dynamic_cast<const UnknownNode *>(child.get()) &&
            !dynamic_cast<const ProtoInstanceTemplate *>(child.get()))
          add(out, Category::Value, Severity::Error,
              "HAnimHumanoid." + field.x3dName + " cannot reference " + child->nodeTypeName());
        if (jointChild && !hanim::allowsJointInField(*node, field.x3dName))
          add(out, Category::Syntax, Severity::Error, std::string(hanim::jointPlacementDiagnostic));
        if (grouping && field.x3dName == "children") {
          // X3D 4.1 allows any X3DChildNode.
          const auto *jointParent = x3d40 ? match.as<nodes::HAnimJoint>() : nullptr;
          if (jointParent && !jointChild &&
              !dynamic_cast<const nodes::HAnimSegment *>(child.get()) &&
              !dynamic_cast<const UnknownNode *>(child.get()) &&
              !dynamic_cast<const ProtoInstanceTemplate *>(child.get()))
            add(out, Category::Value, Severity::Error,
                "HAnimJoint.children requires HAnimJoint or HAnimSegment");
          if (!childPlacements.insert(child.get()).second)
            add(out, Category::Value, Severity::Error,
                node->nodeTypeName() + ".children repeats the same node");
          if (!checks(*child).is<nodes::X3DChildNode>() &&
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
      locate(out, firstIssue, *node, &around);
    };
    for (const auto &root : scene.rootNodes) {
      if (!root) continue;
      const auto firstIssue = out.size();
      if (x3d4 && checks(*root).is<nodes::HAnimJoint>())
        add(out, Category::Syntax, Severity::Error, std::string(hanim::jointPlacementDiagnostic));
      if (x3d4 && root->nodeTypeName() == "LayoutGroup")
        add(out, Category::Syntax, Severity::Error,
            "LayoutGroup must be a child of LayoutLayer or LayoutGroup");
      // §4.3.2. Unknown nodes and unresolved PROTOs already have reader
      // diagnostics, and their eventual interfaces cannot be checked here.
      if (x3d4 &&
          !checks(*root).is<nodes::X3DChildNode>() &&
          !checks(*root).is<nodes::X3DMetadataObject>() &&
          !dynamic_cast<const UnknownNode *>(root.get()) &&
          !dynamic_cast<const ProtoInstanceTemplate *>(root.get()) &&
          !layering::isLayerSet(root.get()) && root->nodeTypeName() != "GeoOrigin")
        add(out, Category::Syntax, Severity::Error,
            root->nodeTypeName() + " cannot be a root node in X3D " + scene.sourceVersion->str());
      locate(out, firstIssue, *root);
      scan(root, nullptr);
    }
    const auto scanChildren = [&] {
      while (!children.empty()) {
        auto [node, scope] = std::move(children.back());
        children.pop_back();
        if (layering::isLayerSet(node.get()) && misplacedLayerSets.insert(node.get()).second)
          addAt(out, node->sourceLine(), Category::Syntax, Severity::Error, "LayerSet must be a root node");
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
      addLimit(out, toString(*profile) + " allows at most eight simultaneous authored lights per presentation layer");
  }
}

} // namespace validation_detail

using namespace validation_detail;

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
    for (const auto &[inl, child] : scene.expandedInlineScenes)
      if (child) sources.emplace(inl.get(), applicableProfile(child->sourceVersion, child->sourceProfile));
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
      addLimit(issues, toString(count.profile) +
          " allows eight simultaneous lights per presentation layer, found " + std::to_string(count.enabled));
  if (!complete)
    add(issues, Category::Range, Severity::Warning,
        "Active lighting validation was incomplete because the placement traversal budget was exhausted");
  return issues;
}

} // namespace x3d::runtime
