// Quote groups of four using the venue's free-seat chart. Each dot is a
// ticket, each X a booking and each space an aisle.
#include "x3d/sdk.hpp"

#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace imp = sdk::importer;

class BoxOffice final : public imp::ImportSource {
public:
  imp::ImportScene load(const std::string &key) override {
    if (key != "matinee.SEATS")
      throw std::runtime_error("unknown performance");
    imp::ImportScene scene;
    auto &seats = scene.meshes.emplace_back();
    seats.topology = imp::ImportMesh::Topology::Points;
    float row = 0;
    for (std::string line : {".... ..X..", "...X ....", ".. .."}) {
      float x = 0;
      for (char seat : line) {
        if (seat == '.')
          seats.positions.push_back({x, 0, row});
        x += 0.5f;
      }
      ++row;
    }
    scene.nodes.emplace_back().meshIndices = {0};
    scene.roots = {0};
    return scene;
  }
};

int main() {
  auto registry = imp::builtinBackends();
  registry.add({"venue",
                {".seats"},
                [](const std::string &key) {
                  return imp::hasExtension(key, {".seats"}) ? 50 : 0;
                },
                [] { return std::make_unique<BoxOffice>(); }});
  if (registry.select("matinee.SEATS?day=1") ||
      registry.select("archive.seats/list"))
    return 1;
  sdk::ImportOptions opts;
  opts.textures = false;
  auto sold = sdk::importFile("matinee.SEATS", opts, registry);
  if (sold.report.backend != "venue")
    return 1;
  auto session = sdk::RuntimeSession::create(std::move(sold.document));
  auto frame = session->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Points)
    return 1;
  std::map<float, std::vector<float>> rows;
  for (auto p : mesh->positions)
    rows[p.z].push_back(p.x);
  int groups = 0;
  for (auto &[row, xs] : rows) {
    std::sort(xs.begin(), xs.end());
    int run = 0;
    float last = -1;
    for (float x : xs) {
      run = x - last == 0.5f ? run + 1 : 1;
      groups += run % 4 == 0;
      last = x;
    }
  }
  std::cout << mesh->positions.size() << " open seats, " << groups
            << " family passes at $80, $" << groups * 80 << " gross\n";
  return mesh->positions.size() == 19 && groups == 2 ? 0 : 1;
}
