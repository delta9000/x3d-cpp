#ifndef X3D_RUNTIME_SOUND_SYSTEM_DETAIL_HPP
#define X3D_RUNTIME_SOUND_SYSTEM_DETAIL_HPP

#include "SoundSystem.hpp"

#include <algorithm>
#include <type_traits>
#include <utility>

namespace x3d::runtime {

template <class ChannelNode>
NodeParams SoundSystem::channelParams(const ChannelNode &node) {
  NodeParams p;
  p.gain = node.getGain();
  p.enabled = node.getEnabled();
  p.channelCountMode = channelMode(node.getChannelCountMode());
  p.channelInterpretation = channelInterpretation(node.getChannelInterpretation());
  if constexpr (std::is_base_of_v<x3d::nodes::X3DSoundProcessingNode, ChannelNode>)
    p.tailTime = tailSeconds(node);
  return p;
}

// An explicit URL or load change releases the old audio. Auto-refresh
// keeps the last PCM while retrying and starts with the selected URL.
template<class Source>
NodeHandle SoundSystem::updateUrlBuffer(Source *source) {
  const auto it = urlBuffers_.find(source);
  const bool load = source->getLoad();
  const auto &urls = source->getUrl();
  const auto generation = refreshGeneration(source);
  const bool changed = it == urlBuffers_.end() || it->second.urls != urls || it->second.load != load;
  if (!changed) {
    const bool refresh = !it->second.selected.empty() && it->second.generation != generation;
    if (!load || (!it->second.pending && !refresh)) return kInvalidNodeHandle;
  }

  auto requested = urls;
  auto candidates = requested;
  if (!changed && !it->second.selected.empty()) {
    const auto selected = std::find(candidates.begin(), candidates.end(), it->second.selected);
    if (selected != candidates.end()) std::rotate(candidates.begin(), selected, selected + 1);
  }

  DecodedAudio audio;
  std::string selected;
  const auto status = load ? decodeAudioUrls(source, candidates, audio, selected)
                           : ClipLoad::Failed;
  const bool pending = status == ClipLoad::Pending;
  NodeHandle fresh = kInvalidNodeHandle;
  if (status == ClipLoad::Ready || changed) {
    fresh = createUrlBuffer(source, status == ClipLoad::Ready ? std::move(audio) : DecodedAudio{});
    if (fresh == kInvalidNodeHandle) return fresh;
  }
  if (pending && !changed) selected = it->second.selected;
  urlBuffers_.insert_or_assign(source, UrlBuffer{std::move(requested), generation, load, pending, std::move(selected)});
  return fresh;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SOUND_SYSTEM_DETAIL_HPP
