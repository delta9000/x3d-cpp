// Public discovery must work through sdk.hpp without runtime helper names.
#include "x3d/sdk.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;

static int failures = 0;
static void check(bool cond, const char *what) {
  if (!cond) {
    std::cerr << "FAIL: " << what << "\n";
    ++failures;
  }
}

static void checkTextGlyphRequests() {
  auto doc = sdk::parseDocument(R"(
    <X3D profile="Immersive" version="4.0"><Scene>
      <Switch whichChoice="-1">
        <Shape>
          <Text DEF="Title" string='"Z&#xE9;Z" "&#x1F642;&#xE9; "'>
            <FontStyle family='"Missing" "Packable" "Unused"' style="BOLDITALIC"/>
          </Text>
        </Shape>
        <Shape><Text USE="Title"/></Shape>
      </Switch>
      <Shape><Text DEF="Default" string='"Z"'/></Shape>
      <Shape>
        <Text DEF="Empty">
          <FontStyle DEF="Replacement" family='"TYPEWRITER"' style="ITALIC"/>
        </Text>
      </Shape>
      <Shape>
        <Text DEF="Fallback" string='"Q"'><FontStyle family='"Missing"'/></Text>
      </Shape>
    </Scene></X3D>)", sdk::Encoding::XML);

  std::vector<sdk::FontKey> probes;
  const sdk::FontMetrics metrics = [&](const sdk::FontKey &key) {
    probes.push_back(key);
    if (key.family == "Packable") return sdk::GlyphResult::makePending();
    if (key.family == "TYPEWRITER") return sdk::GlyphResult::makeReady({});
    return sdk::GlyphResult::makeFailed();
  };

  const auto title = doc.scene.resolve("Title");
  const auto replacement = doc.scene.resolve("Replacement");
  const std::vector<sdk::TextGlyphRequest> requests =
      sdk::textGlyphRequests(doc.scene, metrics);
  check(requests.size() == 4,
        "one request per reachable Text, including shared and inactive Text");
  check(title && replacement, "resolve the Text and replacement FontStyle");
  if (requests.size() != 4 || !title || !replacement) return;

  check(requests[0].node == title.get() &&
            requests[0].families ==
                std::vector<std::string>{"Missing", "Packable", "Unused"} &&
            requests[0].style == "BOLDITALIC" &&
            requests[0].resolvedFamily == "Packable",
        "family selection skips a Failed probe and accepts Pending support");
  const std::vector<std::uint32_t> titleCodepoints{U'Z', 0xE9, 0x1F642, U' '};
  check(requests[0].codepoints == titleCodepoints,
        "unique UTF-32 codepoints in encounter order across strings");
  check(requests[1].node == doc.scene.resolve("Default").get() &&
            requests[1].families.empty() && requests[1].style == "PLAIN" &&
            requests[1].resolvedFamily == "SERIF" &&
            requests[1].codepoints == std::vector<std::uint32_t>{U'Z'},
        "missing FontStyle uses default family and style");
  check(requests[2].node == doc.scene.resolve("Empty").get() &&
            requests[2].codepoints.empty(),
        "empty Text has an empty glyph request");
  check(requests[3].node == doc.scene.resolve("Fallback").get() &&
            requests[3].resolvedFamily == "SERIF",
        "unsupported family list falls back to SERIF");
  check(probes.size() == 4 &&
            probes[0].family == "Missing" && probes[0].style == "BOLDITALIC" &&
            probes[1].family == "Packable" && probes[1].style == "BOLDITALIC" &&
            probes[2].family == "TYPEWRITER" && probes[3].family == "Missing",
        "preparation calls only the necessary family probes");
  for (const auto &probe : probes)
    check(probe.codepoint == U'A', "family probes use U+0041");

  const auto noBackend = sdk::textGlyphRequest(*title);
  check(noBackend && noBackend->resolvedFamily == "Missing",
        "without a backend the first listed family is selected");
  check(!sdk::textGlyphRequest(*replacement, metrics), "no request for FontStyle");

  sdk::X3DExecutionContext context;
  context.buildSceneGraph(doc.scene);
  const std::string edited = std::string("!") + static_cast<char>(0xFF);
  const auto stringWrite =
      context.writeField(title.get(), "string", x3d::core::MFString{edited});
  check(stringWrite == sdk::FieldWriteResult::Ok,
        "write Text.string through the facade");
  check(context.writeField(title.get(), "fontStyle", replacement) ==
            sdk::FieldWriteResult::Ok,
        "replace Text.fontStyle through the facade");
  const auto refreshed = sdk::textGlyphRequest(*title, metrics);
  check(refreshed && refreshed->node == title.get() &&
            refreshed->style == "ITALIC" &&
            refreshed->resolvedFamily == "TYPEWRITER" &&
            refreshed->codepoints == std::vector<std::uint32_t>{U'!', 0xFFFD},
        "one-node refresh sees current string and replacement FontStyle");
  check(requests[0].resolvedFamily == "Packable" &&
            requests[0].codepoints == titleCodepoints,
        "each request owns its font and codepoint values");
}

int main() {
  auto doc = sdk::parseDocument(R"(
    <X3D profile="Immersive" version="4.0"><Scene>
      <Transform DEF="Root">
        <Switch DEF="Inactive" whichChoice="-1">
          <Shape DEF="Shape"><Box DEF="Box"/></Shape>
        </Switch>
        <Viewpoint DEF="View" description="CAVE home"/>
      </Transform>
      <Viewpoint USE="View"/>
      <NavigationInfo DEF="Nav" headlight="false"/>
    </Scene></X3D>)", sdk::Encoding::XML);
  auto peer = sdk::parseDocument(R"(
    <X3D profile="Immersive" version="4.0"><Scene>
      <Viewpoint DEF="Peer"/>
    </Scene></X3D>)", sdk::Encoding::XML);
  doc.scene.protoPeerNodes.push_back(peer.scene.rootNodes.front());
  doc.scene.rootNodes.push_back(nullptr);

  // Add a back edge through reflection, then restore it to release ownership.
  auto &root = *doc.scene.rootNodes.front();
  auto children = sdk::readField<x3d::core::MFNode>(root, "children");
  check(children.has_value(), "MFNode field can be read");
  if (!children) return 1;
  auto cyclicChildren = *children;
  cyclicChildren.push_back(doc.scene.rootNodes.front());
  cyclicChildren.push_back(nullptr);
  for (const auto &field : root.fields())
    if (field.x3dName == "children") field.set(root, std::any(cyclicChildren));

  std::vector<std::string> visited;
  sdk::X3DNode *view = nullptr;
  sdk::X3DNode *nav = nullptr;
  sdk::forEachNode(doc.scene, [&](sdk::X3DNode *node) {
    visited.push_back(node->getDEF());
    if (node->getDEF() == "View") view = node;
    if (node->getDEF() == "Nav") nav = node;
  });
  for (const auto &field : root.fields())
    if (field.x3dName == "children") field.set(root, std::any(*children));
  check(visited == std::vector<std::string>{"Root", "Inactive", "Shape", "Box",
                                          "View", "Nav", "Peer"},
        "walk follows SFNode/MFNode, inactive branches and peers once despite USE/cycle/null");
  check(view && nav, "viewer nodes discovered");
  if (!view || !nav) return 1;

  auto description = sdk::readField<x3d::core::SFString>(*view, "description");
  check(description && *description == "CAVE home", "typed viewpoint label");
  auto headlight = sdk::readField<x3d::core::SFBool>(*nav, "headlight");
  check(headlight && !*headlight, "false is a present field value");
  check(!sdk::readField<x3d::core::SFString>(*view, "missing"), "absent field");
  check(!sdk::readField<x3d::core::SFBool>(*view, "description"),
        "wrong type returns nullopt without asserting");
  check(!sdk::readField<x3d::core::SFString>(*view, "set_description"),
        "event aliases are not field names");
  check(sdk::readField<x3d::core::SFString>(*view, "missing").value_or("fallback") ==
            "fallback", "host chooses an absent-field fallback");
  for (const auto &field : view->fields())
    if (field.x3dName == "description")
      field.set(*view, std::any(x3d::core::SFString{"Changed"}));
  check(description && *description == "CAVE home", "read owns its value");
  check(sdk::readField<x3d::core::SFString>(*view, "description").value_or("") ==
            "Changed", "later reads see field writes");

  // Generic read by name through sdk names only: findField + readFieldValue.
  const auto *headlightField = sdk::findField(*nav, "headlight");
  check(headlightField != nullptr, "sdk::findField finds a reflected field");
  check(sdk::findField(*nav, "missing") == nullptr, "sdk::findField: absent field is null");
  if (headlightField) {
    auto value = sdk::readFieldValue(*nav, *headlightField);
    check(value && sdk::formatFieldValue(*value) == "false", "readFieldValue by found field");
  }
  std::vector<sdk::RangeDiagnostic> ranges;
  sdk::collectRangeWarnings(doc.scene.rootNodes, ranges);
  check(ranges.empty(), "sdk::collectRangeWarnings is reachable");

  sdk::Scene empty;
  sdk::forEachNode(empty, [](sdk::X3DNode *) {
    check(false, "empty scene has no visits");
  });
  check(sdk::textGlyphRequests(empty).empty(), "empty scene has no glyph requests");
  checkTextGlyphRequests();
  if (failures == 0) std::cout << "sdk_node_inspection_test: OK\n";
  return failures == 0 ? 0 : 1;
}
