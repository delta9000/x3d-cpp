// Estimate aggregate on a level quarry pad. The scanner exports northings
// in metres and tags vegetation green. The three survey lines are exact.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
constexpr auto scan = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape><PointSet>
    <CoordinateDouble DEF="Returns" point="
        0 0 6000000.10   4 2 6000000.10   8 0 6000000.10
        8 0 6000004.20   2 6 6000004.20   4 4 6000004.20   0 0 6000004.20
        0 0 6000008.30   4 2 6000008.30   8 0 6000008.30"/>
    <Color color="1 1 1   1 1 1   1 1 1
                  1 1 1   0 1 0   1 1 1   1 1 1
                  1 1 1   1 1 1   1 1 1"/>
  </PointSet></Shape>
</Scene></X3D>)";

using Profile = std::map<double, double>;
using Survey = std::map<double, Profile>;

// Trapezoids across a section, then between section areas along the pile.
double integral(const Profile &samples) {
  if (samples.size() != 3)
    throw std::runtime_error("incomplete or contaminated profile");
  double total = 0;
  for (auto a = samples.begin(), b = std::next(a); b != samples.end(); ++a, ++b)
    total += (b->first - a->first) * (b->second + a->second) / 2;
  return total;
}

double volume(const Survey &lines) {
  Profile areas;
  for (const auto &[station, profile] : lines)
    areas[station] = integral(profile);
  return integral(areas);
}
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(scan, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  if (snapshot.truncated || snapshot.added.size() != 1)
    throw std::runtime_error("missing stockpile");
  const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
  const auto returns = sdk::readField<std::vector<x3d::core::SFVec3d>>(
      *session->scene().defs.at("Returns"), "point");
  if (!returns || !mesh || mesh->topology != sdk::Topology::Points ||
      !mesh->hasColors || mesh->indices.size() != 10)
    throw std::runtime_error("expected ten classified returns");

  Survey source, display;
  for (auto i : mesh->indices) {
    const auto color = mesh->colors.at(i);
    if (color.g > color.r)
      continue;
    // At this northing adjacent floats are half a metre apart. Match
    // each mesh colour to its original double-precision coordinate.
    const auto p = returns->at(mesh->sourceCoordIndex.at(i));
    source[p.z][p.x] = p.y;
    const auto q = mesh->positions.at(i);
    display[q.z][q.x] = q.y;
  }
  const double stock = volume(source);
  std::cout << "Source " << stock << " m^3, display mesh " << volume(display)
            << " m^3, estimated " << stock * 1.7 << " t at 1.7 t/m^3\n";
  // Triangular sections 8 m wide with a mean ridge height of 3 m.
  if (!(std::abs(stock - 8 * 3 * 0.5 * 8.2) < 1e-6))
    throw std::runtime_error("stockpile volume disagrees with control survey");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Quarry survey failed: " << error.what() << '\n';
  return 1;
}
