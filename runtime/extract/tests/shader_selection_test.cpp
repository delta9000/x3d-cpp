// §31 programmable shaders through RuntimeSession: Appearance.shaders
// selection (§31.2.2.3), part source resolution (inline, data: and resolver
// urls), the host validator seam, isSelected/isValid events (§31.3.2),
// activate, live uniform values and source edits reaching RenderItem::
// shaderProgram through the incremental delta channel.
#include "GeometryFields.hpp"
#include "RuntimeSession.hpp"
#include "SaiContext.hpp"
#include "ShaderExtract.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/PixelTexture.hpp"
#include "x3d/nodes/Script.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <any>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
namespace ex = x3d::runtime::extract;

namespace {

const char *kVert = "void main(){ gl_Position = vec4(0.0); }";
const char *kFrag = "uniform vec3 uColor; void main(){ gl_FragColor = vec4(uColor, 1.0); }";

std::string part(const std::string &type, const std::string &source,
                 const std::string &def = "") {
  return "<ShaderPart " + (def.empty() ? "" : "DEF='" + def + "' ") + "type='" + type +
         "'><![CDATA[" + source + "]]></ShaderPart>";
}

std::string shape(const std::string &shaders) {
  return "<Shape><Appearance><Material diffuseColor='0 0 1'/>" + shaders +
         "</Appearance><Box/></Shape>";
}

struct Host {
  std::unique_ptr<RuntimeSession> session;
  double now = 0;
  std::map<std::string, std::vector<bool>> log; // "DEF.isValid" -> values

  explicit Host(const std::string &scene, SessionOptions options = {}) {
    session = RuntimeSession::create(
        x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + scene +
                                  "</Scene></X3D>"),
        std::move(options));
    std::map<const X3DNode *, std::string> names;
    for (const auto &[name, node] : session->scene().defs) names[node.get()] = name;
    session->context().addFieldWriteListener([this, names](const FieldAddress &a) {
      auto found = names.find(a.node);
      if (found == names.end() || (a.field != "isValid" && a.field != "isSelected")) return;
      for (const auto &info : a.node->fields())
        if (info.x3dName == a.field && info.get)
          log[found->second + "." + a.field].push_back(std::any_cast<bool>(info.get(*a.node)));
    });
    session->fullSnapshot();
    tick();
  }

  X3DNode &node(const char *def) {
    auto n = session->scene().resolve(def);
    REQUIRE(n);
    return *n;
  }
  ex::RenderDelta tick() {
    session->tick(now += 0.1);
    return session->delta();
  }
  ex::RenderDelta post(const char *def, const char *field, std::any value) {
    session->context().postEvent(&node(def), field, std::move(value));
    return tick();
  }
  const ex::RenderItem &item() {
    REQUIRE(session->extractor().itemCount() == 1);
    return session->extractor().item(0);
  }
  std::vector<bool> events(const std::string &key) const {
    auto found = log.find(key);
    return found == log.end() ? std::vector<bool>{} : found->second;
  }
};

const ex::ShaderFieldBinding *field(const ex::ShaderProgramDesc &p, const char *name) {
  for (const auto &f : p.fields)
    if (f.name == name) return &f;
  return nullptr;
}

bool updatedMaterial(const ex::RenderDelta &d) {
  return std::find(d.updatedMaterial.begin(), d.updatedMaterial.end(), 0u) !=
         d.updatedMaterial.end();
}

} // namespace

TEST_SUITE("Shader selection (§31)") {

TEST_CASE("ComposedShader reaches RenderItem::shaderProgram with its uniforms") {
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>"
               "<field name='uColor' type='SFColor' accessType='inputOutput' value='1 0 0'/>"
               "<field name='uScale' type='SFFloat' accessType='inputOutput' value='2'/>" +
               part("VERTEX", kVert) + part("FRAGMENT", kFrag) + "</ComposedShader>"));
  const auto &p = h.item().shaderProgram;
  REQUIRE(p.has_value());
  CHECK(p->language == "GLSL");
  REQUIRE(p->stages.size() == 2);
  CHECK(p->stages[0].stage == ex::ShaderStageDesc::Stage::Vertex);
  CHECK(p->stages[0].source == kVert);
  CHECK(p->stages[1].stage == ex::ShaderStageDesc::Stage::Fragment);
  CHECK(p->stages[1].source == kFrag);
  const auto *color = field(*p, "uColor");
  REQUIRE(color);
  CHECK(std::get<SFColor>(color->value.value) == SFColor{1, 0, 0});
  CHECK(std::get<float>(field(*p, "uScale")->value.value) == doctest::Approx(2));
  // §31.3.2: the selected shader reports itself selected and valid, once.
  CHECK(h.events("S.isValid") == std::vector<bool>{true});
  CHECK(h.events("S.isSelected") == std::vector<bool>{true});
  // The fixed-function material is still extracted for fallback.
  CHECK(h.item().material.phong.diffuse.b == doctest::Approx(1));
}

TEST_CASE("Selection takes the first supported, valid shader in order") {
  Host h(shape("<ComposedShader DEF='Hlsl' language='HLSL'>" + part("VERTEX", kVert) +
               part("FRAGMENT", kFrag) + "</ComposedShader>" +
               "<PackagedShader DEF='Pack' language='GLSL'/>" +
               "<ComposedShader DEF='NoVertex' language='GLSL'>" + part("FRAGMENT", kFrag) +
               "</ComposedShader>" +
               "<ComposedShader DEF='Good' language='glsl'>" + part("VERTEX", kVert) +
               part("FRAGMENT", kFrag) + "</ComposedShader>" +
               "<ComposedShader DEF='Later' language='GLSL'>" + part("VERTEX", kVert) +
               part("FRAGMENT", kFrag) + "</ComposedShader>"));
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.events("Good.isSelected") == std::vector<bool>{true});
  CHECK(h.events("Good.isValid") == std::vector<bool>{true});
  CHECK(h.events("NoVertex.isValid") == std::vector<bool>{false});
  CHECK(h.events("NoVertex.isSelected").empty());
  // Unsupported languages and node types stay inert; later entries are not tried.
  CHECK(h.events("Hlsl.isValid").empty());
  CHECK(h.events("Hlsl.isSelected") == std::vector<bool>{false});
  h.post("Hlsl", "activate", std::any(SFBool{true}));
  CHECK(h.events("Hlsl.isSelected") == std::vector<bool>{false});
  CHECK(h.events("Pack.isValid").empty());
  CHECK(h.events("Later.isValid").empty());
  CHECK(h.events("Later.isSelected").empty());
}

TEST_CASE("No valid shader keeps the fixed-function path") {
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>" + part("FRAGMENT", kFrag) +
               "</ComposedShader>"));
  CHECK_FALSE(h.item().shaderProgram.has_value());
  CHECK(h.events("S.isValid") == std::vector<bool>{false});
  CHECK(h.events("S.isSelected").empty());
}

TEST_CASE("A host validator decides validity and selection falls through") {
  SessionOptions options;
  options.meshOptions.shaders.validator = [](const ex::ShaderProgramDesc &p) {
    for (const auto &s : p.stages)
      if (s.source.find("broken") != std::string::npos)
        return ex::ShaderValidation{false, "0:1: syntax error"};
    return ex::ShaderValidation{true, {}};
  };
  const std::string scene =
      shape("<ComposedShader DEF='Bad' language='GLSL'>" + part("VERTEX", kVert) +
            part("FRAGMENT", "void main(){ broken }") + "</ComposedShader>" +
            "<ComposedShader DEF='Good' language='GLSL'>" + part("VERTEX", kVert) +
            part("FRAGMENT", kFrag) + "</ComposedShader>");
  Host h(scene, options);
  CHECK(h.events("Bad.isValid") == std::vector<bool>{false});
  CHECK(h.events("Good.isSelected") == std::vector<bool>{true});
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[1].source == kFrag);

  // The candidate list carries the host's error for diagnostics.
  const auto appearance = geombounds::getNode(*h.item().path.back(), "appearance");
  const auto sel = ex::selectShader(appearance.get(), &h.session->context().authorFields(),
                                    options.meshOptions.shaders);
  REQUIRE(sel.candidates.size() == 2);
  CHECK(sel.candidates[0].error == "0:1: syntax error");
  CHECK(sel.selected == &h.node("Good"));
}

TEST_CASE("Author field events update the uniform values on the next delta") {
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>"
               "<field name='uColor' type='SFColor' accessType='inputOutput' value='1 0 0'/>" +
               part("VERTEX", kVert) + part("FRAGMENT", kFrag) + "</ComposedShader>"));
  const auto d = h.post("S", "uColor", std::any(SFColor{0, 1, 0}));
  CHECK(updatedMaterial(d));
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(std::get<SFColor>(field(*h.item().shaderProgram, "uColor")->value.value) ==
        SFColor{0, 1, 0});
  // A uniform write is not a re-validation: no new isValid/isSelected events.
  CHECK(h.events("S.isValid") == std::vector<bool>{true});
  CHECK(h.events("S.isSelected") == std::vector<bool>{true});
}

TEST_CASE("directOutput author uniform writes reach the render delta") {
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>"
               "<field name='uColor' type='SFColor' accessType='inputOutput' value='1 0 0'/>"
               "<field name='uWeights' type='MFFloat' accessType='inputOutput' value='1 2'/>" +
               part("VERTEX", kVert) + part("FRAGMENT", kFrag) + "</ComposedShader>"));
  x3d::nodes::Script actor;
  actor.setDirectOutputUnchecked(true);
  SaiContext sai(h.session->context(), actor, "test", "1");
  sai.setField(&h.node("S"), "uColor", SFColor{0, 1, 0});
  sai.setField(&h.node("S"), "uWeights", MFFloat{4, 5, 6});
  sai.commitDirectWrites();
  h.session->tick(h.now += 0.1);
  CHECK(std::any_cast<SFColor>(h.session->context().authorFields().getValue(
            h.node("S"), "uColor")) == SFColor{0, 1, 0});
  const auto d = h.session->delta();
  CHECK(updatedMaterial(d));
  CHECK(std::get<SFColor>(field(*h.item().shaderProgram, "uColor")->value.value) ==
        SFColor{0, 1, 0});
  CHECK(field(*h.item().shaderProgram, "uWeights")->elements.size() == 3);
  h.session->tick(h.now += 0.1);
  CHECK(h.session->context().writeField(&h.node("S"), "uColor", SFFloat{3}) ==
        FieldWriteResult::TypeMismatch);
  sai.setField(&h.node("S"), "uColor", SFFloat{3});
  sai.commitDirectWrites();
  h.session->tick(h.now += 0.1);
  const auto rejected = h.session->delta();
  CHECK(rejected.updatedMaterial.empty());
  CHECK(rejected.added.empty());
  CHECK(std::get<SFColor>(field(*h.item().shaderProgram, "uColor")->value.value) ==
        SFColor{0, 1, 0});
}

TEST_CASE("MF author fields reach the descriptor as array elements") {
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>"
               "<field name='uWeights' type='MFFloat' accessType='inputOutput' value='1 2 3'/>"
               "<field name='uPoints' type='MFVec3f' accessType='initializeOnly' "
               "value='1 0 0 0 1 0'/>"
               "<field name='uTurns' type='MFRotation' accessType='initializeOnly' "
               "value='0 0 1 0.5'/>"
               "<field name='uFlags' type='MFBool' accessType='initializeOnly' value='true false'/>"
               "<field name='uNames' type='MFString' accessType='initializeOnly' value='\"a\"'/>" +
               part("VERTEX", kVert) + part("FRAGMENT", kFrag) + "</ComposedShader>"));
  REQUIRE(h.item().shaderProgram.has_value());
  const auto &p = *h.item().shaderProgram;
  const auto *weights = field(p, "uWeights");
  REQUIRE(weights);
  REQUIRE(weights->elements.size() == 3);
  CHECK(std::get<float>(weights->elements[2].value) == doctest::Approx(3));
  CHECK(weights->elements[2].type == X3DFieldType::SFFloat);
  const auto *points = field(p, "uPoints");
  REQUIRE(points->elements.size() == 2);
  CHECK(std::get<SFVec3f>(points->elements[1].value) == SFVec3f{0, 1, 0});
  REQUIRE(field(p, "uTurns")->elements.size() == 1);
  CHECK(std::get<SFVec4f>(field(p, "uTurns")->elements[0].value).w == doctest::Approx(0.5f));
  REQUIRE(field(p, "uFlags")->elements.size() == 2);
  CHECK_FALSE(std::get<bool>(field(p, "uFlags")->elements[1].value));
  CHECK(field(p, "uNames")->elements.empty()); // no GLSL form

  // A write replaces the array on the next delta.
  CHECK(updatedMaterial(h.post("S", "uWeights", std::any(MFFloat{4, 5}))));
  const auto *updated = field(*h.item().shaderProgram, "uWeights");
  REQUIRE(updated->elements.size() == 2);
  CHECK(std::get<float>(updated->elements[0].value) == doctest::Approx(4));
}

TEST_CASE("Texture author fields reach the descriptor as resolved TextureRefs") {
  SessionOptions options;
  options.textureResolver = [](const std::string &) {
    ex::TexturePixels pixels;
    pixels.width = 2;
    pixels.height = 2;
    pixels.rgba.assign(16, 255);
    return ex::TexturePixelResult::makeReady(std::move(pixels));
  };
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>"
               "<field name='uTex' type='SFNode' accessType='inputOutput'>"
               "<PixelTexture DEF='P' image='1 1 3 0xFF0000'/></field>"
               "<field name='uLayers' type='MFNode' accessType='initializeOnly'>"
               "<ImageTexture url='\"a.png\"'/><Material/><PixelTexture image='1 1 1 0x80'/>"
               "</field>"
               "<field name='uNone' type='SFNode' accessType='inputOutput'/>" +
               part("VERTEX", kVert) + part("FRAGMENT", kFrag) + "</ComposedShader>"),
         std::move(options));
  REQUIRE(h.item().shaderProgram.has_value());
  const auto &p = *h.item().shaderProgram;
  const auto *tex = field(p, "uTex");
  REQUIRE(tex);
  REQUIRE(tex->textures.size() == 1);
  CHECK(tex->textures[0].source == ex::TextureRef::Source::Inline);
  CHECK(tex->textures[0].inlinePixels.width == 1);
  const auto *layers = field(p, "uLayers");
  REQUIRE(layers->textures.size() == 2); // the Material is not a texture
  CHECK(layers->textures[0].source == ex::TextureRef::Source::Url);
  CHECK(layers->textures[0].resolvedPixels.ready());
  CHECK(layers->textures[1].inlinePixels.numComponents == 1);
  CHECK(field(p, "uNone")->textures.empty());

  // Replacing the node, and editing the texture in place, both reach the
  // descriptor on the next delta.
  h.post("P", "image", std::any(SFImage{3, 1, 1, {0, 0, 0}}));
  CHECK(field(*h.item().shaderProgram, "uTex")->textures.at(0).inlinePixels.width == 3);
  auto blue = std::make_shared<x3d::nodes::PixelTexture>();
  blue->setImage(SFImage{2, 1, 3, {0, 0, 255, 0, 0, 255}});
  h.post("S", "uTex", std::any(SFNode(blue)));
  CHECK(field(*h.item().shaderProgram, "uTex")->textures.at(0).inlinePixels.width == 2);
}

TEST_CASE("replacement author texture remains a live shader dependency") {
  for (const auto *type : {"SFNode", "MFNode"}) {
    CAPTURE(type);
    Host h(shape("<ComposedShader DEF='S' language='GLSL'>"
                 "<field name='uTex' type='" + std::string(type) +
                 "' accessType='inputOutput'>"
                 "<PixelTexture image='1 1 3 0xff0000'/></field>" +
                 part("VERTEX", kVert) + part("FRAGMENT", kFrag) + "</ComposedShader>"));
    auto replacement = std::make_shared<x3d::nodes::PixelTexture>();
    replacement->setImage(SFImage{2, 1, 3, {0, 0, 255, 0, 0, 255}});
    h.post("S", "uTex", std::string(type) == "SFNode"
                               ? std::any(SFNode(replacement))
                               : std::any(MFNode{replacement}));
    CHECK(field(*h.item().shaderProgram, "uTex")->textures.at(0).inlinePixels.width == 2);
    h.session->context().postEvent(replacement.get(), "image", SFImage{3, 1, 1, {0, 0, 0}});
    const auto d = h.tick();
    CHECK((!d.updatedMaterial.empty() || !d.added.empty()));
    CHECK(field(*h.item().shaderProgram, "uTex")->textures.at(0).inlinePixels.width == 3);
  }
}

TEST_CASE("Part sources resolve from data: urls and the host resolver") {
  SessionOptions options;
  std::vector<std::string> asked;
  options.meshOptions.shaders.resolver = [&asked](const std::string &url, ex::AssetKind kind) {
    CHECK(kind == ex::AssetKind::Shader);
    asked.push_back(url);
    if (url == "frag.glsl")
      return ex::AssetResult::makeReady(std::vector<std::uint8_t>(kFrag, kFrag + std::string(kFrag).size()));
    return ex::AssetResult::makeFailed();
  };
  // "void main(){}" percent-encoded, and the fragment fetched after a failed url.
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>"
               "<ShaderPart type='VERTEX' url='\"data:text/plain,void%20main()%7B%7D\"'/>"
               "<ShaderPart type='FRAGMENT' url='\"missing.glsl\" \"frag.glsl\"'/>"
               "</ComposedShader>"),
         options);
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[0].source == "void main(){}");
  CHECK(h.item().shaderProgram->stages[1].source == kFrag);
  CHECK(std::find(asked.begin(), asked.end(), "missing.glsl") != asked.end());

  CHECK(ex::shader_detail::decodeDataUrl("data:;base64,dm9pZCBtYWluKCl7fQ==") ==
        std::string("void main(){}"));
}

TEST_CASE("GLSL assemblies skip stages with no URL or inline source") {
  Host composed(shape("<ComposedShader language='GLSL'>" + part("VERTEX", kVert) +
                      "<ShaderPart type='GEOMETRY'/>" + part("FRAGMENT", kFrag) +
                      "</ComposedShader>"));
  REQUIRE(composed.item().shaderProgram.has_value());
  CHECK(composed.item().shaderProgram->stages.size() == 2);

  Host program(shape("<ProgramShader language='GLSL'>"
                     "<ShaderProgram type='VERTEX'><![CDATA[" + std::string(kVert) +
                     "]]></ShaderProgram><ShaderProgram type='GEOMETRY'/>"
                     "<ShaderProgram type='FRAGMENT'><![CDATA[" + std::string(kFrag) +
                     "]]></ShaderProgram></ProgramShader>"));
  REQUIRE(program.item().shaderProgram.has_value());
  CHECK(program.item().shaderProgram->stages.size() == 2);
}

TEST_CASE("GLSL ShaderPart falls back to the tenth URL after a compilation failure") {
  SessionOptions options;
  MFString urls;
  std::string authored;
  for (int i = 0; i < 10; ++i) {
    urls.push_back("fragment-" + std::to_string(i) + ".glsl");
    authored += "\"" + urls.back() + "\" ";
  }
  std::vector<std::string> fetched, compiled;
  bool available = false;
  options.meshOptions.shaders.resolver = [&](const std::string &url, ex::AssetKind kind) {
    CHECK(kind == ex::AssetKind::Shader);
    fetched.push_back(url);
    if (url == urls[8] && !available) return ex::AssetResult::makePending();
    if (url != urls[1] && url != urls[9]) return ex::AssetResult::makeFailed();
    const std::string source = url == urls[1] ? "invalid fragment" : kFrag;
    return ex::AssetResult::makeReady({source.begin(), source.end()});
  };
  options.meshOptions.shaders.compiler = [&](const ex::ShaderStageDesc &stage) {
    if (stage.stage == ex::ShaderStageDesc::Stage::Fragment) compiled.push_back(stage.source);
    return ex::ShaderValidation{stage.source != "invalid fragment", "fixture compilation failed"};
  };
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>" + part("VERTEX", kVert) +
               "<ShaderPart type='FRAGMENT' url='" + authored + "'/></ComposedShader>"), options);
  CHECK_FALSE(h.item().shaderProgram.has_value());
  CHECK(h.events("S.isValid").empty());
  REQUIRE(fetched.size() >= urls.size() - 1);
  CHECK(std::equal(urls.begin(), urls.end() - 1, fetched.begin()));
  CHECK(std::all_of(fetched.begin() + 9, fetched.end(), [&](const auto &url) { return url == urls[8]; }));
  CHECK(compiled == std::vector<std::string>{"invalid fragment"});
  const auto beforeReady = fetched.size();

  available = true;
  h.tick();
  CHECK(MFString(fetched.begin() + beforeReady, fetched.end()) == MFString{urls[8], urls[9]});
  CHECK(compiled == std::vector<std::string>{"invalid fragment", kFrag});
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages.back().source == kFrag);
  CHECK(h.events("S.isValid") == std::vector<bool>{true});
}

TEST_CASE("GLSL ShaderProgram skips source rejected by the stage compiler") {
  SessionOptions options;
  options.meshOptions.shaders.compiler = [](const auto &stage) {
    return ex::ShaderValidation{stage.source != "invalid fragment", "fixture compilation failed"};
  };
  Host h(shape("<ProgramShader DEF='S' language='GLSL'>"
               "<ShaderProgram type='VERTEX'><![CDATA[" + std::string(kVert) +
               "]]></ShaderProgram><ShaderProgram type='FRAGMENT' "
               "url='&quot;data:,invalid%20fragment&quot; &quot;data:,void%20main()%7B%7D&quot;'/>"
               "</ProgramShader>"), options);
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages.back().source == "void main(){}");
  CHECK(h.events("S.isValid") == std::vector<bool>{true});
}

TEST_CASE("A pending url becomes valid when it arrives") {
  SessionOptions options;
  auto ready = std::make_shared<bool>(false);
  options.meshOptions.shaders.resolver = [ready](const std::string &, ex::AssetKind) {
    if (!*ready) return ex::AssetResult::makePending();
    return ex::AssetResult::makeReady(std::vector<std::uint8_t>(kFrag, kFrag + std::string(kFrag).size()));
  };
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>" + part("VERTEX", kVert) +
               "<ShaderPart type='FRAGMENT' url='\"frag.glsl\"'/></ComposedShader>"),
         options);
  CHECK_FALSE(h.item().shaderProgram.has_value());
  CHECK(h.events("S.isValid").empty()); // nothing reported while loading
  h.tick();
  CHECK(h.events("S.isValid").empty());
  *ready = true;
  const auto d = h.tick();
  CHECK(h.events("S.isValid") == std::vector<bool>{true});
  CHECK(h.events("S.isSelected") == std::vector<bool>{true});
  // The emitted outputs dirty the shader, so the extractor re-selects.
  CHECK(updatedMaterial(d));
  CHECK(h.item().shaderProgram.has_value());
}

TEST_CASE("GLSL URL edits keep the linked program until successful explicit activation") {
  SessionOptions options;
  std::vector<std::string> linkAttempts;
  std::vector<std::string> compiled;
  options.meshOptions.shaders.compiler = [&](const ex::ShaderStageDesc &stage) {
    compiled.push_back(stage.source);
    return ex::ShaderValidation{true, ""};
  };
  options.meshOptions.shaders.validator = [&](const ex::ShaderProgramDesc &program) {
    const std::string &fragment = program.stages.back().source;
    linkAttempts.push_back(fragment);
    return ex::ShaderValidation{fragment != "bad link", ""};
  };
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>" + part("VERTEX", kVert) +
               "<ShaderPart DEF='F' type='FRAGMENT' url='\"data:,void%20main()%7B%7D\"'/>"
               "</ComposedShader>"), options);
  const std::size_t initialLinks = linkAttempts.size();
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[1].source == "void main(){}");

  h.post("F", "url", std::any(MFString{"data:,void%20main()%7Bdiscard;%7D"}));
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[1].source == "void main(){}");
  CHECK(linkAttempts.size() == initialLinks);
  CHECK(compiled.back() == "void main(){discard;}");
  h.session->fullSnapshot();
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[1].source == "void main(){}");

  CHECK(updatedMaterial(h.post("S", "activate", std::any(SFBool{true}))));
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[1].source == "void main(){discard;}");
  CHECK(linkAttempts.size() == initialLinks + 1);

  h.post("F", "url", std::any(MFString{"data:,bad%20link"}));
  CHECK(linkAttempts.size() == initialLinks + 1);
  h.post("S", "activate", std::any(SFBool{true}));
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[1].source == "void main(){discard;}");
  CHECK(h.events("S.isValid") == std::vector<bool>{true, true, false});
  CHECK(h.events("S.isSelected") == std::vector<bool>{true});
}

TEST_CASE("GLSL part-list edits wait for activation and pending stages keep the old program") {
  SessionOptions options;
  bool available = false;
  unsigned links = 0;
  options.meshOptions.shaders.resolver = [&](const std::string &url, ex::AssetKind kind) {
    CHECK(url == "later.glsl");
    CHECK(kind == ex::AssetKind::Shader);
    if (!available) return ex::AssetResult::makePending();
    const std::string source = "void main(){discard;}";
    return ex::AssetResult::makeReady(std::vector<std::uint8_t>(source.begin(), source.end()));
  };
  options.meshOptions.shaders.validator = [&](const ex::ShaderProgramDesc &program) {
    ++links;
    return ex::structuralShaderValidation(program);
  };
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>" + part("VERTEX", kVert, "V") +
               part("FRAGMENT", kFrag) + "</ComposedShader>" +
               "<ComposedShader language='GLSL'><ShaderPart DEF='NewF' type='FRAGMENT' "
               "url='\"later.glsl\"'/></ComposedShader>"), options);
  REQUIRE(links == 1);
  auto &scene = h.session->scene();
  h.post("S", "parts", std::any(MFNode{scene.resolve("V"), scene.resolve("NewF")}));
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[1].source == kFrag);
  CHECK(links == 1);

  h.post("S", "activate", std::any(SFBool{true}));
  CHECK(links == 1);
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[1].source == kFrag);
  available = true;
  CHECK(updatedMaterial(h.tick()));
  CHECK(links == 2);
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[1].source == "void main(){discard;}");
  CHECK(h.events("S.isValid") == std::vector<bool>{true, true});
  CHECK(h.events("S.isSelected") == std::vector<bool>{true});
}

TEST_CASE("GLSL LoadSensor distinguishes source download from successful stage compilation") {
  SessionOptions options;
  bool available = false;
  std::vector<std::string> requests;
  options.meshOptions.shaders.resolver = [&](const std::string &url, ex::AssetKind kind) {
    CHECK(kind == ex::AssetKind::Shader);
    requests.push_back(url);
    if (!available) return ex::AssetResult::makePending();
    return ex::AssetResult::makeReady(std::vector<std::uint8_t>(url.begin(), url.end()));
  };
  options.meshOptions.shaders.compiler = [](const ex::ShaderStageDesc &stage) {
    return ex::ShaderValidation{stage.source != "bad.glsl", ""};
  };
  options.meshOptions.shaders.validator = [](const ex::ShaderProgramDesc &program) {
    return ex::ShaderValidation{program.stages.back().source != "good.glsl", ""};
  };
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>" + part("VERTEX", kVert) +
               "<ShaderPart DEF='F' type='FRAGMENT' url='\"data:,old\"'/>"
               "</ComposedShader>") +
             "<LoadSensor DEF='Load'><ShaderPart USE='F' containerField='children'/></LoadSensor>", options);
  h.tick();
  std::vector<bool> active, loaded;
  h.session->context().observe(&h.node("Load"), "isActive", [&](const auto &event) {
    active.push_back(std::any_cast<bool>(event.value));
  });
  h.session->context().observe(&h.node("Load"), "isLoaded", [&](const auto &event) {
    loaded.push_back(std::any_cast<bool>(event.value));
  });
  h.post("F", "url", std::any(MFString{"bad.glsl"}));
  CHECK(active.empty());
  CHECK(loaded.empty());
  available = true;
  h.tick();
  CHECK(active.empty());
  CHECK(loaded == std::vector<bool>{true});

  h.post("F", "url", std::any(MFString{"good.glsl"}));
  CAPTURE(active.size());
  CAPTURE(loaded.size());
  CHECK(active == std::vector<bool>{true});
  h.tick();
  CHECK(active == std::vector<bool>{true, false});
  CHECK(loaded == std::vector<bool>{true, true});
  CHECK(requests == std::vector<std::string>{"bad.glsl", "bad.glsl", "good.glsl"});
  REQUIRE(h.item().shaderProgram.has_value());
  CHECK(h.item().shaderProgram->stages[1].source == "old");
  h.post("S", "activate", std::any(SFBool{true}));
  CHECK(h.events("S.isValid") == std::vector<bool>{true, false});
  CHECK(active == std::vector<bool>{true, false});
  CHECK(loaded == std::vector<bool>{true, true});
}

TEST_CASE("GLSL initial load does not request linking after a stage fails to compile") {
  SessionOptions options;
  unsigned links = 0;
  options.meshOptions.shaders.compiler = [](const ex::ShaderStageDesc &stage) {
    return ex::ShaderValidation{stage.source != "uncompilable", ""};
  };
  options.meshOptions.shaders.validator = [&](const ex::ShaderProgramDesc &) {
    ++links;
    return ex::ShaderValidation{true, ""};
  };
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>" + part("VERTEX", kVert) +
               part("FRAGMENT", "uncompilable") + "</ComposedShader>"), options);
  CHECK(links == 0);
  CHECK_FALSE(h.item().shaderProgram.has_value());
  CHECK(h.events("S.isValid") == std::vector<bool>{false});
}

TEST_CASE("activate re-resolves urls and re-reports validity") {
  SessionOptions options;
  auto source = std::make_shared<std::string>(kFrag);
  options.meshOptions.shaders.resolver = [source](const std::string &, ex::AssetKind) {
    return ex::AssetResult::makeReady(std::vector<std::uint8_t>(source->begin(), source->end()));
  };
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>" + part("VERTEX", kVert) +
               "<ShaderPart type='FRAGMENT' url='\"frag.glsl\"'/></ComposedShader>"),
         options);
  CHECK(h.events("S.isValid") == std::vector<bool>{true});
  *source = "void main(){ gl_FragColor = vec4(1.0); }";
  h.tick();
  CHECK(h.item().shaderProgram->stages[1].source == kFrag); // nothing reloaded yet

  const auto d = h.post("S", "activate", std::any(SFBool{true}));
  CHECK(updatedMaterial(d));
  CHECK(h.item().shaderProgram->stages[1].source == *source);
  CHECK(h.events("S.isValid") == std::vector<bool>{true, true});
  CHECK(h.events("S.isSelected") == std::vector<bool>{true});

  h.post("S", "activate", std::any(SFBool{false})); // FALSE does nothing
  CHECK(h.events("S.isValid") == std::vector<bool>{true, true});
}

TEST_CASE("ProgramShader assembles its programs and their fields") {
  Host h(shape("<ProgramShader DEF='P' language='GLSL'>"
               "<ShaderProgram type='VERTEX'>"
               "<field name='uScale' type='SFFloat' accessType='inputOutput' value='3'/>"
               "<![CDATA[" + std::string(kVert) + "]]></ShaderProgram>"
               "<ShaderProgram type='FRAGMENT'>"
               "<field name='uColor' type='SFVec3f' accessType='inputOutput' value='0 0 1'/>"
               "<![CDATA[" + std::string(kFrag) + "]]></ShaderProgram>"
               "</ProgramShader>"));
  const auto &p = h.item().shaderProgram;
  REQUIRE(p.has_value());
  REQUIRE(p->stages.size() == 2);
  CHECK(p->stages[0].source == kVert);
  CHECK(p->stages[1].source == kFrag);
  REQUIRE(field(*p, "uScale"));
  CHECK(std::get<float>(field(*p, "uScale")->value.value) == doctest::Approx(3));
  CHECK(std::get<SFVec3f>(field(*p, "uColor")->value.value) == SFVec3f{0, 0, 1});
  CHECK(h.events("P.isSelected") == std::vector<bool>{true});
}

TEST_CASE("A shader shared by two Appearances is selected once") {
  Host h("<Shape><Appearance><ComposedShader DEF='S' language='GLSL'>" + part("VERTEX", kVert) +
         part("FRAGMENT", kFrag) + "</ComposedShader></Appearance><Box/></Shape>" +
         "<Transform translation='3 0 0'><Shape><Appearance><ComposedShader USE='S'/>"
         "</Appearance><Sphere/></Shape></Transform>");
  REQUIRE(h.session->extractor().itemCount() == 2);
  CHECK(h.session->extractor().item(0).shaderProgram.has_value());
  CHECK(h.session->extractor().item(1).shaderProgram.has_value());
  CHECK(h.events("S.isSelected") == std::vector<bool>{true});
  CHECK(h.events("S.isValid") == std::vector<bool>{true});
}

TEST_CASE("SFImage and MFImage author fields reach the descriptor as int arrays") {
  // Annex I Table I.3: width, height, components, then one packed int per pixel.
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>"
               "<field name='uImage' type='SFImage' accessType='inputOutput' "
               "value='2 1 3 0xFF0000 0x00FF00'/>"
               "<field name='uImages' type='MFImage' accessType='initializeOnly' "
               "value='1 1 1 0x80 1 1 2 0x40FF'/>" +
               part("VERTEX", kVert) + part("FRAGMENT", kFrag) + "</ComposedShader>"));
  REQUIRE(h.item().shaderProgram.has_value());
  const auto ints = [](const ex::ShaderFieldBinding &f) {
    std::vector<int> out;
    for (const auto &e : f.elements) {
      CHECK(e.type == X3DFieldType::SFInt32);
      out.push_back(std::get<int>(e.value));
    }
    return out;
  };
  CHECK(ints(*field(*h.item().shaderProgram, "uImage")) ==
        std::vector<int>{2, 1, 3, 0xFF0000, 0x00FF00});
  CHECK(ints(*field(*h.item().shaderProgram, "uImages")) ==
        std::vector<int>{1, 1, 1, 0x80, 1, 1, 2, 0x40FF});

  h.post("S", "uImage", std::any(SFImage{1, 1, 4, {1, 2, 3, 4}}));
  CHECK(ints(*field(*h.item().shaderProgram, "uImage")) ==
        std::vector<int>{1, 1, 4, 0x01020304});
}

TEST_CASE("Cube and 3D texture author fields keep their texture kind") {
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>"
               "<field name='uCube' type='SFNode' accessType='inputOutput'>"
               "<GeneratedCubeMapTexture update='ALWAYS'/></field>"
               "<field name='uVolume' type='SFNode' accessType='inputOutput'>"
               "<PixelTexture3D image='1 1 1 1 0xFF'/></field>" +
               part("VERTEX", kVert) + part("FRAGMENT", kFrag) + "</ComposedShader>"));
  REQUIRE(h.item().shaderProgram.has_value());
  const auto *cube = field(*h.item().shaderProgram, "uCube");
  REQUIRE(cube->textures.size() == 1);
  CHECK(cube->textures[0].source == ex::TextureRef::Source::Cube);
  CHECK(cube->textures[0].generatedCube.node != nullptr);
  const auto *volume = field(*h.item().shaderProgram, "uVolume");
  REQUIRE(volume->textures.size() == 1);
  CHECK(volume->textures[0].source == ex::TextureRef::Source::Tex3D);
}

TEST_CASE("GEOMETRY and tessellation parts join the program's stages") {
  Host h(shape("<ComposedShader DEF='S' language='GLSL'>" + part("VERTEX", kVert) +
               part("TESS_CONTROL", "void main(){}") +
               part("TESS_EVALUATION", "void main(){}") + part("GEOMETRY", "void main(){}") +
               part("FRAGMENT", kFrag) + "</ComposedShader>"));
  REQUIRE(h.item().shaderProgram.has_value());
  using S = ex::ShaderStageDesc::Stage;
  std::vector<S> stages;
  for (const auto &stage : h.item().shaderProgram->stages) stages.push_back(stage.stage);
  CHECK(stages == std::vector<S>{S::Vertex, S::TessControl, S::TessEval, S::Geometry,
                                 S::Fragment});
}

TEST_CASE("Node-valued author fields reach the descriptor from every encoding") {
  const std::string classic =
      "#X3D V4.0 utf8\nPROFILE Full\n"
      "Shape { appearance Appearance { shaders ComposedShader { language \"GLSL\"\n"
      "  inputOutput SFNode uTex PixelTexture { image 1 1 3 0xFF0000 }\n"
      "  parts [ ShaderPart { type \"VERTEX\" url \"data:text/plain,void main(){}\" }\n"
      "          ShaderPart { type \"FRAGMENT\" url \"data:text/plain,void main(){}\" } ]\n"
      "} } geometry Box {} }\n";
  const std::string json = R"({"X3D": {"@profile": "Full", "@version": "4.0", "Scene": {
    "-children": [{"Shape": {"-appearance": {"Appearance": {"-shaders": [{"ComposedShader": {
      "@language": "GLSL",
      "field": [{"@name": "uTex", "@type": "SFNode", "@accessType": "inputOutput",
                 "-children": [{"PixelTexture": {"@image": [1, 1, 3, 16711680]}}]}],
      "-parts": [
        {"ShaderPart": {"@type": "VERTEX", "@url": ["data:text/plain,void main(){}"]}},
        {"ShaderPart": {"@type": "FRAGMENT", "@url": ["data:text/plain,void main(){}"]}}]
    }}]}}, "-geometry": {"Box": {}}}}]}}})";
  for (const auto &[text, encoding] :
       {std::pair{classic, x3d::codec::Encoding::ClassicVRML},
        std::pair{json, x3d::codec::Encoding::JSON}}) {
    auto session = RuntimeSession::create(x3d::codec::parseDocument(text, encoding));
    session->fullSnapshot();
    session->tick(0.1);
    session->delta();
    REQUIRE(session->extractor().itemCount() == 1);
    const auto &item = session->extractor().item(0);
    REQUIRE(item.shaderProgram.has_value());
    const auto *tex = field(*item.shaderProgram, "uTex");
    REQUIRE(tex);
    REQUIRE(tex->textures.size() == 1);
    CHECK(tex->textures[0].source == ex::TextureRef::Source::Inline);
  }
}

} // TEST_SUITE
