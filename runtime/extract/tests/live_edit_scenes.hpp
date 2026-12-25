// Random scenes for live_edit_fuzz.cpp: groups, layers, PROTO instances and
// Inlines over most kinds of geometry and appearance.
#ifndef X3D_LIVE_EDIT_SCENES_HPP
#define X3D_LIVE_EDIT_SCENES_HPP

#include "FuzzChoices.hpp"
#include "X3DParse.hpp"

#include <memory>
#include <string>
#include <vector>

namespace x3d::test::live_edit {

inline const char *const kGeometries[] = {
    "<ElevationGrid solid='false' xDimension='7' zDimension='5' xSpacing='0.3' height='0 1 0 1 2 1 0 0 1 0 1 2 1 0"
    " 0 1 0 1 2 1 0 0 1 0 1 2 1 0 0 1 0 1 2 1 0'><Color color='1 0 0 0 1 0'/></ElevationGrid>",
    "<IndexedFaceSet solid='false' coordIndex='0 1 5 4 -1 1 2 6 5 -1 2 3 7 6 -1 4 5 9 8 -1 5 6 10 9 -1 6 7 11 10 -1'>"
    "<Coordinate point='0 0 0 1 0 0 2 0 0 3 0 0 0 1 0 1 1 1 2 1 1 3 1 0 0 2 0 1 2 0 2 2 0 3 2 0'/></IndexedFaceSet>",
    "<Box size='1 2 1'/>",
    "<Sphere radius='0.7'/>",
    "<Cone/>",
    "<Cylinder height='1'/>",
    "<IndexedFaceSet solid='false' coordIndex='0 1 2 3 -1 0 4 1 -1'>"
    "<Coordinate point='0 0 0 1 0 0 1 1 0 0 1 0 0.5 -1 1'/></IndexedFaceSet>",
    "<IndexedFaceSet solid='false' creaseAngle='1' coordIndex='0 1 2 -1 2 1 3 -1'>"
    "<Coordinate point='0 0 0 1 0 0 0 1 0 1 1 0.5'/><Color color='1 0 0 0 1 0 0 0 1 1 1 1'/>"
    "<TextureCoordinate point='0 0 1 0 0 1 1 1'/></IndexedFaceSet>",
    "<IndexedTriangleSet solid='false' index='0 1 2 2 1 3'><Coordinate point='0 0 0 1 0 0 0 1 0 1 1 0'/>"
    "<Normal vector='0 0 1 0 0 1 0 0 1 0 0 1'/></IndexedTriangleSet>",
    "<TriangleSet solid='false'><Coordinate point='0 0 0 1 0 0 0 1 0'/></TriangleSet>",
    "<IndexedLineSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 1 1 0'/></IndexedLineSet>",
    "<LineSet vertexCount='3'><Coordinate point='0 0 0 1 1 0 2 0 0'/></LineSet>",
    "<PointSet><Coordinate point='0 0 0 0.5 0.5 0 1 0 0'/></PointSet>",
    "<ElevationGrid solid='false' xDimension='3' zDimension='3' height='0 1 0 1 2 1 0 1 0'/>",
    "<Extrusion solid='false' spine='0 0 0 0 1 0 0 2 1'/>",
    "<Text string='\"ab\" \"c\"' solid='false'><FontStyle size='0.8'/></Text>",
    "<Rectangle2D solid='false'/>",
    "<Disk2D solid='false' innerRadius='0.3'/>",
    "<Arc2D/>",
    "<Polyline2D lineSegments='0 0 1 1 2 0'/>",
    "<TriangleSet2D solid='false' vertices='0 0 1 0 0 1'/>",
    "<NurbsPatchSurface solid='false' uDimension='3' vDimension='3' uOrder='3' vOrder='3' uTessellation='4'"
    " vTessellation='4'><Coordinate containerField='controlPoint'"
    " point='0 0 0 1 0 0 2 0 0 0 1 1 1 1 1 2 1 1 0 2 0 1 2 0 2 2 0'/></NurbsPatchSurface>",
    "<QuadSet solid='false'><CoordinateDouble point='0 0 0 1 0 0 1 1 0 0 1 0'/></QuadSet>",
    "<GeoElevationGrid solid='false' geoSystem='\"GD\" \"WE\"' xDimension='2' zDimension='2' xSpacing='0.00001'"
    " zSpacing='0.00001' geoGridOrigin='0 0 0' height='0 1 0 1'>"
    "<GeoOrigin geoCoords='0 0 0' geoSystem='\"GD\" \"WE\"'/></GeoElevationGrid>"};

inline const char *const kAppearances[] = {
    "<Appearance><Material diffuseColor='1 0 0'/></Appearance>",
    "<Appearance><Material transparency='0.5'/><PixelTexture image='2 2 3 0xff0000 0x00ff00 0x0000ff 0xffffff'/>"
    "<TextureTransform scale='2 1'/></Appearance>",
    "<Appearance><PhysicalMaterial roughness='0.4'/></Appearance>",
    "<Appearance><UnlitMaterial emissiveColor='0 1 0'/><LineProperties linewidthScaleFactor='4'/></Appearance>",
    "<Appearance><Material/><Material containerField='backMaterial' diffuseColor='0 0 1'/>"
    "<PointProperties pointSizeScaleFactor='5'/></Appearance>",
    "<Appearance><Material/><TextureTransform translation='0.2 0' center='0.5 0.5' rotation='0.3'/></Appearance>"};

inline std::string number(Choices &in) {
  static const char *const kNumbers[] = {"0", "1", "2", "-1", "3", "0.5", "-2.5", "4"};
  return in.from(kNumbers);
}

inline std::string shape(Choices &in) {
  if (in.below(14) == 13)
    return "<GaussianSplats positions='0 0 0 1 0 0 0 1 0' scales='0.1 0.1 0.1 0.2 0.1 0.1 0.1 0.3 0.1'"
           " orientations='0 0 0 1 0 0 0 1 0 0 0 1' opacities='1 0.5 0.8'"
           " sphericalHarmonicsDegree0Coef0='1 1 1 1 0 0 0 1 0'/>";
  const std::string appearance = in.below(7) == 6 ? "" : in.from(kAppearances);
  return "<Shape>" + appearance + in.from(kGeometries) + "</Shape>";
}

inline std::string transformFields(Choices &in) {
  std::string out = "translation='" + number(in) + " " + number(in) + " " + number(in) + "'";
  if (in.below(3) == 1) out += " rotation='0 1 0 " + number(in) + "'";
  if (in.below(4) == 1) out += in.below(2) ? " scale='2 2 2'" : " scale='1 0.5 1'";
  return out;
}

inline std::string instance(Choices &in) {
  std::string out = "<ProtoInstance name='P" + std::to_string(in.below(3)) + "'>";
  if (in.below(2)) out += "<fieldValue name='c' value='0 " + std::to_string(in.below(2)) + " 0'/>";
  return out + "</ProtoInstance>";
}

/// A subtree at most `depth` groups deep. `protos`: the scene declares P0 to P2.
inline std::string subtree(Choices &in, int depth, bool protos) {
  const auto children = [&] {
    std::string out;
    for (unsigned n = 1 + in.below(3); n > 0; --n) out += subtree(in, depth - 1, protos);
    return out;
  };
  const auto group = [&](const std::string &type, const std::string &fields = "", const std::string &first = "") {
    return "<" + type + fields + ">" + first + children() + "</" + type + ">";
  };
  switch (depth > 0 ? in.below(17) : 0) {
  case 1: case 2: case 3: case 4: return group("Transform", " " + transformFields(in));
  case 5: return group("Group");
  case 6: return group("Switch", " whichChoice='" + std::to_string(int(in.below(4)) - 1) + "'");
  case 7: return group("LOD", " range='5 12'");
  case 8: return group("Billboard", in.below(2) ? " axisOfRotation='0 1 0'" : " axisOfRotation='0 0 0'");
  case 9:
    return group("Collision", in.below(3) ? " enabled='true'" : " enabled='false'",
                 in.below(2) ? "<Shape containerField='proxy'><Box size='1 1 1'/></Shape>" : "");
  case 10:
    return group("Group", "", in.below(2) ? "<DirectionalLight global='false'/>"
                                          : "<PointLight location='0 2 0' global='false'/>");
  case 11: return group("Group", "", "<ClipPlane plane='0 1 0 " + number(in) + "'/>");
  case 12: return group("Group", "", "<LocalFog visibilityRange='20'/>");
  case 13: return group("ScreenGroup");
  case 14: return group("Anchor");
  case 15: return protos ? instance(in) : shape(in);
  case 16:
    return "<Inline url='\"i" + std::to_string(in.below(6)) + "\"'" + (in.below(3) == 1 ? " load='false'" : "") + "/>";
  default: return shape(in);
  }
}

inline std::string protoDeclarations(Choices &in) {
  std::string out;
  for (int i = 0; i < 3; ++i)
    out += "<ProtoDeclare name='P" + std::to_string(i) +
           "'><ProtoInterface><field name='c' type='SFColor' accessType='inputOutput' value='1 1 0'/>"
           "<field name='t' type='SFVec3f' accessType='inputOutput' value='0 0 0'/></ProtoInterface>"
           "<ProtoBody><Transform><IS><connect nodeField='translation' protoField='t'/></IS><Shape><Appearance>"
           "<Material><IS><connect nodeField='diffuseColor' protoField='c'/></IS></Material>"
           "<TextureTransform scale='2 2'/></Appearance>" +
           std::string(in.from(kGeometries)) + "</Shape></Transform></ProtoBody></ProtoDeclare>";
  return out;
}

inline std::string document(const std::string &body) {
  return "<X3D version='4.1' profile='Full'><Scene>" + body + "</Scene></X3D>";
}

inline std::string layers(Choices &in) {
  return "<LayerSet activeLayer='0' order='0 1 2'><LayoutLayer><Layout containerField='layout'"
         " align='\"LEFT\" \"BOTTOM\"' offsetUnits='\"FRACTION\" \"FRACTION\"' offset='0.1 0.1' size='0.5 0.5'"
         " sizeUnits='\"FRACTION\" \"FRACTION\"'/>" + subtree(in, 2, false) +
         "<LayoutGroup><Layout containerField='layout' size='0.5 0.5'/>" + subtree(in, 1, false) +
         "</LayoutGroup></LayoutLayer><Layer><Viewport containerField='viewport' clipBoundary='0 0.5 0 1'/>" +
         subtree(in, 2, false) + "</Layer></LayerSet>";
}

// Lines and points of several widths, which picking takes into account.
inline std::string wideLines(Choices &in) {
  std::string out;
  for (int width = 3; width < 19; width += 8)
    out += "<Transform " + transformFields(in) + "><Shape><Appearance><PointProperties pointSizeScaleFactor='" +
           std::to_string(width) + "'/></Appearance><PointSet><Coordinate point='0 0 0 1 0 0'/></PointSet></Shape>"
           "</Transform><Transform " + transformFields(in) + "><Shape><Appearance><LineProperties"
           " linewidthScaleFactor='" + std::to_string(width + 4) + "'/></Appearance><LineSet vertexCount='2'>"
           "<Coordinate point='-1 0 0 1 1 0'/></LineSet></Shape></Transform>";
  return out;
}

inline std::string scene(Choices &in) {
  std::string body = "<NavigationInfo headlight='false'/><Viewpoint position='0 0 10'/>" + protoDeclarations(in);
  for (unsigned n = 3 + in.below(4); n > 0; --n) body += subtree(in, 3, true);
  switch (in.below(5)) {
  case 1: body += layers(in); break;
  case 2: body += wideLines(in); break;
  default: break;
  }
  return document(body);
}

/// The scenes behind the Inline urls "i0" to "i5". They hold no Inlines.
inline std::shared_ptr<runtime::Scene> inlineScene(const std::vector<std::string> &url, const std::string &) {
  if (url.empty() || url[0].size() < 2 || url[0][0] != 'i') return nullptr;
  std::vector<std::uint8_t> bytes(48);
  unsigned state = unsigned(url[0][1]);
  for (auto &byte : bytes) byte = std::uint8_t((state = state * 1103515245u + 12345u) >> 16);
  Choices in(bytes.data(), bytes.size());
  std::string body = protoDeclarations(in) + instance(in);
  for (int i = 0; i < 2; ++i) body += "<Transform " + transformFields(in) + ">" + shape(in) + "</Transform>";
  return std::make_shared<runtime::Scene>(codec::parseDocument(document(body), codec::Encoding::XML).scene);
}

} // namespace x3d::test::live_edit

#endif
