// author_shader_test.cpp — observable output: a scene-authored
// ComposedShader selected by the SDK (RenderItem::shaderProgram) runs in the
// CPU reference host, its author <field> uniforms (SF values, MF arrays,
// SFImage int arrays and 2D, cube and 3D texture samplers) reach the pixels,
// a uniform
// event changes the next frame, and a program the host cannot compile falls
// through to the next shader or to the fixed-function material (§31.2.2.3),
// as does one with a stage the host does not run (GEOMETRY, tessellation).
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "cpuraster/AuthorShader.hpp"
#include "cpuraster/SceneRender.hpp"

#include <any>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

using namespace x3d::cpuraster;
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

static bool near(const g::vec4 &c, float r, float gr, float b) {
  return std::fabs(c.x - r) < 0.02f && std::fabs(c.y - gr) < 0.02f &&
         std::fabs(c.z - b) < 0.02f;
}

static const char *kVert = "void main(){ gl_Position = vec4(0.0); }";

static std::string composed(const std::string &def, const std::string &frag,
                            const std::string &fields = "") {
  return "<ComposedShader DEF='" + def + "' language='GLSL'>" + fields +
         "<ShaderPart type='VERTEX'><![CDATA[" + kVert + "]]></ShaderPart>"
         "<ShaderPart type='FRAGMENT'><![CDATA[" + frag + "]]></ShaderPart>"
         "</ComposedShader>";
}

struct Host {
  std::unique_ptr<rt::RuntimeSession> session;
  AuthorShaderCache cache;
  double now = 0;

  explicit Host(const std::string &shaders, const std::string &extra = "") {
    rt::SessionOptions options;
    options.meshOptions.shaders.validator = interpreterShaderValidator();
    session = rt::RuntimeSession::create(
        x3d::codec::parseDocument(
            "<X3D profile='Full' version='4.0'><Scene><Viewpoint position='0 0 5'/>"
            "<NavigationInfo headlight='false'/>"
            "<Shape><Appearance><Material emissiveColor='0 0 1' diffuseColor='0 0 0'/>" +
            shaders + "</Appearance><Box size='2 2 2'/></Shape>" + extra +
            "</Scene></X3D>"),
        std::move(options));
    session->fullSnapshot();
    tick();
  }
  void tick() {
    session->tick(now += 0.1);
    session->delta();
  }
  g::vec4 center() {
    RenderOptions opt;
    opt.width = opt.height = 32;
    opt.authorShaderFor = cache.hook();
    return renderScene(session->context(), session->extractor(), opt).colorAt(16, 16);
  }
  bool flag(const char *def, const char *field) {
    auto n = session->scene().resolve(def);
    for (const auto &info : n->fields())
      if (info.x3dName == field) return std::any_cast<bool>(info.get(*n));
    return false;
  }
};

int main() {
  const std::string colorFrag =
      "uniform vec3 uColor; void main(){ FragColor = vec4(uColor, 1.0); }";
  const std::string colorField =
      "<field name='uColor' type='SFColor' accessType='inputOutput' value='1 0 0'/>";

  // The author program draws instead of the material (emissive blue).
  {
    Host h(composed("S", colorFrag, colorField));
    CHECK(near(h.center(), 1, 0, 0));
    CHECK(h.flag("S", "isSelected"));
    CHECK(h.flag("S", "isValid"));

    // A uniform event reaches the next frame through the delta channel.
    h.session->context().postEvent(h.session->scene().resolve("S").get(), "uColor",
                                   std::any(x3d::core::SFColor{0, 1, 0}));
    h.tick();
    CHECK(near(h.center(), 0, 1, 0));
  }

  // texture (SFNode -> sampler2D, MFNode -> sampler2D[]) and
  // array (MF -> float[] / vec3[]) fields reach the program; an MF event too.
  {
    const std::string frag =
        "uniform sampler2D uTex; uniform sampler2D uLayers[2];"
        "uniform float uW[3]; uniform vec3 uP[2];"
        "void main(){ FragColor = vec4(texture(uTex, vec2(0.5)).g * uW[2],"
        " texture(uLayers[1], vec2(0.5)).b, uP[1].x, 1.0); }";
    const std::string fields =
        "<field name='uTex' type='SFNode' accessType='inputOutput'>"
        "<PixelTexture image='1 1 3 0x00FF00'/></field>"
        "<field name='uLayers' type='MFNode' accessType='inputOutput'>"
        "<PixelTexture image='1 1 3 0xFF0000'/><PixelTexture image='1 1 3 0x0000FF'/>"
        "</field>"
        "<field name='uW' type='MFFloat' accessType='inputOutput' value='0 0 0.5'/>"
        "<field name='uP' type='MFVec3f' accessType='inputOutput' value='0 0 0 0.25 0 0'/>";
    Host h(composed("T", frag, fields));
    CHECK(h.flag("T", "isSelected"));
    CHECK(near(h.center(), 0.5f, 1, 0.25f));
    h.session->context().postEvent(h.session->scene().resolve("T").get(), "uW",
                                   std::any(x3d::core::MFFloat{0, 0, 1}));
    h.tick();
    CHECK(near(h.center(), 1, 1, 0.25f));
  }

  // Annex I Table I.2: an environment texture reaches samplerCube with the
  // Figure 34.1 faces (front -Z, back +Z, each upright from the centre), a 3D
  // texture reaches sampler3D; Table I.3: SFImage reaches int[].
  {
    const std::string frag =
        "uniform samplerCube uCube; uniform sampler3D uVolume; uniform int uImage[5];"
        "void main(){ FragColor = vec4("
        " texture(uCube, vec3(-0.5, 0.0, -1.0)).r * (1.0 - texture(uCube, vec3(0.5, 0.0, -1.0)).r),"
        " texture(uVolume, vec3(0.25, 0.5, 0.75)).b * (1.0 - texture(uVolume, vec3(0.25, 0.5, 0.25)).g),"
        " float(uImage[0]) / 4.0 + float(uImage[4] == 65280) * 0.25, 1.0); }";
    const std::string fields =
        "<field name='uCube' type='SFNode' accessType='inputOutput'><ComposedCubeMapTexture>"
        "<PixelTexture containerField='frontTexture' image='2 1 3 0xFF0000 0x00FF00'/>"
        "<PixelTexture containerField='backTexture' image='1 1 3 0x000000'/>"
        "<PixelTexture containerField='leftTexture' image='1 1 3 0x000000'/>"
        "<PixelTexture containerField='rightTexture' image='1 1 3 0x000000'/>"
        "<PixelTexture containerField='topTexture' image='1 1 3 0x000000'/>"
        "<PixelTexture containerField='bottomTexture' image='1 1 3 0x000000'/>"
        "</ComposedCubeMapTexture></field>"
        "<field name='uVolume' type='SFNode' accessType='inputOutput'>"
        "<PixelTexture3D image='3 2 1 2 0xFF0000 0x00FF00 0x0000FF 0xFFFFFF'/></field>"
        "<field name='uImage' type='SFImage' accessType='inputOutput'"
        " value='2 1 3 0xFF0000 0x00FF00'/>";
    Host h(composed("C", frag, fields));
    CHECK(h.flag("C", "isSelected"));
    CHECK(near(h.center(), 1, 1, 0.75f));
  }

  // Texture fields are sampled as stored (0x80 reads 128/255), and row i of an
  // SFMatrix value is column i of the GLSL matrix.
  {
    const std::string frag =
        "uniform sampler2D uTex; uniform mat3 uMat;"
        "void main(){ FragColor = vec4(texture(uTex, vec2(0.5)).r, uMat[1][0], uMat[0][1], 1.0); }";
    Host h(composed("Raw", frag,
                    "<field name='uTex' type='SFNode' accessType='inputOutput'>"
                    "<PixelTexture image='1 1 3 0x800000'/></field>"
                    "<field name='uMat' type='SFMatrix3f' accessType='inputOutput'"
                    " value='1 0.25 0 0.75 1 0 0 0 1'/>"));
    CHECK(near(h.center(), 128 / 255.f, 0.75f, 0.25f));
  }

  // A GeneratedCubeMapTexture used only by a shader field is still rendered
  // (from the Shape, without it): the red wall lies along -Z.
  {
    const std::string frag =
        "uniform samplerCube uCube;"
        "void main(){ FragColor = vec4(texture(uCube, vec3(0.0, 0.0, -1.0)).r,"
        " texture(uCube, vec3(0.0, 0.0, 1.0)).r, 0.0, 1.0); }";
    Host h(composed("G", frag,
                    "<field name='uCube' type='SFNode' accessType='inputOutput'>"
                    "<GeneratedCubeMapTexture update='ALWAYS' size='8'/></field>"),
           "<Background skyColor='0 0 0'/><Transform translation='0 0 -20'><Shape><Appearance>"
           "<Material emissiveColor='1 0 0' diffuseColor='0 0 0'/></Appearance>"
           "<Box size='30 30 1'/></Shape></Transform>");
    CHECK(near(h.center(), 1, 0, 0));
  }

  // GEOMETRY and tessellation parts: this host cannot run them, so the
  // program is invalid and the next shader draws.
  for (const char *stage : {"GEOMETRY", "TESS_CONTROL", "TESS_EVALUATION"}) {
    Host h("<ComposedShader DEF='Staged' language='GLSL'>"
           "<ShaderPart type='VERTEX'><![CDATA[" + std::string(kVert) + "]]></ShaderPart>"
           "<ShaderPart type='" + stage + "'><![CDATA[void main(){}]]></ShaderPart>"
           "<ShaderPart type='FRAGMENT'><![CDATA[void main(){ FragColor = vec4(1.0); }]]>"
           "</ShaderPart></ComposedShader>" +
           composed("Next", "void main(){ FragColor = vec4(0.0, 1.0, 1.0, 1.0); }"));
    CHECK(!h.flag("Staged", "isValid"));
    CHECK(h.flag("Next", "isSelected"));
    CHECK(near(h.center(), 0, 1, 1));
  }

  // A program this host cannot compile is invalid: selection moves on.
  {
    Host h(composed("Bad", "void main(){ FragColor = ; }") +
           composed("Good", "void main(){ FragColor = vec4(1.0, 1.0, 0.0, 1.0); }"));
    CHECK(near(h.center(), 1, 1, 0));
    CHECK(!h.flag("Bad", "isValid"));
    CHECK(!h.flag("Bad", "isSelected"));
    CHECK(h.flag("Good", "isSelected"));
  }

  // No runnable shader: the fixed-function material draws.
  {
    Host h(composed("Bad", "void main(){ FragColor = ; }"));
    CHECK(near(h.center(), 0, 0, 1));
    CHECK(!h.flag("Bad", "isValid"));
  }

  {
    Host h(composed("Empty", "void main(){}"));
    CHECK(near(h.center(), 0, 0, 0));
  }
  CHECK(interpreterRuntimeErrors == 0);

  // Runtime failures retain the material fallback and remain observable.
  for (const char *source : {
      "void main(){ FragColor = missing; }",
      "void main(){ FragColor = vec4(uLightDirEye[2], 1.0); }",
      "void main(){ for(;;){} }"}) {
    InterpretedProgram program;
    CHECK(program.compile(source));
    const ex::MaterialDesc material;
    const auto fallback = material.toRGBA();
    auto shader = makeInterpretedShader(program, material, {}, false);
    const auto before = interpreterRuntimeErrors;
    g::vec4 color;
    CHECK(shader(FragmentInput{}, color));
    CHECK(near(color, fallback.r, fallback.g, fallback.b));
    CHECK(shader(FragmentInput{}, color));
    CHECK(near(color, fallback.r, fallback.g, fallback.b));
    CHECK(interpreterRuntimeErrors == before + 2);
  }

  if (failures) {
    std::fprintf(stderr, "author_shader_test: %d failure(s)\n", failures);
    return 1;
  }
  std::printf("author_shader_test: OK\n");
  return 0;
}
