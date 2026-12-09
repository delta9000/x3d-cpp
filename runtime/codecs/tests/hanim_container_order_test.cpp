#include "doctest/doctest.h"
// Shared nodes retain authored DEF placement across container fields.
// HAnim skeleton holds the hierarchy; joints holds the USE reference.

#include "X3DCodecs.hpp"
#include "X3DProtoClone.hpp"
#include "X3DRuntime.hpp"
#include "parse/ClassicVrmlReader.hpp"
#include "parse/JsonReader.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/nodes/MetadataString.hpp"

#include <string>

using namespace x3d;

namespace {

// The opening tag of the <HAnimJoint> element carrying `marker` (DEF=/USE=).
std::string openingTag(const std::string &xml, const std::string &marker) {
  auto at = xml.find(marker);
  if (at == std::string::npos)
    return {};
  auto start = xml.rfind('<', at);
  auto end = xml.find('>', at);
  if (start == std::string::npos || end == std::string::npos)
    return {};
  return xml.substr(start, end - start + 1);
}

const char *kScene =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<X3D profile=\"Full\" version=\"4.0\"><Scene>\n"
    "  <HAnimHumanoid name=\"h\" DEF=\"Hum\">\n"
    "    <HAnimJoint name=\"humanoid_root\" containerField=\"skeleton\" DEF=\"root\">\n"
    "      <HAnimJoint name=\"sacroiliac\" containerField=\"children\"/>\n"
    "    </HAnimJoint>\n"
    "    <HAnimJoint USE=\"root\" containerField=\"joints\"/>\n"
    "  </HAnimHumanoid>\n"
    "</Scene></X3D>\n";

// The DEF joint (which carries the hierarchy) must round-trip into `skeleton`,
// and the USE reference into `joints` — regardless of declaration order.
void assertAuthoredPlacement(const std::string &xml) {
  const std::string defTag = openingTag(xml, "DEF=\"root\"");
  const std::string useTag = openingTag(xml, "USE=\"root\"");
  REQUIRE_FALSE(defTag.empty());
  REQUIRE_FALSE(useTag.empty());
  CHECK(defTag.find("containerField=\"skeleton\"") != std::string::npos);
  CHECK(useTag.find("containerField=\"joints\"") != std::string::npos);
}

} // namespace

TEST_CASE("hanim_container_order: DEF placement survives XML round-trip") {
  codec::XmlReader reader;
  codec::XmlWriter writer;
  runtime::X3DDocument doc = reader.readDocument(kScene);
  assertAuthoredPlacement(writer.writeDocument(doc));
}

TEST_CASE("hanim_container_order: survives XML -> JSON -> VRML -> XML") {
  codec::XmlReader xr;
  codec::JsonReader jr;
  codec::ClassicVrmlReader vr;
  codec::XmlWriter xw;
  codec::JsonWriter jw;
  codec::VrmlWriter vw;

  // XML -> JSON
  std::string json = jw.writeDocument(xr.readDocument(kScene));
  // JSON -> VRML
  std::string vrml = vw.writeDocument(jr.readDocument(json));
  // VRML -> XML
  std::string xml = xw.writeDocument(vr.readDocument(vrml));

  assertAuthoredPlacement(xml);
}

TEST_CASE("HAnimHumanoid preserves info and equivalent metadata across encodings") {
  const auto check = [](const runtime::X3DDocument &doc) {
    const auto info = std::dynamic_pointer_cast<nodes::HAnimHumanoid>(doc.scene.resolve("AsInfo"));
    const auto metadata = std::dynamic_pointer_cast<nodes::HAnimHumanoid>(doc.scene.resolve("AsMetadata"));
    REQUIRE(info);
    REQUIRE(metadata);
    const core::MFString expected{"Author: Jane Doe", "Copyright: Example & Co."};
    CHECK(info->getInfo() == expected);
    const auto set = std::dynamic_pointer_cast<nodes::MetadataSet>(metadata->getMetadata());
    REQUIRE(set);
    CHECK(set->getName() == "credits");
    REQUIRE(set->getValue().size() == 1);
    const auto credits = std::dynamic_pointer_cast<nodes::MetadataString>(set->getValue().front());
    REQUIRE(credits);
    CHECK(credits->getName() == "text");
    CHECK(credits->getValue() == expected);
  };

  const auto xml = codec::XmlReader{}.readDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <HAnimHumanoid DEF="AsInfo" name="asInfo" info='"Author: Jane Doe" "Copyright: Example &amp; Co."'/>
    <HAnimHumanoid DEF="AsMetadata" name="asMetadata">
      <MetadataSet name="credits">
        <MetadataString containerField="value" name="text" value='"Author: Jane Doe" "Copyright: Example &amp; Co."'/>
      </MetadataSet>
    </HAnimHumanoid>
  </Scene></X3D>)");
  check(xml);
  const auto json = codec::JsonReader{}.readDocument(codec::JsonWriter{}.writeDocument(xml));
  check(json);
  const auto classic = codec::ClassicVrmlReader{}.readDocument(codec::VrmlWriter{}.writeDocument(json));
  check(classic);
  check(codec::XmlReader{}.readDocument(codec::XmlWriter{}.writeDocument(classic)));
}

TEST_CASE("HAnimMotion preserves omitted and explicit zero endFrame across encodings") {
  const auto parse = [](const runtime::X3DDocument &doc, const char *name) {
    const auto motion = std::dynamic_pointer_cast<nodes::HAnimMotion>(doc.scene.resolve(name));
    REQUIRE(motion);
    return motion;
  };
  const auto check = [&](const runtime::X3DDocument &doc) {
    const auto zero = parse(doc, "Zero");
    const auto automatic = parse(doc, "Automatic");
    zero->emitFrameCount(3);
    automatic->emitFrameCount(3);
    CHECK(zero->getEndFrame() == 0);
    CHECK(automatic->getEndFrame() == 2);
    CHECK(zero->hasExplicitFrameIndex());
    CHECK_FALSE(automatic->hasExplicitFrameIndex());
  };
  const auto xml = codec::XmlReader{}.readDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <HAnimMotion DEF="Zero" name="zero" endFrame="0" frameIndex="0"/>
    <HAnimMotion DEF="Automatic" name="automatic"/>
  </Scene></X3D>)");
  check(xml);
  const auto json = codec::JsonReader{}.readDocument(codec::JsonWriter{}.writeDocument(xml));
  check(json);
  const auto classic = codec::ClassicVrmlReader{}.readDocument(codec::VrmlWriter{}.writeDocument(json));
  check(classic);
  check(codec::XmlReader{}.readDocument(codec::XmlWriter{}.writeDocument(classic)));
  for (const auto *name : {"Zero", "Automatic"}) {
    const auto original = parse(xml, name);
    const auto clone = std::dynamic_pointer_cast<nodes::HAnimMotion>(runtime::deepClone(original));
    REQUIRE(clone);
    clone->emitFrameCount(4);
    CHECK(clone->getEndFrame() == (original->hasExplicitEndFrame() ? 0 : 3));
    CHECK(clone->hasExplicitFrameIndex() == original->hasExplicitFrameIndex());
  }
}
