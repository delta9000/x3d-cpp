// Test two sands against a curved sculpture mould. Estimate the horizontal
// footprint where the slope exceeds the sand's static friction coefficient.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><NurbsSweptSurface DEF="Dune" solid="false">
      <MetadataDouble containerField="metadata" name="friction" reference="urn:sand:mu" value=".5 1"/>
      <NurbsCurve2D containerField="crossSectionCurve" order="2" tessellation="1"
          controlPoint="0 -.25 0 .25"/>
      <NurbsCurve DEF="Rise" containerField="trajectoryCurve" order="3" tessellation="16">
        <MetadataDouble containerField="metadata" name="layer" reference="urn:sand:vertical-mm" value="20"/>
        <Coordinate containerField="controlPoint" point="0 0 0 1 0 0 2 1 0"/>
      </NurbsCurve>
    </NurbsSweptSurface></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto data = [&](const char *key) {
    auto record = session->scene().defs.at(key)->getMetadata();
    return sdk::readField<x3d::core::MFDouble>(*record, "value").value();
  };
  auto mu = data("Dune");
  double layer = data("Rise").at(0);
  auto id = session->fullSnapshot().added.at(0);
  auto mesh = session->extractor().item(id).mesh;
  if (!mesh || mesh->indices.empty())
    return 1;
  auto loose = [&](double friction) {
    double litres = 0;
    for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
      auto point = [&](int k) {
        return mesh->positions.at(mesh->indices.at(i + k));
      };
      auto p = point(0), q = point(1), r = point(2);
      double run = std::max({p.x, q.x, r.x}) - std::min({p.x, q.x, r.x});
      double rise = std::max({p.y, q.y, r.y}) - std::min({p.y, q.y, r.y});
      if (rise > run * friction)
        litres +=
            .5 * layer *
            std::abs((q.x - p.x) * (r.z - p.z) - (r.x - p.x) * (q.z - p.z));
    }
    return litres;
  };
  // y=x²/4. The steeper final metre has a half-square-metre footprint.
  const double first = loose(mu.at(0)), second = loose(mu.at(1));
  std::cout << "Unstable sand " << first << " L with first mix, " << second
            << " L with second\n";
  return !(std::abs(first - 10) < .001 && second == 0);
}
