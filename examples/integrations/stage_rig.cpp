// Preview stage cues. Lower one batten over a 2.5 m scenery wagon and
// check the clearance at its underside while the other batten stays parked.
#include "x3d/session.hpp"

#include <any>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

namespace {
constexpr auto plot = R"(#X3D V4.0 utf8
PROFILE Immersive
PROTO Batten [
  inputOutput SFVec3f hang 0 6 -2
  initializeOnly SFVec3f beam 8 0.5 0.25
] {
  Group { children [
    Transform { translation IS hang children [
      Shape { geometry Box { size IS beam } }
    ] }
  ] }
}
DEF Rear Batten {}
DEF Front Batten { hang 0 6 2 beam 6 1 0.25 }
)";
} // namespace

int main() try {
  auto doc = sdk::parseDocument(plot, sdk::Encoding::ClassicVRML);
  if (!doc.protoWarnings.empty())
    throw std::runtime_error(doc.protoWarnings.front().detail);
  auto session = sdk::RuntimeSession::create(std::move(doc));
  auto &ctx = session->context();
  auto &feed = session->extractor();
  const auto front = session->scene().defs.at("Front");
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 2)
    throw std::runtime_error("expected two instances");
  // The console's scalar height must be converted to the interface's vector.
  if (ctx.postEvent(front, "set_hang", std::any(3.f)) !=
      sdk::FieldWriteResult::TypeMismatch)
    throw std::runtime_error("expected rejection of a scalar cue");

  double now = 0;
  for (float height : {4.f, 3.f, 2.75f, 6.f}) {
    if (ctx.postEvent(front, "set_hang", std::any(SFVec3f{0, height, 2})) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("cue rejected by the Batten interface");
    session->tick(++now);
    const auto changes = session->delta();
    // A saved show file can retain the authored PROTO override rather than
    // the running cue. Reload once to see which position the operator gets.
    if (now == 1) {
      const auto xml = sdk::XmlWriter{}.writeDocument(session->document());
      auto replay = sdk::RuntimeSession::create(
          sdk::parseDocument(xml, sdk::Encoding::XML));
      bool found = false;
      for (auto id : replay->fullSnapshot().added) {
        const auto centre =
            replay->extractor().item(id).worldTransform.transformPoint({});
        if (centre.z != 2)
          continue;
        found = true;
        std::cout << "Live height " << height << " m, reloaded height "
                  << centre.y << " m\n";
        if (centre.y != 6 && centre.y != height)
          throw std::runtime_error("unrecognised saved cue");
      }
      if (!found)
        throw std::runtime_error("saved plot lost front batten");
    }
    if (changes.updatedTransform.size() != 1 || !changes.added.empty() ||
        !changes.removed.empty())
      throw std::runtime_error("expected one moving batten");
    for (auto id : frame.added) {
      const auto box =
          feed.localBounds(id).transformed(feed.item(id).worldTransform);
      if (id != changes.updatedTransform.front()) {
        if (!(box.min.y == 5.75f && box.center().z == -2 && box.size().x == 8))
          throw std::runtime_error("independent rear instance moved");
        continue;
      }
      const float clearance = box.min.y - 2.5f;
      if (!(box.center().z == 2 && box.size().x == 6 &&
            std::abs(clearance - (height - 3)) < 1e-5f))
        throw std::runtime_error("wrong underside for overridden beam");
      std::cout << "Trim " << height << " m, gap " << clearance << " m, "
                << (clearance > 0    ? "clear"
                    : clearance == 0 ? "contact"
                                     : "overlap")
                << '\n';
    }
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Cue preview failed: " << e.what() << '\n';
  return 1;
}
