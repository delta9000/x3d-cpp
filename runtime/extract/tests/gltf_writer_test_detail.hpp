#pragma once

#include "x3d/session.hpp"
#include "JsonLite.hpp"

#include "doctest/doctest.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace x3d::test::gltf_writer_detail {

namespace sdk = x3d::sdk;

struct Glb {
  std::string json;
  std::string bin;
  sdk::GltfWriteReport report;
};

inline std::uint32_t u32(const std::string &s, std::size_t at) {
  std::uint32_t v = 0;
  std::memcpy(&v, s.data() + at, 4);
  return v;
}

inline Glb exportScene(const std::string &body, const sdk::GltfWriteOptions &options = {}) {
  const std::string text =
      "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
  sdk::X3DDocument doc = sdk::parseDocument(text, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  sdk::SceneExtractor ex(ctx, doc.scene);
  const auto frame = ex.fullSnapshot();
  Glb out;
  const std::string glb = sdk::writeGlb(ex, frame.added, options, &out.report);

  REQUIRE(glb.size() >= 20);
  CHECK(glb.compare(0, 4, "glTF") == 0);
  CHECK(u32(glb, 4) == 2);
  CHECK(u32(glb, 8) == glb.size());
  CHECK(glb.size() % 4 == 0);
  const std::uint32_t jsonLen = u32(glb, 12);
  CHECK(glb.compare(16, 4, "JSON") == 0);
  CHECK(jsonLen % 4 == 0);
  out.json = glb.substr(20, jsonLen);
  if (glb.size() > 20 + jsonLen) {
    const std::uint32_t binLen = u32(glb, 20 + jsonLen);
    CHECK(glb.compare(24 + jsonLen, 4, std::string("BIN\0", 4)) == 0);
    CHECK(binLen % 4 == 0);
    out.bin = glb.substr(28 + jsonLen, binLen);
    CHECK(28 + jsonLen + binLen == glb.size());
  }
  return out;
}

inline bool has(const std::string &text, const std::string &needle) {
  return text.find(needle) != std::string::npos;
}

inline std::size_t count(const std::string &text, const std::string &needle) {
  std::size_t n = 0;
  for (std::size_t at = text.find(needle); at != std::string::npos;
       at = text.find(needle, at + needle.size()))
    ++n;
  return n;
}

inline const x3d::json::Value &member(const x3d::json::Value &value, const char *name) {
  const auto *result = value.member(name);
  REQUIRE_MESSAGE(result, "Missing JSON member ", name);
  return *result;
}

// The float rows of accessor `index`, read from the BIN chunk.
inline std::vector<std::vector<float>> accessorRows(const Glb &g, double index) {
  const auto json = x3d::json::parse(g.json);
  REQUIRE(json);
  const auto *accessor = &json->member("accessors")->at(std::size_t(index));
  const std::string type(accessor->member("type")->str());
  const std::size_t width = type == "SCALAR" ? 1 : std::size_t(type.back() - '0');
  const auto *view = &json->member("bufferViews")
                          ->at(std::size_t(accessor->member("bufferView")->number));
  std::size_t at = 0;
  if (const auto *o = view->member("byteOffset")) at += std::size_t(o->number);
  if (const auto *o = accessor->member("byteOffset")) at += std::size_t(o->number);
  std::vector<std::vector<float>> rows(std::size_t(accessor->member("count")->number));
  for (auto &row : rows) {
    row.resize(width);
    std::memcpy(row.data(), g.bin.data() + at, width * 4);
    at += width * 4;
  }
  return rows;
}

// Attribute `name` of morph target `target` of mesh `mesh`'s first primitive
// (target -1: the primitive's own attribute).
inline std::vector<std::vector<float>> morphAttribute(const Glb &g, std::size_t mesh,
                                               int target, const std::string &name) {
  const auto json = x3d::json::parse(g.json);
  REQUIRE(json);
  const auto *primitive =
      &json->member("meshes")->at(mesh).member("primitives")->at(0);
  const x3d::json::Value *attributes =
      target < 0 ? primitive->member("attributes")
                 : &primitive->member("targets")->at(std::size_t(target));
  const auto *index = attributes->member(name);
  REQUIRE(index);
  return accessorRows(g, index->number);
}

} // namespace x3d::test::gltf_writer_detail
