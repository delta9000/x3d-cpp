// assimp_source_test.cpp — the Assimp backend: an OBJ fixture, and glTF
// written by the SDK's exporter read back through Assimp and compared frame
// by frame against the source scene (RoundTripOracle.hpp).
#include "AssimpSource.hpp"
#include "gltf/CgltfSource.hpp"

#include "RoundTripOracle.hpp"

#include <filesystem>
#include <fstream>

using namespace roundtrip;

namespace {
imp::BackendRegistry withAssimp() {
  imp::BackendRegistry r = imp::builtinBackends();
  imp::addAssimpBackend(r);
  return r;
}

/// A model directory, removed at the end of the test.
struct TempDir {
  std::filesystem::path root = std::filesystem::temp_directory_path() / "x3d_assimp_source_files";
  std::filesystem::path dir = root / "model";
  TempDir() {
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(dir);
  }
  ~TempDir() { std::filesystem::remove_all(root); }
  std::string file(const std::string &name, const std::string &body) {
    std::filesystem::create_directories((dir / name).parent_path());
    std::ofstream(dir / name, std::ios::binary) << body;
    return (dir / name).string();
  }
};
} // namespace

TEST_CASE("assimp: registered for its formats, behind cgltf for glTF") {
  const imp::BackendRegistry r = withAssimp();
  REQUIRE(r.select("m.obj") != nullptr);
  CHECK(r.select("m.obj")->name == "assimp");
  CHECK(r.select("m.FBX")->name == "assimp");
  CHECK(r.select("m.dae")->name == "assimp");
  CHECK(r.select("m.glb")->name == "gltf");
  CHECK(r.byName("assimp") != nullptr);
  // A .ply is a mesh unless its header declares Gaussian splats.
  CHECK(r.select("m.ply")->name == "assimp");
  CHECK(r.select(std::string(X3D_IMPORT_FIXTURES) + "/splats/degree3.ply")->name == "splats");
}

TEST_CASE("assimp: an OBJ with its MTL material") {
  const imp::ImportScene s = imp::AssimpSource{}.load(std::string(X3D_IMPORT_FIXTURES) + "/tri.obj");
  REQUIRE(s.meshes.size() == 1);
  CHECK(s.meshes[0].positions.size() == 3);
  CHECK(s.meshes[0].indices.size() == 3);
  CHECK(s.meshes[0].normals.size() == 3);
  REQUIRE(s.meshes[0].materialIndex >= 0);
  const auto &m = s.materials[static_cast<std::size_t>(s.meshes[0].materialIndex)];
  CHECK(m.name == "tri_mat");
  CHECK(m.diffuse.x == doctest::Approx(0.8f));
  CHECK(m.diffuse.y == doctest::Approx(0.2f));
}

TEST_CASE("assimp: a material library outside the model's directory is not read") {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "x3d_assimp_source_test";
  fs::remove_all(dir);
  fs::create_directories(dir / "model");
  const auto hasMaterial = [&](const std::string &library) {
    std::ofstream(dir / "model/tri.obj") << "mtllib " << library << "\nv 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl red\nf 1 2 3\n";
    for (const auto &m : imp::AssimpSource{}.load((dir / "model/tri.obj").string()).materials)
      if (m.name == "red" && m.diffuse.x == 1.0f && m.diffuse.y == 0.0f) return true;
    return false;
  };
  for (const char *file : {"outside.mtl", "model/red.mtl"}) std::ofstream(dir / file) << "newmtl red\nKd 1 0 0\n";
  CHECK(hasMaterial("red.mtl"));
  CHECK_FALSE(hasMaterial("../outside.mtl"));
  fs::remove_all(dir);
}

TEST_CASE("assimp: vertices alone are a point cloud, and an empty solid is dropped") {
  TempDir t;
  const auto cloud = imp::AssimpSource{}.load(t.file("cloud.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\n"));
  REQUIRE(cloud.meshes.size() == 1);
  CHECK(cloud.meshes[0].topology == imp::ImportMesh::Topology::Points);
  CHECK(cloud.meshes[0].positions.size() == 3);

  const auto solids = imp::AssimpSource{}.load(
      t.file("solids.stl", "solid none\nendsolid none\nsolid one\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\n"
                           "vertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\nendsolid one\n"));
  REQUIRE(solids.meshes.size() == 1);
  CHECK(solids.meshes[0].indices.size() == 3);
}

TEST_CASE("assimp: a file of lights alone loads without a made-up mesh") {
  TempDir t;
  const auto s = imp::AssimpSource{}.load(t.file(
      "light.dae",
      "<?xml version=\"1.0\"?><COLLADA xmlns=\"http://www.collada.org/2005/11/COLLADASchema\" version=\"1.4.1\">"
      "<asset><unit meter=\"1\"/><up_axis>Y_UP</up_axis></asset><library_lights><light id=\"L\" name=\"L\"><technique_common>"
      "<point><color>1 1 1</color></point></technique_common></light></library_lights><library_visual_scenes>"
      "<visual_scene id=\"S\"><node id=\"N\" name=\"N\"><instance_light url=\"#L\"/></node></visual_scene>"
      "</library_visual_scenes><scene><instance_visual_scene url=\"#S\"/></scene></COLLADA>"));
  CHECK(s.lights.size() == 1);
  CHECK(s.meshes.empty());
}

TEST_CASE("assimp: a texture is found by the end of its path, letter case aside") {
  TempDir t;
  t.file("Textures/Wood 100%.png", "w");
  t.file("../secret.png", "s");
  t.file("m.obj", "mtllib m.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nusemtl m\nf 1/1 2/1 3/1\n");
  const auto path = [&](const std::string &name) {
    t.file("m.mtl", "newmtl m\nmap_Kd " + name + "\n");
    for (const auto &m : imp::AssimpSource{}.load((t.dir / "m.obj").string()).materials)
      if (m.textures.baseColor) return *m.textures.baseColor->externalPath;
    return std::string();
  };
  CHECK(path("Textures/Wood 100%.png") == "Textures/Wood 100%25.png"); // written as a url
  CHECK(path("C:\\work\\scene\\TEXTURES\\wood 100%.PNG") == "Textures/Wood 100%25.png");
  CHECK(path("/home/x/textures/wood 100%.png") == "Textures/Wood 100%25.png");
  CHECK(path("gone.png") == "gone.png");
}

TEST_CASE("assimp: an opacity map becomes the base texture's alpha") {
  TempDir t;
  t.file("d.png", "d");
  t.file("a.png", "a");
  t.file("m.mtl", "newmtl m\nmap_Kd d.png\nmap_d a.png\n");
  const auto s = imp::AssimpSource{}.load(
      t.file("m.obj", "mtllib m.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nusemtl m\nf 1/1 2/1 3/1\n"));
  REQUIRE(s.packed.size() == 1);
  CHECK(s.packed[0].channels[0].image->externalPath == "d.png");
  CHECK(s.packed[0].channels[3].image->externalPath == "a.png");
  CHECK(s.packed[0].channels[3].channel == imp::PackedChannel::kCoverage);
  const auto &m = s.materials.at(static_cast<std::size_t>(s.meshes.at(0).materialIndex));
  CHECK(m.textures.baseColor->packedIndex == 0);
  CHECK(m.alpha == imp::AlphaMode::Blend);
}

TEST_CASE("assimp: glb with an embedded texture, camera and light") {
  const imp::ImportScene s = imp::AssimpSource{}.load(std::string(X3D_IMPORT_FIXTURES) + "/twobox.glb");
  REQUIRE(s.meshes.size() >= 1);
  CHECK(s.embedded.size() == 1);
  REQUIRE(s.cameras.size() == 1);
  CHECK(s.cameras[0].yfov == doctest::Approx(0.7853982f).epsilon(1e-3));
  REQUIRE(s.lights.size() == 1);
  CHECK(s.lights[0].kind == imp::ImportLight::Kind::Point);
  int camNode = -1;
  for (std::size_t i = 0; i < s.nodes.size(); ++i)
    if (s.nodes[i].camera == 0) camNode = static_cast<int>(i);
  CHECK(camNode >= 0);
}

TEST_CASE("assimp: agrees with the built-in glTF backend on twobox.glb") {
  // The ImportSource seam is generic if two independent parsers agree on the
  // invariants of one input. Vertex order, mesh splitting and material naming
  // differ between them, so only counts and authored PBR values are compared.
  const std::string path = std::string(X3D_IMPORT_FIXTURES) + "/twobox.glb";
  const imp::ImportScene a = imp::CgltfSource{}.load(path);
  const imp::ImportScene b = imp::AssimpSource{}.load(path);
  const auto tris = [](const imp::ImportScene &s) {
    std::size_t t = 0;
    for (const auto &m : s.meshes) t += m.indices.size() / 3;
    return t;
  };
  CHECK(tris(a) == tris(b));
  CHECK(a.cameras.size() == b.cameras.size());
  CHECK(a.lights.size() == b.lights.size());
  CHECK(a.embedded.size() == b.embedded.size());
  // Assimp's glTF importer appends an unused default material, so only the
  // authored one (index 0 in both) is compared.
  REQUIRE(!a.materials.empty());
  REQUIRE(!b.materials.empty());
  REQUIRE(a.materials[0].pbr.has_value());
  REQUIRE(b.materials[0].pbr.has_value());
  CHECK(a.materials[0].pbr->metallic == doctest::Approx(b.materials[0].pbr->metallic).epsilon(1e-4));
  CHECK(a.materials[0].pbr->roughness == doctest::Approx(b.materials[0].pbr->roughness).epsilon(1e-4));
  CHECK(a.materials[0].pbr->baseColor.x == doctest::Approx(b.materials[0].pbr->baseColor.x).epsilon(1e-4));
}

TEST_CASE("assimp: round trip of static geometry and a TRS animation") {
  RoundTrip rt = roundTrip(
      "<Transform DEF='T' translation='1 0 0'>"
      "  <Shape><Appearance><PhysicalMaterial baseColor='0.2 0.4 0.6'/></Appearance><Box/></Shape>"
      "</Transform>"
      "<Shape><Appearance><PhysicalMaterial baseColor='1 0 0'/></Appearance><Sphere radius='0.5'/></Shape>"
      "<TimeSensor DEF='Clock' cycleInterval='2' loop='true'/>"
      "<PositionInterpolator DEF='P' key='0 0.5 1' keyValue='0 0 0  3 1 0  0 0 0'/>"
      "<OrientationInterpolator DEF='R' key='0 1' keyValue='0 1 0 0  0 1 0 3'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='P' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='R' toField='set_fraction'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='T' toField='translation'/>"
      "<ROUTE fromNode='R' fromField='value_changed' toNode='T' toField='rotation'/>",
      "assimp_trs", withAssimp(), "assimp");
  CHECK(rt.imported.report.backend == "assimp");
  compareOver(rt, {0.0, 0.35, 0.9, 1.6});
}

TEST_CASE("assimp: round trip of a skinned humanoid") {
  RoundTrip rt = roundTrip(
      "<HAnimHumanoid DEF='Hum' name='Hum' version='2.0'>"
      "  <HAnimJoint DEF='hip' name='hip' containerField='skeleton'"
      "      skinCoordIndex='0 1 2 3' skinCoordWeight='1 1 0.5 0.5'>"
      "    <HAnimJoint DEF='knee' name='knee' center='0 1 0' skinCoordIndex='2 3 4 5'"
      "        skinCoordWeight='0.5 0.5 1 1'/>"
      "  </HAnimJoint>"
      "  <HAnimJoint USE='hip' containerField='joints'/>"
      "  <HAnimJoint USE='knee' containerField='joints'/>"
      "  <Coordinate DEF='SkinC' containerField='skinCoord'"
      "      point='0 0 0 0.2 0 0 0 1 0 0.2 1 0 0 2 0 0.2 2 0'/>"
      "  <Shape containerField='skin'><Appearance><PhysicalMaterial baseColor='0.5 0.5 1'/></Appearance>"
      "    <IndexedFaceSet coordIndex='0 1 3 2 -1 2 3 5 4 -1'>"
      "      <Coordinate USE='SkinC'/></IndexedFaceSet></Shape>"
      "</HAnimHumanoid>"
      "<TimeSensor DEF='Clock' cycleInterval='2' loop='true'/>"
      "<OrientationInterpolator DEF='Bend' key='0 1' keyValue='0 0 1 0  0 0 1 1.2'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Bend' toField='set_fraction'/>"
      "<ROUTE fromNode='Bend' fromField='value_changed' toNode='knee' toField='rotation'/>",
      "assimp_skin", withAssimp(), "assimp");
  CHECK(rt.imported.report.emit.humanoids == 1);
  compareOver(rt, {0.0, 0.5, 1.3});
}

TEST_CASE("assimp: an FBX unit is UnitScaleFactor centimetres") {
  const auto fbx = [](const std::string &unit) {
    return "; FBX 7.4.0 project file\nFBXHeaderExtension:  {\n\tFBXHeaderVersion: 1003\n\tFBXVersion: 7400\n}\n"
           "GlobalSettings:  {\n\tVersion: 1000\n\tProperties70:  {\n"
           "\t\tP: \"UpAxis\", \"int\", \"Integer\", \"\",1\n\t\tP: \"UpAxisSign\", \"int\", \"Integer\", \"\",1\n"
           "\t\tP: \"FrontAxis\", \"int\", \"Integer\", \"\",2\n\t\tP: \"FrontAxisSign\", \"int\", \"Integer\", \"\",1\n"
           "\t\tP: \"CoordAxis\", \"int\", \"Integer\", \"\",0\n\t\tP: \"CoordAxisSign\", \"int\", \"Integer\", \"\",1\n" +
           unit +
           "\t}\n}\nObjects:  {\n\tGeometry: 1, \"Geometry::G\", \"Mesh\" {\n\t\tVertices: *9 {\n\t\t\ta: 0,0,0,200,0,0,0,200,0\n\t\t}\n"
           "\t\tPolygonVertexIndex: *3 {\n\t\t\ta: 0,1,-3\n\t\t}\n\t\tGeometryVersion: 124\n\t}\n"
           "\tModel: 2, \"Model::M\", \"Mesh\" {\n\t\tVersion: 232\n\t}\n}\n"
           "Connections:  {\n\tC: \"OO\",1,2\n\tC: \"OO\",2,0\n}\n";
  };
  const auto width = [&](const std::string &name, const std::string &unit) {
    TempDir t;
    const imp::ImportScene s = imp::AssimpSource{}.load(t.file(name, fbx(unit)));
    REQUIRE(s.meshes.size() == 1);
    REQUIRE(s.roots.size() == 1);
    float scale = 1;
    // Only uniform scales lie between the root and the mesh.
    for (int n = s.roots[0]; n >= 0;) {
      const imp::ImportNode &node = s.nodes[static_cast<std::size_t>(n)];
      scale *= node.localTransform.m[0];
      n = node.childIndices.empty() ? -1 : node.childIndices[0];
    }
    float x = 0;
    for (const auto &p : s.meshes[0].positions) x = std::max(x, p.x);
    return x * scale;
  };
  const auto unit = [](const std::string &cm) {
    return "\t\tP: \"UnitScaleFactor\", \"double\", \"Number\", \"\"," + cm + "\n";
  };
  CHECK(width("cm.fbx", unit("1")) == doctest::Approx(2));
  CHECK(width("m.fbx", unit("100")) == doctest::Approx(200));
  CHECK(width("inch.fbx", unit("2.54")) == doctest::Approx(5.08));
  CHECK(width("unstated.fbx", "") == doctest::Approx(2));
}

TEST_CASE("assimp: an FBX camera keeps its field of view") {
  TempDir t;
  const imp::ImportScene s = imp::AssimpSource{}.load(t.file("camera.fbx",
      "; FBX 7.4.0 project file\nFBXHeaderExtension:  {\n\tFBXHeaderVersion: 1003\n\tFBXVersion: 7400\n}\n"
      "Objects:  {\n\tNodeAttribute: 1, \"NodeAttribute::C\", \"Camera\" {\n\t\tProperties70:  {\n"
      "\t\t\tP: \"AspectWidth\", \"double\", \"Number\", \"\",200\n\t\t\tP: \"AspectHeight\", \"double\", \"Number\", \"\",100\n"
      "\t\t\tP: \"FieldOfView\", \"FieldOfView\", \"\", \"A\",90\n\t\t}\n\t\tTypeFlags: \"Camera\"\n\t}\n"
      "\tModel: 2, \"Model::C\", \"Camera\" {\n\t\tVersion: 232\n\t}\n}\n"
      "Connections:  {\n\tC: \"OO\",1,2\n\tC: \"OO\",2,0\n}\n"));
  REQUIRE(s.cameras.size() == 1);
  CHECK(s.cameras[0].aspectRatio == doctest::Approx(2));
  CHECK(s.cameras[0].yfov == doctest::Approx(2 * std::atan(0.5f)));  // 90 degrees across
}

TEST_CASE("assimp: camera clipping distances follow the unit of the file") {
  TempDir t;
  const imp::ImportScene s = imp::AssimpSource{}.load(t.file("camera.dae",
      "<?xml version=\"1.0\"?><COLLADA xmlns=\"http://www.collada.org/2005/11/COLLADASchema\" version=\"1.4.1\">"
      "<asset><unit name=\"centimeter\" meter=\"0.01\"/><up_axis>Y_UP</up_axis></asset>"
      "<library_cameras><camera id=\"cam\" name=\"cam\"><optics><technique_common><perspective><yfov>45</yfov>"
      "<aspect_ratio>1</aspect_ratio><znear>10</znear><zfar>4000</zfar></perspective></technique_common></optics></camera></library_cameras>"
      "<library_visual_scenes><visual_scene id=\"S\"><node id=\"C\" name=\"C\"><instance_camera url=\"#cam\"/></node></visual_scene>"
      "</library_visual_scenes><scene><instance_visual_scene url=\"#S\"/></scene></COLLADA>"));
  REQUIRE(s.cameras.size() == 1);
  CHECK(s.cameras[0].znear == doctest::Approx(0.1f));
  CHECK(s.cameras[0].zfar == doctest::Approx(40));
}

TEST_CASE("assimp: the shadows of FBX lights are reported as not read") {
  TempDir t;
  const imp::ImportScene s = imp::AssimpSource{}.load(t.file("lamp.fbx",
      "; FBX 7.4.0 project file\nFBXHeaderExtension:  {\n\tFBXHeaderVersion: 1003\n\tFBXVersion: 7400\n}\n"
      "Objects:  {\n\tNodeAttribute: 1, \"NodeAttribute::Lamp\", \"Light\" {\n\t\tProperties70:  {\n"
      "\t\t\tP: \"LightType\", \"enum\", \"\", \"\",0\n\t\t\tP: \"CastShadows\", \"bool\", \"\", \"\",1\n\t\t}\n"
      "\t\tTypeFlags: \"Light\"\n\t\tGeometryVersion: 124\n\t}\n"
      "\tModel: 2, \"Model::Lamp\", \"Light\" {\n\t\tVersion: 232\n\t}\n}\n"
      "Connections:  {\n\tC: \"OO\",1,2\n\tC: \"OO\",2,0\n}\n"));
  REQUIRE(s.lights.size() == 1);
  REQUIRE(s.warnings.size() == 1);
  CHECK(s.warnings[0].effect == imp::ImportWarning::Effect::Approximated);
  CHECK(s.warnings[0].message.find("shadows") != std::string::npos);
}
