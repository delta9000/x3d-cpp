// Quote membrane by sloping roof area. A binary STL supplies two triangles
// with a 3 m rise over a 4 m run and a 6 m eave.
#include "x3d/ext.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
namespace ext = x3d::ext;

int main() {
  auto roof = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <ExternProtoDeclare name="Survey" url='"urn:x3d-cpp-gen:ext:ExternalGeometry"'>
      <field name="url" type="MFString" accessType="initializeOnly"/>
    </ExternProtoDeclare>
    <Shape><ProtoInstance name="Survey" containerField="geometry">
      <fieldValue name="url" value='"partial.stl" "backup.STL"'/>
    </ProtoInstance></Shape>
  </Scene></X3D>)",
                                 sdk::Encoding::XML, "", ext::install({}));
  // Binary STL header, face count and two 50-byte facet records.
  std::vector<std::uint8_t> bytes(184);
  bytes[80] = 2;
  const float first[]{0, .8f, .6f, 0, 0, 0, 6, 0, 0, 6, 3, -4};
  const float second[]{0, .8f, .6f, 0, 0, 0, 6, 3, -4, 0, 3, -4};
  std::memcpy(bytes.data() + 84, first, sizeof first);
  std::memcpy(bytes.data() + 134, second, sizeof second);
  std::vector<std::string> reads;
  sdk::SessionOptions options;
  options.meshOptions.externalGeometryResolver =
      ext::makeExternalGeometryResolver();
  options.assetResolver = [&](const std::string &url, sdk::AssetKind kind) {
    if (kind != sdk::AssetKind::ExternalGeometry)
      return sdk::AssetResult::makeFailed();
    reads.push_back(url);
    if (url == "partial.stl")
      return sdk::AssetResult::makeReady({bytes.begin(), bytes.end() - 1});
    return sdk::AssetResult::makeReady(bytes);
  };
  auto session =
      sdk::RuntimeSession::create(std::move(roof), std::move(options));
  auto frame = session->fullSnapshot();
  if (frame.added.size() != 1 ||
      reads != std::vector<std::string>{"partial.stl", "backup.STL"})
    return 1;
  const auto packed =
      session->extractor().item(frame.added.front()).geometry_ext.packed;
  if (!packed || packed->index_count != 0 || packed->vertex_count != 6)
    return 1;
  const auto mesh = sdk::unpackMesh(*packed);
  double area = 0;
  for (std::size_t i = 0; i < 6; i += 3) {
    const auto a = mesh.positions.at(i), b = mesh.positions.at(i + 1),
               c = mesh.positions.at(i + 2);
    const double plan =
        .5 * std::abs((b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x));
    const double cosine = mesh.normals.at(i).y;
    if (!(cosine > 0))
      return 1;
    area += plan / cosine;
  }
  std::cout << "Roof membrane " << area << " m^2 from " << reads.size()
            << " STL requests\n";
  return !(std::abs(area - 30) < 1e-4);
}
