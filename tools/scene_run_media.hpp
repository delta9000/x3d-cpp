#ifndef X3D_TOOLS_SCENE_RUN_MEDIA_HPP
#define X3D_TOOLS_SCENE_RUN_MEDIA_HPP

#include "AssetResolver.hpp"
#include "AudioStreams.hpp"
#include "InlineResolver.hpp"
#include "SoundSystem.hpp"
#include "TextureResolver.hpp"
#include "x3d/session.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace x3d::scene_run {

/// The host side of url media for the `media` directive: DDS images beside the
/// scene, movies described by a line of text, and a record of every fetch.
///
/// A movie file holds `movie SECONDS WIDTH HEIGHT CHANNELS SOUND`. It has no
/// pictures; the host reports what the line says, as it would for a real one.
/// SOUND is the constant level of its sound track, and 0 is a movie without one.
class ScenarioMedia : public std::enable_shared_from_this<ScenarioMedia> {
public:
  explicit ScenarioMedia(x3d::runtime::extract::AssetResolver files) : files_(std::move(files)) {}

  /// The files, with each url asked for recorded.
  x3d::runtime::extract::AssetResolver assets();
  x3d::runtime::extract::TextureResolver textures();
  /// `resolver`, with the urls of each Inline or InlineGeometry load recorded.
  x3d::runtime::InlineResolver inlines(x3d::runtime::InlineResolver resolver);
  /// Open the movies that are new or due again; their reports arrive in the next tick.
  /// `sound`, when not null, plays their sound tracks.
  void openMovies(x3d::sdk::RuntimeSession &session, x3d::runtime::SoundSystem *sound);
  /// The urls fetched since the last call, as a JSON list.
  std::string takeFetched();

private:
  struct Opened {
    std::vector<std::string> urls;
    std::uint64_t generation = 0;
    bool operator==(const Opened &) const = default;
  };
  x3d::runtime::extract::AssetResolver files_;
  std::vector<std::string> fetched_;
  std::map<const x3d::runtime::X3DNode *, Opened> movies_;
};

/// A live input for the `audio` directive: an id such as "0.5 -0.25" is a
/// device with those constant channels, and any other id names no device.
x3d::runtime::AudioInputCallback openConstantInput(const x3d::runtime::AudioStreamRequest &request);

} // namespace x3d::scene_run

#endif // X3D_TOOLS_SCENE_RUN_MEDIA_HPP
