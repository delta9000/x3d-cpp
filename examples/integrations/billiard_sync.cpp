// A cue strike is both visible and audible at half a source second.
// Predict how far the click leads contact in a half-speed replay.
#include "MediaTimeSystem.hpp"
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>
namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<Sound><MovieTexture DEF="Break" containerField="source" description="Break shot"
 url='"memory:break"' speed=".5" pitch="2" gain=".25"/></Sound>
<Shape><Appearance><MovieTexture USE="Break"/></Appearance><Rectangle2D/></Shape>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &film =
      dynamic_cast<x3d::nodes::MovieTexture &>(*doc.scene.defs.at("Break"));
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto log = std::make_shared<audio::RecordingBackend>();
  audio::SoundSystem system(log);
  audio::PcmTrack track{1, 8000, 8000,
                        [](size_t first, size_t count, float *out) {
                          for (size_t i = 0; i < count; ++i)
                            out[i] = first + i == 4000 ? .75f : 0;
                        }};
  system.setMovieTrack(film, track);
  system.attach(doc.scene.rootNodes.at(0).get(), ctx);
  audio::reportMovieDuration(ctx, film, 1);
  ctx.tick(0);
  if (ctx.writeField(&film, "pitch", 1.f) != sdk::FieldWriteResult::Filtered)
    return 1;
  ctx.tick(.5);
  system.update(.5, ctx);
  auto media = ctx.findSystem<audio::MediaTimeSystem>();
  if (!media || !film.getIsActive())
    return 1;
  double picture = media->movieFrameTime(film);
  const auto &buffer = log->creates.back();
  double rate = 0;
  for (const auto &op : log->setParams)
    if (op.node == buffer.handle && op.param == audio::Param::PlaybackRate)
      rate = op.value;
  const auto &p = buffer.params;
  double sound = film.getElapsedTime() * rate;
  if (!p.track || sound != .5 || picture != .25)
    return 1;
  float hit = 0;
  p.track.read(size_t(sound * p.track.sampleRate), 1, &hit);
  const double lead = 1000 * (sound - picture) / film.getSpeed();
  std::cout << film.X3DUrlObject::getDescription() << ", click " << hit * p.gain
            << " FS, " << lead << " ms early\n";
  return hit * p.gain == .1875 && lead == 500 ? 0 : 1;
}
