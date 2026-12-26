// Inspect a triangular crystal facet for a buried scattering inclusion.
// A calibrated projection registers points on the facet to a synthetic scan.
#include "Texture3D.hpp"
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;
using Vec = x3d::core::SFVec3f;

int main() try {
  // A single voxel in slice 2 (zero based) contains an inclusion. The
  // matrix maps (s,t,r) to (s,t,1.5r + 1/8) divided by (1 + r).
  constexpr auto facet = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Appearance>
      <PixelTexture3D repeatS="false" repeatT="false" repeatR="false"
          image="1 2 2 4  0 0 0 0  0 0 0 0  255 0 0 0  0 0 0 0"/>
      <TextureTransformMatrix3D
          matrix="1 0 0 0  0 1 0 0  0 0 1.5 1  0 0 .125 1"/>
    </Appearance>
    <TriangleSet>
      <Coordinate point="0 0 0  .006 0 0  0 .006 0"/>
      <TextureCoordinate4D point=".25 .25 0 1   3 1 4 4   .25 .75 0 1"/>
    </TriangleSet></Shape>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(facet, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing crystal facet");
  const auto &item = session->extractor().item(frame.added.front());
  const auto &ref = item.material.textures.at(0);
  const auto scan = extract::volumeOf(ref);
  if (!scan || scan->width != 2 || scan->height != 2 || scan->depth != 4 ||
      !item.mesh || item.mesh->indices.size() != 3 ||
      item.mesh->texcoordWeights.size() != 3)
    throw std::runtime_error("missing volume or projective weights");
  const auto &mesh = *item.mesh;
  const auto a = mesh.indices[0], b = mesh.indices[1], c = mesh.indices[2];
  const auto project = [&](Vec w) {
    const auto &p = mesh.texcoords3.at(a);
    const auto &q = mesh.texcoords3.at(b);
    const auto &r = mesh.texcoords3.at(c);
    return extract::applyTexture3DMatrix(ref,
                                         {w.x * p.x + w.y * q.x + w.z * r.x,
                                          w.x * p.y + w.y * q.y + w.z * r.y,
                                          w.x * p.z + w.y * q.z + w.z * r.z});
  };
  // Nearest sampling keeps the categorical inclusion mask binary.
  const auto inclusion = [&](Vec p) {
    return extract::sampleVolume(*scan, p.x, p.y, p.z, ref.repeatS, ref.repeatT,
                                 ref.repeatR, false)[0] > .5f;
  };
  for (const auto vertex : std::array{Vec{1, 0, 0}, Vec{0, 1, 0}, Vec{0, 0, 1}})
    if (inclusion(project(vertex)))
      throw std::runtime_error("expected clear facet corners");

  // Mesh positions in texture space have already been divided by w.
  // Recover the homogeneous interpolation before applying the scan matrix.
  constexpr Vec centre{1.f / 3, 1.f / 3, 1.f / 3};
  const auto affine = project(centre);
  const auto calibrated = project(
      extract::texcoordBarycentric(mesh.texcoordWeights, centre, a, b, c));
  // Summing the three authored four-vectors gives (3.5,2,4,6).
  // The matrix takes that sum directly to (3.5,2,6.75,10).
  if (!(std::abs(calibrated.x - .35) < 1e-6 &&
        std::abs(calibrated.y - .2) < 1e-6 &&
        std::abs(calibrated.z - .675) < 1e-6 &&
        std::abs(affine.z - .46875) < 1e-6) ||
      inclusion(affine) || !inclusion(calibrated))
    throw std::runtime_error("incorrect inclusion registration");
  std::cout << "Three clear corners, centre inclusion at depth " << calibrated.z
            << ", missed at unweighted depth " << affine.z << '\n';
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Crystal inspection failed: " << error.what() << '\n';
  return 1;
}
