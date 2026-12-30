// tools/x3d-cli/scene_equiv_test.cpp
// Unit tests for scene_equiv.hpp: sceneEquivalent().
//
// Tests:
//   1. Empty scenes are equal.
//   2. A round-tripped simple scene is equivalent (XML → XML).
//   3. A mutated scene (changed field value) is not equivalent.
//   4. A scene with an extra root node is not equivalent.
//   5. A scene with an added ROUTE is not equivalent.
//   6. Equal scenes with ROUTEs are equivalent (order-insensitive).
//   7. Script and shader text is equal in sourceCode and first in url.
#include "doctest/doctest.h"
#include "scene_equiv.hpp"
#include "x3d/document.hpp"
#include "Encoding.hpp"

#include <cassert>
#include <iostream>
#include <string>

namespace sdk = x3d::sdk;


static const char kScene1[] = R"(<?xml version="1.0" encoding="UTF-8"?>
<X3D version="4.0" profile="Interchange" xmlns:xsd="http://www.w3.org/2001/XMLSchema-instance">
  <Scene>
    <Transform DEF="Root" translation="1 2 3">
      <Shape>
        <Box size="1 1 1"/>
        <Appearance>
          <Material DEF="Mat" diffuseColor="0.8 0.2 0.1"/>
        </Appearance>
      </Shape>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="10"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Root" toField="set_translation"/>
  </Scene>
</X3D>
)";

// Same scene with diffuseColor changed.
static const char kScene1Mutated[] = R"(<?xml version="1.0" encoding="UTF-8"?>
<X3D version="4.0" profile="Interchange" xmlns:xsd="http://www.w3.org/2001/XMLSchema-instance">
  <Scene>
    <Transform DEF="Root" translation="1 2 3">
      <Shape>
        <Box size="1 1 1"/>
        <Appearance>
          <Material DEF="Mat" diffuseColor="0.9 0.1 0.1"/>
        </Appearance>
      </Shape>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="10"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Root" toField="set_translation"/>
  </Scene>
</X3D>
)";

// Extra root node appended.
static const char kScene1ExtraNode[] = R"(<?xml version="1.0" encoding="UTF-8"?>
<X3D version="4.0" profile="Interchange" xmlns:xsd="http://www.w3.org/2001/XMLSchema-instance">
  <Scene>
    <Transform DEF="Root" translation="1 2 3">
      <Shape>
        <Box size="1 1 1"/>
        <Appearance>
          <Material DEF="Mat" diffuseColor="0.8 0.2 0.1"/>
        </Appearance>
      </Shape>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="10"/>
    <Sphere/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Root" toField="set_translation"/>
  </Scene>
</X3D>
)";

// Extra ROUTE added.
static const char kScene1ExtraRoute[] = R"(<?xml version="1.0" encoding="UTF-8"?>
<X3D version="4.0" profile="Interchange" xmlns:xsd="http://www.w3.org/2001/XMLSchema-instance">
  <Scene>
    <Transform DEF="Root" translation="1 2 3">
      <Shape>
        <Box size="1 1 1"/>
        <Appearance>
          <Material DEF="Mat" diffuseColor="0.8 0.2 0.1"/>
        </Appearance>
      </Shape>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="10"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Root" toField="set_translation"/>
    <ROUTE fromNode="Clock" fromField="isActive" toNode="Mat" toField="set_diffuseColor"/>
  </Scene>
</X3D>
)";

TEST_CASE("empty scenes are equivalent") {
    sdk::Scene a, b;
    std::string why;
    CHECK_MESSAGE((x3d_cli::sceneEquivalent(a, b, why)), "empty scenes are equal");
}

TEST_CASE("ROUTE set comparison is order-insensitive") {
    sdk::Scene sa, sb;
    sa.routes.push_back({"A", "f1", "B", "g1"});
    sa.routes.push_back({"C", "f2", "D", "g2"});
    sb.routes.push_back({"C", "f2", "D", "g2"});
    sb.routes.push_back({"A", "f1", "B", "g1"});
    std::string why;
    CHECK_MESSAGE((x3d_cli::sceneEquivalent(sa, sb, why)),
                  "ROUTE set comparison is order-insensitive");
}

TEST_CASE("sceneEquivalent against a parsed scene") {
    sdk::X3DDocument doc1 = sdk::parseDocument(kScene1, x3d::codec::Encoding::XML);

    SUBCASE("an XML roundtrip is equivalent") {
        sdk::XmlWriter w;
        std::string xml = w.writeDocument(doc1);
        sdk::X3DDocument doc1rt = sdk::parseDocument(xml, x3d::codec::Encoding::XML);
        std::string why;
        CHECK_MESSAGE((x3d_cli::sceneEquivalent(doc1.scene, doc1rt.scene, why)),
                      "round-tripped XML scene is equivalent");
    }

    SUBCASE("a ClassicVRML roundtrip is equivalent") {
        sdk::VrmlWriter w;
        std::string vrml = w.writeDocument(doc1);
        sdk::X3DDocument doc1rt = sdk::parseDocument(vrml, x3d::codec::Encoding::ClassicVRML);
        std::string why;
        CHECK_MESSAGE((x3d_cli::sceneEquivalent(doc1.scene, doc1rt.scene, why)),
                      "round-tripped ClassicVRML scene is equivalent");
    }

    SUBCASE("a changed diffuseColor is not equivalent") {
        sdk::X3DDocument doc2 = sdk::parseDocument(kScene1Mutated, x3d::codec::Encoding::XML);
        std::string why;
        bool eq = x3d_cli::sceneEquivalent(doc1.scene, doc2.scene, why);
        CHECK_MESSAGE((!eq), "mutated diffuseColor is not equivalent");
        CHECK_MESSAGE((!why.empty()), "mismatch has a reason");
    }

    SUBCASE("an extra root node is not equivalent") {
        sdk::X3DDocument doc3 = sdk::parseDocument(kScene1ExtraNode, x3d::codec::Encoding::XML);
        std::string why;
        bool eq = x3d_cli::sceneEquivalent(doc1.scene, doc3.scene, why);
        CHECK_MESSAGE((!eq), "extra root node is not equivalent");
    }

    SUBCASE("an extra ROUTE is not equivalent") {
        sdk::X3DDocument doc4 = sdk::parseDocument(kScene1ExtraRoute, x3d::codec::Encoding::XML);
        std::string why;
        bool eq = x3d_cli::sceneEquivalent(doc1.scene, doc4.scene, why);
        CHECK_MESSAGE((!eq), "extra ROUTE is not equivalent");
    }
}

// A chain of Groups that each USE the previous one twice unfolds to 2^N
// subtrees; the comparison must stay linear in the DAG.
TEST_CASE("USE-heavy DAG scenes compare in linear time") {
    std::string x3d = "<X3D version='4.0' profile='Interchange'><Scene>"
                      "<Group DEF='G0'><Shape><Box/></Shape></Group>";
    constexpr int kLevels = 48;
    for (int i = 1; i <= kLevels; ++i)
        x3d += "<Group DEF='G" + std::to_string(i) + "'><Group USE='G" + std::to_string(i - 1) +
               "'/><Group USE='G" + std::to_string(i - 1) + "'/></Group>";
    x3d += "</Scene></X3D>";
    sdk::X3DDocument a = sdk::parseDocument(x3d, x3d::codec::Encoding::XML);
    sdk::X3DDocument b = sdk::parseDocument(x3d, x3d::codec::Encoding::XML);
    std::string why;
    CHECK(x3d_cli::sceneEquivalent(a.scene, b.scene, why));

    // A difference at the bottom of the DAG is still found.
    std::string changed = x3d;
    changed.replace(changed.find("<Box/>"), 6, "<Box size='3 3 3'/>");
    sdk::X3DDocument c = sdk::parseDocument(changed, x3d::codec::Encoding::XML);
    CHECK_FALSE(x3d_cli::sceneEquivalent(a.scene, c.scene, why));
}

// Script and shader text in the document: sourceCode in XML and JSON, a url
// entry in ClassicVRML.
TEST_CASE("program text is equivalent in sourceCode and in url") {
    const auto scene = [](const std::string &script, const std::string &shader) {
        return sdk::parseDocument(
            "<X3D version='4.0' profile='Full'><Scene><Script DEF='S' url='\"a.js\"'><![CDATA[" + script +
                "]]></Script><Shape><Appearance><ComposedShader language='GLSL'><ShaderPart><![CDATA[" +
                shader + "]]></ShaderPart></ComposedShader></Appearance><Box/></Shape></Scene></X3D>",
            x3d::codec::Encoding::XML);
    };
    const std::string shader = "// 100% #1\nvoid main() {}\n";
    std::string why;
    for (const std::string script : {"function initialize() { print('a'); }",
                                     "\n  ecmascript:\nfunction initialize() {}\n"}) {
        CAPTURE(script);
        const auto a = scene(script, shader);
        for (const auto encoding : {x3d::codec::Encoding::ClassicVRML, x3d::codec::Encoding::JSON}) {
            const std::string text = encoding == x3d::codec::Encoding::JSON
                                         ? sdk::JsonWriter().writeDocument(a)
                                         : sdk::VrmlWriter().writeDocument(a);
            const auto b = sdk::parseDocument(text, encoding);
            CHECK_MESSAGE(x3d_cli::sceneEquivalent(a.scene, b.scene, why), why);
            CHECK_MESSAGE(x3d_cli::sceneEquivalent(b.scene, a.scene, why), why);
            CHECK_FALSE(x3d_cli::sceneEquivalent(scene(script + "x", shader).scene, b.scene, why));
            CHECK_FALSE(x3d_cli::sceneEquivalent(scene(script, shader + "x").scene, b.scene, why));
        }
    }
}

TEST_CASE("a program in url is equivalent only in the place that sourceCode has") {
    const auto script = [](const std::string &urls, const std::string &source) {
        return sdk::parseDocument("<X3D version='4.0' profile='Full'><Scene><Script DEF='S' url='" + urls + "'>" +
                                      (source.empty() ? "" : "<![CDATA[" + source + "]]>") +
                                      "</Script></Scene></X3D>",
                                  x3d::codec::Encoding::XML);
    };
    const auto equal = [](const sdk::X3DDocument &a, const sdk::X3DDocument &b) {
        std::string why;
        const bool result = x3d_cli::sceneEquivalent(a.scene, b.scene, why);
        CHECK(x3d_cli::sceneEquivalent(b.scene, a.scene, why) == result);
        return result;
    };
    const auto text = script("\"a.js\"", "f()");
    CHECK(equal(text, script("\"ecmascript:f()\" \"a.js\"", "")));
    CHECK_FALSE(equal(text, script("\"a.js\" \"ecmascript:f()\"", "")));
    CHECK_FALSE(equal(text, script("\"ecmascript:f()\"", "")));
    CHECK_FALSE(equal(text, script("\"a.js\"", "")));
    // With the program on both sides in the same field, every entry counts.
    CHECK_FALSE(equal(script("\"a.js\" \"ecmascript:f()\"", ""), script("\"ecmascript:f()\" \"a.js\"", "")));
    CHECK_FALSE(equal(script("\"ecmascript:f()\"", ""), script("\"vrmlscript:f()\"", "")));
    CHECK_FALSE(equal(text, script("", "f()")));
}
