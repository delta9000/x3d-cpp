// Preflight the glyph cache and measure a bilingual departures board
// before and after a gate reassignment.
#include "x3d/session.hpp"

#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
using x3d::core::MFString;
using x3d::core::MFVec2f;

int main() try {
  constexpr auto board = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape>
      <Text DEF="Gate" string='"東京" "B11"' maxExtent="2.5">
        <FontStyle family='"TerminalCJK" "SANS"' size="1" language="ja"/>
      </Text>
    </Shape>
  </Scene></X3D>)";
  // Simulate a sparse destination font and a general-purpose fallback.
  // Selection probes Latin A, even though neither line requests that glyph.
  bool probedLatin = false;
  sdk::FontMetrics metrics = [&](const sdk::FontKey &key) {
    const bool latin = key.codepoint < 128;
    if (key.family == "TerminalCJK" && latin) {
      probedLatin |= key.codepoint == U'A';
      return sdk::GlyphResult::makeFailed();
    }
    sdk::GlyphMetrics cell;
    cell.advanceEm = latin ? 0.5f : 1.f;
    return sdk::GlyphResult::makeReady(cell);
  };
  auto doc = sdk::parseDocument(board, sdk::Encoding::XML);
  const auto first = sdk::textGlyphRequests(doc.scene, metrics);
  const std::vector<std::uint32_t> needed{U'東', U'京', U'B', U'1'};
  if (first.size() != 1 || !probedLatin || first[0].language != "ja" ||
      first[0].resolvedFamily != "SANS" || first[0].codepoints != needed)
    throw std::runtime_error("wrong fallback font or duplicated gate digit");
  sdk::SessionOptions options;
  options.meshOptions.fontMetrics = metrics;
  auto session =
      sdk::RuntimeSession::create(std::move(doc), std::move(options));
  const auto gate = session->scene().defs.at("Gate");
  auto measure = [&](double time, float destination, float number) {
    session->tick(time);
    if (session->fullSnapshot().added.size() != 1)
      throw std::runtime_error("missing sign");
    auto lines = sdk::readField<MFVec2f>(*gate, "lineBounds");
    if (!lines || lines->size() != 2 ||
        !(std::abs(lines->at(0).x - destination) < 1e-5f &&
          std::abs(lines->at(1).x - number) < 1e-5f))
      throw std::runtime_error("incorrect line fitting");
    std::cout << first[0].resolvedFamily << " widths: " << lines->at(0).x
              << " m, " << lines->at(1).x << " m\n";
  };
  measure(0, 2, 1.5f);
  if (session->context().postEvent(gate.get(), "set_string",
                                   MFString{"東京", "B12345"}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("gate change rejected");
  // The new code is 3 m long. maxExtent compresses BOTH lines by 2.5/3.
  measure(1, 2 * 2.5f / 3, 2.5f);
  auto refresh = sdk::textGlyphRequest(*gate, metrics);
  if (!refresh || refresh->codepoints.size() != 8 ||
      refresh->codepoints.back() != U'5')
    throw std::runtime_error("glyph cache request still stale");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Airport signs: " << error.what() << '\n';
  return 1;
}
