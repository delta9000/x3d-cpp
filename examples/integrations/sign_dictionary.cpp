// A tutor freezes a hand shape while a corrected demonstration arrives.
// Compare cache keys by frame alone and by revision plus frame.
#include "MediaTimeSystem.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <cstdint>
#include <iostream>
#include <set>
#include <utility>
namespace sdk = x3d::sdk;
int main() {
  auto lesson = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<Shape><Appearance><MovieTexture DEF="Sign" url='"memory:sign"' load="false" enabled="false"
  autoRefresh="1" autoRefreshTimeLimit="1" loop="true" startTime="1" pauseTime="1.5" resumeTime=".5">
 <MetadataInteger containerField="metadata" name="rate" reference="urn:sign:frames-per-second" value="8"/>
</MovieTexture></Appearance><Rectangle2D/></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  lesson->tick(0);
  lesson->fullSnapshot();
  auto &view = lesson->extractor();
  auto &sign = *view.movies().at(0).node;
  if (!view.movies().at(0).urls.empty() || sign.getEnabled())
    return 1;
  const int fps =
      dynamic_cast<const x3d::nodes::MetadataInteger &>(*sign.getMetadata())
          .getValue()
          .at(0);
  sign.setLoad(true);
  sign.setEnabled(true);
  x3d::runtime::reportMovieDuration(lesson->context(), sign, 1);
  std::set<int> naive;
  std::set<std::pair<std::uint64_t, int>> cache;
  auto sample = [&](double t) {
    lesson->tick(t);
    lesson->delta();
    auto movie = view.movies().at(0);
    if (movie.urls.empty())
      return -1;
    const int frame = int(movie.time * fps);
    naive.insert(frame);
    cache.emplace(movie.refreshGeneration, frame);
    return frame;
  };
  if (sample(1) != 0 || sample(1.5) != 4 || sample(2) != 4 ||
      !sign.getIsPaused() || cache.size() != 3)
    return 1;
  sign.setResumeTime(2.25);
  if (sample(2.25) != 4 || sample(2.75) != 0 || sample(3) != 2)
    return 1;
  std::cout << cache.size() << " distinct frames, "
            << cache.size() - naive.size() << " stale cache hits avoided\n";
  return !sign.getIsPaused() && cache.size() == 5 && naive.size() == 3 ? 0 : 1;
}
