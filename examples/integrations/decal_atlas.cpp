// Locate the visible edge of a racing decal in a 1024 by 512 atlas.
// The glTF strip uses interleaved positions, normalized UVs and RGBA.
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;

int main() {
  // Four corners, top left then bottom left then the right pair.
  // The upper vertices are opaque and the lower ones transparent.
  const std::string decal = R"({
    "asset":{"version":"2.0"},"extensionsUsed":["KHR_texture_transform"],
    "buffers":[{"byteLength":80,"uri":"data:application/octet-stream;base64,AAAAAAAAgD8AAAAAAAAAAP////8AAAAAAAAAAAAAAAAAAP//////AAAAgD8AAIA/AAAAAP//AAD/////AACAPwAAAAAAAAAA/////////wA="}],
    "bufferViews":[{"buffer":0,"byteLength":80,"byteStride":20}],
    "accessors":[
      {"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
      {"bufferView":0,"byteOffset":12,"componentType":5123,"normalized":true,"count":4,"type":"VEC2"},
      {"bufferView":0,"byteOffset":16,"componentType":5121,"normalized":true,"count":4,"type":"VEC4"}],
    "images":[{"uri":"team.png"}],"textures":[{"source":0}],
    "materials":[{"alphaMode":"BLEND","pbrMetallicRoughness":{"baseColorTexture":{
      "index":0,"extensions":{"KHR_texture_transform":{"offset":[0.25,0.125],"scale":[0.5,0.25]}}}}}],
    "meshes":[{"primitives":[{"mode":5,"material":0,"attributes":{"POSITION":0,"TEXCOORD_0":1,"COLOR_0":2}}]}],
    "nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0})";

  sdk::ImportOptions options;
  options.textures = false;
  auto imported = sdk::importGltf(
      {reinterpret_cast<const std::uint8_t *>(decal.data()), decal.size()},
      "stripe.gltf", "memory://kit", {}, options);
  // In-memory glTF import keeps image references even in this mode.
  if (imported.report.emit.textures != 1)
    return 1;
  auto session = sdk::RuntimeSession::create(std::move(imported.document));
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->indices.size() != 6 || !mesh->colorsHaveAlpha)
    return 1;
  float left = 1024, right = 0, top = 512, bottom = 0;
  for (auto i : mesh->indices) {
    auto uv = mesh->texcoords.at(i);
    auto alpha = mesh->colors.at(i).a;
    float x = uv.x * 1024, y = (1 - uv.y) * 512;
    if (alpha != mesh->positions.at(i).y || (alpha == 1 ? y != 64 : y != 192))
      return 1;
    left = std::min(left, x);
    right = std::max(right, x);
    top = std::min(top, y);
    bottom = std::max(bottom, y);
  }
  std::cout << "Decal starts at (" << left << ", " << top << "), size "
            << right - left << " by " << bottom - top << " px\n";
  return left == 256 && right == 768 && top == 64 && bottom == 192 ? 0 : 1;
}
