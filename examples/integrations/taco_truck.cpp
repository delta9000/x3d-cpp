// Find mirrored lettering on a taco truck wrap. The blue menu faces +Z,
// and an amber order panel turns the corner to face +X.
#include "Vec3.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;

int main() {
  auto truck = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><IndexedFaceSet DEF="Wrap" ccw="false" coordIndex="0 3 2 1 -1  1 2 5 4 -1"
        normalPerVertex="false" normalIndex="1 0" colorPerVertex="false" colorIndex="1 0"
        texCoordIndex="0 3 2 1 -1  1 2 3 0 -1">
      <Coordinate point="0 0 0 2 0 0 2 1 0 0 1 0 2 0 -1 2 1 -1"/>
      <Normal vector="1 0 0  0 0 1"/>
      <Color color="1 .7 0  0 .3 1"/>
      <TextureCoordinate point="0 0 1 0 1 1 0 1"/>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto frame = truck->fullSnapshot();
  const auto id = frame.added.at(0);
  const auto proof = [&] {
    const auto mesh = truck->extractor().item(id).mesh;
    if (!mesh || mesh->ccw || mesh->indices.size() != 12)
      throw std::runtime_error("incomplete wrap");
    std::array<double, 2> mirrored{}, total{};
    for (size_t i = 0; i < mesh->indices.size(); i += 3) {
      auto a = mesh->indices.at(i), b = mesh->indices.at(i + 1),
           c = mesh->indices.at(i + 2);
      auto p = mesh->positions.at(a), q = mesh->positions.at(b),
           r = mesh->positions.at(c);
      auto u = mesh->texcoords.at(a), v = mesh->texcoords.at(b),
           w = mesh->texcoords.at(c);
      double signedArea =
          .5 * vec::dot(mesh->normals.at(a),
                        vec::cross(vec::sub(q, p), vec::sub(r, p)));
      double uv = (v.x - u.x) * (w.y - u.y) - (v.y - u.y) * (w.x - u.x);
      if (signedArea >= 0 || uv == 0)
        throw std::runtime_error("invalid wrap orientation");
      const int amber = mesh->colors.at(a).r == 1;
      total[amber] -= signedArea;
      if (signedArea * uv < 0)
        mirrored[amber] -= signedArea;
    }
    if (total != std::array{2., 1.})
      throw std::runtime_error("wrong panel colors");
    std::cout << "Mirrored menu " << mirrored[0] << " m², order panel "
              << mirrored[1] << " m²\n";
    return mirrored;
  };
  if (proof() != std::array{0., 1.})
    return 1;
  auto *wrap = truck->scene().defs.at("Wrap").get();
  if (truck->context().postEvent(
          wrap, "set_texCoordIndex",
          std::vector<int>{0, 3, 2, 1, -1, 0, 3, 2, 1, -1}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  truck->tick(1);
  if (truck->delta().updatedGeometry != std::vector{id})
    return 1;
  return proof() == std::array{0., 0.} ? 0 : 1;
}
