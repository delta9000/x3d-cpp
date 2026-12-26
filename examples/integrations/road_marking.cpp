// A road crew's striping plan references a binary stencil in the host's
// cache. Estimate paint for two full dashes and one cut short at a crossing.
#include "x3d/session.hpp"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
constexpr auto plan = R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape DEF="Dash"><InlineGeometry url='"dash.bin"'/></Shape>
  <Transform translation="0 0 -6"><Shape USE="Dash"/></Transform>
  <Transform translation="0 0 -12" scale="1 1 0.5"><Shape USE="Dash"/></Transform>
</Scene></X3D>)";

sdk::PackedMesh stencil() {
  // Four XYZ corners in metres and six unsigned short indices, little-endian.
  using namespace x3d::runtime::extract;
  std::vector<std::uint8_t> positions;
  for (float v :
       {0.f, 0.f, 0.f, .15f, 0.f, 0.f, .15f, 0.f, -3.f, 0.f, 0.f, -3.f}) {
    const auto bits = std::bit_cast<std::uint32_t>(v);
    for (int shift = 0; shift < 32; shift += 8)
      positions.push_back(static_cast<std::uint8_t>(bits >> shift));
  }
  sdk::PackedMesh mesh;
  mesh.vertex_count = 4;
  mesh.set_attrib(VertexAttrib::Position, {.vertex_count = mesh.vertex_count},
                  std::move(positions));
  mesh.index_count = 6;
  mesh.index_view = {.component_type = ComponentType::UShort,
                     .components_per_vertex = 1,
                     .vertex_count = mesh.index_count};
  mesh.index_data = {0, 0, 1, 0, 2, 0, 0, 0, 2, 0, 3, 0};
  return mesh;
}
} // namespace

int main() try {
  bool ready = false;
  int deliveries = 0;
  sdk::SessionOptions options;
  options.meshOptions.externalGeometryResolver =
      [&](const sdk::ExternalGeometryRequest &request)
      -> sdk::ExternalGeometryResult {
    const auto urls =
        sdk::readField<std::vector<std::string>>(*request.node, "url");
    if (!urls || urls->empty() || urls->front() != "dash.bin")
      return sdk::ExternalGeometryResult::unsupported();
    if (!ready)
      return sdk::ExternalGeometryResult::pending();
    ++deliveries;
    return stencil();
  };
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(plan, sdk::Encoding::XML), std::move(options));
  if (!session->fullSnapshot().added.empty())
    throw std::runtime_error("stencils drawn before delivery");
  ready = true;
  session->tick(1);
  const auto frame = session->delta();
  if (frame.truncated || frame.added.size() != 3 || deliveries != 1)
    throw std::runtime_error("expected one delivery for three dashes");

  auto &extractor = session->extractor();
  const auto packed = extractor.item(frame.added.front()).geometry_ext.packed;
  if (!packed)
    throw std::runtime_error("missing binary stencil");
  const auto mesh = sdk::unpackMesh(*packed);
  if (mesh.positions.size() != 4 || mesh.indices.size() != 6)
    throw std::runtime_error("invalid stencil buffers");

  double area = 0;
  for (auto id : frame.added) {
    const auto &dash = extractor.item(id);
    if (dash.geometry_ext.packed != packed)
      throw std::runtime_error("duplicate stencil payload");
    auto corner = [&](std::size_t i) {
      return dash.worldTransform.transformPoint(
          mesh.positions.at(mesh.indices.at(i)));
    };
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
      const auto a = corner(i), b = corner(i + 1), c = corner(i + 2);
      area +=
          .5 * std::abs((b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x));
    }
  }
  const float span = extractor.sceneWorldBounds().size().z;
  std::cout << frame.added.size() << " dashes over " << span << " m, " << area
            << " m^2, " << area * .4 << " L at 0.4 L/m^2\n";
  if (!(std::abs(area - .15 * 7.5) < 1e-6 && std::abs(span - 13.5) < 1e-5))
    throw std::runtime_error("expected 7.5 m of paint and two 3 m gaps");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Road marking failed: " << e.what() << '\n';
  return 1;
}
