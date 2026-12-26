// Audit a fictional ranked-choice graphic. One vertical unit per ballot
// in columns A, B, C and exhausted (no remaining preference).
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <exception>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string_view>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto graphic = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Switch DEF="Round" whichChoice="0">
      <Group>
        <Transform translation="0 21.5 0" scale="1 43 1">
          <Shape DEF="Bar"><Box size="8 1 1"/></Shape></Transform>
        <Transform translation="10 19.5 0" scale="1 39 1"><Shape USE="Bar"/></Transform>
        <Transform translation="20 9 0" scale="1 18 1"><Shape USE="Bar"/></Transform>
      </Group>
      <Group>
        <Transform translation="0 23 0" scale="1 46 1"><Shape USE="Bar"/></Transform>
        <Transform translation="10 25 0" scale="1 50 1"><Shape USE="Bar"/></Transform>
        <Transform translation="30 2 0" scale="1 4 1"><Shape USE="Bar"/></Transform>
      </Group>
    </Switch>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(graphic, sdk::Encoding::XML));
  const auto selector = session->scene().defs.at("Round");
  struct Batch {
    std::string_view ranking;
    int count;
  };
  constexpr Batch ballots[] = {
      {"AB", 43}, {"BA", 39}, {"CA", 3}, {"CBA", 11}, {"C", 4}};
  const auto tally = [&](char eliminated) {
    std::array<int, 4> votes{};
    for (auto [ranking, count] : ballots) {
      const auto i = ranking.find_first_not_of(eliminated);
      votes.at(i == ranking.npos ? 3 : ranking[i] - 'A') += count;
    }
    return votes;
  };
  const auto first = tally('-');
  const auto loser = std::min_element(first.begin(), first.begin() + 3);
  const auto final = tally(static_cast<char>('A' + (loser - first.begin())));
  auto &feed = session->extractor();
  int tick = 0;
  const auto show = [&](std::int32_t choice) {
    auto &ctx = session->context();
    if (ctx.postEvent(selector.get(), "set_whichChoice", choice) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("round selector rejected");
    session->tick(++tick);
    return session->fullSnapshot();
  };
  // A one-based round number sent directly to whichChoice can blank the board.
  const auto blank = show(2);
  if (blank.truncated || !blank.added.empty())
    throw std::runtime_error("unexpected bars beyond the final round");
  std::cout << "round,A,B,C,exhausted\n";
  for (int round : {1, 2, 1}) {
    const auto frame = show(round - 1);
    if (frame.truncated || frame.added.size() != 3)
      throw std::runtime_error("incomplete election graphic");
    std::array<float, 4> shown{};
    for (auto id : frame.added) {
      const auto bar =
          feed.localBounds(id).transformed(feed.item(id).worldTransform);
      const auto slot = static_cast<int>(bar.center().x / 10);
      if (bar.empty || bar.center().x != slot * 10 ||
          bar.center().y * 2 != bar.size().y)
        throw std::runtime_error("misplaced bar");
      shown.at(slot) = bar.size().y;
    }
    const auto &votes = round == 1 ? first : final;
    if (!std::equal(votes.begin(), votes.end(), shown.begin()) ||
        std::accumulate(shown.begin(), shown.end(), 0.f) != 100)
      throw std::runtime_error("bar heights disagree with ballot count");
    std::cout << round << ',' << shown[0] << ',' << shown[1] << ',' << shown[2]
              << ',' << shown[3] << '\n';
  }
  if (final[1] * 2 <= 100 - final[3])
    throw std::runtime_error("expected a majority of continuing ballots");
  std::cout << "B wins with " << final[1] << " of " << 100 - final[3]
            << " continuing ballots\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Election graphic failed: " << e.what() << '\n';
  return 1;
}
