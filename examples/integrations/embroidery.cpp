// Preview the thread visible on the front of a running-stitch border.
// The shop maps one line-width unit to 0.25 mm and keeps phase across bends.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto border = R"X3D(<X3D profile="Full" version="4.0"><Scene>
  <Shape>
    <Appearance><LineProperties DEF="Thread" linetype="2"
                  linewidthScaleFactor="2"/></Appearance>
    <LineSet vertexCount="4">
      <Coordinate point="0 0 0, .0035 0 0, .0035 .005 0, .0135 .005 0"/>
    </LineSet>
  </Shape>
</Scene></X3D>)X3D";

void preview(const sdk::RenderItem &item, int expectedRuns,
             double expectedFront) {
  if (!item.mesh || item.mesh->topology != sdk::Topology::Lines ||
      item.mesh->indices.size() != 6)
    throw std::runtime_error("expected three border segments");
  const auto corner = [&](std::size_t i) {
    return item.worldTransform.transformPoint(
        item.mesh->positions.at(item.mesh->indices.at(i)));
  };
  double length = 0;
  for (std::size_t i = 0; i < item.mesh->indices.size(); i += 2) {
    const auto a = corner(i), b = corner(i + 1);
    length += 1000 * std::hypot(b.x - a.x, b.y - a.y);
  }

  // Use the shop's standard thread for nonpositive width factors.
  const auto &line = item.material.line;
  const double unit =
      .25 * (line.linewidthScaleFactor > 0 ? line.linewidthScaleFactor : 1);
  const int type = line.applied ? line.linetype : 1;
  double front = length;
  int runs = 1;
  if (type == 2 || type == 3) {
    const double stitch = (type == 2 ? 8 : 2) * unit;
    const double gap = (type == 2 ? 4 : 3) * unit;
    front = 0;
    runs = 0;
    for (double start = 0; start < length; start += stitch + gap) {
      front += std::min(stitch, length - start);
      ++runs;
    }
  }
  std::cout << "Pattern " << type << ", " << runs << " runs, " << front
            << " mm visible over " << length << " mm\n";
  if (runs != expectedRuns || !(std::abs(length - 18.5) < 1e-5 &&
                                std::abs(front - expectedFront) < 1e-5))
    throw std::runtime_error("stitch plan disagrees with sample border");
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(border, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected one border");
  const auto id = frame.added.front();
  auto &feed = session->extractor();
  // Three 4 mm dashes plus a final half millimetre.
  preview(feed.item(id), 4, 12.5);

  auto &ctx = session->context();
  auto *thread = session->scene().defs.at("Thread").get();
  using Result = sdk::FieldWriteResult;
  if (ctx.writeField(thread, "linetype", 0) != Result::Filtered ||
      ctx.writeField(thread, "linetype", 3) != Result::Ok ||
      ctx.writeField(thread, "linewidthScaleFactor", -2.f) != Result::Ok)
    throw std::runtime_error("unexpected thread edit result");
  session->tick(1);
  const auto delta = session->delta();
  if (delta.updatedMaterial.size() != 1 ||
      delta.updatedMaterial.front() != id || !delta.updatedGeometry.empty() ||
      feed.item(id).material.line != sdk::LinePropertiesDesc{true, 3, -2.f})
    throw std::runtime_error("expected a raw style change on the same border");
  preview(feed.item(id), 15, 7.5); // Fifteen half-millimetre dots.

  if (ctx.writeField(thread, "applied", false) != Result::Ok)
    throw std::runtime_error("could not switch off pattern");
  session->tick(2);
  session->delta();
  preview(feed.item(id), 1, 18.5);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Embroidery failed: " << e.what() << '\n';
  return 1;
}
