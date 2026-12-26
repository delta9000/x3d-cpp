// Estimate the air volume above the free surface in a horizontal cider vat.
// A chord joins the two ends of the wetted wall in the end elevation.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
namespace sdk = x3d::sdk;

int main() {
  const auto vat =
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
   <Shape><ArcClose2D DEF="Air" closureType="CHORD" solid="false"
      radius=".5" startAngle=".7853981634" endAngle="2.35619449"/></Shape>
   <Shape><ArcClose2D DEF="Brim" closureType="CHORD" solid="false"
      radius=".5" startAngle="1.55" endAngle="1.59"/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML);

  const auto inspect = [&](const char *name) {
    const auto *cap = vat.scene.defs.at(name).get();
    bool recognized = false;
    sdk::MeshBuildOptions options;
    options.radialSlices = 360;
    const auto mesh = x3d::runtime::extract::buildLocalMesh(
        cap, x3d::runtime::geo::builtinProjection(), options, &recognized);
    if (!recognized || mesh.solid || mesh.topology != sdk::Topology::Triangles)
      throw std::runtime_error("invalid end elevation");
    double area = 0;
    auto point = [&](size_t n) {
      return mesh.positions.at(mesh.indices.at(n));
    };
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
      auto a = point(i), b = point(i + 1), c = point(i + 2);
      area += .5 * ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
    }
    const double angle = sdk::readField<float>(*cap, "endAngle").value() -
                         sdk::readField<float>(*cap, "startAngle").value();
    // Circular segment times a barrel length of 1.2 m, in litres.
    const double actual = 1200 * .125 * (angle - std::sin(angle));
    const double model = 1200 * area;
    std::cout << name << " headspace " << actual << " L, mesh " << model
              << " L, deficit " << 1000 * (actual - model) << " mL\n";
    return actual - model;
  };
  const auto bulk = inspect("Air"), sliver = inspect("Brim");
  return bulk > .37 && bulk < .39 && sliver > .00159 && sliver < .00161 ? 0 : 1;
}
