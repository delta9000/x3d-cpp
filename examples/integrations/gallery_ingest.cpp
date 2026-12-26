// A gallery queues neon designs for a preview and a tube-length quote.
// Keep discarded jobs separate from submissions that exceed the preview tier.
#include "x3d/extract.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
const std::string diamond = R"(<X3D profile="Interchange" version="4.0">
  <Scene>
    <Shape>
      <IndexedLineSet DEF="Tube" coordIndex="0 1 2 3 0 -1">
        <Coordinate DEF="Bends" point="0 0.4 0  0.3 0 0  0 -0.4 0  -0.3 0 0"/>
      </IndexedLineSet>
    </Shape>
  </Scene>
</X3D>)";
} // namespace

int main() try {
  using Status = sdk::LoadResult::Status;
  std::atomic<bool> withdrawn{false};
  sdk::ParseLimits limits;
  limits.budget.cancel = &withdrawn;
  limits.maxInputBytes = diamond.size();
  limits.maxNodes = 3;
  limits.maxFieldElements = 12; // Four bends, three numbers per bend.

  const auto submit = [&](const std::string &job, Status expected) {
    // This queue accepts self-contained designs. Disable both file resolvers.
    auto result =
        sdk::loadDocument(diamond, sdk::Encoding::XML, "", {}, {}, limits);
    std::cout << job << "  " << sdk::loadStatusName(result.status) << "  "
              << result.message << '\n';
    if (result.status != expected)
      throw std::runtime_error(job + " expected " +
                               sdk::loadStatusName(expected));
    return result;
  };

  // Exercise each boundary separately before retrying on the full tier.
  --limits.maxInputBytes;
  submit("byte quota", Status::LimitExceeded);
  ++limits.maxInputBytes;
  --limits.maxNodes;
  submit("node quota", Status::LimitExceeded);
  ++limits.maxNodes;
  --limits.maxFieldElements;
  submit("field quota", Status::LimitExceeded);
  ++limits.maxFieldElements;
  withdrawn = true;
  submit("withdrawn", Status::Cancelled);
  withdrawn = false;
  limits.budget.deadline = std::chrono::steady_clock::now();
  submit("expired", Status::Cancelled);
  limits.budget.deadline.reset();

  auto accepted = submit("retry", Status::Ok);
  const auto &doc = accepted.document;
  if (doc.parseStats.nodes != 3 || doc.parseStats.fileReads != 0 ||
      !sdk::validate(doc).valid())
    throw std::runtime_error(
        "expected a valid, self-contained three-node design");
  const auto bends =
      sdk::readField<x3d::core::MFVec3f>(*doc.scene.defs.at("Bends"), "point");
  const auto path = sdk::readField<x3d::core::MFInt32>(
      *doc.scene.defs.at("Tube"), "coordIndex");
  if (!bends || bends->size() != 4 || !path || path->size() != 6 ||
      path->at(4) != path->front() || path->back() != -1)
    throw std::runtime_error("expected one closed four-bend tube");

  double metres = 0;
  for (std::size_t i = 1; i + 1 < path->size(); ++i) {
    const auto &a = bends->at(path->at(i - 1));
    const auto &b = bends->at(path->at(i));
    metres += std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
  }
  // Each side spans 30 cm horizontally and 40 cm vertically.
  if (!(std::abs(metres - 2.0) < 1e-6))
    throw std::runtime_error("expected four 50 cm sides");
  std::cout << diamond.size() << " bytes, " << doc.parseStats.nodes
            << " nodes, " << metres << " m of neon\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Gallery intake failed: " << error.what() << '\n';
  return 1;
}
