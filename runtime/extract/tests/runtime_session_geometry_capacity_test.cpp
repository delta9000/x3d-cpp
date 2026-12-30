#include "RuntimeSession.hpp"
#include "doctest/doctest.h"
#include "X3DParse.hpp"
#include "Validate.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/Group.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

TEST_SUITE_BEGIN("runtime_session_geometry_capacity");

TEST_CASE("RuntimeSession: extraction consumes 15000 routed coordinates and authored normals") {
  const auto positionRow = [](std::string_view z) {
    std::string points;
    for (int face = 0; face < 5000; ++face) {
      const auto left = std::to_string(2 * face);
      const auto right = std::to_string(2 * face + 1);
      points += left + " 0 ";
      points += z;
      points += right + " 0 ";
      points += z;
      points += left + " 1 ";
      points += z;
    }
    return points;
  };
  const auto points = positionRow("0 ");
  const auto keyValues = points + positionRow("2 ");
  std::string normals;
  for (int vertex = 1; vertex < 15000; ++vertex) normals += "0 0 1 ";
  normals += "0 0.6 0.8";
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    const std::string normalNode = profile == "MPEG4Interactive"
        ? "" : "<Normal vector='" + normals + "'/>";
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><Shape><TriangleSet><Coordinate DEF='Points' point='" + points + "'/>" +
        normalNode + "</TriangleSet></Shape><CoordinateInterpolator DEF='Motion' key='0 1' keyValue='" +
        keyValues + "'/><ROUTE fromNode='Motion' fromField='value_changed' toNode='Points' "
        "toField='set_point'/></Scene></X3D>";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(xml));
    REQUIRE(session->routes().routesAdded == 1);
    const auto motion = session->scene().resolve("Motion");
    REQUIRE(motion);
    session->context().postEvent(motion.get(), "set_fraction", SFFloat{0.5f});
    session->tick(1);
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &item = session->extractor().item(snapshot.added.front());
    REQUIRE(item.mesh);
    REQUIRE(item.mesh->positions.size() == 15000);
    CHECK(item.mesh->positions.front().z == doctest::Approx(1));
    CHECK(item.mesh->positions.back().z == doctest::Approx(1));
    if (!normalNode.empty()) {
      REQUIRE(item.mesh->normals.size() == 15000);
      CHECK(item.mesh->normals.front().z == doctest::Approx(1));
      CHECK(item.mesh->normals.back().y == doctest::Approx(0.6));
      CHECK(item.mesh->normals.back().z == doctest::Approx(0.8));
    }
  }
}

TEST_CASE("RuntimeSession: mesh extraction reaches the last geometric property at profile capacity") {
  enum class Property { Position, Color, ColorRgba, Tex2D, Tex3D, Tex4D, Fog };
  struct Case {
    std::string_view profile, type, field, tuple, tail;
    std::size_t count;
    Property property;
  };
  for (const auto &c : {
      Case{"Interchange", "Coordinate", "point", "0 0 0 ", "0 1 0", 65535, Property::Position},
      Case{"Interactive", "Coordinate", "point", "0 0 0 ", "0 1 0", 65535, Property::Position},
      Case{"MPEG4Interactive", "Coordinate", "point", "0 0 0 ", "0 1 0", 65535, Property::Position},
      Case{"MedicalInterchange", "Coordinate", "point", "0 0 0 ", "0 1 0", 65535, Property::Position},
      Case{"Immersive", "Coordinate", "point", "0 0 0 ", "0 1 0", 15000, Property::Position},
      Case{"Full", "Coordinate", "point", "0 0 0 ", "0 1 0", 15000, Property::Position},
      Case{"Full", "CoordinateDouble", "point", "0 0 0 ", "0 1 0", 15000, Property::Position},
      Case{"MedicalInterchange", "CoordinateDouble", "point", "0 0 0 ", "0 1 0", 65535, Property::Position},
      Case{"Full", "GeoCoordinate", "point", "0 0 0 ", "0 1 0", 15000, Property::Position},
      Case{"Interchange", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 65535, Property::Tex2D},
      Case{"MPEG4Interactive", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 65535, Property::Tex2D},
      Case{"Interactive", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 15000, Property::Tex2D},
      Case{"Immersive", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 15000, Property::Tex2D},
      Case{"Full", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 15000, Property::Tex2D},
      Case{"MedicalInterchange", "TextureCoordinate", "point", "0 0 ", "0.5 0.25", 65535, Property::Tex2D},
      Case{"Full", "TextureCoordinate3D", "point", "0 0 0 ", "0.5 0.25 0.125", 15000, Property::Tex3D},
      Case{"MedicalInterchange", "TextureCoordinate3D", "point", "0 0 0 ", "0.5 0.25 0.125", 65535, Property::Tex3D},
      Case{"Full", "TextureCoordinate4D", "point", "0 0 0 1 ", "1 0.5 0.25 2", 15000, Property::Tex4D},
      Case{"MedicalInterchange", "TextureCoordinate4D", "point", "0 0 0 1 ", "1 0.5 0.25 2", 65535, Property::Tex4D},
      Case{"Full", "FogCoordinate", "depth", "0 ", "0.75", 15000, Property::Fog},
      Case{"Full", "Color", "color", "1 0 0 ", "0 1 0", 15000, Property::Color},
      Case{"Full", "ColorRGBA", "color", "1 0 0 1 ", "0 1 0 0.25", 15000, Property::ColorRgba},
  }) {
    CAPTURE(c.profile);
    CAPTURE(c.type);
    const bool isPosition = c.property == Property::Position;
    const auto positionRow = [&] {
      std::string points = "0 0 0 1 0 0 ";
      for (std::size_t i = 2; i + 1 < c.count; ++i) points += "0 0 0 ";
      return points + "0 1 0";
    };
    std::string childNodes;
    if (!isPosition) childNodes = "<Coordinate point='" + positionRow() + "'/>";
    childNodes += "<" + std::string(c.type);
    if (c.type == "GeoCoordinate") childNodes += " geoSystem='&quot;GC&quot;'";
    childNodes += " " + std::string(c.field) + "='";
    if (isPosition) {
      childNodes += positionRow();
    } else {
      for (std::size_t i = 1; i < c.count; ++i) childNodes += c.tuple;
      childNodes += c.tail;
    }
    childNodes += "'/>";
    const auto index = std::to_string(c.count - 1);
    const auto xml = "<X3D version='4.0' profile='" + std::string(c.profile) +
        "'><Scene><Shape><IndexedFaceSet coordIndex='0 1 " + index + " -1'>" + childNodes +
        "</IndexedFaceSet></Shape></Scene></X3D>";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(xml));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &item = session->extractor().item(snapshot.added.front());
    REQUIRE(item.mesh);
    const auto &mesh = *item.mesh;
    const auto at = std::ranges::find(mesh.sourceCoordIndex, c.count - 1);
    REQUIRE(at != mesh.sourceCoordIndex.end());
    const auto i = static_cast<std::size_t>(at - mesh.sourceCoordIndex.begin());
    CHECK(mesh.positions.at(i).y == doctest::Approx(1));
    switch (c.property) {
    case Property::Position: break;
    case Property::Color:
    case Property::ColorRgba:
      CHECK(mesh.colors.at(i).g == doctest::Approx(1));
      CHECK(mesh.colors.at(i).a == doctest::Approx(c.property == Property::ColorRgba ? 0.25 : 1));
      CHECK(mesh.colorsHaveAlpha == (c.property == Property::ColorRgba));
      break;
    case Property::Tex2D:
      CHECK(mesh.texcoords.at(i) == SFVec2f{0.5f, 0.25f});
      break;
    case Property::Tex3D:
    case Property::Tex4D:
      CHECK(mesh.texcoords3.at(i) == SFVec3f{0.5f, 0.25f, 0.125f});
      break;
    case Property::Fog:
      CHECK(mesh.fogDepths.at(i) == doctest::Approx(0.75));
      break;
    }
  }
}

TEST_CASE("CADInterchange accepts the geometric property limits and extracts the last indexed tuple") {
  const auto store = [](auto &node, std::string_view field, const std::any &values) {
    const auto *info = findField(node, field);
    REQUIRE(info);
    REQUIRE(info->set);
    info->set(node, values);
  };
  const auto exercise = [&]<class T>(std::string_view type, std::string_view field, std::size_t count,
                                     T filler, T tail, const auto &checkMesh) {
    CAPTURE(type);
    const bool isCoordinate = type == "Coordinate";
    const auto xml = "<X3D version='4.0' profile='CADInterchange'><Scene><Shape>"
        "<IndexedTriangleSet index='0 1 " + std::to_string(count - 1) + "'>" +
        (isCoordinate ? "" : "<Coordinate DEF='Positions'/>") + "<" + std::string(type) +
        " DEF='Data'/></IndexedTriangleSet></Shape></Scene></X3D>";
    auto doc = x3d::codec::parseDocument(xml);
    const auto property = doc.scene.resolve("Data");
    REQUIRE(property);
    // The reflective setter copies its input. Keep the same array for the
    // over-limit and exact-limit fixtures, changing only the boundary values.
    std::any data;
    auto &values = data.emplace<std::vector<T>>(count + 1, filler);
    store(*property, field, data);
    const auto tooMany = validate(doc);
    REQUIRE(tooMany.diagnostics.size() == 1);
    CHECK(tooMany.diagnostics.front().category == DiagnosticCategory::ProfileLimit);
    CHECK(tooMany.diagnostics.front().message.starts_with(std::string(type) + "." + std::string(field)));
    values.pop_back();
    values.back() = tail;
    if constexpr (std::is_same_v<T, SFVec3f>) {
      if (isCoordinate) values[1] = {1, 0, 0};
    }
    store(*property, field, data);
    data.reset();
    if (!isCoordinate) {
      const auto coord = doc.scene.resolve("Positions");
      REQUIRE(coord);
      MFVec3f positions(count);
      positions[1] = {1, 0, 0};
      positions.back() = {0, 1, 0};
      store(*coord, "point", std::move(positions));
    }
    CHECK(validate(doc).diagnostics.empty());

    auto session = RuntimeSession::create(std::move(doc));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
    REQUIRE(mesh);
    REQUIRE(mesh->positions.size() == 3);
    const auto at = std::ranges::find(mesh->sourceCoordIndex, count - 1);
    REQUIRE(at != mesh->sourceCoordIndex.end());
    const auto i = static_cast<std::size_t>(at - mesh->sourceCoordIndex.begin());
    CHECK(mesh->positions.at(i) == SFVec3f{0, 1, 0});
    checkMesh(*mesh, i, tail);
  };
  exercise("Coordinate", "point", 16'777'216, SFVec3f{}, SFVec3f{0, 1, 0},
      [](const MeshData &mesh, std::size_t i, const SFVec3f &tail) {
        CHECK(mesh.positions.at(i) == tail);
      });
  exercise("Color", "color", 5'592'405, SFColor{1, 0, 0}, SFColor{0, 1, 0},
      [](const MeshData &mesh, std::size_t i, const SFColor &tail) {
        CHECK(mesh.colors.at(i) == SFColorRGBA{tail.r, tail.g, tail.b, 1});
      });
  exercise("ColorRGBA", "color", 4'194'304, SFColorRGBA{1, 0, 0, 1}, SFColorRGBA{0, 1, 0, 0.25f},
      [](const MeshData &mesh, std::size_t i, const SFColorRGBA &tail) {
        CHECK(mesh.colorsHaveAlpha);
        CHECK(mesh.colors.at(i) == tail);
      });
  exercise("Normal", "vector", 5'592'405, SFVec3f{0, 0, 1}, SFVec3f{0, 0.6f, 0.8f},
      [](const MeshData &mesh, std::size_t i, const SFVec3f &tail) {
        CHECK(mesh.normals.at(i).y == doctest::Approx(tail.y));
        CHECK(mesh.normals.at(i).z == doctest::Approx(tail.z));
      });
  exercise("TextureCoordinate", "point", 5'592'405, SFVec2f{}, SFVec2f{0.5f, 0.25f},
      [](const MeshData &mesh, std::size_t i, const SFVec2f &tail) {
        CHECK(mesh.texcoords.at(i) == tail);
      });
}

// Run separately with --no-skip because the real annex boundary requires
// over sixteen million distinct nodes and a raised parse node budget.

TEST_CASE("CADInterchange validates the exact group child capacity" * doctest::skip()) {
  constexpr std::size_t childLimit = 16'777'216;
  constexpr std::string_view child = "Group{} ";
  std::string text = "#X3D V4.0 utf8\nPROFILE CADInterchange\nDEF Parent Group { children [ ";
  text.reserve(text.size() + childLimit * child.size() + 32);
  for (std::size_t i = 1; i < childLimit; ++i) text += child;
  text += "DEF Last Group{} ] }";

  x3d::codec::ParseLimits limits;
  limits.maxNodes = childLimit + 1; // the children and their parent
  auto doc = x3d::codec::parseDocument(text, x3d::codec::Encoding::ClassicVRML, "",
                                     {}, {}, "", limits);
  std::string{}.swap(text);
  const auto parent = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("Parent"));
  REQUIRE(parent);
  REQUIRE(parent->getChildren().size() == childLimit);
  REQUIRE(doc.scene.resolve("Last"));
  CHECK(parent->getChildren().back() == doc.scene.resolve("Last"));
  CHECK(validate(doc).diagnostics.empty());

  auto children = parent->getChildren();
  children.push_back(std::make_shared<x3d::nodes::Group>());
  parent->setChildren(std::move(children));
  const auto over = validate(doc);
  REQUIRE(over.diagnostics.size() == 1);
  CHECK(over.diagnostics.front().category == DiagnosticCategory::ProfileLimit);
  CHECK(over.diagnostics.front().message ==
        "Group.children allows at most 16,777,216 values in CADInterchange");
}

TEST_CASE("RuntimeSession: PointSet reaches the authored capacity of each profile") {
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange", "CADInterchange"}) {
    CAPTURE(profile);
    const std::size_t count = profile == "CADInterchange" ? 5'592'405 : 5'000;
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><Shape><PointSet><Coordinate DEF='Points'/></PointSet></Shape></Scene></X3D>";
    auto doc = x3d::codec::parseDocument(xml);
    const auto coordinate = doc.scene.resolve("Points");
    REQUIRE(coordinate);
    const auto *field = findField(*coordinate, "point");
    REQUIRE(field);
    field->set(*coordinate, MFVec3f(count + 1));
    const auto over = validate(doc);
    REQUIRE(over.diagnostics.size() == 1);
    CHECK(over.diagnostics.front().message.starts_with("PointSet.coord allows at most "));
    MFVec3f values(count);
    values.back() = {0, 1, 0};
    field->set(*coordinate, std::move(values));
    CHECK(validate(doc).diagnostics.empty());
    auto session = RuntimeSession::create(std::move(doc));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
    REQUIRE(mesh);
    CHECK(mesh->topology == Topology::Points);
    REQUIRE(mesh->positions.size() == count);
    CHECK(mesh->indices.back() == count - 1);
    CHECK(mesh->positions.back() == SFVec3f{0, 1, 0});
  }
}

TEST_CASE("RuntimeSession: extracts line and triangle runs at authored profile capacities") {
  const auto repeat = [](std::string_view value, int count) {
    std::string text;
    for (int i = 0; i < count; ++i) text += value;
    return text;
  };
  const auto run = [](std::string_view profile, std::string_view geometry, Topology topology,
                      std::size_t indices) {
    CAPTURE(profile);
    CAPTURE(topology);
    CAPTURE(indices);
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><Shape>" + std::string(geometry) + "</Shape></Scene></X3D>";
    auto doc = x3d::codec::parseDocument(xml);
    REQUIRE(validate(doc).diagnostics.empty());
    auto session = RuntimeSession::create(std::move(doc));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
    REQUIRE(mesh);
    CHECK(mesh->topology == topology);
    CHECK(mesh->indices.size() == indices);
  };
  const auto linePoints = repeat("0 0 0 1 0 0 0 1 0 ", 5000);
  const auto chain = repeat("0 1 2 ", 5000);
  const auto fansWithSeparators = repeat("0 1 2 -1 ", 3750);
  const auto threePoints = "<Coordinate point='0 0 0 1 0 0 0 1 0'/>";
  // The runs test index counts and topology. Use flat normals so repeated
  // corners do not trigger smoothing across thousands of incident triangles.
  const std::string flatNormals = " normalPerVertex='false'";
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange"}) {
    run(profile, "<LineSet vertexCount='15000'><Coordinate point='" + linePoints + "'/></LineSet>",
        Topology::Lines, 29998);
    run(profile, "<IndexedLineSet coordIndex='" + chain + "' colorIndex='" + chain + "'>" +
          threePoints + "<Color color='1 0 0 0 1 0 0 0 1'/></IndexedLineSet>",
        Topology::Lines, 29998);
    if (profile == "MPEG4Interactive") continue;
    const bool coordinateLimits = profile == "Immersive" || profile == "Full";
    const int triangles = coordinateLimits ? 5000 : 15000;
    const auto points = repeat("0 0 0 1 0 0 0 1 0 ", triangles);
    run(profile, "<TriangleSet><Coordinate point='" + points + "'/></TriangleSet>",
        Topology::Triangles, 3 * triangles);
    run(profile, "<IndexedTriangleSet" + flatNormals + " index='" + chain + "'>" + threePoints +
          "</IndexedTriangleSet>", Topology::Triangles, 15000);
    for (const auto &unboundPair : {std::pair{"TriangleFanSet", "fanCount"},
                                           std::pair{"TriangleStripSet", "stripCount"}}) {
      // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
      const auto &type = unboundPair.first;
      const auto &countField = unboundPair.second;
      const auto name = std::string(type);
      CAPTURE(type);
      // Repeating the three fixed corners still defines complete triples.
      const auto caps = coordinateLimits ? "15000" : "5002 5002 5002";
      const auto vertexCount = coordinateLimits ? 15000 : 15006;
      run(profile, "<" + name + flatNormals + " " + countField + "='" + caps +
            "'><Coordinate point='" + repeat("0 0 0 1 0 0 0 1 0 ", vertexCount / 3) + "'/></" + name + ">",
          Topology::Triangles, coordinateLimits ? 44994 : 45000);
      run(profile, "<Indexed" + name + flatNormals + " index='" + fansWithSeparators + "'>" + threePoints +
            "</Indexed" + name + ">", Topology::Triangles, 11250);
      // The final run has no separator. In the profiles with a 5,000-face
      // limit that run reaches exactly the independent face bound.
      const auto count = coordinateLimits ? 15000 : 5002;
      const auto openRun = repeat("0 1 2 ", count / 3) + (count % 3 == 1 ? "0" : "");
      run(profile, "<Indexed" + name + flatNormals + " index='" + openRun + "'>" + threePoints +
            "</Indexed" + name + ">", Topology::Triangles, 3 * (count - 2));
    }
    if (coordinateLimits)
      run(profile, "<TriangleSet2D vertices='" + repeat("0 0 1 0 0 1 ", 5000) + "'/>",
          Topology::Triangles, 15000);
  }
}

namespace {

// CADInterchange geometry at the profile limit (5,592,405 elements). Each
// TEST_CASE below runs a few of these, and CTest registers each case on its
// own so they run in parallel.
constexpr int kCadLimit = 5'592'405;

struct CadCapacityCase {
  std::string_view type, field;
  std::size_t coordinateCount;
  std::size_t indexCount;
  int groupSize;
  std::size_t outputCount;
  Topology topology = Topology::Triangles;
  bool browserFaceProbe = false;
};

void checkCadCapacity(std::initializer_list<CadCapacityCase> cases) {
  for (const auto &c : cases) {
    CAPTURE(c.type);
    CAPTURE(c.browserFaceProbe);
    const auto xml = "<X3D version='4.0' profile='CADInterchange'><Scene><Shape><" +
        std::string(c.type) + " DEF='Geom'>" +
        "<Coordinate DEF='Coords'/></" + std::string(c.type) + "></Shape></Scene></X3D>";
    auto doc = x3d::codec::parseDocument(xml);
    const auto geometry = doc.scene.resolve("Geom");
    const auto coord = std::dynamic_pointer_cast<x3d::nodes::Coordinate>(doc.scene.resolve("Coords"));
    REQUIRE(geometry);
    REQUIRE(coord);
    REQUIRE(findField(*coord, "point"));
    if (const auto *normal = findField(*geometry, "normalPerVertex"))
      normal->set(*geometry, SFBool{false});
    const auto *field = c.field.empty() ? nullptr : findField(*geometry, c.field);
    if (!c.field.empty()) REQUIRE(field);
    if (c.indexCount) {
      // One index sequence supplies both lengths and, for IndexedLineSet,
      // both fields. The node keeps its own copy at each write.
      std::any indices;
      auto &values = indices.emplace<MFInt32>(c.indexCount + 1);
      if (c.type == "IndexedTriangleFanSet") {
        // Keep vertex zero as the hub and alternate the two rim vertices
        // so every triangle has three distinct corners.
        for (std::size_t i = 1; i < values.size(); ++i)
          values[i] = 1 + static_cast<int>((i - 1) % 2);
      } else {
        for (std::size_t i = 0; i < values.size(); ++i)
          values[i] = static_cast<int>(i % static_cast<std::size_t>(c.groupSize));
      }
      if (!c.browserFaceProbe) {
        field->set(*geometry, indices);
        CHECK_FALSE(validate(doc).diagnostics.empty());
      }
      const auto extra = values.back();
      values.pop_back();
      field->set(*geometry, indices);
      if (c.type == "IndexedLineSet") {
        const auto *colorIndex = findField(*geometry, "colorIndex");
        REQUIRE(colorIndex);
        values.push_back(extra);
        colorIndex->set(*geometry, indices);
        CHECK_FALSE(validate(doc).diagnostics.empty());
        values.pop_back();
        colorIndex->set(*geometry, indices);
      }
    } else if (field) {
      field->set(*geometry, MFInt32{static_cast<int>(c.coordinateCount + 1)});
      CHECK_FALSE(validate(doc).diagnostics.empty());
      field->set(*geometry, MFInt32{static_cast<int>(c.coordinateCount)});
    } else if (!c.browserFaceProbe) {
      coord->setPoint(MFVec3f(c.coordinateCount + 3));
      CHECK_FALSE(validate(doc).diagnostics.empty());
    }
    constexpr std::array<SFVec3f, 3> triangle{{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}};
    constexpr std::array<SFVec3f, 4> quad{{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}};
    MFVec3f points;
    points.reserve(c.coordinateCount);
    for (std::size_t i = 0; i < c.coordinateCount; ++i)
      points.push_back(c.groupSize == 3 ? triangle[i % 3] : quad[i % 4]);
    coord->setPoint(std::move(points));
    if (c.browserFaceProbe)
      CHECK_FALSE(validate(doc).diagnostics.empty());
    else
      REQUIRE(validate(doc).diagnostics.empty());

    auto session = RuntimeSession::create(std::move(doc));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
    REQUIRE(mesh);
    CHECK_FALSE(mesh->droppedForSize);
    CHECK(mesh->topology == c.topology);
    CHECK(mesh->indices.size() == c.outputCount);
  }
}

} // namespace

TEST_CASE("RuntimeSession: CADInterchange geometry limits: lines") {
  constexpr int limit = kCadLimit;
  checkCadCapacity({
      CadCapacityCase{"LineSet", "vertexCount", limit, 0, 3, 2 * (limit - 1), Topology::Lines},
      CadCapacityCase{"IndexedLineSet", "coordIndex", 3, limit, 3, 2 * (limit - 1), Topology::Lines},
  });
}

TEST_CASE("RuntimeSession: CADInterchange geometry limits: indexed triangle and quad sets") {
  constexpr int limit = kCadLimit;
  checkCadCapacity({
      CadCapacityCase{"IndexedTriangleSet", "index", 3, limit, 3, limit},
      CadCapacityCase{"IndexedTriangleFanSet", "index", 3, limit, 3, 3 * (limit - 2)},
      CadCapacityCase{"IndexedTriangleStripSet", "index", 3, limit, 3, 3 * (limit - 2)},
      CadCapacityCase{"IndexedQuadSet", "index", 4, limit, 4, (limit / 4) * 6},
  });
}

TEST_CASE("RuntimeSession: CADInterchange geometry limits: coordinate-only triangle sets") {
  constexpr int limit = kCadLimit;
  checkCadCapacity({
      CadCapacityCase{"TriangleSet", "", 3 * limit, 0, 3, 3 * limit},
      CadCapacityCase{"TriangleFanSet", "fanCount", limit + 2, 0, 3, 3 * limit},
      CadCapacityCase{"TriangleStripSet", "stripCount", limit + 2, 0, 3, 3 * limit},
  });
}

TEST_CASE("RuntimeSession: CADInterchange geometry limits: indexed triangle faces beyond the index limit") {
  constexpr int limit = kCadLimit;
  // A host must handle the face count independently of the file's
  // index and point limits. Exercise it with typed runtime geometry.
  checkCadCapacity({
      CadCapacityCase{"IndexedTriangleSet", "index", 3, 3 * limit, 3, 3 * limit, Topology::Triangles, true},
      CadCapacityCase{"IndexedTriangleFanSet", "index", 3, limit + 2, 3, 3 * limit, Topology::Triangles, true},
  });
}

TEST_CASE("RuntimeSession: CADInterchange geometry limits: strip and quad faces beyond the index limit") {
  constexpr int limit = kCadLimit;
  checkCadCapacity({
      CadCapacityCase{"IndexedTriangleStripSet", "index", 3, limit + 2, 3, 3 * limit, Topology::Triangles, true},
      CadCapacityCase{"IndexedQuadSet", "index", 4, 4 * limit, 4, 6 * limit, Topology::Triangles, true},
      CadCapacityCase{"QuadSet", "", 4 * limit, 0, 4, 6 * limit, Topology::Triangles, true},
  });
}

TEST_SUITE_END();
