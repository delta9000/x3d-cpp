#include "validate_test_detail.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

using namespace validate_test_detail;

TEST_SUITE_BEGIN("validate_geometry");

TEST_CASE("validate checks the profile limit on authored Normal arrays") {
  std::string normals;
  for (int i = 0; i < 15000; ++i) normals += "0 0 1 ";
  for (const std::string_view profile : {"Interchange", "Interactive", "Immersive", "Full",
                                         "MedicalInterchange", "MPEG4Interactive", "CADInterchange"}) {
    CAPTURE(profile);
    const auto scene = [&](const std::string &values) {
      const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
          "'><Scene><Shape><TriangleSet><Normal vector='" + values +
          "'/></TriangleSet></Shape></Scene></X3D>";
      return parse(xml.c_str());
    };
    CHECK(only(scene(normals), Category::ProfileLimit).empty());
    const auto over = only(scene(normals + "0 0 1"), Category::ProfileLimit);
    if (profile == "MPEG4Interactive" || profile == "CADInterchange") {
      CHECK(over.empty());
    } else {
      REQUIRE(over.size() == 1);
      CHECK(bare(over.front().message) == "Normal.vector allows at most 15,000 normals in " + std::string(profile));
    }
  }
}

TEST_CASE("validate checks profile-specific geometric property array limits") {
  struct Case {
    std::string_view profile, type, field, tuple, item, displayedLimit;
    std::size_t count;
  };
  for (const auto &c : {
      Case{"Interchange", "Coordinate", "point", "0 0 0 ", "points", "65,535", 65535},
      Case{"Interactive", "Coordinate", "point", "0 0 0 ", "points", "65,535", 65535},
      Case{"MPEG4Interactive", "Coordinate", "point", "0 0 0 ", "points", "65,535", 65535},
      Case{"MedicalInterchange", "Coordinate", "point", "0 0 0 ", "points", "65,535", 65535},
      Case{"Immersive", "Coordinate", "point", "0 0 0 ", "points", "15,000", 15000},
      Case{"Full", "Coordinate", "point", "0 0 0 ", "points", "15,000", 15000},
      Case{"Full", "CoordinateDouble", "point", "0 0 0 ", "points", "15,000", 15000},
      Case{"MedicalInterchange", "CoordinateDouble", "point", "0 0 0 ", "points", "65,535", 65535},
      Case{"Full", "GeoCoordinate", "point", "0 0 0 ", "points", "15,000", 15000},
      Case{"Interchange", "TextureCoordinate", "point", "0 0 ", "coordinates", "65,535", 65535},
      Case{"MPEG4Interactive", "TextureCoordinate", "point", "0 0 ", "coordinates", "65,535", 65535},
      Case{"Interactive", "TextureCoordinate", "point", "0 0 ", "coordinates", "15,000", 15000},
      Case{"Immersive", "TextureCoordinate", "point", "0 0 ", "coordinates", "15,000", 15000},
      Case{"Full", "TextureCoordinate", "point", "0 0 ", "coordinates", "15,000", 15000},
      Case{"MedicalInterchange", "TextureCoordinate", "point", "0 0 ", "coordinates", "65,535", 65535},
      Case{"Full", "TextureCoordinate3D", "point", "0 0 0 ", "coordinates", "15,000", 15000},
      Case{"MedicalInterchange", "TextureCoordinate3D", "point", "0 0 0 ", "coordinates", "65,535", 65535},
      Case{"Full", "TextureCoordinate4D", "point", "0 0 0 1 ", "coordinates", "15,000", 15000},
      Case{"MedicalInterchange", "TextureCoordinate4D", "point", "0 0 0 1 ", "coordinates", "65,535", 65535},
      Case{"Full", "FogCoordinate", "depth", "0 ", "coordinates", "15,000", 15000},
      Case{"Interchange", "CoordinateDouble", "point", "0 0 0 ", "", "", 65535},
      Case{"Interactive", "TextureCoordinate3D", "point", "0 0 0 ", "", "", 15000},
      Case{"MedicalInterchange", "GeoCoordinate", "point", "0 0 0 ", "", "", 15000},
  }) {
    CAPTURE(c.profile);
    CAPTURE(c.type);
    const bool coordinate = c.type.starts_with("Coordinate") || c.type == "GeoCoordinate";
    std::string values = coordinate ? "0 0 0 1 0 0 0 1 0 " : "";
    values.reserve((c.count + 1) * c.tuple.size());
    const auto doc = [&] {
      const std::string fixedCoordinates = coordinate ? "" : "<Coordinate point='0 0 0 1 0 0 0 1 0'/>";
      const std::string geographicFrame = c.type == "GeoCoordinate" ? "geoSystem='&quot;GC&quot;' " : "";
      const auto xml = "<X3D version='4.0' profile='" + std::string(c.profile) +
          "'><Scene><Shape><IndexedFaceSet coordIndex='0 1 2 -1'>" + fixedCoordinates +
          "<" + std::string(c.type) + " DEF='Data' " + geographicFrame +
          std::string(c.field) + "='" + values + "'/></IndexedFaceSet></Shape></Scene></X3D>";
      return parse(xml.c_str());
    };
    for (std::size_t i = coordinate ? 3 : 0; i < c.count; ++i) values += c.tuple;
    const auto atLimit = doc();
    REQUIRE(atLimit.scene.resolve("Data"));
    CHECK(only(atLimit, Category::ProfileLimit).empty());
    values += c.tuple;
    const auto over = doc();
    const auto issues = only(over, Category::ProfileLimit);
    if (c.item.empty()) {
      CHECK(issues.empty());
    } else {
      REQUIRE(issues.size() == 1);
      CHECK(bare(issues.front().message) == std::string(c.type) + "." + std::string(c.field) +
          " allows at most " + std::string(c.displayedLimit) + " " + std::string(c.item) +
          " in " + std::string(c.profile));
      sdk::ValidateOptions options;
      options.profile = false;
      CHECK(sdk::validate(over, options).diagnostics.empty());
    }
  }
}

TEST_CASE("validate checks both Color field limits by tuple count") {
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
      "Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const std::string_view type : {"Color", "ColorRGBA"}) {
      CAPTURE(type);
      const std::string_view tuple = type == "Color" ? "1 0 0 " : "1 0 0 0.25 ";
      std::string values;
      const auto doc = [&] {
        const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
            "'><Scene><Shape><IndexedFaceSet><" + std::string(type) + " color='" +
            values + "'/></IndexedFaceSet></Shape></Scene></X3D>";
        return parse(xml.c_str());
      };
      for (int i = 0; i < 15000; ++i) values += tuple;
      CHECK(sdk::validate(doc()).diagnostics.empty());
      values += tuple;
      const auto issues = only(doc(), Category::ProfileLimit);
      REQUIRE(issues.size() == 1);
      CHECK(bare(issues.front().message) == std::string(type) +
          ".color allows at most 15,000 colors in " + std::string(profile));
    }
  }
}

TEST_CASE("validate applies PointSet capacity independently of the Coordinate array limit") {
  std::string points;
  for (int i = 0; i < 5000; ++i) points += "0 0 0 ";
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange", "CADInterchange"}) {
    CAPTURE(profile);
    const auto doc = [&](const std::string &values) {
      const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
          "'><Scene><Shape><PointSet><Coordinate point='" + values +
          "'/></PointSet></Shape></Scene></X3D>";
      return parse(xml.c_str());
    };
    CHECK(sdk::validate(doc(points)).diagnostics.empty());
    const auto issues = only(doc(points + "0 0 0"), Category::ProfileLimit);
    if (profile == "CADInterchange") {
      CHECK(issues.empty());
    } else {
      REQUIRE(issues.size() == 1);
      CHECK(bare(issues.front().message) == "PointSet.coord allows at most 5,000 points in " +
            std::string(profile));
    }
  }
}

TEST_CASE("Full profile validates background colors and node-specific NURBS capacities") {
  const auto document = [](const std::string &content) {
    return parse(("<X3D version='4.0' profile='Full'><Scene>" + content + "</Scene></X3D>").c_str());
  };
  std::string colors;
  for (int i = 0; i < 15001; ++i) colors += "1 0 0 ";
  for (const std::string type : {"Background", "TextureBackground"}) {
    CAPTURE(type);
    const auto colorIssues = only(document("<" + type + " skyColor='" + colors + "'/>"), Category::ProfileLimit);
    REQUIRE(colorIssues.size() == 1);
    CHECK(bare(colorIssues.front().message) == type + ".skyColor allows at most 15,000 values in Full");
  }

  std::string points;
  for (int i = 0; i < 1500; ++i) points += "0 0 ";
  const auto curve = [&](const std::string &payload) {
    return document("<NurbsCurve2D controlPoint='" + payload + "'/>");
  };
  CHECK(only(curve(points), Category::ProfileLimit).empty());
  const auto issues = only(curve(points + "1 1"), Category::ProfileLimit);
  REQUIRE(issues.size() == 1);
  CHECK(bare(issues.front().message) == "NurbsCurve2D.controlPoint allows at most 1,500 points in Full");
}

TEST_CASE("Full profile validates NURBS control nets and their dependent arrays") {
  const auto repeat = [](std::string_view token, int count) {
    std::string result;
    for (int i = 0; i < count; ++i) result += token;
    return result;
  };
  const auto world = [](const std::string &geometry) {
    return parse(("<X3D profile='Full' version='4.0'><Scene><Shape>" + geometry +
                  "</Shape></Scene></X3D>").c_str());
  };
  const auto check = [&](const auto &build, const std::string &accepted, const std::string &extra,
                         std::string_view message) {
    CHECK(only(world(build(accepted)), Category::ProfileLimit).empty());
    const auto issues = only(world(build(accepted + extra)), Category::ProfileLimit);
    REQUIRE(issues.size() == 1);
    CHECK(bare(issues.front().message) == message);
  };
  const auto control = [](const std::string &points) {
    return "<CoordinateDouble containerField='controlPoint' point='" + points + "'/>";
  };
  const auto points = repeat("0 0 0 ", 1500);
  const auto shape = [&](const std::string &tag, const std::string &attribute, const std::string &value,
                         const std::string &net) {
    return "<" + tag + " " + attribute + "='" + value + "'>" + control(net) + "</" + tag + ">";
  };
  for (const std::string type : {"NurbsCurve", "NurbsPatchSurface", "NurbsTrimmedSurface"}) {
    CAPTURE(type);
    check([&](const auto &net) { return shape(type, "weight", "", net); }, points, "0 0 0 ",
          type + ".controlPoint allows at most 1,500 points in Full");
    check([&](const auto &weights) { return shape(type, "weight", weights, points); },
          repeat("1 ", 1500), "1 ", type + ".weight allows at most 1,500 values in Full");
  }
  check([&](const auto &knots) {
    return "<NurbsCurve order='30' knot='" + knots + "'>" + control(points) + "</NurbsCurve>";
  }, repeat("0 ", 1530), "0 ", "NurbsCurve.knot allows at most 1,530 values in Full");
  check([&](const auto &knots) {
    return "<NurbsPatchSurface uDimension='750' vDimension='2' uOrder='30' vOrder='2' uKnot='" +
        knots + "'>" + control(points) + "</NurbsPatchSurface>";
  }, repeat("0 ", 1000), "0 ", "NurbsPatchSurface.uKnot allows at most 1,000 values in Full");
  check([](const auto &dimensions) {
    return "<NurbsPatchSurface " + dimensions + "/>";
  }, "uDimension='50'", " vDimension='31'",
     "NurbsPatchSurface.controlPoint allows at most 1,500 points in Full");
  check([&](const auto &uv) {
    return "<NurbsPatchSurface><NurbsTextureCoordinate containerField='texCoord' controlPoint='" +
        uv + "'/></NurbsPatchSurface>";
  }, repeat("0 0 ", 1500), "0 0 ", "NurbsTextureCoordinate.controlPoint allows at most 1,500 points in Full");

  const auto viaIs = parse(("<X3D profile='Full' version='4.0'><Scene>"
      "<ProtoDeclare name='Curve'><ProtoInterface>"
      "<field name='points' accessType='initializeOnly' type='SFNode'/>"
      "</ProtoInterface><ProtoBody><Shape><NurbsCurve><IS>"
      "<connect nodeField='controlPoint' protoField='points'/></IS></NurbsCurve></Shape>"
      "</ProtoBody></ProtoDeclare><ProtoInstance name='Curve'><fieldValue name='points'>"
      "<CoordinateDouble point='" + points + "0 0 0'/>"
      "</fieldValue></ProtoInstance></Scene></X3D>").c_str());
  const auto issues = only(viaIs, Category::ProfileLimit);
  REQUIRE(issues.size() == 1);
  CHECK(bare(issues.front().message) == "NurbsCurve.controlPoint allows at most 1,500 points in Full");
}

TEST_CASE("Full profile extracts NURBS geometry and texture coordinates at order 30") {
  const auto extract = [](const std::string &geometry) {
    auto doc = parse(("<X3D profile='Full' version='4.0'><Scene><Shape>" + geometry +
                      "</Shape></Scene></X3D>").c_str());
    const auto validation = sdk::validate(doc);
    std::string diagnostics;
    for (const auto &issue : validation.diagnostics) diagnostics += issue.message + "\n";
    REQUIRE_MESSAGE(validation.valid(), diagnostics);
    auto session = sdk::RuntimeSession::create(std::move(doc));
    const auto delta = session->fullSnapshot();
    REQUIRE(delta.added.size() == 1);
    const auto mesh = session->extractor().item(delta.added.front()).mesh;
    REQUIRE(mesh);
    CHECK_FALSE(mesh->positions.empty());
    return mesh;
  };

  std::string curvePoints;
  std::string curveWeights;
  std::string knots;
  for (int i = 0; i < 1500; ++i) {
    curvePoints += std::to_string(i) + " 0 0 ";
    curveWeights += "1 ";
  }
  for (int i = 0; i < 30; ++i) knots += "0 ";
  for (int i = 1; i <= 1470; ++i) knots += std::to_string(i) + " ";
  for (int i = 0; i < 30; ++i) knots += "1471 ";
  const auto curve = extract("<NurbsCurve order='30' tessellation='30' weight='" + curveWeights +
      "' knot='" + knots + "'><Coordinate containerField='controlPoint' point='" + curvePoints +
      "'/></NurbsCurve>");
  REQUIRE_FALSE(curve->positions.empty());
  CHECK(curve->positions.front().x == doctest::Approx(0));
  CHECK(curve->positions.back().x == doctest::Approx(1499));

  std::string grid;
  std::string uv;
  for (int v = 0; v < 30; ++v) {
    for (int u = 0; u < 50; ++u) {
      grid += std::to_string(u) + " " + std::to_string(v) + " 0 ";
      uv += std::to_string((49 - u) / 49.0) + " " + std::to_string(v / 29.0) + " ";
    }
  }
  const std::string dimensions = " uOrder='30' vOrder='30' uDimension='50' vDimension='30'";
  const auto texture = "<NurbsTextureCoordinate containerField='texCoord'" + dimensions +
      " controlPoint='" + uv + "' weight='" + curveWeights + "'/>";
  for (const std::string type : {"NurbsPatchSurface", "NurbsTrimmedSurface"}) {
    CAPTURE(type);
    const auto mesh = extract("<" + type + dimensions + " uTessellation='30' vTessellation='30' weight='" +
        curveWeights + "'><Coordinate containerField='controlPoint' point='" + grid + "'/>" +
        texture + "</" + type + ">");
    REQUIRE(mesh->texcoords.size() == mesh->positions.size());
    const auto last = std::ranges::max_element(mesh->positions, {}, &x3d::core::SFVec3f::x);
    REQUIRE(last != mesh->positions.end());
    CHECK(last->x == doctest::Approx(49));
    const auto index = static_cast<std::size_t>(last - mesh->positions.begin());
    CHECK(mesh->texcoords[index].x == doctest::Approx(0));
  }

  const auto contourPoints = [] {
    std::string points;
    const auto addPoint = [&](double u, double v) {
      points += std::to_string(u) + " " + std::to_string(v) + " ";
    };
    for (int i = 0; i < 375; ++i) addPoint(0.125 + 0.75 * i / 375, 0.125);
    for (int i = 0; i < 375; ++i) addPoint(0.875, 0.125 + 0.75 * i / 375);
    for (int i = 0; i < 375; ++i) addPoint(0.875 - 0.75 * i / 375, 0.875);
    for (int i = 0; i < 374; ++i) addPoint(0.125, 0.875 - 0.75 * i / 374);
    addPoint(0.125, 0.125);
    return points;
  };
  const auto trimmed = extract("<NurbsTrimmedSurface" + dimensions +
      " uTessellation='30' vTessellation='30'><Coordinate containerField='controlPoint' point='" +
      grid + "'/><Contour2D><ContourPolyline2D controlPoint='" + contourPoints() +
      "'/></Contour2D></NurbsTrimmedSurface>");
  REQUIRE_FALSE(trimmed->positions.empty());
  CHECK(std::ranges::all_of(trimmed->positions, [](const auto &p) { return p.x > 0 && p.x < 49; }));

  std::string profile;
  std::string path2D;
  std::string path3D;
  for (int i = 0; i < 30; ++i) {
    profile += "1 " + std::to_string(i) + " ";
    path2D += "1 " + std::to_string(i) + " ";
    path3D += std::to_string(i) + " 0 0 ";
  }
  const auto twoDimensional = [](const std::string &field, const std::string &points) {
    return "<NurbsCurve2D containerField='" + field + "' order='30' tessellation='30' controlPoint='" +
        points + "'/>";
  };
  const auto swept = extract("<NurbsSweptSurface>" + twoDimensional("crossSectionCurve", profile) +
      "<NurbsCurve containerField='trajectoryCurve' order='30' tessellation='30'>"
      "<Coordinate containerField='controlPoint' point='" + path3D + "'/></NurbsCurve></NurbsSweptSurface>");
  CHECK(swept->indices.size() == 30 * 30 * 6);
  const auto swung = extract("<NurbsSwungSurface>" + twoDimensional("profileCurve", profile) +
      twoDimensional("trajectoryCurve", path2D) + "</NurbsSwungSurface>");
  CHECK(swung->indices.size() == 30 * 30 * 6);
}

TEST_CASE("Full profile validates vertex matrix arrays supplied directly and through IS") {
  const auto mesh = [](const std::string &attribute) {
    return "<Shape><TriangleSet>" + attribute + "</TriangleSet></Shape>";
  };
  const auto document = [](const std::string &content, std::string_view edition = "4.0") {
    return parse(("<X3D version='" + std::string(edition) + "' profile='Full'><Scene>" +
                  content + "</Scene></X3D>").c_str());
  };
  for (const std::string dimension : {"3", "4"}) {
    CAPTURE(dimension);
    const auto node = "Matrix" + dimension + "VertexAttribute";
    const auto type = "MFMatrix" + dimension + "f";
    const std::string_view value = dimension == "3"
        ? "1 0 0 0 1 0 0 0 1 " : "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1 ";
    std::string values;
    const auto authored = [&](std::string_view payload) {
      return mesh("<" + node + " name='basis' value='" + std::string(payload) + "'/>");
    };
    for (int i = 0; i < 257; ++i) values += value;
    CHECK(only(document(authored(std::string_view(values).substr(0, 256 * value.size()))),
               Category::ProfileLimit).empty());
    const auto direct = authored(values);
    const auto viaIs = "<ProtoDeclare name='Mesh'><ProtoInterface>"
        "<field name='basis' accessType='initializeOnly' type='" + type + "'/>"
        "</ProtoInterface><ProtoBody>" +
        mesh("<" + node + " name='basis'><IS>"
             "<connect nodeField='value' protoField='basis'/></IS></" + node + ">") +
        "</ProtoBody></ProtoDeclare><ProtoInstance name='Mesh'>"
        "<fieldValue name='basis' value='" + values + "'/></ProtoInstance>";
    const auto message = node + ".value allows at most 256 values in Full";
    for (const auto &content : {direct, viaIs}) {
      const auto issues = only(document(content), Category::ProfileLimit);
      REQUIRE(issues.size() == 1);
      CHECK(bare(issues.front().message) == message);
    }
    CHECK(only(document(direct, "3.3"), Category::ProfileLimit).empty());

    const auto inlineDoc = sdk::parseDocument(
        R"(<X3D version='4.0' profile='Full'><Scene><Inline url='"matrices.x3d"'/></Scene></X3D>)",
        sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
          auto child = document(direct);
          return std::make_shared<sdk::Scene>(std::move(child.scene));
        });
    REQUIRE(inlineDoc.scene.expandedInlineScenes.size() == 1);
    const auto issues = only(inlineDoc, Category::ProfileLimit);
    REQUIRE(issues.size() == 1);
    CHECK(bare(issues.front().message) == message);
  }
}

TEST_CASE("Full profile extracts the last of 16000 authored grid heights") {
  std::string values;
  for (int i = 0; i < 15999; ++i) values += "0 ";
  values += "10";
  for (const std::string type : {"ElevationGrid", "GeoElevationGrid"}) {
    CAPTURE(type);
    const bool geographic = type == "GeoElevationGrid";
    const auto placement = geographic
        ? " xSpacing='0.00001' zSpacing='0.00001'><GeoOrigin rotateYUp='true'/></GeoElevationGrid>"
        : "/>";
    auto doc = parse(("<X3D profile='Full' version='4.0'><Scene><Shape><" + type +
        " xDimension='128' zDimension='125' height='" + values + "'" + placement +
        "</Shape></Scene></X3D>").c_str());
    CHECK(sdk::validate(doc).valid());
    auto session = sdk::RuntimeSession::create(std::move(doc));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
    REQUIRE(mesh);
    CHECK(mesh->indices.size() == 127 * 124 * 6);
    REQUIRE(mesh->latticeIndex.size() == mesh->positions.size());
    const auto tail = std::ranges::find(mesh->latticeIndex, 15999);
    REQUIRE(tail != mesh->latticeIndex.end());
    const auto vertex = static_cast<std::size_t>(tail - mesh->latticeIndex.begin());
    CHECK(mesh->positions[vertex].y == doctest::Approx(10.0f).epsilon(0.01));
  }
}

TEST_CASE("validate rejects reversed Disk2D radii") {
  const auto doc = parse(
      R"(<X3D version='4.0'><Scene><Shape><Disk2D innerRadius='1' outerRadius='1'/></Shape>)"
      R"(<Shape><Disk2D innerRadius='2' outerRadius='1'/></Shape></Scene></X3D>)");
  const auto issues = only(doc, Category::Range);
  REQUIRE(issues.size() == 1);
  CHECK(bare(issues.front().message) == "Disk2D.innerRadius must not exceed outerRadius");
}

TEST_CASE("validate checks FloatVertexAttribute tuple lengths") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><Shape><TriangleSet>)"
      R"(<FloatVertexAttribute name='valid' numComponents='2' value='1 2 3 4'/>)"
      R"(<FloatVertexAttribute name='empty' numComponents='3' value=''/>)"
      R"(<FloatVertexAttribute name='incomplete' numComponents='3' value='1 2 3 4'/>)"
      R"(</TriangleSet></Shape></Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().severity == Severity::Error);
  CHECK(bare(issues.front().message) == "FloatVertexAttribute.value length must be a multiple of numComponents");
}

TEST_CASE("validate checks ElevationGrid height cardinality") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><Shape><ElevationGrid/></Shape>)"
      R"(<Shape><ElevationGrid xDimension='1' zDimension='2' height='2 3'/></Shape>)"
      R"(<Shape><ElevationGrid xDimension='2' zDimension='2' height='0 1 2'/></Shape>)"
      R"(<Shape><ElevationGrid xDimension='2' zDimension='2' height='0 1 2 3 4'/></Shape>)"
      R"(<Shape><ElevationGrid xDimension='2147483647' zDimension='2147483647'/></Shape>)"
      R"(</Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 3);
  for (const auto &issue : issues) {
    CHECK(issue.severity == Severity::Error);
    CHECK(issue.message.starts_with("ElevationGrid.height requires xDimension × zDimension values: "));
  }
}

TEST_CASE("validate checks GeoElevationGrid height cardinality") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><Shape><GeoElevationGrid/></Shape>)"
      R"(<Shape><GeoElevationGrid xDimension='2' zDimension='2' height='0 1 2 3'/></Shape>)"
      R"(<Shape><GeoElevationGrid xDimension='2' zDimension='2' height='0 1 2'/></Shape>)"
      R"(</Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().severity == Severity::Error);
  CHECK(bare(issues.front().message) == "GeoElevationGrid.height requires xDimension × zDimension values: 4, got 3");
}

TEST_CASE("validate checks minimum line, fan and strip counts") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene>)"
      R"(<Shape><LineSet vertexCount='2 1'/></Shape>)"
      R"(<Shape><TriangleFanSet fanCount='3 2'/></Shape>)"
      R"(<Shape><TriangleStripSet stripCount='0 3'/></Shape>)"
      R"(<Shape><LineSet vertexCount='2 3'/></Shape>)"
      R"(<Shape><TriangleFanSet fanCount='3 4'/></Shape>)"
      R"(<Shape><TriangleStripSet stripCount='3 4'/></Shape>)"
      R"(</Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 3);
  CHECK(std::ranges::all_of(issues, [](const auto &issue) { return issue.severity == Severity::Error; }));
  for (const std::string_view expected : {"LineSet.vertexCount requires each count to be at least 2",
                                         "TriangleFanSet.fanCount requires each count to be at least 3",
                                         "TriangleStripSet.stripCount requires each count to be at least 3"})
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) { return bare(issue.message) == expected; }));
}

TEST_CASE("validate reports vertex counts that ask for more points than coord has") {
  const auto issues = [](const std::string &nodes) {
    return only(parse(("<X3D version='4.0' profile='Full'><Scene>" + nodes + "</Scene></X3D>").c_str()), Category::Value);
  };
  const std::string two = "<Coordinate DEF='P' point='0 0 0 1 0 0'/>";
  const auto shape = [](const std::string &geometry, const std::string &coord) {
    const auto name = geometry.substr(0, geometry.find(' '));
    return "<Shape><" + geometry + ">" + coord + "</" + name + "></Shape>";
  };
  for (const auto &[geometry, coord, message] : {
           std::tuple{"LineSet vertexCount='3'", two, "LineSet.vertexCount asks for 3 vertices, but its coord has 2 point(s)"},
           std::tuple{"TriangleFanSet fanCount='3 3'", std::string("<CoordinateDouble point='0 0 0 1 0 0 0 1 0'/>"),
                      "TriangleFanSet.fanCount asks for 6 vertices, but its coord has 3 point(s)"},
           std::tuple{"TriangleStripSet stripCount='2147483647 2147483647 2147483647'", two,
                      "TriangleStripSet.stripCount asks for 6442450941 vertices, but its coord has 2 point(s)"}}) {
    const auto found = issues(shape(geometry, coord));
    REQUIRE(found.size() == 1);
    CHECK(bare(found.front().message) == message); // names the node type
    CHECK(found.front().severity == Severity::Error);
  }
  CHECK(issues(shape("LineSet vertexCount='2'", two)).empty());
  CHECK(issues(shape("LineSet vertexCount='2'", "<Coordinate point='0 0 0 1 0 0 2 0 0'/>")).empty());
  // Points can arrive after the document is read.
  CHECK(issues(shape("LineSet vertexCount='3'", "")).empty());
  CHECK(issues(shape("LineSet vertexCount='3'", "<Coordinate/>")).empty());
  CHECK(issues(shape("LineSet vertexCount='3'", two) +
               "<CoordinateInterpolator DEF='Move' key='0' keyValue='0 0 0 1 0 0 2 0 0'/>"
               "<ROUTE fromNode='Move' fromField='value_changed' toNode='P' toField='point'/>").empty());
}

TEST_CASE("validate enforces geometry index and primitive limits by profile") {
  const auto repeat = [](std::string_view value, int count) {
    std::string list;
    list.reserve(value.size() * count);
    for (int i = 0; i < count; ++i) list += value;
    return list;
  };
  const auto issues = [](std::string_view profile, std::string_view node, const std::string &attributes) {
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) + "'><Scene><Shape><" +
        std::string(node) + " " + attributes + "/></Shape></Scene></X3D>";
    return only(parse(xml.c_str()), Category::ProfileLimit);
  };
  const auto has = [](const auto &diagnostics, std::string_view text) {
    return std::ranges::any_of(diagnostics, [&](const auto &d) {
      return d.message.find(text) != std::string::npos;
    });
  };

  const auto lineIndices = repeat("0 1 2 ", 5000);
  const auto fanAtLimit = repeat("0 1 2 -1 ", 3749) + "0 1 2 3";
  const auto longStrip = repeat("0 1 2 ", 1667);
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    CHECK(issues(profile, "LineSet", "vertexCount='7500 7500'").empty());
    CHECK(has(issues(profile, "LineSet", "vertexCount='7500 7501'"), ".vertexCount allows at most 15,000 vertices"));
    CHECK(issues(profile, "IndexedLineSet", "coordIndex='" + lineIndices + "' colorIndex='" + lineIndices + "'").empty());
    const auto over = issues(profile, "IndexedLineSet",
        "coordIndex='" + lineIndices + "-1' colorIndex='" + lineIndices + "0'");
    REQUIRE(over.size() == 2);
    CHECK(has(over, ".coordIndex allows at most 15,000 index entries"));
    CHECK(has(over, ".colorIndex allows at most 15,000 index entries"));
    CHECK(issues(profile, "IndexedTriangleSet", "index='" + lineIndices + "'").empty());
    const auto triangles = issues(profile, "IndexedTriangleSet", "index='" + lineIndices + "0 1 2'");
    if (profile == "MPEG4Interactive") {
      CHECK(triangles.empty());
      continue;
    }
    CHECK(has(triangles, "15,000 index entries"));
    CHECK(has(triangles, "5,000 faces") ==
        (profile != "Immersive" && profile != "Full"));

    for (const auto *node : {"IndexedTriangleFanSet", "IndexedTriangleStripSet"}) {
      CAPTURE(node);
      CHECK(issues(profile, node, "index='" + fanAtLimit + "'").empty());
      const auto overIndex = issues(profile, node, "index='" + fanAtLimit + " -1'");
      REQUIRE(overIndex.size() == 1);
      CHECK(has(overIndex, "15,000 index entries"));
      const auto faces = issues(profile, node, "index='" + longStrip + " 0 1'");
      if (profile == "Immersive" || profile == "Full") {
        CHECK(faces.empty());
      } else {
        REQUIRE(faces.size() == 1);
        CHECK(has(faces, "5,000 faces"));
      }
    }
  }
}

TEST_CASE("validate counts authored triangles across complete groups and their runs") {
  const auto issues = [](std::string_view profile, const std::string &mesh) {
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><Shape>" + mesh + "</Shape></Scene></X3D>";
    return only(parse(xml.c_str()), Category::ProfileLimit);
  };
  const auto coords = [](int count, std::string_view tuple) {
    std::string values;
    for (int i = 0; i < count; ++i) values += tuple;
    return values;
  };
  for (const std::string_view profile : {"Interchange", "Interactive", "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const auto &unboundPair : {std::pair{"TriangleFanSet", "fanCount"},
                                       std::pair{"TriangleStripSet", "stripCount"}}) {
      // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
      const auto &node = unboundPair.first;
      const auto &field = unboundPair.second;
      const auto source = [&](const char *counts) {
        return "<" + std::string(node) + " " + field + "='" + counts + "'/>";
      };
      CHECK(issues(profile, source("5002 5002 5002")).empty());
      const auto longRun = issues(profile, source("5003"));
      REQUIRE(longRun.size() == 1);
      CHECK(longRun.front().message.find("5,000 triangles per run") != std::string::npos);
      const auto manyRuns = issues(profile, source("5002 5002 5002 3"));
      REQUIRE(manyRuns.size() == 1);
      CHECK(manyRuns.front().message.find("15,000 triangles in total") != std::string::npos);
    }
    // A partial final group contributes no triangle.
    const auto mesh = [&](int count) {
      return "<TriangleSet><Coordinate point='" + coords(count, "0 0 0 ") + "'/></TriangleSet>";
    };
    CHECK(issues(profile, mesh(45000)).empty());
    CHECK(issues(profile, mesh(45002)).empty());
    const auto over = issues(profile, mesh(45003));
    REQUIRE(over.size() == 1);
    CHECK(over.front().message.find("15,000 triangles") != std::string::npos);
  }
  for (const std::string_view profile : {"Immersive", "Full"}) {
    CAPTURE(profile);
    for (const auto *node : {"TriangleFanSet", "TriangleSet", "TriangleStripSet"}) {
      const auto mesh = [&](int count) {
        return "<" + std::string(node) + "><Coordinate point='" + coords(count, "0 0 0 ") +
            "'/></" + node + ">";
      };
      CHECK(issues(profile, mesh(15000)).empty());
      const auto over = issues(profile, mesh(15001));
      CHECK(std::ranges::any_of(over, [&](const auto &d) {
        return d.message.starts_with(std::string(node) + ".coord");
      }));
    }
    const auto mesh2d = [&](int count) {
      return "<TriangleSet2D vertices='" + coords(count, "0 0 ") + "'/>";
    };
    CHECK(issues(profile, mesh2d(15000)).empty());
    REQUIRE(issues(profile, mesh2d(15001)).size() == 1);
  }
}

TEST_CASE("profile index limits apply to every IndexedFaceSet array and each source scope") {
  const auto face = [](std::size_t count) {
    std::string array;
    for (std::size_t i = 0; i < count; ++i) array += "0 ";
    return "<Shape><IndexedFaceSet colorIndex='" + array + "' normalIndex='" + array +
        "' texCoordIndex='" + array + "'/></Shape>";
  };
  const auto scene = [&](std::string_view profile, const std::string &body) {
    return parse(("<X3D version='4.0' profile='" + std::string(profile) + "'><Scene>" + body +
        "</Scene></X3D>").c_str());
  };
  CHECK(only(scene("Interchange", face(65534)), Category::ProfileLimit).empty());
  CHECK(only(scene("Interchange", face(65535)), Category::ProfileLimit).size() == 3);
  for (const std::string_view profile : {"Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    const auto proto = [](const std::string &body) {
      return "<ProtoDeclare name='Example'><ProtoBody>" + body +
          "</ProtoBody></ProtoDeclare>";
    };
    CHECK(only(scene(profile, proto(face(14999))), Category::ProfileLimit).empty());
    CHECK(only(scene(profile, proto(face(15000))), Category::ProfileLimit).size() == 3);
    std::string indices;
    for (int i = 0; i < 3750; ++i) indices += "0 1 2 -1 ";
    const auto oversized = only(scene(profile, proto(
        "<Shape><IndexedFaceSet coordIndex='" + indices + "'/></Shape>")), Category::ProfileLimit);
    REQUIRE(oversized.size() == 1);
    CHECK(bare(oversized.front().message).ends_with("fewer than 15,000 coordIndex entries"));
  }
  const auto inlined = sdk::parseDocument(
      R"(<X3D version='4.0' profile='Full'><Scene><Inline url='"limit.x3d"'/></Scene></X3D>)",
      sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
        auto child = scene("Full", face(15000));
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(inlined.scene.expandedInlineScenes.size() == 1);
  CHECK(only(inlined, Category::ProfileLimit).size() == 3);
}

TEST_CASE("Interchange-family profiles validate IndexedFaceSet file limits") {
  const auto mesh = [](const std::string &profile, const std::string &indices) {
    const std::string xml = "<X3D version='4.0' profile='" + profile + "'><Scene>"
        "<Shape><IndexedFaceSet coordIndex='" + indices + "'/></Shape></Scene></X3D>";
    return parse(xml.c_str());
  };
  const auto profileValues = [](const auto &doc) {
    auto issues = only(doc, Category::Value);
    std::erase_if(issues, [](const auto &issue) {
      return !issue.message.starts_with("IndexedFaceSet profile ");
    });
    return issues;
  };
  for (const std::string profile : {"Interchange", "Interactive", "MPEG4Interactive"}) {
    CAPTURE(profile);
    CHECK(only(mesh(profile, "0 1 2 3 4 5 6 7 8 9 -1"), Category::ProfileLimit).empty());
    CHECK(profileValues(mesh(profile, "0 1 2 3 4 5 6 7 8 9 -1")).empty());

    const auto oversized = only(mesh(profile, "0 1 2 3 4 5 6 7 8 9 10 -1"), Category::ProfileLimit);
    REQUIRE(oversized.size() == 1);
    CHECK(bare(oversized.front().message).ends_with("at most 10 vertices per face"));

    const auto malformed = profileValues(mesh(profile, "0 1 0 -1 0 1 2"));
    REQUIRE(malformed.size() == 2);
    CHECK(bare(malformed[0].message).ends_with("last face to end with -1"));
    CHECK(bare(malformed[1].message).ends_with("no repeated coordIndex"));
  }
  CHECK(profileValues(mesh("Full", "0 1 0 -1 0 1 2")).empty());

  std::string faces;
  for (int i = 0; i < 5000; ++i) faces += "0 1 2 -1 ";
  CHECK(only(mesh("Interchange", faces), Category::ProfileLimit).empty());
  faces += "0 1 2 -1 ";
  const auto tooManyFaces = only(mesh("Interchange", faces), Category::ProfileLimit);
  REQUIRE(tooManyFaces.size() == 1);
  CHECK(bare(tooManyFaces.front().message).ends_with("at most 5,000 faces"));

  faces.clear();
  for (int i = 0; i < 16383; ++i) faces += "0 1 2 -1 ";
  faces += "0 1 2";
  const auto tooManyIndices = only(mesh("Interchange", faces), Category::ProfileLimit);
  REQUIRE(tooManyIndices.size() == 2);
  CHECK(bare(tooManyIndices.front().message).ends_with("fewer than 65,535 coordIndex entries"));
}

TEST_CASE("Geometry3D level 2 validates complete and well-defined IndexedFaceSet faces") {
  const auto mesh = [](std::string_view profile, std::string_view head,
                       const char *indices, const char *points) {
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) + "'>" +
        std::string(head) + "<Scene><Shape><IndexedFaceSet coordIndex='" +
        indices + "'><Coordinate point='" + points +
        "'/></IndexedFaceSet></Shape></Scene></X3D>";
    return parse(xml.c_str());
  };
  const std::string prerequisites =
      "<head><component name='Grouping' level='1'/><component name='Rendering' level='1'/>"
      "<component name='Shape' level='1'/><component name='Geometry3D' level='2'/></head>";
  const char *quad = "0 0 0 2 0 0 2 2 0 0 2 0";
  struct Case {
    const char *indices;
    const char *points;
    std::string_view message;
  };
  for (const auto &c : {
      Case{"0 1 2 3", quad, "last face to end with -1"},
      Case{"0 1 -1", quad, "three non-coincident vertices"},
      Case{"0 1 2 1 3 -1", quad, "no repeated coordIndex"},
      Case{"0 1 2 3 -1", "0 0 0 2 0 0 2 0 0 0 0 0", "three non-coincident vertices"},
      Case{"0 1 2 3 -1", "0 0 0 2 0 0 2 2 0 0 2 1", "planar polygon"},
      Case{"0 2 1 3 -1", quad, "non-self-intersecting"},
      Case{"0 1 2 3 4 -1", "0 0 0 2 0 0 2 2 0 1 0 0 0 2 0", "non-self-intersecting"},
      Case{"0 1 2 4 -1", quad, "missing coordinate"},
  }) {
    CAPTURE(c.indices);
    CAPTURE(c.points);
    for (const auto &doc : {
        mesh("Interchange", "", c.indices, c.points),
        mesh("Core", prerequisites, c.indices, c.points),
        mesh("MedicalInterchange", "", c.indices, c.points),
    }) {
      const auto issues = only(doc, Category::Value);
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.severity == Severity::Error && issue.message.find(c.message) != std::string::npos;
      }));
    }
  }
  CHECK(sdk::validate(mesh("Core", prerequisites, "0 1 2 3 -1", quad)).valid());
  CHECK(sdk::validate(mesh("Full", "", "0 1 2 3", quad)).valid());
  // An oblique plane with distinct coordinates at large translation.
  CHECK(sdk::validate(mesh("Interchange", "", "0 1 2 3 -1",
      "10000000 10000000 10000000 10000002 10000000 10000002 "
      "10000002 10000002 10000004 10000000 10000002 10000002")).valid());
  // A small face away from the origin, flat but for the rounding of its floats.
  CHECK(sdk::validate(mesh("Interchange", "", "0 1 2 3 -1",
      "0.1507371 1.07 -0.1156647 0.1343503 1.07 -0.1343503 "
      "0.0777817 0.98 -0.0777817 0.0872689 0.98 -0.0669638")).valid());
  // The same face with one corner a hundredth of its size off the plane.
  CHECK_FALSE(sdk::validate(mesh("Interchange", "", "0 1 2 3 -1",
      "0.1507371 1.071 -0.1156647 0.1343503 1.07 -0.1343503 "
      "0.0777817 0.98 -0.0777817 0.0872689 0.98 -0.0669638")).valid());
  // The coordinates that say how far a corner is off are exact here, however far away the face is.
  CHECK_FALSE(sdk::validate(mesh("Interchange", "", "0 1 2 3 -1",
      "500000 0 0 500001 0 0 500001 0 1 500000 0.2 1")).valid());
  // Adjacent edges may meet and a straight run may have intermediate vertices.
  CHECK(sdk::validate(mesh("Interchange", "", "0 1 2 3 4 -1",
      "0 0 0 1 0 0 2 0 0 2 2 0 0 2 0")).valid());
}

TEST_CASE("Restricted IndexedFaceSet checks use coordinate precision and Inline declarations") {
  const auto precise = parse(R"(<X3D version='4.0' profile='Interchange'><Scene>
    <Shape><IndexedFaceSet coordIndex='0 1 2 3 -1'>
      <CoordinateDouble point='1000000000 1000000000 0 1000000001 1000000000 0
        1000000001 1000000001 0 1000000000 1000000001 0'/>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  CHECK(sdk::validate(precise).valid());
  const auto geo = parse(R"(<X3D version='4.0' profile='Interchange'>
    <head><component name='Geospatial' level='1'/></head><Scene>
      <Shape><IndexedFaceSet coordIndex='0 1 2 3 -1'><GeoCoordinate geoSystem='"GC"'
        point='6378000 0 0 6378000 1 0 6378000 1 1 6378000 0 1'/>
      </IndexedFaceSet></Shape>
    </Scene></X3D>)");
  CHECK(only(geo, Category::Value).empty());
  const auto inlineDoc = sdk::parseDocument(
      R"(<X3D version='4.0' profile='Full'><Scene><Inline url='"level2.x3d"'/></Scene></X3D>)",
      sdk::Encoding::XML, "", {}, [](const auto &, const auto &) {
        auto child = parse(R"(<X3D version='4.0' profile='Interchange'><Scene>
          <Shape><IndexedFaceSet coordIndex='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/>
          </IndexedFaceSet></Shape></Scene></X3D>)");
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(inlineDoc.scene.expandedInlineScenes.size() == 1);
  const auto issues = only(inlineDoc, Category::Value);
  REQUIRE(issues.size() == 1);
  CHECK(bare(issues.front().message).ends_with("last face to end with -1"));
}

TEST_CASE("Full IndexedFaceSet validates authored faces across encodings") {
  const auto doc = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><IndexedFaceSet coordIndex='0 1 2 3'><Coordinate point='0 0 0 2 0 0 2 2 0 0 2 1'/>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 2 1 3'><Coordinate point='0 0 0 2 0 0 2 2 0 0 2 0'/>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 1 2'><Coordinate point='0 0 0 0 0 0 2 0 0'/>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 1 5'><CoordinateDouble point='0 0 0 2 0 0 0 2 0'/>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 1 2'/></Shape>
    <Shape><IndexedFaceSet convex='false' coordIndex='0 1 2 3 4'>
      <Coordinate point='0 0 0 2 0 0 1 1 0 2 2 0 0 2 0'/>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  sdk::ValidateOptions options;
  options.profile = false;
  for (const auto &encoded : {sdk::XmlWriter().writeDocument(doc),
                              sdk::VrmlWriter().writeDocument(doc),
                              sdk::JsonWriter().writeDocument(doc)}) {
    auto diagnostics = sdk::validate(sdk::parseDocument(encoded), options).diagnostics;
    std::erase_if(diagnostics, [](const auto &issue) { return issue.category != Category::Value; });
    REQUIRE(diagnostics.size() == 5);
    for (const auto *message : {"planar polygon", "non-self-intersecting", "three non-coincident vertices"})
      CHECK(std::ranges::count_if(diagnostics, [&](const auto &issue) {
        return issue.message.find(message) != std::string::npos;
      }) == 1);
    CHECK(std::ranges::count_if(diagnostics, [](const auto &issue) {
      return issue.message.find("missing coordinate: index ") != std::string::npos;
    }) == 2);
  }
}

TEST_CASE("IndexedFaceSet validates parallel and implicit attribute indices") {
  const auto mesh = [](std::string_view fields, std::string_view attributes) {
    const auto xml = std::string("<X3D version='4.0' profile='Full'><Scene><Shape>") +
        "<IndexedFaceSet coordIndex='0 1 2 -1 0 2 3' " + std::string(fields) + ">" +
        "<Coordinate point='0 0 0 2 0 0 2 2 0 0 2 0'/>" +
        std::string(attributes) + "</IndexedFaceSet></Shape></Scene></X3D>";
    return parse(xml.c_str());
  };
  const auto check = [&](std::string_view fields, std::string_view nodes,
                         std::initializer_list<std::string_view> errors) {
    const auto issues = only(mesh(fields, nodes), Category::Value);
    REQUIRE(issues.size() == errors.size());
    for (const auto field : errors)
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.message.starts_with("IndexedFaceSet." + std::string(field) + " ");
      }));
  };
  check("colorPerVertex='false' normalPerVertex='false'",
        "<ColorRGBA color='1 0 0 1 0 1 0 1'/><Normal vector='0 0 1 0 0 1'/>", {});
  check("colorPerVertex='false' colorIndex='1 0 1' normalPerVertex='false' normalIndex='0 0'",
        "<Color color='1 0 0 0 1 0'/><Normal vector='0 0 1'/>", {});
  check("colorIndex='0 1 2 -1 2 1 0 2' normalIndex='0 0 0 -1 0 0 0' texCoordIndex='0 1 2 -1 2 1 0'",
        "<Color color='1 0 0 0 1 0 0 0 1'/><Normal vector='0 0 1'/>"
        "<TextureCoordinate3D point='0 0 0 1 0 0 0 1 0'/>", {});
  check("colorPerVertex='false' colorIndex='0 -1' normalPerVertex='false' normalIndex='0'",
        "<Color color='1 0 0'/><Normal vector='0 0 1'/>", {"colorIndex", "normalIndex"});
  check("colorIndex='0 1 -1 0 0 0 0' normalIndex='0 0 0 -1 1 0 0' texCoordIndex='0 1'",
        "<Color color='1 0 0 0 1 0'/><Normal vector='0 0 1'/>"
        "<TextureCoordinate point='0 0 1 0'/>", {"colorIndex", "normal", "texCoordIndex"});
  check("", "<ColorRGBA color='1 0 0 1 0 1 0 1 0 0 1 1'/><Normal vector='0 0 1'/>"
        "<MultiTextureCoordinate><TextureCoordinateGenerator/>"
        "<TextureCoordinate4D point='0 0 0 1 1 0 0 1 0 1 0 1'/>"
        "<TextureCoordinate point='0 0 1 0 1 1 0 1'/></MultiTextureCoordinate>",
        {"color", "normal", "texCoord"});
  check("", "<TextureCoordinateGenerator/>", {});
}

TEST_CASE("validate checks authored Normal vectors have unit length") {
  const auto mesh = [](const char *vectors) {
    const auto xml = std::string("<X3D version='4.0' profile='Full'><Scene>") +
        "<Shape><IndexedFaceSet coordIndex='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/>"
        "<Normal vector='" + vectors + "'/></IndexedFaceSet></Shape></Scene></X3D>";
    return parse(xml.c_str());
  };
  CHECK(sdk::validate(mesh("0 0 1 0.707107 0 0.707107 0.57735 0.57735 0.57735")).valid());
  for (const auto *invalid : {"0 0 1 0 0 0 0 0 1", "0 0 1 0.8 0.8 0 0 0 1",
                              "0 0 1 0.2 0.2 0.2 0 0 1"}) {
    CAPTURE(invalid);
    const auto diagnostics = only(mesh(invalid), Category::Value);
    REQUIRE(diagnostics.size() == 1);
    CHECK(bare(diagnostics.front().message) == "Normal.vector requires unit-length normals");
  }
}

TEST_CASE("Immersive and Full limit Extrusion crossSection points times spine points to 2,500") {
  const auto extrusion = [](const std::string &profile, int spinePoints) {
    std::string crossSection, spine;
    for (int i = 0; i < 50; ++i) crossSection += std::to_string(i) + " 0 ";
    for (int i = 0; i < spinePoints; ++i) spine += "0 " + std::to_string(i) + " 0 ";
    const std::string xml = "<X3D version='4.0' profile='" + profile + "'><Scene><Shape><Extrusion crossSection='" +
        crossSection + "' spine='" + spine + "'/></Shape></Scene></X3D>";
    return only(parse(xml.c_str()), Category::ProfileLimit);
  };
  for (const std::string profile : {"Immersive", "Full"}) {
    CAPTURE(profile);
    CHECK(extrusion(profile, 50).empty());  // 50 x 50 = 2,500
    const auto over = extrusion(profile, 51);  // 50 x 51 = 2,550
    REQUIRE(over.size() == 1);
    CHECK(bare(over.front().message) ==
          "Extrusion.crossSection allows at most 2,500 crossSection points times spine points in " + profile);
  }
}

TEST_CASE("Immersive, Full and MedicalInterchange limit IndexedFaceSet index fields") {
  const auto mesh = [](const std::string &profile, const std::string &attributes) {
    const std::string xml = "<X3D version='4.0' profile='" + profile + "'><Scene>"
        "<Shape><IndexedFaceSet " + attributes + "/></Shape></Scene></X3D>";
    return parse(xml.c_str());
  };

  std::string faces;
  for (int i = 0; i < 3748; ++i) faces += "0 1 2 -1 ";
  const std::string belowLimit = faces + "0 1 2 3 4 5 -1";
  const std::string atLimit = faces + "0 1 2 3 4 5 6 -1";
  for (const std::string profile : {"Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const std::string field : {"coordIndex", "colorIndex", "normalIndex", "texCoordIndex"}) {
      CAPTURE(field);
      CHECK(only(mesh(profile, field + "='" + belowLimit + "'"), Category::ProfileLimit).empty());
      const auto oversized = only(mesh(profile, field + "='" + atLimit + "'"), Category::ProfileLimit);
      REQUIRE(oversized.size() == 1);
      CHECK(bare(oversized.front().message).ends_with("fewer than 15,000 " + field + " entries"));
    }
    const auto longFace = only(mesh(profile, "coordIndex='0 1 2 3 4 5 6 7 8 9 10 -1'"), Category::ProfileLimit);
    REQUIRE(longFace.size() == 1);
    CHECK(bare(longFace.front().message).ends_with("at most 10 vertices per face"));

    // Tables E.3, F.3 and M.3 also cap the face count at 5,000. Below the
    // 15,000-entry index cap only short faces can reach that boundary.
    std::string shortFaces;
    for (int i = 0; i < 5000; ++i) shortFaces += "0 -1 ";
    CHECK(only(mesh(profile, "coordIndex='" + shortFaces + "'"), Category::ProfileLimit).empty());
    const auto tooManyFaces = only(mesh(profile, "coordIndex='" + shortFaces + "0 -1'"), Category::ProfileLimit);
    REQUIRE(tooManyFaces.size() == 1);
    CHECK(bare(tooManyFaces.front().message).ends_with("at most 5,000 faces"));
  }
  CHECK(only(mesh("Interchange", "coordIndex='" + atLimit + "'"), Category::ProfileLimit).empty());
}

TEST_CASE("Contour2D segments join and close (27.4.1)") {
  const auto issues = [](const std::string &segments) {
    const std::string xml = "<X3D version='4.0' profile='Full'><Scene><Shape><NurbsTrimmedSurface><Contour2D "
        "containerField='trimmingContour'>" + segments + "</Contour2D></NurbsTrimmedSurface></Shape></Scene></X3D>";
    std::vector<std::string> found;
    for (const auto &issue : only(parse(xml.c_str()), Category::Value))
      if (issue.message.starts_with("Contour2D")) found.push_back(bare(issue.message));
    return found;
  };
  const auto line = [](const std::string &points) {
    return "<ContourPolyline2D containerField='children' controlPoint='" + points + "'/>";
  };
  const auto curve = [](const std::string &points) {
    return "<NurbsCurve2D containerField='children' order='3' controlPoint='" + points + "'/>";
  };
  using Messages = std::vector<std::string>;
  CHECK(issues("").empty());
  CHECK(issues(line("")).empty());
  CHECK(issues(line("0 0 1 0 1 1 0 0")).empty());
  CHECK(issues(line("0.1 0.1 0.9 0.1") + curve("0.9 0.1 0.9 0.9 0.1 0.9") + line("0.1 0.9 0.1 0.1")).empty());
  CHECK(issues(line("0 0 1 0 1 1")) ==
        Messages{"Contour2D.children must form a closed loop: the last point must repeat the first"});
  CHECK(issues(line("0 0 1 0") + line("1 1 0 0")) ==
        Messages{"Contour2D.children segment 2 must begin where segment 1 ends"});
}

TEST_CASE("CADFace.shape levels hold single shapes (32.4.2)") {
  const auto issues = [](const std::string &shape) {
    const std::string xml = "<X3D version='4.0' profile='Full'><Scene><CADPart><CADFace>" + shape +
        "</CADFace></CADPart></Scene></X3D>";
    std::vector<std::string> found;
    for (const auto &issue : only(parse(xml.c_str()), Category::Value)) found.push_back(bare(issue.message));
    return found;
  };
  const std::string box = "<Shape><Box/></Shape>";
  using Messages = std::vector<std::string>;
  CHECK(issues("<Shape containerField='shape'><Box/></Shape>").empty());
  CHECK(issues("<LOD containerField='shape' range='5'>" + box + "<Transform>" + box + "</Transform></LOD>").empty());
  CHECK(issues("<Transform containerField='shape'><LOD range='5'>" + box + box + "</LOD></Transform>").empty());
  CHECK(issues("<LOD containerField='shape'><Group>" + box + box + "</Group></LOD>") ==
        Messages{"CADFace.shape LOD.children requires Shape or Transform, got Group"});
  CHECK(issues("<Transform containerField='shape'><Switch/></Transform>") ==
        Messages{"CADFace.shape Transform.children requires Shape, Transform or LOD, got Switch"});
}

TEST_CASE("validate names what a faulty geometry without a DEF is in") {
  const std::string bad = "<Shape><IndexedFaceSet coordIndex='0 1 9 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape>";
  const auto messages = [&](const std::string &body) {
    const auto xml = "<X3D version='4.0' profile='Full'><Scene>\n" + body + "</Scene></X3D>";
    std::vector<std::string> out;
    for (const auto &issue : only(parse(xml.c_str()), Category::Value))
      if (issue.message.find("coordIndex") != std::string::npos) out.push_back(issue.message);
    return out;
  };
  const auto ends = [&](const std::string &body, const std::string &tail) {
    const auto got = messages(body);
    CAPTURE(body);
    REQUIRE(got.size() == 1);
    CAPTURE(got.front());
    CHECK(got.front().ends_with(tail));
  };
  ends("<Transform DEF='Outer'><Transform DEF='Vase'><Group>" + bad + "</Group></Transform></Transform>", " (in DEF 'Vase', line 2)");
  ends(bad, " (line 2)");
  std::string named = bad;
  named.insert(named.find(" coordIndex"), " DEF='Mesh'");
  ends("<Transform DEF='Vase'>" + named + "</Transform>", " (DEF 'Mesh', line 2)");
  ends("<ProtoDeclare name='Lamp'><ProtoBody><Transform>" + bad + "</Transform></ProtoBody></ProtoDeclare><ProtoInstance name='Lamp' DEF='Desk'/>",
       " (in PROTO 'Lamp', line 2)");
  ends("<ProtoDeclare name='Lamp'><ProtoBody><Group><Transform DEF='Shade'>" + bad + "</Transform></Group></ProtoBody></ProtoDeclare><ProtoInstance name='Lamp'/>",
       " (in DEF 'Shade', line 2)");
  // Nodes the author gives to an instance are not in its PROTO.
  const std::string holder = "<ProtoDeclare name='Holder'><ProtoInterface><field name='kids' type='MFNode' accessType='inputOutput'/></ProtoInterface>"
      "<ProtoBody><Group><IS><connect nodeField='children' protoField='kids'/></IS></Group></ProtoBody></ProtoDeclare>";
  const auto held = [&](const std::string &def) {
    return holder + "<Transform DEF='Outer'><ProtoInstance name='Holder'" + def + "><fieldValue name='kids'>" + bad +
        "</fieldValue></ProtoInstance></Transform>";
  };
  ends(held(" DEF='H'"), " (in DEF 'H', line 2)");
  ends(held(""), " (in DEF 'Outer', line 2)");
}

TEST_SUITE_END();
