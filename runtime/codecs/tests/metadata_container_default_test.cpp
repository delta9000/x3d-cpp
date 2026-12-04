#include "doctest/doctest.h"
// A metadata child without containerField fills `metadata`, except under a
// MetadataSet where it joins `value` (containerFieldChoicesMetadata).

#include "X3DCodecs.hpp"
#include "X3DRuntime.hpp"

#include <x3d/nodes/CADFace.hpp>
#include <x3d/nodes/MetadataSet.hpp>
#include <x3d/nodes/Transform.hpp>
#include <x3d/nodes/WorldInfo.hpp>

using namespace x3d;

TEST_CASE("metadata_container_default: metadata vs value by parent") {
  const char *xml =
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      "<X3D profile=\"Immersive\" version=\"4.0\"><Scene>\n"
      "  <WorldInfo DEF=\"W\"><MetadataInteger DEF=\"M\" name=\"n\" value=\"5\"/></WorldInfo>\n"
      "  <Transform DEF=\"T\"><MetadataInteger USE=\"M\"/></Transform>\n"
      "  <MetadataSet DEF=\"S\" name=\"s\"><MetadataString name=\"a\"/></MetadataSet>\n"
      "</Scene></X3D>\n";
  codec::XmlReader reader;
  runtime::X3DDocument doc = reader.readDocument(xml);
  auto &defs = doc.scene.defs;
  auto m = defs.at("M");
  auto w = std::dynamic_pointer_cast<nodes::WorldInfo>(defs.at("W"));
  auto t = std::dynamic_pointer_cast<nodes::Transform>(defs.at("T"));
  auto s = std::dynamic_pointer_cast<nodes::MetadataSet>(defs.at("S"));
  REQUIRE(w);
  REQUIRE(t);
  REQUIRE(s);
  CHECK(w->getMetadata() == m);
  CHECK(t->getMetadata() == m);
  CHECK(t->getChildren().empty());
  CHECK(s->getValue().size() == 1);
  CHECK(s->getMetadata() == nullptr);
}

TEST_CASE("metadata_container_default: a child with no slot skips IS and metadata") {
  const char *xml =
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      "<X3D profile=\"Full\" version=\"4.0\"><Scene>\n"
      "  <CADFace DEF=\"F\"><Shape DEF=\"S\"><Box/></Shape></CADFace>\n"
      "</Scene></X3D>\n";
  codec::XmlReader reader;
  runtime::X3DDocument doc = reader.readDocument(xml);
  auto f = std::dynamic_pointer_cast<nodes::CADFace>(doc.scene.defs.at("F"));
  REQUIRE(f);
  CHECK(f->getShape() == doc.scene.defs.at("S"));
  CHECK(f->getMetadata() == nullptr);
}
