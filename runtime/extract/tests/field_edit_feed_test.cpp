// A host that applies every RenderDelta must hold what a fresh extractor builds.
#include "PackedMesh.hpp"
#include "RuntimeSession.hpp"
#include "Visibility.hpp"
#include "Volume.hpp"
#include "X3DParse.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <any>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace field_edit_feed {
namespace {

using Node = std::shared_ptr<X3DNode>;

// Content that carries every kind of per-placement state.
const char *const kContent[] = {
    "<Shape><Appearance><Material/></Appearance><Box/></Shape>",
    "<Shape><Appearance alphaMode='MASK'><Material><ImageTexture containerField='diffuseTexture' url='\"a.png\"'/></Material>"
    "<TextureTransform translation='1 0'/><TextureProperties containerField='textureProperties'/></Appearance>"
    "<IndexedFaceSet coordIndex='0 1 2 -1 0 2 3 -1'><Coordinate point='0 0 0 1 0 0 1 1 0 0 1 0'/>"
    "<TextureCoordinate point='0 0 1 0 1 1 0 1'/><Color color='1 0 0 0 1 0 0 0 1 1 1 1'/></IndexedFaceSet></Shape>",
    "<Group><Shape DEF='%S'><Appearance DEF='%A'><PhysicalMaterial/><LineProperties/><FillProperties/><PointProperties/></Appearance>"
    "<Sphere/></Shape><Transform translation='0 3 0'><Shape USE='%S'/></Transform>"
    "<Shape castShadow='false'><Appearance USE='%A'/><IndexedLineSet coordIndex='0 1 -1'><Coordinate point='0 0 0 1 1 1'/></IndexedLineSet></Shape></Group>",
    "<Shape><Appearance><Material/><Material containerField='backMaterial'><ImageTexture containerField='emissiveTexture' url='\"late.png\"'/></Material>"
    "<MultiTexture><ImageTexture url='\"b.png\"'/><ImageTexture url='\"late.png\"'/></MultiTexture>"
    "<MultiTextureTransform><TextureTransform/><TextureTransform scale='2 2'/></MultiTextureTransform></Appearance>"
    "<Extrusion/></Shape>",
    "<Shape><Appearance><Material/><ComposedShader language='GLSL'><field name='tint' type='SFColor' accessType='inputOutput' value='1 0 0'/>"
    "<field name='map' type='SFNode' accessType='inputOutput'><ImageTexture url='\"late.png\"'/></field>"
    "<ShaderPart url='\"data:text/plain,void main(){}\"'/><ShaderPart type='FRAGMENT' url='\"data:text/plain,void main(){}\"'/></ComposedShader></Appearance><Cone/></Shape>",
    "<Shape castShadow='false'><Appearance><Material/></Appearance><InlineGeometry url='\"packed\"'/></Shape>",
    "<Group><Shape DEF='%P'><Appearance><UnlitMaterial/></Appearance><InlineGeometry url='\"packed\"'/></Shape>"
    "<Transform translation='2 0 0'><Shape USE='%P'/></Transform></Group>",
    "<Group><ClipPlane plane='0 1 0 1'/><Shape><Box/></Shape><LocalFog visibilityRange='9'/><Shape><Cylinder/></Shape></Group>",
    "<Transform rotation='0 1 0 1'><LocalFog enabled='false' visibilityRange='4'/><PointLight global='false'/><Shape><Box/></Shape></Transform>",
    "<Group><DirectionalLight/><SpotLight global='false' on='false'/><Shape><Appearance><Material/></Appearance><Cone/></Shape></Group>",
    "<Shape><Appearance><Material/></Appearance><IndexedFaceSet coordIndex='-1'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape>",
    "<HAnimHumanoid><HAnimJoint name='r' containerField='skeleton' skinCoordIndex='0 1' skinCoordWeight='1 1'>"
    "<HAnimDisplacer containerField='displacers' coordIndex='1' displacements='0 0 1' weight='.5'/>"
    "<HAnimJoint name='c' center='0 1 0' skinCoordIndex='2' skinCoordWeight='1'/>"
    "<HAnimSegment><Shape><Box size='.1 .1 .1'/></Shape></HAnimSegment></HAnimJoint>"
    "<Coordinate DEF='%C' containerField='skinCoord' point='0 0 0 1 0 0 0 1 0'/>"
    "<Shape containerField='skin'><Appearance><Material/></Appearance><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='%C'/></IndexedFaceSet></Shape></HAnimHumanoid>",
    "<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' image='1 1 1 2 255 0'/><OpacityMapVolumeStyle/></VolumeData>",
    "<ParticleSystem geometryType='GEOMETRY' enabled='false'><PointEmitter/><Appearance><Material/></Appearance><Box/></ParticleSystem>",
    "<TransmitterPdu whichGeometry='1'/>",
    "<Shape bboxDisplay='true'><Appearance><Material/></Appearance><ElevationGrid xDimension='2' zDimension='2' height='0 1 0 1'/></Shape>",
    "<Shape><Appearance><Material/></Appearance><IndexedTriangleSet index='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/><Normal vector='0 0 1 0 0 1 0 0 1'/>"
    "<TextureCoordinateGenerator/></IndexedTriangleSet></Shape>",
    "<Shape><Appearance><Material><RenderedTexture containerField='emissiveTexture' width='8' height='8'><Shape><Box/></Shape><Background/><Viewpoint/></RenderedTexture></Material></Appearance><Box/></Shape>",
    "<Shape><Appearance><Material/><GeneratedCubeMapTexture update='ALWAYS'/></Appearance><Box/></Shape>",
    "<Group><EnvironmentLight/><TextureProjector><ImageTexture url='\"a.png\"'/></TextureProjector></Group>",
    "<Shape><Appearance><Material/></Appearance><PointSet><Coordinate point='0 0 0 1 1 1'/></PointSet></Shape>",
    "<Shape><Appearance><Material/></Appearance><NurbsPatchSurface uDimension='2' vDimension='2' uOrder='2' vOrder='2' uKnot='0 0 1 1' vKnot='0 0 1 1'>"
    "<Coordinate containerField='controlPoint' point='0 0 0 1 0 0 0 1 0 1 1 1'/></NurbsPatchSurface></Shape>",
    "<Shape><Appearance><Material/></Appearance><Text string='\"ab\" \"c\"'><FontStyle justify='\"MIDDLE\"'/></Text></Shape>",
    "<Shape><Appearance><Material/></Appearance><Text string='\"a\"'><ScreenFontStyle pointSize='9'/></Text></Shape>",
    "<HAnimHumanoid><HAnimSegment containerField='segments' name='s'/><HAnimJoint containerField='skeleton'><HAnimSegment><Coordinate DEF='%C' containerField='coord' point='0 0 0 1 0 0 0 1 0'/>"
    "<HAnimDisplacer containerField='displacers' coordIndex='1' displacements='0 0 1' weight='.5'/>"
    "<Shape><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='%C'/></IndexedFaceSet></Shape></HAnimSegment></HAnimJoint></HAnimHumanoid>",
    "<GeoLocation geoCoords='0 0 0'><GeoOrigin geoCoords='0 0 1'/><Group><ClipPlane plane='1 0 0 1'/><Shape><Box/></Shape></Group></GeoLocation>",
    "<GeoTransform><GeoOrigin geoCoords='0 0 1'/><ClipPlane plane='1 0 0 1'/><LocalFog visibilityRange='3'/><Shape><Box/></Shape></GeoTransform>",
    "<Shape><Appearance><Material/><ComposedTexture3D><ImageTexture url='\"late.png\"'/><ImageTexture url='\"a.png\"'/></ComposedTexture3D></Appearance><Box/></Shape>",
    "<Shape><Appearance><Material/><ComposedCubeMapTexture><ImageTexture containerField='frontTexture' url='\"late.png\"'/></ComposedCubeMapTexture></Appearance><Box/></Shape>",
    "<ScreenGroup><PointLight global='false'/><LocalFog visibilityRange='2'/><Shape><Appearance><PointProperties/><UnlitMaterial/></Appearance><Box/></Shape></ScreenGroup>",
    "<LayoutGroup><Layout containerField='layout' size='.5 1'/><DirectionalLight/><SpotLight/><Shape><Box/></Shape></LayoutGroup>",
    "<SegmentedVolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' image='1 1 1 2 255 0'/><PixelTexture3D containerField='segmentIdentifiers' image='1 1 1 1 1'/><ToneMappedVolumeStyle/></SegmentedVolumeData>",
    "<GaussianSplats/>",
    "<Group><Shape><Appearance><Material/></Appearance><IndexedFaceSet DEF='%P' coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape>"
    "<Shape><Appearance><Material ambientIntensity='.4'/><Material containerField='backMaterial'/></Appearance><IndexedFaceSet USE='%P'/></Shape></Group>",
};

const char *const kFrames[] = {
    "<Group>%</Group>",
    "<Transform translation='3 0 0'>%</Transform>",
    "<Transform rotation='1 0 0 1' scale='1 2 1'><Transform translation='0 1 0'>%</Transform></Transform>",
    "<Billboard>%</Billboard>",
    "<Switch whichChoice='0'><Group>%</Group><Shape><Box/></Shape></Switch>",
    "<LOD range='6'><Group>%</Group><Shape><Sphere/></Shape></LOD>",
    "<Collision>%</Collision>",
    "<StaticGroup>%</StaticGroup>",
    "<Anchor>%</Anchor>",
    "<Viewport clipBoundary='0 .5 0 1'>%</Viewport>",
    "<CADLayer>%</CADLayer>",
    "<Group DEF='%G'>%</Group><Transform translation='0 0 -4'><Group USE='%G'/></Transform>",
};

PackedMesh triangle() {
  static const float points[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
  PackedMesh mesh;
  std::vector<std::uint8_t> bytes(sizeof points);
  std::memcpy(bytes.data(), points, sizeof points);
  VertexBufferView view;
  view.component_type = ComponentType::Float;
  view.components_per_vertex = 3;
  view.vertex_count = 3;
  mesh.set_attrib(VertexAttrib::Position, view, std::move(bytes));
  mesh.vertex_count = 3;
  return mesh;
}

const char *const kViews =
    "<Viewpoint position='0 0 10'/><NavigationInfo visibilityLimit='12'/><Fog visibilityRange='30'/><Background skyColor='0 0 1'/>";

struct Host {
  std::map<RenderItemId, RenderItem> items;
  std::vector<LightDesc> lights;
  std::vector<LocalFogDesc> localFogs;
  std::optional<CameraDesc> camera;
  std::optional<FogDesc> fog;
  std::optional<BackgroundDesc> background;
  std::map<std::pair<const X3DNode *, std::uint64_t>, std::vector<SFVec3f>> uploads;
};

struct World {
  std::unique_ptr<RuntimeSession> session;
  std::mt19937 random;
  Host host;
  double time = 0;
  bool late = false, packedReady = true;
  std::string log;
  std::set<std::string> covered; // the kinds of state that check() compared
  std::vector<std::pair<Node, FieldInfo>> fields;

  std::size_t below(std::size_t n) { return random() % n; }
  template <class T, std::size_t N> const T &any(const T (&from)[N]) { return from[below(N)]; }

  static std::string fill(std::string text, const std::string &body, int id) {
    for (const char *name : {"%S", "%A", "%P", "%C", "%G"})
      for (auto at = text.find(name); at != std::string::npos; at = text.find(name))
        text.replace(at, 2, name[1] + std::to_string(id));
    if (const auto at = text.find('%'); at != std::string::npos) text.replace(at, 1, body);
    return text;
  }

  std::string content(int &id) {
    std::string out;
    for (std::size_t i = 0, n = 1 + below(3); i < n; ++i) {
      auto text = fill(any(kContent), "", id++);
      for (std::size_t depth = below(3); depth > 0; --depth) text = fill(any(kFrames), text, id++);
      out += text;
    }
    return out;
  }

  SceneExtractor fresh() const {
    const auto &ex = session->extractor();
    return SceneExtractor(session->context(), session->scene(), ex.meshOptions(),
                          [this](const std::string &url) { return pixels(url); });
  }

  TexturePixelResult pixels(const std::string &url) const {
    static const auto image = std::make_shared<const TexturePixels>(TexturePixels{2, 1, std::vector<std::uint8_t>(8, 255)});
    if (url == "late.png" && !late) return TexturePixelResult::makePending();
    return url.ends_with(".png") ? TexturePixelResult::makeReady(image) : TexturePixelResult::makeFailed();
  }

  static std::string urlOf(const X3DNode &node) {
    for (const auto &field : node.fields())
      if (field.x3dName == "url") {
        const auto urls = std::any_cast<MFString>(field.get(node));
        return urls.empty() ? "" : urls.front();
      }
    return "";
  }

  explicit World(unsigned seed) : random(seed) {
    int id = 0;
    std::string scene = kViews;
    if (seed % 4 == 0)
      scene = "<LayerSet activeLayer='1' order='0 1 2'><Layer>" + scene + content(id) + "</Layer><LayoutLayer><Layout containerField='layout' size='.5 .5'/>" +
              content(id) + "</LayoutLayer></LayerSet>" + content(id);
    else scene += content(id) + content(id);
    log = scene;
    SessionOptions options;
    options.textureResolver = [this](const std::string &url) { return pixels(url); };
    options.meshOptions.externalGeometryResolver = [this](const ExternalGeometryRequest &request) -> ExternalGeometryResult {
      const auto urls = urlOf(*request.node);
      if (urls == "none") return ExternalGeometryResult::failed({});
      if (urls == "late.png" ? !late : !packedReady) return ExternalGeometryResult::pending();
      return triangle();
    };
    options.meshOptions.sphereRings = 3;
    options.meshOptions.sphereSegments = 4;
    options.meshOptions.radialSlices = 4;
    packedReady = below(3) != 0;
    session = RuntimeSession::create(
        x3d::codec::parseDocument("<X3D profile='Full' version='4.1'><Scene>" + scene + "</Scene></X3D>"), std::move(options));
    std::set<const X3DNode *> seen;
    const auto collect = [&](auto &self, const Node &node) -> void {
      if (!node || !seen.insert(node.get()).second) return;
      for (const auto &field : node->fields())
        if (!field.isNode() && (field.access == AccessType::InputOutput || field.access == AccessType::InputOnly))
          fields.emplace_back(node, field);
      forEachChildNode(*node, [&](const FieldInfo &, const Node &child) { self(self, child); });
    };
    for (const auto &root : session->scene().rootNodes) collect(collect, root);
    session->tick(time);
    apply(session->fullSnapshot());
  }

  float number() {
    static const float values[] = {0, .25f, .5f, 1, 1, 2, 3, 7, -1};
    return any(values);
  }
  template <class T> std::any list(const std::any &now, T value) {
    auto items = std::any_cast<std::vector<T>>(now);
    if (items.empty() || below(5) == 0) items.push_back(value);
    else if (below(5) == 0) items.pop_back();
    else items[below(items.size())] = value;
    return items;
  }

  std::any value(const Node &node, const FieldInfo &f) {
    const std::any now = f.get ? f.get(*node) : std::any{};
    const SFVec3f v{number(), number(), number()};
    const auto unit = [&] { return std::fabs(number()) / 7; };
    switch (f.type) {
    case X3DFieldType::SFBool: return SFBool(below(2) != 0);
    case X3DFieldType::SFInt32: return SFInt32(int(below(4)) - 1);
    case X3DFieldType::SFFloat: return SFFloat(number());
    case X3DFieldType::SFVec2f: return SFVec2f{v.x, v.y};
    case X3DFieldType::SFVec3f: return v;
    case X3DFieldType::SFVec3d: return SFVec3d{v.x, v.y, v.z};
    case X3DFieldType::SFVec4f: return SFVec4f{v.x, v.y, v.z, number()};
    case X3DFieldType::SFColor: return SFColor{unit(), unit(), unit()};
    case X3DFieldType::SFRotation: return SFRotation{0, below(2) ? 1.f : 0.f, 1, number()};
    case X3DFieldType::SFEnum:
      if (f.enumTokens.empty()) return {};
      return std::string(f.enumTokens[below(f.enumTokens.size())]);
    default: break;
    }
    if (!now.has_value()) return {};
    switch (f.type) {
    case X3DFieldType::MFInt32: return list(now, SFInt32(int(below(5)) - 1));
    case X3DFieldType::MFFloat: return list(now, SFFloat(number()));
    case X3DFieldType::MFVec2f: return list(now, SFVec2f{v.x, v.y});
    case X3DFieldType::MFVec3f: return list(now, v);
    case X3DFieldType::MFColor: return list(now, SFColor{unit(), unit(), unit()});
    case X3DFieldType::MFString: {
      if (f.x3dName != "url") return {};
      static const char *const urls[] = {"a.png", "b.png", "late.png", "none"};
      return MFString{any(urls)};
    }
    default: return {};
    }
  }

  void edit() {
    if (below(12) == 0) { late = true; log += "\nlate"; return; }
    if (below(12) == 0) { packedReady = true; log += "\npacked"; return; }
    if (below(10) == 0) {
      session->context().setViewerWorldPose(Mat4::translation({number(), number(), 2 * number()}));
      log += "\nmove";
      return;
    }
    const auto &[node, field] = fields[below(fields.size())];
    const auto v = value(node, field);
    if (!v.has_value()) return edit();
    log += "\n" + node->nodeTypeName() + "." + field.x3dName;
    (void)session->context().postEvent(node.get(), field.x3dName, v);
  }

  void apply(const RenderDelta &delta) {
    const auto &ex = session->extractor();
    if (delta.lightsChanged) host.lights = ex.snapshotLights();
    if (delta.fogChanged) { host.localFogs = ex.snapshotLocalFogs(); host.fog = ex.fog(); }
    if (delta.cameraChanged) host.camera = ex.camera();
    if (delta.backgroundChanged) host.background = ex.currentBackground();
    for (auto id : delta.removed) REQUIRE(host.items.erase(id) == 1);
    for (auto id : delta.added) REQUIRE(host.items.emplace(id, ex.item(id)).second);
    const auto each = [&](const std::vector<RenderItemId> &ids, auto &&copy) {
      CHECK(std::set(ids.begin(), ids.end()).size() == ids.size());
      for (auto id : ids) {
        REQUIRE(host.items.contains(id));
        copy(host.items.at(id), ex.item(id));
      }
    };
    each(delta.updatedTransform, [](auto &mine, const auto &now) { mine.worldTransform = now.worldTransform; });
    each(delta.updatedGeometry, [](auto &mine, const auto &now) {
      mine.geometry = now.geometry;
      mine.mesh = now.mesh;
      mine.geometry_ext = now.geometry_ext;
    });
    each(delta.updatedMaterial, [](auto &mine, const auto &now) {
      mine.material = now.material;
      mine.shaderProgram = now.shaderProgram;
      mine.volume = now.volume;
    });
    each(delta.updatedSkinPose, [](auto &mine, const auto &now) { mine.skin = now.skin; });
    if (delta.lightsChanged)
      for (auto &[id, item] : host.items) item.lights = ex.lightsOf(id);
    // A GeomId names one payload for the life of the extractor.
    for (const auto &[id, item] : host.items) {
      const auto [seen, first] = host.uploads.try_emplace({item.geometry.node, item.geometry.contentVersion}, item.mesh->positions);
      if (!first) CHECK(seen->second == item.mesh->positions);
    }
  }

  static bool same(const MeshData &a, const MeshData &b) {
    return a.positions == b.positions && a.indices == b.indices && a.normals == b.normals && a.texcoords == b.texcoords &&
           a.texcoordSets == b.texcoordSets && a.colors == b.colors && a.topology == b.topology && a.solid == b.solid && a.ccw == b.ccw;
  }

  void check() {
    auto &ex = session->extractor();
    auto now = fresh();
    const auto ids = now.fullSnapshot().added;
    REQUIRE(ex.placementOrder().size() == ids.size());
    REQUIRE(host.items.size() == ids.size());
    CHECK(host.lights == now.snapshotLights());
    CHECK(host.camera->sameValue(now.camera()));
    CHECK(host.fog->sameValue(now.fog()));
    CHECK(host.background->sameValue(now.currentBackground()));
    std::vector<ViewVolume> views(2);
    views[0].worldToClip = Mat4::scale({.2f, .2f, .05f});
    views[1].worldToClip = Mat4::scale({.3f, .3f, .05f}) * Mat4::translation({-4, 0, 0});
    for (auto &view : views) view.pixels = {64, 64};
    std::vector<std::uint16_t> got(ex.itemCount()), want(now.itemCount());
    ex.visiblePlacements(views, got);
    now.visiblePlacements(views, want);
    const auto frame = ex.lightFrame();
    for (std::size_t i = 0; i < ids.size(); ++i) {
      const auto id = ex.placementOrder()[i];
      REQUIRE(host.items.contains(id));
      const auto &mine = host.items.at(id), &expected = now.item(ids[i]);
      REQUIRE(mine.path == expected.path);
      CAPTURE(mine.path.back()->nodeTypeName());
      CAPTURE(mine.geometry.node->nodeTypeName());
      for (const auto &[name, present] : std::initializer_list<std::pair<const char *, bool>>{
               {"packed", mine.geometry_ext.is_packed()}, {"shader", mine.shaderProgram.has_value()},
               {"back material", mine.material.backMaterial != nullptr}, {"volume", mine.volume != nullptr},
               {"particles", mine.particles.has_value()}, {"skin", mine.skin.has_value()}, {"lights", !mine.lights.empty()},
               {"local fog", mine.localFog >= 0}, {"clip plane", mine.clipPlanes.size > 0},
               {"beyond the limit", mine.beyondVisibilityLimit}, {"rendered texture", mine.renderedTexture != nullptr},
               {"layer", mine.layer > 1}, {"not visible", got[id] == 0}})
        if (present) covered.insert(name);
      CHECK(mine.worldTransform.m == expected.worldTransform.m);
      CHECK(mine.geometry.node == expected.geometry.node);
      CHECK(same(*mine.mesh, *expected.mesh));
      CHECK(mine.geometry_ext.kind == expected.geometry_ext.kind);
      CHECK(bool(mine.geometry_ext.packed) == bool(expected.geometry_ext.packed));
      CHECK(mine.material == expected.material);
      CHECK(mine.shaderProgram == expected.shaderProgram);
      CHECK(bool(mine.volume) == bool(expected.volume));
      if (mine.volume && expected.volume) CHECK((*mine.volume == *expected.volume));
      CHECK(mine.particles == expected.particles);
      CHECK(mine.skin.has_value() == expected.skin.has_value());
      if (mine.skin && expected.skin) {
        CHECK(mine.skin->binding->bindPositions == expected.skin->binding->bindPositions);
        CHECK(ex.item(id).skin == mine.skin);
        CHECK(same(ex.deformedMesh(id), now.deformedMesh(ids[i])));
      }
      CHECK(mine.lights == expected.lights);
      CHECK(std::vector<std::size_t>(frame->lightsOf(id).begin(), frame->lightsOf(id).end()) == expected.lights);
      // The lists can differ in fogs of content that is not drawn.
      const auto fogs = now.snapshotLocalFogs();
      REQUIRE((mine.localFog < 0) == (expected.localFog < 0));
      if (mine.localFog >= 0) CHECK((host.localFogs.at(mine.localFog) == fogs.at(expected.localFog)));
      CHECK(mine.clipPlanes.size == expected.clipPlanes.size);
      for (std::size_t k = 0; k < std::min(mine.clipPlanes.size, expected.clipPlanes.size); ++k)
        CHECK((mine.clipPlanes.items[k].planeWorld == expected.clipPlanes.items[k].planeWorld));
      CHECK(mine.beyondVisibilityLimit == expected.beyondVisibilityLimit);
      CHECK(mine.layer == expected.layer);
      CHECK(mine.viewport == expected.viewport);
      CHECK(mine.clip == expected.clip);
      CHECK(mine.castShadow == expected.castShadow);
      CHECK(mine.renderedTexture == expected.renderedTexture);
      CHECK(mine.role == expected.role);
      CHECK(got[id] == want[ids[i]]);
      const Aabb a = ex.localBounds(id), b = now.localBounds(ids[i]);
      CHECK(a.empty == b.empty);
      if (!a.empty) CHECK((a.min == b.min && a.max == b.max));
    }
    const auto boxes = ex.boundingBoxDisplays(), boxesNow = now.boundingBoxDisplays();
    REQUIRE(boxes.size() == boxesNow.size());
    for (std::size_t i = 0; i < boxes.size(); ++i) {
      CHECK(boxes[i].path == boxesNow[i].path);
      CHECK(boxes[i].world.m == boxesNow[i].world.m);
      CHECK((boxes[i].center == boxesNow[i].center && boxes[i].size == boxesNow[i].size));
    }
    const auto radios = ex.disPduVisuals(), radiosNow = now.disPduVisuals();
    REQUIRE(radios.size() == radiosNow.size());
    for (std::size_t i = 0; i < radios.size(); ++i) {
      CHECK(radios[i].path == radiosNow[i].path);
      CHECK(radios[i].world.m == radiosNow[i].world.m);
    }
    CHECK((ex.environmentLights() == now.environmentLights()));
    CHECK((ex.projectors() == now.projectors()));
    const auto images = ex.renderedTextures(), imagesNow = now.renderedTextures();
    REQUIRE(images.size() == imagesNow.size());
    for (std::size_t i = 0; i < images.size(); ++i) CHECK(images[i].node == imagesNow[i].node);
    const auto cubes = ex.generatedCubeMaps(), cubesNow = now.generatedCubeMaps();
    REQUIRE(cubes.size() == cubesNow.size());
    for (std::size_t i = 0; i < cubes.size(); ++i) {
      CHECK(cubes[i].node == cubesNow[i].node);
      CHECK((cubes[i].worldOrigin == cubesNow[i].worldOrigin));
    }
  }
};


Node named(const RuntimeSession &session, const char *name) { return session.scene().resolve(name); }

std::unique_ptr<RuntimeSession> run(const std::string &scene, SessionOptions options = {}) {
  auto session = RuntimeSession::create(
      x3d::codec::parseDocument("<X3D profile='Full' version='4.1'><Scene>" + scene + "</Scene></X3D>"), std::move(options));
  session->tick(0);
  session->fullSnapshot();
  return session;
}

} // namespace

TEST_CASE("the feed after random field writes equals a fresh build") {
  std::set<std::string> covered;
  for (unsigned seed = 1; seed <= 200; ++seed) {
    CAPTURE(seed);
    World world(seed);
    world.check();
    for (int step = 1; step <= 25; ++step) {
      CAPTURE(step);
      CAPTURE(world.log);
      for (std::size_t i = 0, n = 1 + world.below(3); i < n; ++i) world.edit();
      world.log += "\n-- tick";
      world.session->tick(world.time += 1);
      world.apply(world.session->delta());
      world.check();
    }
    covered.merge(world.covered);
  }
  CAPTURE(covered.size());
  CHECK(covered.size() == 13);
}

// §35.3.1: each layer has its own bound Viewpoint. Lights and LocalFogs below an
// LOD or a Billboard follow the viewer that draws their layer.
TEST_CASE("lights and local fogs follow the viewer of their own layer") {
  auto session = run(R"(<LayerSet activeLayer='1' order='0 1 2'>
    <Layer><Viewpoint position='0 0 1'/><Shape><Box/></Shape></Layer>
    <Layer><Viewpoint DEF='V' position='0 0 50'/>
      <LOD range='10'>
        <Group><PointLight/><LocalFog visibilityRange='5'/><Shape><Box/></Shape></Group>
        <Group><Shape><Sphere/></Shape></Group>
      </LOD>
      <Billboard><DirectionalLight direction='0 0 -1'/><Shape><Cone/></Shape></Billboard>
    </Layer></LayerSet>)");
  const auto &extractor = session->extractor();
  // The far level is drawn: only the DirectionalLight is there.
  REQUIRE(extractor.snapshotLights().size() == 1);
  CHECK(extractor.snapshotLocalFogs().empty());
  CHECK(extractor.snapshotLights()[0].worldDirection.z == doctest::Approx(-1));

  // The other layer's viewer moves to the side, still far away.
  session->context().postEvent(named(*session, "V").get(), "position", SFVec3f{50, 0, 0});
  session->tick(1);
  CHECK(session->delta().lightsChanged);
  REQUIRE(extractor.snapshotLights().size() == 1);
  CHECK(extractor.snapshotLights()[0].worldDirection.x == doctest::Approx(-1));

  session->context().postEvent(named(*session, "V").get(), "position", SFVec3f{5, 0, 0});
  session->tick(2);
  CHECK(session->delta().lightsChanged);
  CHECK(extractor.snapshotLights().size() == 2);
  CHECK(extractor.snapshotLocalFogs().size() == 1);
}

TEST_CASE("a skin edited while its humanoid is not selected is current when it returns") {
  // The humanoid starts selected or not; both keep its compiled binding.
  for (const bool replace : {false, true}) {
    CAPTURE(replace);
    auto session = run(R"(<Switch DEF='S' whichChoice='0'><HAnimHumanoid>
      <HAnimJoint name='r' containerField='skeleton' skinCoordIndex='0 1 2' skinCoordWeight='1 1 1'/>
      <Coordinate DEF='C' containerField='skinCoord' point='0 0 0 1 0 0 0 1 0'/>
      <Shape containerField='skin'><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='C'/></IndexedFaceSet></Shape>
      </HAnimHumanoid></Switch>)");
    auto &context = session->context();
    context.postEvent(named(*session, "S").get(), "whichChoice", SFInt32(-1));
    session->tick(1);
    session->delta();
    if (replace) session->fullSnapshot();
    const MFVec3f points{{0, 0, 0}, {4, 0, 0}, {0, 4, 0}};
    context.postEvent(named(*session, "C").get(), "point", points);
    session->tick(2);
    session->delta();
    context.postEvent(named(*session, "S").get(), "whichChoice", SFInt32(0));
    session->tick(3);
    const auto delta = session->delta();
    REQUIRE(delta.added.size() == 1);
    CHECK(session->extractor().item(delta.added[0]).skin->binding->bindPositions == points);
    CHECK(session->extractor().deformedMesh(delta.added[0]).positions == points);
  }
}

TEST_CASE("a packed mesh that comes back has the lights of that moment") {
  bool ready = true;
  SessionOptions options;
  options.meshOptions.externalGeometryResolver = [&](const ExternalGeometryRequest &) -> ExternalGeometryResult {
    return ready ? ExternalGeometryResult(triangle()) : ExternalGeometryResult::failed({});
  };
  auto session = run(R"(<PointLight DEF='L'/><DirectionalLight/>
      <Shape><InlineGeometry DEF='G' url='"packed"'/></Shape>)", std::move(options));
  auto &context = session->context();
  const auto write = [&](const char *name, const char *field, std::any value, double time) {
    context.postEvent(named(*session, name).get(), field, std::move(value));
    session->tick(time);
    return session->delta();
  };
  ready = false;
  CHECK(write("G", "url", MFString{"a"}, 1).removed.size() == 1);
  CHECK(write("L", "on", SFBool(false), 2).lightsChanged);
  ready = true;
  const auto delta = write("G", "url", MFString{"b"}, 3);
  REQUIRE(delta.added.size() == 1);
  CHECK(session->extractor().item(delta.added[0]).lights == std::vector<std::size_t>{0});
}

} // namespace field_edit_feed
