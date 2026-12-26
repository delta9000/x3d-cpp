// A walker stands 8 m along a 24 m span. Two quadratic arcs model the
// loaded wire. Their slopes change abruptly at the walker's foot.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
struct Profile {
  double sag = 0, station = 0, length = 0;
};

Profile measure(int tessellation) {
  // Repeating the interior knot allows a corner at one third of the span.
  const auto wire = std::string(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><NurbsCurve order="3" knot="0 0 0 1 1 3 3 3" tessellation=")") +
                    std::to_string(tessellation) + R"(">
      <Coordinate containerField="controlPoint"
                  point="0 0 0  4 -1 0  8 -1.8 0  16 -1.3 0  24 0 0"/>
    </NurbsCurve></Shape>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(wire, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing wire");
  const auto &mesh = *session->extractor().item(frame.added.front()).mesh;
  if (mesh.topology != sdk::Topology::Lines || mesh.indices.empty())
    throw std::runtime_error("expected a polyline");

  Profile result;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 2) {
    const auto a = mesh.positions.at(mesh.indices.at(i));
    const auto b = mesh.positions.at(mesh.indices.at(i + 1));
    result.length += std::hypot(double(b.x) - a.x, double(b.y) - a.y);
    if (-b.y > result.sag) {
      result.sag = -b.y;
      result.station = b.x;
    }
  }
  std::cout << mesh.indices.size() / 2 << " chords, sag " << result.sag
            << " m at " << result.station << " m, length " << result.length
            << " m\n";
  return result;
}
} // namespace

int main() try {
  std::cout << std::fixed << std::setprecision(6);
  const auto coarse = measure(0);
  // Choose a multiple of three to include the foot and refine each arc.
  const auto fine = measure(384);
  // Integrate sqrt(1 + slope^2) dx. The slope increases by 1/160 per
  // metre on both sides, from -0.25 to -0.20 and from 0.0625 to 0.1625.
  const auto primitive = [](double slope) {
    return 80 * (std::asinh(slope) + slope * std::hypot(1., slope));
  };
  const double exact =
      primitive(-.2) - primitive(-.25) + primitive(.1625) - primitive(.0625);
  std::cout << "Default sampling misses " << (fine.sag - coarse.sag) * 1000
            << " mm of sag and " << (exact - coarse.length) * 1000
            << " mm of wire\n";
  if (!(coarse.sag < 1.7 && coarse.length < exact - .01 &&
        std::abs(fine.station - 8) < 1e-5 && std::abs(fine.sag - 1.8) < 1e-5 &&
        std::abs(fine.length - exact) < 1e-5))
    throw std::runtime_error("wire profile disagrees with the loaded span");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "High wire failed: " << error.what() << '\n';
  return 1;
}
