#include "Vrml97WriteScope.hpp"

#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "ProtoNameMaps.hpp"
#include "VrmlWriter.hpp"
#include "parse/Vrml97Dialect.hpp"
#include "x3d/nodes/ColorRGBA.hpp"
#include "x3d/nodes/CoordinateDouble.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <limits>
#include <sstream>

namespace x3d::codec {
namespace vrml97 {
namespace {

struct NodeInterface {
  std::string_view type;
  std::string_view exposed = {};
  std::string_view fields = {};
  std::string_view inputs = {};
  std::string_view outputs = {};
};

// Built-in interfaces from ISO/IEC 14772-1 clause 6, in VRML97 spelling.
constexpr NodeInterface interfaces[] = {
    {"Anchor", "children description parameter url", "bboxCenter bboxSize",
     "addChildren removeChildren"},
    {"Appearance", "material texture textureTransform"},
    {"AudioClip", "description loop pitch startTime stopTime url", "", "",
     "duration_changed isActive"},
    {"Background",
     "groundAngle groundColor backUrl bottomUrl frontUrl leftUrl rightUrl topUrl skyAngle skyColor",
     "", "set_bind", "isBound"},
    {"Billboard", "axisOfRotation children", "bboxCenter bboxSize", "addChildren removeChildren"},
    {"Box", "", "size"},
    {"Collision", "children collide", "bboxCenter bboxSize proxy", "addChildren removeChildren",
     "collideTime"},
    {"Color", "color"},
    {"ColorInterpolator", "key keyValue", "", "set_fraction", "value_changed"},
    {"Cone", "", "bottomRadius height side bottom"},
    {"Coordinate", "point"},
    {"CoordinateInterpolator", "key keyValue", "", "set_fraction", "value_changed"},
    {"Cylinder", "", "bottom height radius side top"},
    {"CylinderSensor", "autoOffset diskAngle enabled maxAngle minAngle offset", "", "",
     "isActive rotation_changed trackPoint_changed"},
    {"DirectionalLight", "ambientIntensity color direction intensity on"},
    {"ElevationGrid", "color normal texCoord",
     "height ccw colorPerVertex creaseAngle normalPerVertex solid xDimension xSpacing zDimension zSpacing",
     "set_height"},
    {"Extrusion", "",
     "beginCap ccw convex creaseAngle crossSection endCap orientation scale solid spine",
     "set_crossSection set_orientation set_scale set_spine"},
    {"Fog", "color fogType visibilityRange", "", "set_bind", "isBound"},
    {"FontStyle", "",
     "family horizontal justify language leftToRight size spacing style topToBottom"},
    {"Group", "children", "bboxCenter bboxSize", "addChildren removeChildren"},
    {"ImageTexture", "url", "repeatS repeatT"},
    {"IndexedFaceSet", "color coord normal texCoord",
     "ccw colorIndex colorPerVertex convex coordIndex creaseAngle normalIndex normalPerVertex solid texCoordIndex",
     "set_colorIndex set_coordIndex set_normalIndex set_texCoordIndex"},
    {"IndexedLineSet", "color coord", "colorIndex colorPerVertex coordIndex",
     "set_colorIndex set_coordIndex"},
    {"Inline", "url", "bboxCenter bboxSize"},
    {"LOD", "level", "center range"},
    {"Material",
     "ambientIntensity diffuseColor emissiveColor shininess specularColor transparency"},
    {"MovieTexture", "loop speed startTime stopTime url", "repeatS repeatT", "",
     "duration_changed isActive"},
    {"NavigationInfo", "avatarSize headlight speed type visibilityLimit", "", "set_bind",
     "isBound"},
    {"Normal", "vector"},
    {"NormalInterpolator", "key keyValue", "", "set_fraction", "value_changed"},
    {"OrientationInterpolator", "key keyValue", "", "set_fraction", "value_changed"},
    {"PixelTexture", "image", "repeatS repeatT"},
    {"PlaneSensor", "autoOffset enabled maxPosition minPosition offset", "", "",
     "isActive trackPoint_changed translation_changed"},
    {"PointLight", "ambientIntensity attenuation color intensity location on radius"},
    {"PointSet", "color coord"},
    {"PositionInterpolator", "key keyValue", "", "set_fraction", "value_changed"},
    {"ProximitySensor", "center size enabled", "", "",
     "isActive position_changed orientation_changed enterTime exitTime"},
    {"ScalarInterpolator", "key keyValue", "", "set_fraction", "value_changed"},
    {"Script", "url", "directOutput mustEvaluate"},
    {"Shape", "appearance geometry"},
    {"Sound", "direction intensity location maxBack maxFront minBack minFront priority source",
     "spatialize"},
    {"Sphere", "", "radius"},
    {"SphereSensor", "autoOffset enabled offset", "", "",
     "isActive rotation_changed trackPoint_changed"},
    {"SpotLight",
     "ambientIntensity attenuation beamWidth color cutOffAngle direction intensity location on radius"},
    {"Switch", "choice whichChoice"},
    {"Text", "string fontStyle length maxExtent"},
    {"TextureCoordinate", "point"},
    {"TextureTransform", "center rotation scale translation"},
    {"TimeSensor", "cycleInterval enabled loop startTime stopTime", "", "",
     "cycleTime fraction_changed isActive time"},
    {"TouchSensor", "enabled", "", "",
     "hitNormal_changed hitPoint_changed hitTexCoord_changed isActive isOver touchTime"},
    {"Transform", "center children rotation scale scaleOrientation translation",
     "bboxCenter bboxSize", "addChildren removeChildren"},
    {"Viewpoint", "fieldOfView jump orientation position", "description", "set_bind",
     "bindTime isBound"},
    {"VisibilitySensor", "center enabled size", "", "", "enterTime exitTime isActive"},
    {"WorldInfo", "", "info title"},
};

const NodeInterface *findNode(std::string_view type) {
  for (const auto &node : interfaces)
    if (node.type == type)
      return &node;
  return nullptr;
}

bool contains(std::string_view words, std::string_view name) {
  while (!words.empty()) {
    const auto end = words.find(' ');
    if (words.substr(0, end) == name)
      return true;
    if (end == std::string_view::npos)
      break;
    words.remove_prefix(end + 1);
  }
  return false;
}

bool metadataType(std::string_view type) {
  return type == "MetadataBoolean" || type == "MetadataDouble" ||
         type == "MetadataFloat" || type == "MetadataInteger" ||
         type == "MetadataSet" || type == "MetadataString";
}

// An exact interface name takes precedence over an implicit exposedField event.
template <typename Lookup>
std::optional<Member> resolveMember(std::string_view name, Lookup lookup) {
  if (auto exact = lookup(name))
    return exact;
  const bool input = name.starts_with("set_");
  const bool output = name.ends_with("_changed");
  for (bool asInput : {true, false}) {
    if (asInput ? !input : !output)
      continue;
    auto base = lookup(asInput ? name.substr(4) : name.substr(0, name.size() - 8));
    if (base && base->access == AccessType::InputOutput) {
      base->name = asInput ? "set_" + base->name : base->name + "_changed";
      base->access = asInput ? AccessType::InputOnly : AccessType::OutputOnly;
      return base;
    }
  }
  return std::nullopt;
}

bool sameType(X3DFieldType a, X3DFieldType b) {
  // Generated enum fields have SFString or MFString type on the wire.
  return std::string_view(fieldTypeName(a)) == fieldTypeName(b);
}

} // namespace

void requireIdentifier(std::string_view name) {
  // ISO/IEC 14772-1 Annex A, IdFirstChar and IdRestChars.
  if (name.empty() || name.find_first_of("0123456789+-") == 0 ||
      name.find_first_of("\"'#,.[]\\{}") != std::string_view::npos ||
      std::any_of(name.begin(), name.end(), [](unsigned char c) {
        return c <= 0x20 || c == 0x7f;
      }) ||
      contains("DEF EXTERNPROTO FALSE IS NULL PROTO ROUTE TO TRUE USE "
               "eventIn eventOut exposedField field", name))
    throw std::runtime_error("invalid VRML97 identifier: " + std::string(name));
}

bool supportsNode(std::string_view type) { return findNode(nodeType(type)); }

std::string_view nodeType(std::string_view x3dType) {
  if (x3dType == "StaticGroup")
    return "Group";
  if (x3dType == "ColorRGBA")
    return "Color";
  if (x3dType == "CoordinateDouble")
    return "Coordinate";
  return x3dType;
}

bool hasConvertedField(std::string_view type) {
  return type == "ColorRGBA" || type == "CoordinateDouble";
}

ConvertedField convertField(const X3DNode &node, std::string_view type) {
  if (type == "ColorRGBA") {
    const auto *rgba = dynamic_cast<const nodes::ColorRGBA *>(&node);
    if (!rgba) return {"color", X3DFieldType::MFColor, {}};
    MFColor rgb;
    rgb.reserve(rgba->getColor().size());
    for (const auto &color : rgba->getColor()) {
      if (color.a != 1)
        return {"color", X3DFieldType::MFColor, {}};
      rgb.push_back(SFColor{color.r, color.g, color.b});
    }
    return {"color", X3DFieldType::MFColor, std::move(rgb)};
  }
  const auto fits = [](double value) {
    return std::isfinite(value) && std::abs(value) <= std::numeric_limits<float>::max() &&
           static_cast<double>(static_cast<float>(value)) == value;
  };
  const auto *coords = dynamic_cast<const nodes::CoordinateDouble *>(&node);
  if (!coords) return {"point", X3DFieldType::MFVec3f, {}};
  const auto &points = coords->getPoint();
  MFVec3f floats;
  floats.reserve(points.size());
  for (const auto &point : points) {
    if (!fits(point.x) || !fits(point.y) || !fits(point.z))
      return {"point", X3DFieldType::MFVec3f, {}};
    floats.push_back(SFVec3f{static_cast<float>(point.x), static_cast<float>(point.y),
                             static_cast<float>(point.z)});
  }
  return {"point", X3DFieldType::MFVec3f, std::move(floats)};
}

bool supportsDeclaration(X3DFieldType type) {
  // ISO/IEC 14772-1 Annex A.4.
  return contains("MFColor MFFloat MFInt32 MFNode MFRotation MFString MFTime "
                  "MFVec2f MFVec3f SFBool SFColor SFFloat SFImage SFInt32 "
                  "SFNode SFRotation SFString SFTime SFVec2f SFVec3f",
                  fieldTypeName(type));
}

const char *accessName(AccessType access) {
  switch (access) {
  case AccessType::InitializeOnly: return "field";
  case AccessType::InputOnly: return "eventIn";
  case AccessType::OutputOnly: return "eventOut";
  case AccessType::InputOutput: return "exposedField";
  }
  return "exposedField";
}

std::optional<AccessType> fieldAccess(std::string_view type, std::string_view field) {
  const auto *node = findNode(type);
  if (!node)
    return std::nullopt;
  if (contains(node->exposed, field))
    return AccessType::InputOutput;
  if (contains(node->fields, field))
    return AccessType::InitializeOnly;
  if (contains(node->inputs, field))
    return AccessType::InputOnly;
  if (contains(node->outputs, field))
    return AccessType::OutputOnly;
  return std::nullopt;
}

std::optional<Member> builtinMember(const X3DNode &node, std::string_view name) {
  const auto type = node.nodeTypeName();
  if (hasConvertedField(type))
    return std::nullopt;
  return resolveMember(name, [&](std::string_view base) -> std::optional<Member> {
    const auto *field = runtime::findField(node, base);
    if (!field)
      return std::nullopt;
    auto mapped = mapFieldName(type, base, true);
    if (auto access = fieldAccess(nodeType(type), mapped))
      return Member{std::move(mapped), field->type, *access};
    return std::nullopt;
  });
}

std::optional<Member> protoMember(const std::vector<runtime::ProtoField> &fields,
                                  std::string_view name) {
  return resolveMember(name, [&](std::string_view base) -> std::optional<Member> {
    for (const auto &field : fields)
      if (field.name == base && supportsDeclaration(field.type))
        return Member{field.name, field.type, field.access};
    return std::nullopt;
  });
}

void applyDefaults(X3DNode &node) {
  // ISO/IEC 14772-1 clause 6 defaults that differ from the X3D factory.
  static constexpr struct {
    std::string_view node, field;
    const char *value;
  } defaults[] = {
    {"CylinderSensor", "diskAngle", "0.262"},
    {"NavigationInfo", "type", R"("WALK" "ANY")"},
    {"SpotLight", "beamWidth", "1.570796"},
    {"SpotLight", "cutOffAngle", "0.785398"},
    {"Viewpoint", "fieldOfView", "0.785398"},
  };
  const auto type = node.nodeTypeName();
  for (const auto &entry : defaults) {
    if (type == entry.node) {
      const auto *field = runtime::findField(node, entry.field);
      field->set(node, parseValue(field->type, entry.value));
    }
  }
}

void Diagnostics::metadata() {
  if (warnedMetadata)
    return;
  warnedMetadata = true;
  warnings.push_back({Vrml97WriteWarning::Kind::Metadata, {}, {}, {},
                      "omitted X3D metadata"});
}

void Diagnostics::node(std::string_view type, const std::string &def) {
  if (metadataType(type)) {
    metadata();
    return;
  }
  warnings.push_back({Vrml97WriteWarning::Kind::UnsupportedNode, std::string(type),
                      def, {}, "omitted node " + std::string(type) +
                      (def.empty() ? "" : " (DEF " + def + ")")});
}

void Diagnostics::field(std::string_view type, const std::string &def,
                        const std::string &fieldName) {
  warnings.push_back({Vrml97WriteWarning::Kind::UnsupportedField, std::string(type),
                      def, fieldName, "omitted field " + std::string(type) + "." +
                      fieldName + (def.empty() ? "" : " (DEF " + def + ")")});
}

void Diagnostics::statement(std::string description) {
  warnings.push_back({Vrml97WriteWarning::Kind::UnsupportedStatement, {}, {}, {},
                      "omitted " + std::move(description)});
}

void Diagnostics::droppedTree(const X3DNode &nodeValue, bool unsupported) {
  const auto type = nodeValue.nodeTypeName();
  const auto [visit, first] = visitedDrops.try_emplace(&nodeValue, false);
  if (!visit->second && (unsupported || (!supportsNode(type) && type != "ProtoInstance"))) {
    node(type, nodeValue.getDEF());
    visit->second = true;
  }
  if (!first) return;
  if (const auto *opaque = dynamic_cast<const runtime::UnknownNode *>(&nodeValue))
    for (const auto &child : opaque->children)
      if (child.node) droppedTree(*child.node);
  runtime::forEachChildNode(nodeValue, [&](const FieldInfo &fieldInfo, const auto &child) {
    if (fieldInfo.x3dName == "metadata")
      metadata();
    droppedTree(*child);
  });
}

const WriteScope::Interface *WriteScope::findPrototype(const std::string &name) const {
  const auto found = prototypes.find(name);
  if (found != prototypes.end())
    return found->second;
  return parent ? parent->findPrototype(name) : nullptr;
}

const runtime::ProtoField *WriteScope::isTarget(const std::optional<Member> &member,
                                              std::string_view name) const {
  if (interface && member)
    for (const auto &field : *interface)
      if (field.name == name && sameType(field.type, member->type) &&
          supportsDeclaration(field.type) &&
          (member->access == AccessType::InputOutput || member->access == field.access))
        return &field;
  return nullptr;
}

void WriteScope::writeRoute(std::ostringstream &os, const runtime::Route &route,
                            std::string_view indent) const {
  const auto endpoint = [&](const std::string &def, const std::string &field,
                            bool output) -> std::optional<Member> {
    const auto found = defs.find(def);
    if (found == defs.end())
      return std::nullopt;
    const auto &[node, prototype, script] = found->second;
    auto member = prototype ? protoMember(*prototype, field) : builtinMember(*node, field);
    if (!member)
      for (const auto &entry : script)
        if (entry.x3dName == field && entry.access != AccessType::InputOutput &&
            supportsDeclaration(entry.type)) {
          member = Member{field, entry.type, entry.access};
          break;
        }
    if (member && member->access == AccessType::InputOutput)
      member->name = output ? member->name + "_changed" : "set_" + member->name;
    else if (!member || member->access != (output ? AccessType::OutputOnly : AccessType::InputOnly))
      return std::nullopt;
    return member;
  };
  const auto from = endpoint(route.fromNode, route.fromField, true);
  const auto to = endpoint(route.toNode, route.toField, false);
  if (!from || !to || !sameType(from->type, to->type)) {
    diagnostics.warnings.push_back({
        Vrml97WriteWarning::Kind::UnsupportedRoute, {}, {}, {},
        "omitted ROUTE " + route.fromNode + "." + route.fromField + " TO " +
            route.toNode + "." + route.toField});
    return;
  }
  os << indent << "ROUTE " << route.fromNode << "." << from->name << " TO "
     << route.toNode << "." << to->name << "\n";
}

} // namespace vrml97

std::string Vrml97Writer::writeDocument(const runtime::X3DDocument &doc) {
  warnings_.clear();
  vrml97::Diagnostics diagnostics{warnings_, {}, false};
  vrml97::WriteScope scope(diagnostics);
  VrmlWriter writer(options_);
  writer.vrml97_ = &scope;
  return writer.writeDocument(doc);
}

} // namespace x3d::codec
