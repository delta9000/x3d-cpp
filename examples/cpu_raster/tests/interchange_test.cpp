// Annex B acceptance cases for the CPU reference host. These exercise profile
// minima and presentation, independently of descriptor/schema coverage.
#include "FieldValueIO.hpp"
#include "JsonWriter.hpp"
#include "ProtoNameMaps.hpp"
#include "RuntimeSession.hpp"
#include "StbTextureResolver.hpp"
#include "TextureExtract.hpp"
#include "Validate.hpp"
#include "VrmlWriter.hpp"
#include "XmlWriter.hpp"
#include "X3DParse.hpp"
#include "cpuraster/ProceduralTexture.hpp"
#include "cpuraster/SceneRender.hpp"
#include "x3d/nodes/Group.hpp"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string_view>
#include <type_traits>
using namespace x3d::cpuraster;
using namespace x3d::core;
namespace ex = x3d::runtime::extract;
namespace rt = x3d::runtime;
namespace g = x3d::cpuraster::glsl;
static int failures = 0;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x);                     \
      ++failures;                                                              \
    }                                                                          \
  } while (0)
static bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

static void nodeArrayCapacity() {
  std::string world = "<X3D profile='Full' version='4.0'><Scene><Group DEF='Source'>";
  for (int i = 0; i < 500; ++i) world += "<Transform/>";
  world += "</Group><Group DEF='Sink'/><ROUTE fromNode='Source' fromField='children_changed' "
           "toNode='Sink' toField='set_children'/></Scene></X3D>";
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(world));
  const auto source = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Source"));
  const auto sink = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Sink"));
  CHECK(source && sink);
  if (!source || !sink) return;

  const auto children = source->getChildren();
  CHECK(children.size() == 500);
  CHECK(sink->getChildren().empty());
  auto &ctx = session->context();
  int deliveries = 0;
  ctx.observe(sink.get(), "children", [&](const auto &event) {
    ++deliveries;
    CHECK(event.time == 1 && event.type() == X3DFieldType::MFNode);
    const auto *delivered = std::any_cast<MFNode>(&event.value);
    CHECK(delivered && *delivered == children);
  });
  CHECK(ctx.postEvent(source.get(), "set_children", children) == rt::FieldWriteResult::Ok);
  session->tick(1);
  CHECK(deliveries == 1);
  CHECK(sink->getChildren() == children);
}

static float shadowPixel(bool shadows, float intensity, bool casts,
                         bool visible, float scale = 1) {
  std::ostringstream s;
  s << "<X3D profile='Interchange' version='4.0'><Scene><Viewpoint position='0 0 "
    << 5 * scale << "' nearDistance='" << 0.005f * scale
    << "'/><NavigationInfo headlight='false'/>"
       "<DirectionalLight direction='-1 0 -1' shadows='"
    << (shadows ? "true" : "false") << "' shadowIntensity='" << intensity
    << "'/><Transform scale='" << scale << " " << scale << " " << scale
    << "'>"
       "<Shape><Appearance><Material diffuseColor='1 1 1' specularColor='0 0 "
       "0'/></Appearance>"
       "<IndexedFaceSet coordIndex='0 1 2 3 -1'><Coordinate point='-2 -2 0 2 "
       "-2 0 2 2 0 -2 2 0'/>"
       "</IndexedFaceSet></Shape><Transform translation='1 0 1'><Shape "
       "castShadow='"
    << (casts ? "true" : "false") << "' visible='"
    << (visible ? "true" : "false")
    << "'><Box size='0.7 0.7 "
       "0.7'/></Shape></Transform></Transform></Scene></X3D>";
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(s.str()));
  session->fullSnapshot();
  RenderOptions opt;
  opt.width = opt.height = 64;
  auto frame = renderScene(session->context(), session->extractor(), opt);
  return frame.colorAt(32, 32).x;
}

static void indexedFaceCapacities() {
  constexpr int decagonCorners = 10;
  constexpr std::size_t decagonSlots = decagonCorners + 1;
  constexpr std::size_t triangleSlots = 4;
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange"}) {
    const bool smallIndexLimit =
        profile == "Immersive" || profile == "Full" || profile == "MedicalInterchange";
    const std::size_t indexLimit = smallIndexLimit ? 15000 : 65535;
    for (const bool checkIndexLimit : {false, true}) {
      // The file rules and the browser minima are independent. Apply these
      // boundary values through runtime events to a small, authored scene.
      const std::string appearance = checkIndexLimit
          ? "<Material diffuseColor='1 1 1' ambientIntensity='0'/>"
          : "<Material diffuseColor='0 0 0' emissiveColor='1 0 0'/>";
      const std::string attributes = checkIndexLimit
          ? "<Color color='0 1 0 1 0 0'/><Normal vector='1 0 0 0 0 1'/>"
            "<TextureCoordinate point='0 0 0.25 0.75'/>"
          : "";
      std::ostringstream points;
      for (const int offset : {20, 0}) {
        for (int corner = 0; corner < decagonCorners; ++corner) {
          const double angle = corner * 0.2 * 3.141592653589793;
          points << offset + std::cos(angle) << ' ' << std::sin(angle) << " 0 ";
        }
      }
      const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
          "'><Scene><Viewpoint position='0 0 5'/><Shape><Appearance>" + appearance +
          "</Appearance><IndexedFaceSet DEF='Faces' coordIndex='0 1 2 -1'>"
          "<Coordinate point='" + points.str() + "'/>" + attributes +
          "</IndexedFaceSet></Shape></Scene></X3D>";
      auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
      RenderOptions options;
      options.width = options.height = 32;
      options.clearColor = {0, 0, 0};
      session->fullSnapshot();
      const auto before = renderScene(session->context(), session->extractor(), options);
      CHECK(before.colorAt(16, 16).x < 0.05f);
      const auto geometry = session->scene().resolve("Faces");
      CHECK(geometry);
      if (!geometry) continue;

      MFInt32 coordIndex, attributeIndex;
      std::size_t triangles = 0;
      const auto addFace = [&](int corners, bool visible) {
        for (int i = 0; i < corners; ++i) {
          coordIndex.push_back(visible ? decagonCorners + i : i);
          attributeIndex.push_back(visible ? 1 : 0);
        }
        coordIndex.push_back(-1);
        attributeIndex.push_back(-1);
        triangles += static_cast<std::size_t>(corners - 2);
      };
      if (checkIndexLimit) {
        // Reserve the final 11 slots for the visible decagon, and fill
        // the intervening remainder with a single smaller polygon.
        const auto prefixSlots = indexLimit - decagonSlots;
        while (coordIndex.size() + decagonSlots + triangleSlots <= prefixSlots)
          addFace(decagonCorners, false);
        const auto finalPrefixCorners = prefixSlots - coordIndex.size() - 1;
        addFace(static_cast<int>(finalPrefixCorners), false);
      } else {
        for (int face = 0; face < 4999; ++face) addFace(3, false);
      }
      addFace(decagonCorners, true);
      if (checkIndexLimit) CHECK(coordIndex.size() == indexLimit);

      auto &context = session->context();
      context.postEvent(geometry.get(), "set_coordIndex", std::move(coordIndex));
      if (checkIndexLimit) {
        context.postEvent(geometry.get(), "set_colorIndex", attributeIndex);
        context.postEvent(geometry.get(), "set_normalIndex", attributeIndex);
        context.postEvent(geometry.get(), "set_texCoordIndex", std::move(attributeIndex));
      }
      session->tick(1);
      const auto snapshot = session->fullSnapshot();
      CHECK(snapshot.added.size() == 1);
      if (snapshot.added.size() != 1) continue;
      const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
      CHECK(mesh && !mesh->droppedForSize && mesh->indices.size() == 3 * triangles);
      if (mesh && checkIndexLimit) {
        CHECK(!mesh->normals.empty() && near(mesh->normals.back().z, 1));
        CHECK(!mesh->texcoords.empty() && near(mesh->texcoords.back().x, 0.25f) &&
              near(mesh->texcoords.back().y, 0.75f));
      }
      const auto after = renderScene(context, session->extractor(), options).colorAt(16, 16);
      CHECK(after.x > 0.5f && after.y < 0.05f && after.z < 0.05f);
    }
  }
}

static void restrictedIndexedFaceCreases() {
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive"}) {
    const auto leftPixel = [&](std::string_view angle) {
      const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
          "'><Scene><Viewpoint position='0 0 5'/><Shape>"
          "<Appearance><Material ambientIntensity='0' diffuseColor='1 1 1'/></Appearance>"
          "<IndexedFaceSet coordIndex='0 1 2 3 -1 1 4 5 2 -1' creaseAngle='" +
          std::string(angle) + "'><Coordinate point='-1.6 -1 0 0 -1 0 0 1 0 -1.6 1 0 "
          "1 -1 1.5 1 1 1.5'/></IndexedFaceSet></Shape></Scene></X3D>";
      auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
      session->fullSnapshot();
      RenderOptions options;
      options.width = options.height = 32;
      options.clearColor = {0, 0, 0};
      return renderScene(session->context(), session->extractor(), options).colorAt(15, 16).x;
    };
    const auto flat = leftPixel("0");
    const auto smooth = leftPixel("3.141592653589793");
    CHECK(flat > 0.95f && smooth > 0.5f && smooth < flat - 0.04f);
  }
}

static void authoredPixelTextureCapacity() {
  const auto pixels = [](int size) {
    std::string image = std::to_string(size) + " " + std::to_string(size) + " 4";
    std::string row;
    for (int x = 0; x < size / 2; ++x) row += " 0xff000000";
    for (int x = size / 2; x < size; ++x) row += " 0x00ff00ff";
    for (int y = 0; y < size; ++y) image += row;
    return image;
  };
  const std::string maxTexture = pixels(512);
  const std::string smallerImage = pixels(256);
  const auto checkRender = [](rt::X3DDocument doc) {
    const auto report = rt::validate(doc);
    if (!report.diagnostics.empty())
      for (const auto &issue : report.diagnostics)
        std::fprintf(stderr, "%s texture fixture: %s\n", doc.profileName().c_str(), issue.message.c_str());
    CHECK(report.diagnostics.empty());
    auto session = rt::RuntimeSession::create(std::move(doc));
    session->fullSnapshot();
    RenderOptions options;
    options.width = options.height = 32;
    options.clearColor = {0, 0, 1};
    const auto frame = renderScene(session->context(), session->extractor(), options);
    const auto transparent = frame.colorAt(8, 16);
    const auto opaque = frame.colorAt(24, 16);
    CHECK(transparent.x < 0.05f && transparent.y < 0.05f && transparent.z > 0.95f);
    CHECK(opaque.x < 0.05f && opaque.y > 0.95f && opaque.z < 0.05f);
  };

  for (const std::string profile : {"Core", "Interchange", "Interactive", "MPEG4Interactive",
                                    "Immersive", "CADInterchange", "MedicalInterchange", "Full"}) {
    for (const bool useInterface : {false, true}) {
      if (profile == "Core" && !useInterface) continue;
      const bool smaller = profile == "Core" || (useInterface && profile == "MPEG4Interactive");
      const auto &image = smaller ? smallerImage : maxTexture;
      const std::string proto = useInterface
          ? "<ProtoDeclare name='AuthoredImage'><ProtoInterface><field name='pixels' type='SFImage'"
            " accessType='initializeOnly' value='" + image +
            "'/></ProtoInterface><ProtoBody><PixelTexture><IS><connect nodeField='image'"
            " protoField='pixels'/></IS></PixelTexture></ProtoBody></ProtoDeclare>"
          : "";
      const std::string texture = useInterface
          ? "<ProtoInstance name='AuthoredImage' containerField='texture'/>"
          : "<PixelTexture image='" + image + "'/>";
      const auto xml = "<X3D version='4.0' profile='" + profile +
          "'><head><component name='Core' level='2'/><component name='Geometry3D' level='2'/>"
          "<component name='Rendering' level='1'/>"
          "<component name='Shape' level='1'/><component name='Texturing' level='1'/>"
          "<component name='Lighting' level='1'/><component name='Navigation' level='1'/></head>"
          "<Scene><Viewpoint position='0 0 5'/>" + proto + "<Shape><Appearance alphaMode='BLEND'>" + texture +
          "</Appearance><IndexedFaceSet coordIndex='0 1 2 3 -1'>"
          "<Coordinate point='-2 -2 0 2 -2 0 2 2 0 -2 2 0'/>"
          "<TextureCoordinate point='0 0 1 0 1 1 0 1'/></IndexedFaceSet></Shape></Scene></X3D>";
      auto doc = x3d::codec::parseDocument(xml);
      if (profile == "Full" || profile == "MPEG4Interactive") {
        for (const auto &encoded : {x3d::codec::XmlWriter().writeDocument(doc),
                                    x3d::codec::VrmlWriter().writeDocument(doc),
                                    x3d::codec::JsonWriter().writeDocument(doc)})
          checkRender(x3d::codec::parseDocument(encoded));
      } else {
        checkRender(std::move(doc));
      }
    }
  }
}

int main() {
  using Mode = ex::TexCoordGenMode;
  using detail::texCoordGenUv;
  auto local = texCoordGenUv(Mode::Coord, {9, 8, -7}, {1, 0, 0}, true,
                             {0.25f, 0.75f, 2}, {0, 1, 0});
  CHECK(near(local.x, 0.25f) && near(local.y, 0.75f));
  auto sphere = texCoordGenUv(Mode::SphereLocal, {9, 8, -7}, {1, 0, 0}, true,
                              {}, {0, 1, 0});
  CHECK(near(sphere.x, 0.5f) && near(sphere.y, 1));
  auto back = texCoordGenUv(Mode::SphereLocal, {9, 8, -7}, {1, 0, 0}, false, {},
                            {0, 1, 0});
  CHECK(near(back.y, 0));
  auto refract = texCoordGenUv(Mode::SphereReflect, {3, 0, -4}, {0, 0, 1}, true,
                               {}, {}, {0.5f});
  CHECK(near(refract.x, 0.3f) && near(refract.y, 0));
  auto localRefract =
      texCoordGenUv(Mode::SphereReflectLocal, {9, 8, 7}, {1, 0, 0}, true,
                    {4, 2, -1}, {0, 0, 1}, {0.5f, 1, 2, 3});
  CHECK(near(localRefract.x, 0.3f) && near(localRefract.y, 0));
  auto total = texCoordGenUv(Mode::SphereReflect, {3, 0, -4}, {0, 0, 1}, true,
                             {}, {}, {2});
  CHECK(near(total.x, 0) && near(total.y, 0));
  auto zero = texCoordGenUv(Mode::Noise, {9, 8, 7}, {1, 0, 0}, true, {1, 2, 3});
  CHECK(near(zero.x, 0) &&
        near(zero.y, 0)); // gradient noise vanishes at lattice points.
  auto a = texCoordGenUv(Mode::Noise, {}, {}, true, {0.21f, 0.32f, 0.43f}, {},
                         {2, 3, 4, 1, 2, 3});
  auto b = texCoordGenUv(Mode::NoiseEye, {1.42f, 2.96f, 4.72f}, {}, true, {});
  CHECK(near(a.x, b.x) && near(a.y, b.y));
  auto c = texCoordGenUv(Mode::Noise, {}, {}, true, {0.21001f, 0.32f, 0.43f},
                         {}, {2, 3, 4, 1, 2, 3});
  CHECK(near(a.x, c.x) && near(a.y, c.y));
  CHECK(std::fabs(a.x) > 0.001f || std::fabs(a.y) > 0.001f);

  // Generated coordinates reach unlit presentation and the authored transform.
  ex::MaterialDesc material;
  material.model = ex::MaterialModel::Unlit;
  material.emissive = {1, 1, 1};
  ex::TextureRef tex;
  tex.source = ex::TextureRef::Source::Inline;
  tex.slot = ex::TextureRef::Slot::BaseColor;
  tex.inlinePixels = SFImage{2, 1, 3, {255, 0, 0, 0, 255, 0}};
  tex.hasTexCoordGen = true;
  tex.texCoordGen.mode = Mode::Coord;
  tex.generatedTransform.translationS = 0.5f;
  material.textures.push_back(tex);
  FragmentInput f;
  f.posLocal = {0.25f, 0, 0};
  f.texcoord = {0, 0};
  g::vec4 out;
  CHECK(makeUnlitShader(material, false)(f, out));
  CHECK(out.y > 0.95f && out.x < 0.05f);

  std::vector<ex::LightDesc> lights(8);
  CHECK(render_detail::buildEyeLights(lights, rt::Mat4::identity(), true)
            .size() == 9);
  CHECK(render_detail::buildEyeLights(lights, rt::Mat4::identity(), false)
            .size() == 8);
  for (auto &light : lights)
    light.intensity = 0;
  lights.back().intensity = 0.5f;
  lights.back().color = {0, 1, 0};
  lights.back().worldDirection = {0, 0, -1};
  ex::MaterialDesc eightLightMaterial;
  eightLightMaterial.model = ex::MaterialModel::Phong;
  eightLightMaterial.phong.diffuse = {0.25f, 0.25f, 0.25f};
  eightLightMaterial.phong.specular = {0, 0, 0};
  FragmentInput eightLightFragment;
  eightLightFragment.posEye = {0, 0, -1};
  eightLightFragment.normalEye = {0, 0, 1};
  auto eightLightShader = makePhongShader(
      eightLightMaterial,
      render_detail::buildEyeLights(lights, rt::Mat4::identity(), true), false);
  CHECK(eightLightShader(eightLightFragment, out));
  CHECK(near(out.x, 0.25f) && near(out.y, 0.375f) && near(out.z, 0.25f));
  const float lit = shadowPixel(false, 1, true, true);
  CHECK(lit > 0.6f);
  CHECK(shadowPixel(true, 1, true, true) < 0.02f);
  CHECK(near(shadowPixel(true, 0.5f, true, true), lit * 0.5f));
  CHECK(near(shadowPixel(true, 1, false, true), lit));
  CHECK(near(shadowPixel(true, 1, true, false), lit));
  CHECK(shadowPixel(false, 1, true, true, 1e-5f) > 0.6f);
  CHECK(shadowPixel(true, 1, true, true, 1e-5f) < 0.02f);
  CHECK(shadowPixel(false, 1, true, true, 1e5f) > 0.6f);
  CHECK(shadowPixel(true, 1, true, true, 1e5f) < 0.02f);

  // Annex B.3/B.6: 65,535 coordinates, 5,000 planar ten-vertex faces,
  // 65,535 texture coordinates and 500 children in one Group.
  std::ostringstream scene;
  scene << "<X3D profile='Interchange' version='4.0'><Scene><Group>";
  scene << "<Shape><IndexedFaceSet coordIndex='";
  for (int face = 0; face < 5000; ++face) {
    for (int j = 0; j < 10; ++j)
      scene << (face == 0 ? 65525 + j : j) << " ";
    scene << "-1 ";
  }
  scene << "'><Coordinate point='";
  for (int i = 0; i < 65535; ++i) {
    float angle = float(i % 10) * 6.28318530718f / 10;
    scene << std::cos(angle) << ' ' << std::sin(angle) << " 0 ";
  }
  scene << "'/><TextureCoordinate point='";
  for (int i = 0; i < 65535; ++i)
    scene << "0.5 0.5 ";
  scene << "'/></IndexedFaceSet></Shape>";
  for (int i = 1; i < 500; ++i)
    scene << "<Shape><Box/></Shape>";
  scene << "</Group></Scene></X3D>";
  auto session =
      rt::RuntimeSession::create(x3d::codec::parseDocument(scene.str()));
  session->fullSnapshot();
  CHECK(session->extractor().itemCount() == 500);
  const auto &mesh = *session->extractor().item(0).mesh;
  CHECK(mesh.indices.size() == 5000 * 8 * 3);

  // Full parse/extract/raster path: channel 1 and its transform must win.
  const char *multiScene = R"(<X3D profile='Interchange' version='4.0'><Scene>
<Viewpoint position='0 0 5'/><Shape><Appearance>
<MultiTexture mode='"REPLACE" "REPLACE"'><PixelTexture DEF='Pixels' image='2 1 3 0xff0000 0x00ff00'/><PixelTexture USE='Pixels'/></MultiTexture>
<MultiTextureTransform><TextureTransform/><TextureTransform translation='0.5 0'/></MultiTextureTransform>
</Appearance><IndexedFaceSet coordIndex='0 1 2 3 -1'>
<Coordinate point='-2 -2 0 2 -2 0 2 2 0 -2 2 0'/>
<MultiTextureCoordinate><TextureCoordinate point='0.25 0 0.25 0 0.25 0 0.25 0'/><TextureCoordinate point='0.25 0 0.25 0 0.25 0 0.25 0'/></MultiTextureCoordinate>
</IndexedFaceSet></Shape></Scene></X3D>)";
  auto multiSession =
      rt::RuntimeSession::create(x3d::codec::parseDocument(multiScene));
  multiSession->fullSnapshot();
  RenderOptions multiOptions;
  multiOptions.width = multiOptions.height = 32;
  auto multiFrame = renderScene(multiSession->context(),
                                multiSession->extractor(), multiOptions);
  CHECK(multiFrame.colorAt(16, 16).y > 0.95f &&
        multiFrame.colorAt(16, 16).x < 0.05f);

  // Remaining Annex B geometry capacities: validate emitted primitives,
  // not just whether the parser accepts a long array.
  auto geometryCapacity = [](const std::string &node,
                             const std::string &attributes, int points,
                             int expectedIndices, ex::Topology topology) {
    std::ostringstream xml;
    xml << "<X3D profile='Interchange' version='4.0'><Scene><Shape><" << node
        << " " << attributes << "><Coordinate point='";
    for (int i = 0; i < points; ++i) {
      const int k = i % 3;
      if (node.find("Fan") != std::string::npos) {
        const int j = i % 5002;
        const double angle = 2 * 3.141592653589793 * (j - 1) / 5000;
        xml << (j ? std::cos(angle) : 0) << " " << (j ? std::sin(angle) : 0)
            << " 0 ";
      } else if (node.find("Strip") != std::string::npos) {
        xml << i / 2 << " " << i % 2 << " 0 ";
      } else
        xml << (k == 1 ? 1 : 0) << " " << (k == 2 ? 1 : 0) << " 0 ";
    }
    xml << "'/></" << node << "></Shape></Scene></X3D>";
    auto session =
        rt::RuntimeSession::create(x3d::codec::parseDocument(xml.str()));
    session->fullSnapshot();
    CHECK(session->extractor().itemCount() == 1);
    if (session->extractor().itemCount() == 1) {
      const auto &mesh = *session->extractor().item(0).mesh;
      CHECK(mesh.topology == topology);
      CHECK(mesh.indices.size() == static_cast<std::size_t>(expectedIndices));
    }
  };
  geometryCapacity("TriangleSet", "", 45000, 45000, ex::Topology::Triangles);
  geometryCapacity("TriangleFanSet", "fanCount='5002 5002 5002'", 15006, 45000,
                   ex::Topology::Triangles);
  geometryCapacity("TriangleStripSet", "stripCount='5002 5002 5002'", 15006,
                   45000, ex::Topology::Triangles);
  geometryCapacity("LineSet", "vertexCount='15000'", 15000, 29998,
                   ex::Topology::Lines);
  geometryCapacity("PointSet", "", 5000, 5000, ex::Topology::Points);
  std::ostringstream triangleIndices, chainIndices;
  for (int i = 0; i < 15000; ++i)
    triangleIndices << i % 3 << " ";
  for (int i = 0; i < 5002; ++i)
    chainIndices << i << " ";
  geometryCapacity("IndexedTriangleSet",
                   "index='" + triangleIndices.str() + "'", 3, 15000,
                   ex::Topology::Triangles);
  geometryCapacity("IndexedTriangleFanSet",
                   "index='" + chainIndices.str() + " -1'", 5002, 15000,
                   ex::Topology::Triangles);
  geometryCapacity("IndexedTriangleStripSet",
                   "index='" + chainIndices.str() + " -1'", 5002, 15000,
                   ex::Topology::Triangles);
  geometryCapacity("IndexedLineSet",
                   "coordIndex='" + triangleIndices.str() + "'", 3, 29998,
                   ex::Topology::Lines);

  // The last two vertices of a full-sized line are the only horizontal
  // segment in view. Both line nodes must present that segment.
  std::string linePoints;
  for (int i = 0; i < 14998; ++i) linePoints += "20 20 0 ";
  linePoints += "-1 0 0 1 0 0";
  std::string lineIndices;
  for (int i = 0; i < 15000; ++i) lineIndices += std::to_string(i) + " ";
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange"}) {
    for (const bool indexed : {false, true}) {
      const auto shape = indexed ? "<IndexedLineSet coordIndex='" + lineIndices + "'>"
                                 : std::string("<LineSet vertexCount='15000'>");
      const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
          "'><Scene><Viewpoint position='0 0 5'/><Shape><Appearance>"
          "<Material diffuseColor='0 0 0' emissiveColor='1 0 0'/></Appearance>" + shape +
          "<Coordinate point='" + linePoints + "'/>" +
          (indexed ? "</IndexedLineSet>" : "</LineSet>") + "</Shape></Scene></X3D>";
      auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
      session->fullSnapshot();
      RenderOptions opt;
      opt.width = opt.height = 32;
      const auto frame = renderScene(session->context(), session->extractor(), opt);
      bool renderedCenter = false;
      for (int y : {15, 16}) {
        const auto pixel = frame.colorAt(16, y);
        renderedCenter |= pixel.x > 0.95f && pixel.y < 0.05f && pixel.z < 0.05f;
      }
      CHECK(renderedCenter);
    }
  }

  // Keep every triangle out of view except the last one after the ROUTE.
  // Its visible pixel depends on the end of a full 15,000-coordinate row.
  std::string offscreen;
  for (int face = 0; face < 4999; ++face)
    offscreen += "19 -1 0 21 -1 0 20 1 0 ";
  const auto initialRow = offscreen + "19 -1 0 21 -1 0 20 1 0 ";
  const auto finalRow = offscreen + "-1 -1 0 1 -1 0 0 1 0";
  for (const char *profile : {"Interchange", "Interactive", "MPEG4Interactive", "Immersive", "Full"}) {
    const auto xml = std::string("<X3D version='4.0' profile='") + profile +
        "'><Scene><Viewpoint position='0 0 5'/><Background skyColor='0 0 0'/>"
        "<Shape><Appearance><Material diffuseColor='0 0 0' emissiveColor='1 0 0'/>"
        "</Appearance><TriangleSet><Coordinate DEF='Points' point='" + initialRow +
        "'/></TriangleSet></Shape><CoordinateInterpolator DEF='Motion' key='0 1' keyValue='" +
        initialRow + finalRow + "'/><ROUTE fromNode='Motion' fromField='value_changed' "
        "toNode='Points' toField='set_point'/></Scene></X3D>";
    auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
    CHECK(session->routes().routesAdded == 1);
    RenderOptions opt;
    opt.width = opt.height = 32;
    session->fullSnapshot();
    const auto before = renderScene(session->context(), session->extractor(), opt).colorAt(16, 16);
    CHECK(before.x < 0.05f);
    const auto motion = session->scene().resolve("Motion");
    CHECK(motion);
    if (!motion) continue;
    session->context().postEvent(motion.get(), "set_fraction", SFFloat{1});
    session->tick(1);
    session->fullSnapshot();
    const auto after = renderScene(session->context(), session->extractor(), opt).colorAt(16, 16);
    CHECK(after.x > 0.95f && after.y < 0.05f && after.z < 0.05f);
  }

  // Only the last coordinate completes the visible triangle, and each
  // corner uses the last color. An RGBA tail also lets the background through.
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange"}) {
    const int capacity = profile == "Immersive" || profile == "Full" ? 15000 : 65535;
    const auto index = std::to_string(capacity - 1);
    std::string points = "-1 -1 0 1 -1 0 ";
    for (int i = 2; i < capacity - 1; ++i) points += "-1 -1 0 ";
    points += "0 1 0";
    for (const bool rgba : {false, true}) {
      const std::string type = rgba ? "ColorRGBA" : "Color";
      std::string values;
      for (int i = 1; i < 15000; ++i) values += rgba ? "1 0 0 1 " : "1 0 0 ";
      values += rgba ? "0 1 0 0.25" : "0 1 0";
      const std::string appearance = rgba ? "<Appearance alphaMode='BLEND'>" : "<Appearance>";
      const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
          "'><Scene><Viewpoint position='0 0 5'/><Shape>" + appearance +
          "<Material diffuseColor='1 1 1' ambientIntensity='0'/></Appearance>"
          "<IndexedFaceSet coordIndex='0 1 " + index + " -1' colorIndex='14999 14999 14999 -1'>"
          "<Coordinate point='" + points + "'/><" + type + " color='" + values +
          "'/></IndexedFaceSet></Shape></Scene></X3D>";
      auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
      session->fullSnapshot();
      RenderOptions opt;
      opt.width = opt.height = 32;
      opt.clearColor = {0, 0, 1};
      const auto sample = renderScene(session->context(), session->extractor(), opt).colorAt(16, 16);
      CHECK(sample.x < 0.05f);
      if (rgba) {
        CHECK(sample.y > 0.1f && sample.z > sample.y);
      } else {
        CHECK(sample.y > 0.5f && sample.z < 0.05f);
      }
    }

    const int texCapacity = profile == "Interactive" || profile == "Immersive" ||
                            profile == "Full" ? 15000 : 65535;
    const auto texIndex = std::to_string(texCapacity - 1);
    std::string uv;
    for (int i = 1; i < texCapacity; ++i) uv += "0.25 0.5 ";
    uv += "0.75 0.5";
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><Viewpoint position='0 0 5'/><Shape><Appearance>"
        "<Material diffuseColor='1 1 1' ambientIntensity='0'/>"
        "<PixelTexture image='2 1 3 0xff0000 0x00ff00'/></Appearance>"
        "<IndexedFaceSet coordIndex='0 1 " + index + " -1' texCoordIndex='" +
        texIndex + " " + texIndex + " " + texIndex + " -1'><Coordinate point='" + points +
        "'/><TextureCoordinate point='" + uv + "'/></IndexedFaceSet></Shape></Scene></X3D>";
    auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
    session->fullSnapshot();
    RenderOptions opt;
    opt.width = opt.height = 32;
    const auto sample = renderScene(session->context(), session->extractor(), opt).colorAt(16, 16);
    CHECK(sample.y > 0.5f && sample.x < 0.05f && sample.z < 0.05f);
  }

  // Annex F.6: exercise the same payload in the document and the live cascade.
  auto arrayCapacity = []<typename T>(X3DFieldType type, const T &value, std::size_t count) {
    std::vector<T> values(count, value);
    if constexpr (std::is_same_v<T, SFString>) {
      values.back().replace(0, 2, "ab");
    } else {
      values.back() = T{};
    }
    const auto wire = x3d::codec::formatValue(type, std::any(values));
    const auto world = std::string(
        "<X3D profile='Full' version='4.0'><Scene>"
        "<ProtoDeclare name='Array'><ProtoInterface>"
        "<field name='values' accessType='inputOutput' type='") +
        x3d::codec::fieldTypeName(type) +
        "' value='" + x3d::codec::formatValue(type, std::vector<T>{value}) +
        "'/></ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>"
        "<ProtoInstance DEF='Source' name='Array'><fieldValue name='values' value='" +
        wire + "'/></ProtoInstance><ProtoInstance DEF='Sink' name='Array'/>"
        "<ROUTE fromNode='Source' fromField='values_changed' "
        "toNode='Sink' toField='set_values'/></Scene></X3D>";
    auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(world));
    const auto source = session->scene().resolve("Source");
    const auto sink = session->scene().resolve("Sink");
    CHECK(source && sink);
    if (!source || !sink) return;

    auto &ctx = session->context();
    const auto authored = ctx.authorFields().getValue(*source, "values");
    const auto *authoredValues = std::any_cast<std::vector<T>>(&authored);
    CHECK(authoredValues && authoredValues->size() == count);
    if (!authoredValues) return;
    CHECK(x3d::codec::formatValue(type, authored) == wire);
    const auto initialSink = ctx.authorFields().getValue(*sink, "values");
    const auto *initialValues = std::any_cast<std::vector<T>>(&initialSink);
    CHECK(initialValues && initialValues->size() == 1);
    int deliveries = 0;
    ctx.observe(sink.get(), "values", [&](const auto &event) {
      ++deliveries;
      CHECK(event.time == 1 && event.type() == type);
      CHECK(x3d::codec::formatValue(type, event.value) == wire);
    });
    CHECK(ctx.postEvent(source.get(), "set_values", authored) == rt::FieldWriteResult::Ok);
    session->tick(1);
    CHECK(deliveries == 1);
    CHECK(x3d::codec::formatValue(type, ctx.authorFields().getValue(*sink, "values")) == wire);
  };
  arrayCapacity(X3DFieldType::MFColor, SFColor{0.25f, 0.5f, 0.75f}, 15000);
  arrayCapacity(X3DFieldType::MFColorRGBA, SFColorRGBA{0.25f, 0.5f, 0.75f, 1},
                15000);
  arrayCapacity(X3DFieldType::MFDouble, 1.23456789123e12, 1000);
  arrayCapacity(X3DFieldType::MFFloat, 1.25f, 1000);
  arrayCapacity(X3DFieldType::MFInt32, -2147483647, 20000);
  arrayCapacity(X3DFieldType::MFRotation, SFRotation{0, 1, 0, 0.5f}, 1000);
  arrayCapacity(X3DFieldType::MFTime, 1.23456789123e12, 1000);
  arrayCapacity(X3DFieldType::MFVec2f, SFVec2f{0.25f, 0.75f}, 15000);
  arrayCapacity(X3DFieldType::MFVec2d, SFVec2d{1.23456789123e12, 1e-12}, 15000);
  arrayCapacity(X3DFieldType::MFVec3f, SFVec3f{0.25f, 0.75f, 1}, 15000);
  arrayCapacity(X3DFieldType::MFVec3d, SFVec3d{1.23456789123e12, 1e-12, -1e12},
                15000);
  // Table F.4 also sets capacity requirements for matrices and 4D vectors.
  arrayCapacity(X3DFieldType::MFVec4f, SFVec4f{0.25f, 0.75f, 1, 2}, 15000);
  arrayCapacity(X3DFieldType::MFVec4d, SFVec4d{1.23456789123e12, 1e-12, -1e12, 2.5}, 15000);
  arrayCapacity(X3DFieldType::MFMatrix3f, SFMatrix3f{{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}}}, 256);
  arrayCapacity(X3DFieldType::MFMatrix3d, SFMatrix3d{{{1e-12, 2, 3}, {4, 5, 6}, {7, 8, 9}}}, 256);
  arrayCapacity(X3DFieldType::MFMatrix4f,
                SFMatrix4f{{{1, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}, {13, 14, 15, 16}}}, 256);
  arrayCapacity(X3DFieldType::MFMatrix4d,
                SFMatrix4d{{{1e-12, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}, {13, 14, 15, 16}}}, 256);
  const std::string longString(30000, 's');
  CHECK(std::any_cast<SFString>(x3d::codec::parseValue(
            X3DFieldType::SFString, longString)) == longString);
  std::string unicodeString;
  unicodeString.reserve(30000);
  for (int i = 0; i < 15000; ++i) unicodeString += "\xc3\xa9";
  arrayCapacity(X3DFieldType::MFString, unicodeString, 10);
  nodeArrayCapacity();
  const std::string defName(50, 'N');
  auto namedDocument = x3d::codec::parseDocument(
      "<X3D profile='Interchange' version='4.0'><Scene><WorldInfo DEF='" +
      defName + "' title='" + unicodeString + "'/></Scene></X3D>");
  CHECK(namedDocument.scene.defs.count(defName) == 1);
  CHECK(rt::geombounds::getField<SFString>(
            *namedDocument.scene.defs.at(defName), "title", {}) == unicodeString);

  // Named material mapping also selects its transform when children are
  // reordered.
  const std::string namedScene =
      R"(<X3D profile='Interchange' version='4.0'><Scene>
<Viewpoint position='0 0 5'/><Shape><Appearance>
<UnlitMaterial emissiveTextureMapping='second'><PixelTexture containerField='emissiveTexture' image='2 1 3 0xff0000 0x00ff00'/></UnlitMaterial>
<MultiTextureTransform><TextureTransform mapping='second' translation='0.5 0'/><TextureTransform mapping='first'/></MultiTextureTransform>
</Appearance><IndexedFaceSet coordIndex='0 1 2 3 -1'>
<Coordinate point='-2 -2 0 2 -2 0 2 2 0 -2 2 0'/>
<MultiTextureCoordinate><TextureCoordinate mapping='first' point='0.25 0 0.25 0 0.25 0 0.25 0'/><TextureCoordinate mapping='second' point='0.25 0 0.25 0 0.25 0 0.25 0'/></MultiTextureCoordinate>
</IndexedFaceSet></Shape></Scene></X3D>)";
  auto namedSession =
      rt::RuntimeSession::create(x3d::codec::parseDocument(namedScene));
  namedSession->fullSnapshot();
  auto namedFrame = renderScene(namedSession->context(),
                                namedSession->extractor(), multiOptions);
  CHECK(namedFrame.colorAt(16, 16).y > 0.95f &&
        namedFrame.colorAt(16, 16).x < 0.05f);

  authoredPixelTextureCapacity();

  // Required PixelTexture dimensions and fully transparent/opaque pixels.
  ex::TextureRef large;
  large.source = ex::TextureRef::Source::Inline;
  large.inlinePixels =
      SFImage{512, 512, 4, std::vector<std::uint8_t>(512 * 512 * 4, 255)};
  large.inlinePixels.data[3] = 0;
  auto image = Texture::fromRef(large, false);
  CHECK(image.valid());
  CHECK(image.sample({0.5f / 512, 0.5f / 512}).w < 0.01f);
  CHECK(image.sample({0.5f, 0.5f}).w > 0.99f);

  // Minification must use the authored filter, rather than magnification.
  ex::TextureRef filter;
  filter.source = ex::TextureRef::Source::Inline;
  filter.inlinePixels =
      SFImage{2, 2, 3, {255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255}};
  filter.extSampler.generateMipmaps = true;
  filter.extSampler.minificationFilter = ex::MinFilter::AvgPixelAvgMipmap;
  auto mip = Texture::fromRef(filter, false);
  auto averaged = mip.sample({0.25f, 0.25f}, {1, 0}, {0, 1});
  CHECK(near(averaged.x, 0.5f) && near(averaged.y, 0.5f) &&
        near(averaged.z, 0.5f));
  filter.extSampler.generateMipmaps = false;
  filter.extSampler.minificationFilter = ex::MinFilter::NearestPixel;
  auto nearest =
      Texture::fromRef(filter, false).sample({0.4f, 0.4f}, {1, 0}, {0, 1});
  CHECK(near(nearest.x, 1) && near(nearest.y, 0) && near(nearest.z, 0));

  // Fetch/decode composition: URL extension is not a format oracle.
  auto read = [](const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
  };
  const auto png =
      read(std::string(X3D_CPURASTER_ASSET_DIR) +
           "/../../../runtime/io/tests/fixtures/texture/rgba_gradient.png");
  CHECK(!png.empty());
  auto decoder = x3d::runtime::io::stb::makeStbTextureResolver(
      [png](const std::string &url, ex::AssetKind kind) {
        CHECK(kind == ex::AssetKind::Texture);
        if (url == "pending")
          return ex::AssetResult::makePending();
        if (url == "missing")
          return ex::AssetResult::makeFailed();
        return ex::AssetResult::makeReady(png);
      });
  CHECK(decoder("pending").pending());
  CHECK(decoder("missing").failed());
  auto decoded = decoder("ftp://fixture/no-extension");
  CHECK(decoded.ready() && decoded.pixels->width == 16 &&
        decoded.pixels->height == 16);
  // All ten URL candidates remain available in authored fallback order.
  ex::TextureRef fallback;
  fallback.source = ex::TextureRef::Source::Url;
  for (int i = 0; i < 9; ++i)
    fallback.url.push_back("missing" + std::to_string(i));
  fallback.url.push_back("ready");
  int attempted = 0;
  auto fallbackDecoder = x3d::runtime::io::stb::makeStbTextureResolver(
      [&](const std::string &url, ex::AssetKind) {
        CHECK(url == fallback.url[static_cast<std::size_t>(attempted)]);
        ++attempted;
        return url == "ready" ? ex::AssetResult::makeReady(png)
                              : ex::AssetResult::makeFailed();
      });
  std::vector<ex::TextureRef> fallbacks{fallback};
  ex::resolveTextureRefs(fallbacks, fallbackDecoder);
  CHECK(attempted == 10 && fallbacks.front().resolvedPixels.ready());

  const auto jpeg = read(std::string(X3D_CPURASTER_ASSET_DIR) +
                         "/models/lion_head/lion_head_diff_1k.jpg");
  auto jpgDecoder = x3d::runtime::io::stb::makeStbTextureResolver(
      [jpeg](const std::string &, ex::AssetKind) {
        return ex::AssetResult::makeReady(jpeg);
      });
  CHECK(jpgDecoder("http://fixture/wrong.png").ready());
  CHECK(x3d::runtime::io::stb::makeStbTextureResolver(
            [](const std::string &, ex::AssetKind) {
              return ex::AssetResult::makeReady({1, 2, 3});
            })("corrupt")
            .failed());

  // Each stage samples its own channel; the second REPLACE must be green.
  tex.hasTexCoordGen = false;
  tex.inlinePixels = SFImage{2, 1, 3, {255, 0, 0, 0, 255, 0}};
  tex.multiMode = "REPLACE";
  tex.channel = 0;
  material.textures = {tex};
  tex.channel = 1;
  material.textures.push_back(tex);
  f.texcoordSets = {{0.25f, 0}, {0.75f, 0}};
  CHECK(makeUnlitShader(material, false)(f, out));
  CHECK(out.y > 0.95f && out.x < 0.05f);
  material.textures[1].slot = ex::TextureRef::Slot::Emissive;
  material.textures.erase(material.textures.begin());
  CHECK(makeUnlitShader(material, false)(f, out));
  CHECK(out.y > 0.95f && out.x < 0.05f);
  f.texcoordSets.clear();

  // Numeric operator oracles: Table 18.3, including separate RGB/alpha modes.
  g::vec4 arg1{0.2f, 0.4f, 0.6f, 0.25f}, arg2{0.8f, 0.6f, 0.4f, 0.75f};
  CHECK(near(detail::multiCombine("ADDSMOOTH", arg1, arg2).x, 0.84f));
  CHECK(
      near(detail::multiCombine("BLENDTEXTUREALPHA", arg1, arg2).x, 0.65f));
  CHECK(
      near(detail::multiCombine("BLENDCURRENTALPHA", arg1, arg2, 1, 1, arg2.w).x, 0.35f));
  CHECK(near(detail::multiCombine("BLENDDIFFUSEALPHA", arg1, arg2, 0.5f).x,
             0.5f));
  CHECK(
      near(detail::multiCombine("BLENDFACTORALPHA", arg1, arg2, 1, 0.5f).x,
           0.5f));
  CHECK(near(detail::multiCombine("MODULATEALPHA_ADDCOLOR", arg1, arg2).x,
             0.4f));
  CHECK(
      near(detail::multiCombine("MODULATEINVALPHA_ADDCOLOR", arg1, arg2).x,
           0.8f));
  CHECK(
      near(detail::multiCombine("MODULATEINVCOLOR_ADDALPHA", arg1, arg2).x,
           0.89f));
  CHECK(near(detail::multiCombine("DOTPRODUCT3", arg1, arg1).x, 0.44f));
  tex.hasTexCoordGen = false;
  tex.inlinePixels = SFImage{1, 1, 4, {128, 128, 128, 64}};
  tex.multiMode = "MODULATE, REPLACE";
  material.textures = {tex};
  CHECK(makeUnlitShader(material, false)(f, out));
  CHECK(near(out.x, 128.0f / 255) && near(out.w, 64.0f / 255));

  // Coordinate-channel selection must not reorder authored texture stages.
  ex::TextureRef firstStage;
  firstStage.source = ex::TextureRef::Source::Inline;
  firstStage.inlinePixels = SFImage{1, 1, 3, {0, 255, 0}};
  firstStage.channel = 1;
  firstStage.multiMode = "REPLACE";
  auto lastStage = firstStage;
  lastStage.inlinePixels = SFImage{1, 1, 3, {255, 0, 0}};
  lastStage.channel = 0;
  material.textures = {firstStage, lastStage};
  CHECK(makeUnlitShader(material, false)(f, out));
  CHECK(out.x > 0.95f && out.y < 0.05f);

  // Non-base material slots use their own coordinate channel.
  ex::MaterialDesc ambientMaterial;
  ambientMaterial.model = ex::MaterialModel::Phong;
  ambientMaterial.phong.diffuse = {1, 1, 1};
  ambientMaterial.phong.ambientIntensity = 1;
  ambientMaterial.phong.specular = {0, 0, 0};
  ex::TextureRef ambientTexture;
  ambientTexture.slot = ex::TextureRef::Slot::Ambient;
  ambientTexture.source = ex::TextureRef::Source::Inline;
  ambientTexture.channel = 1;
  ambientTexture.inlinePixels = SFImage{2, 1, 3, {255, 0, 0, 0, 255, 0}};
  ambientTexture.extSampler.magnificationFilter = ex::MagFilter::NearestPixel;
  ambientMaterial.textures = {ambientTexture};
  EyeLight ambientLight;
  ambientLight.ambientIntensity = 1;
  ambientLight.color = {1, 1, 1};
  ambientLight.dirEye = {0, 0,
                         1}; // diffuse faces away, only ambient contributes.
  FragmentInput ambientFragment;
  ambientFragment.normalEye = {0, 0, 1};
  ambientFragment.posEye = {0, 0, -1};
  ambientFragment.texcoord = {0.25f, 0};
  ambientFragment.texcoordSets = {{0.25f, 0}, {0.75f, 0}};
  glsl::vec4 ambientResult;
  CHECK(makePhongShader(ambientMaterial, {ambientLight}, false)(ambientFragment,
                                                                ambientResult));
  CHECK(ambientResult.y > 0.95f && ambientResult.x < 0.05f);

  indexedFaceCapacities();
  restrictedIndexedFaceCreases();
  std::printf("Interchange acceptance: %d failures\n", failures);
  return failures ? 1 : 0;
}
