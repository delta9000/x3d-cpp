// Reads the ISO/IEC 19775-1 §16 audio graph and drives AudioBackend.
// A node's `children` are its inputs. Each edge connects child to parent.
// update() reads animated fields into setParam.
// DSP implementation and engine types remain private to the backend.
//
// Classic Sound (§16.4.17) uses a Destination <- ellipsoid Panner <- source
// graph. Camera pose, source pose, and world-scaled ellipsoid sizes cross as
// positions. AudioClip bytes are resolved and decoded into PCM once at
// Buffer creation; Pending fetches retry each tick. See ADR-0050.
// Playback follows the AudioClip lifecycle and pitch through MediaTimeSystem.
// BufferAudioSource (§16.4.5) preserves planar PCM channels, honors looping,
// and captures playbackRate x detune at activation. MovieTexture uses an
// injected movie-audio decoder and the same Buffer lifecycle path.
// StreamAudioSource and MicrophoneSource pull live PCM from a host opener;
// StreamAudioDestination graphs render to a host sink (AudioStreams.hpp).
#ifndef X3D_RUNTIME_SOUND_SYSTEM_HPP
#define X3D_RUNTIME_SOUND_SYSTEM_HPP

#include "AssetResolver.hpp"
#include "AudioBackend.hpp"
#include "AudioDecoder.hpp"
#include "AudioStreams.hpp"
#include "CoreTypes.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::nodes {
class Analyser;
class AudioClip;
class BufferAudioSource;
class ChannelSplitter;
class ListenerPointSource;
class MovieTexture;
class OscillatorSource;
class PeriodicWave;
class Sound;
class SpatialSound;
class StreamAudioDestination;
class X3DSoundProcessingNode;
class X3DSoundSourceNode;
class X3DTimeDependentNode;
} // namespace x3d::nodes

namespace x3d::runtime {

/**
 * @brief One Sound or SpatialSound as a voice (§16.2.2), as SoundSystem
 *        ranked it on the last update.
 */
struct SoundVoice {
  /// The Sound or SpatialSound.
  const X3DNode *node = nullptr;
  /// Its destination index for render(), renderStereo() and renderChannels().
  std::size_t destination = 0;
  /// The authored priority, clamped to [0, 1].
  float priority = 0.0f;
  /// Its `enabled` field. A disabled voice is silent and never active.
  bool enabled = true;
  /// A classic Sound is audible only through a traversed scene placement.
  bool traversed = true;
  /// A source feeding it (through any processing nodes) is active and not paused.
  bool active = false;
  /// The latest startTime of its active sources.
  double startTime = 0.0;
  /// Its ranking level at the listener: intensity times ellipsoid attenuation
  /// for classic Sound. SpatialSound uses distance, cone, intensity and gain.
  double level = 0.0;
  /// Selected to play under maxVoices(); an unselected voice's destination
  /// is disabled and renders silence.
  bool playing = false;
};

/**
 * @brief Drives the §16 Sound audio graph through an abstract AudioBackend.
 * @details attach() walks an AudioDestination's `children` graph into backend
 *          nodes + connections; update() re-reads each node's animatable fields
 *          and pushes them as setParam. Inert (a clean no-op) when constructed
 *          without a backend, so the System can always be attached.
 */
class SoundSystem : public System {
public:
  /**
   * @brief Construct with the backend (null -> inert).
   * @param backend The audio DSP implementation. Shared so a test can hold it
   *        and so the System retains it for the graph's lifetime.
   */
  explicit SoundSystem(std::shared_ptr<AudioBackend> backend);

  // System interface.

  /**
   * @brief Enroll an AudioDestination, Sound, SpatialSound, or ChannelSplitter.
   * @details Builds the upstream graph and wires any splitter outputs.
   *          Sound and SpatialSound get a synthetic destination and panner.
   *          A standalone splitter gets no render destination of its own.
   */
  void attach(X3DNode *node, X3DExecutionContext &ctx) override;
  void detach(X3DNode *node, X3DExecutionContext &ctx) override;

  /**
   * @brief Override the listener for SpatialSound in every layer.
   * @details Without an override each layer uses its first enabled, active
   *          scene listener, or its viewer when it has none. Null drops the
   *          override. The node must outlive the override.
   */
  void setListener(x3d::nodes::ListenerPointSource *listener);

  /** @brief Listener for the default layer. Null means its current view. */
  [[nodiscard]] x3d::nodes::ListenerPointSource *listener() const noexcept;

  /** @brief Byte oracle for AudioClip urls (null -> no clip loads). */
  void setAssetResolver(extract::AssetResolver r);
  /** @brief AudioClip decoder (null / default -> clips stay silent). */
  void setAudioDecoder(AudioDecoder d);
  /** @brief MovieTexture audio decoder (null / default -> movies stay silent). */
  void setMovieAudioDecoder(AudioDecoder d);

  /**
   * @brief Live input opener for StreamAudioSource and MicrophoneSource
   *        (null -> those sources are silent). Reopens every attached source.
   */
  void setAudioInputOpener(AudioInputOpener opener);

  /** @brief Receiver for StreamAudioDestination blocks (null -> none render). */
  void setAudioOutputSink(AudioOutputSink sink);

  /**
   * @brief Render every StreamAudioDestination and pass each block to the sink.
   * @details `channels` is the interleaved width, 1 to kMaxAudioChannels
   *          (mono, stereo, quad and 5.1 mix by the speaker rules). A
   *          destination rendered here reports isActive TRUE on the next
   *          update while it is enabled. No-op without a backend or sink.
   */
  void renderStreams(int frames, float sampleRate, int channels = 2);

  /**
   * @brief Render all audible destinations and any stream sinks in one block.
   * @details Audible buffers follow the same destination index order as
   *          renderChannels. Stream destinations are delivered to the current
   *          sink. Use this entry point to play and record the same block.
   */
  void renderAllDestinations(int frames, float sampleRate, int channels,
                             std::vector<std::vector<float>> &audible);

  /**
   * @brief Render every audible destination and add them into one block: what
   *        a scene with several Sounds plays through one output.
   * @details `out` holds frames * channels interleaved samples, or is empty
   *          without a destination. The sum is not limited, so it can pass 1.
   */
  void renderMix(int frames, float sampleRate, int channels, std::vector<float> &out);

  /** @brief Number of attached StreamAudioDestination nodes. */
  std::size_t streamDestinationCount() const;

  /**
   * @brief The mediaDeviceID of the indexed audible destination: the
   *        AudioDestination's authored device, empty for Sound and
   *        SpatialSound or an out-of-range index.
   */
  std::string mediaDeviceID(std::size_t destIndex = 0) const;

  /**
   * @brief Render one AudioDestination's graph to a stereo interleaved buffer.
   * @details Renders the i-th enrolled destination (default the first).
   *          Inert (clears outLR) without a backend or destination.
   */
  void renderStereo(int frames, float sampleRate, std::vector<float> &outLR,
                    std::size_t destIndex = 0);

  /**
   * @brief Render one destination's graph to `channels` interleaved channels
   *        (1 to kMaxAudioChannels), mixed by the speaker rules for mono,
   *        stereo, quad and 5.1 and discretely otherwise.
   * @details Renders the i-th enrolled destination (default the first).
   *          Lanes beyond the destination capacity are silent.
   *          Inert (clears `out`) without a backend or destination.
   */
  void renderChannels(int frames, float sampleRate, int channels, std::vector<float> &out,
                      std::size_t destIndex = 0);

  /** @brief Copy the Analyser data from the most recent render of this node. */
  std::optional<AnalyserData> analyserData(x3d::nodes::Analyser &node) const;

  /**
   * @brief Re-read every mapped node's animatable fields -> setParam.
   * @details Param animation rides the inbound cascade: an author routes an
   *          interpolator into (e.g.) Gain.gain; the cascade writes the field;
   *          here we read the current field each tick and push it to the backend.
   *          Publishes changed analyser bin counts and channel output widths.
   */
  void update(double now, X3DExecutionContext &ctx) override;

  /**
   * @brief Render one AudioDestination's graph to a mono buffer (for tests/embed).
   * @details Renders the i-th enrolled AudioDestination (default the first).
   *          Inert (clears `out`) without a backend or destination.
   */
  void render(int frames, float sampleRate, std::vector<float> &out,
              std::size_t destIndex = 0);
  std::size_t nodeCount() const;

  /**
   * @brief Play at most `count` Sound and SpatialSound voices at once
   *        (0, the default: no limit).
   * @details §16.2.2: on each update the active voices are ranked by
   *          decreasing priority, then, for priority above 0.5, by increasing
   *          time since startTime, then by decreasing level at the listener.
   *          The first `count` play; the destinations of the rest are
   *          disabled until they rank in again.
   */
  void setMaxVoices(std::size_t count);
  std::size_t maxVoices() const;

  /** @brief Every enrolled Sound and SpatialSound, ranked as of the last
   *         update: active voices in §16.2.2 order, then inactive ones. */
  const std::vector<SoundVoice> &voices() const;
  std::size_t destinationCount() const;

private:
  void renderDestinationBatch(int frames, float sampleRate, int channels,
                              std::vector<std::vector<float>> *audible);
  NodeHandle buildChild(X3DNode *node, NodeHandle parent);
  void wireInputs(X3DNode *node, NodeHandle handle);
  void wireSplitterOutputs(x3d::nodes::ChannelSplitter &splitter, NodeHandle handle);

  /** @brief The authored routing lists of a node, as identities. */
  struct Routing {
    std::vector<X3DNode *> inputs;
    std::vector<X3DNode *> outputs;
    bool operator==(const Routing &) const = default;
  };

  static Routing routingOf(X3DNode *node);
  void releasePorts(X3DNode *node);
  void rewireChanged();
  void rewire(X3DNode *node);
  std::uint64_t refreshGeneration(const X3DNode *node) const;
  void rememberNode(X3DNode *node, NodeHandle handle);
  static bool loadsFromUrl(const x3d::nodes::BufferAudioSource &node);
  void noteLoaded(X3DNode *node);
  void refreshMedia();
  void replaceMediaBuffer(X3DNode *node, NodeHandle fresh);
  NodeHandle inputHandle(X3DNode *node) const;

  template <class ChannelNode>
  static NodeParams channelParams(const ChannelNode &node);
  static float tailSeconds(const x3d::nodes::X3DSoundProcessingNode &node);
  static int oversampleFactor(core::WaveShaperOversampleChoices value);
  static ChannelCountMode channelMode(ChannelCountModeChoices mode);
  static ChannelInterpretation channelInterpretation(ChannelInterpretationChoices value);

  template <class ChannelNode>
  static void publishChannelCount(ChannelNode &node, int count, X3DExecutionContext &ctx);

  template <class ChannelNode>
  AudioMeasurements pushChannelParams(ChannelNode &node, NodeHandle handle, X3DExecutionContext &ctx);
  static const x3d::nodes::PeriodicWave *periodicWaveFor(
      const x3d::nodes::OscillatorSource *osc);
  void pushWaveform(const x3d::nodes::OscillatorSource *osc, NodeHandle handle);
  static void applyPeriodicWave(NodeParams &p, const x3d::nodes::PeriodicWave &w);
  static MFNode childrenOf(X3DNode *node);
  void pushAudioClipParams(x3d::nodes::AudioClip *clip, NodeHandle handle,
                           const X3DExecutionContext &ctx);
  void pushParams(X3DNode *node, NodeHandle handle, double now, X3DExecutionContext &ctx);
  static AudioStreamRequest streamRequest(const X3DNode *node);
  AudioInputCallback openInput(const AudioStreamRequest &r) const;
  NodeHandle createStream(const X3DNode *node, float gain, bool enabled);
  void pushStream(x3d::nodes::X3DSoundSourceNode &src, NodeHandle handle);
  void pushTimeState(x3d::nodes::X3DTimeDependentNode *tdn, NodeHandle handle);
  static FilterType mapFilterType(BiquadTypeFilterChoices t);
  static DistanceModel mapDistanceModel(DistanceModelChoices dm);
  static NodeParams buildPannerParams(x3d::nodes::SpatialSound *ss,
                                      x3d::nodes::ListenerPointSource *listener,
                                      const X3DExecutionContext &ctx,
                                      const X3DExecutionContext::SoundPlacement *placement = nullptr);
  static Mat4 listenerPose(const x3d::nodes::ListenerPointSource &listener,
                           const X3DExecutionContext &ctx);
  static void applyListenerPose(NodeParams &p, const Mat4 &pose);

  /// Speed of sound in m/s; a per-tick step at or above it is a jump.
  static constexpr double kDopplerJumpSpeed = 343.0;

  struct PoseSample {
    double time;
    std::uint64_t tick;
    SFVec3f source;
    SFVec3f listener;
    const x3d::nodes::X3DNode *view = nullptr; // bound viewpoint a tracking listener follows
    const x3d::nodes::ListenerPointSource *listenerNode = nullptr;
  };
  struct Motion {
    std::optional<PoseSample> previous;
    std::optional<PoseSample> current;
  };

  void pushSpatialSound(x3d::nodes::SpatialSound &node, NodeHandle handle,
                        double now, X3DExecutionContext &ctx,
                        x3d::nodes::ListenerPointSource *listener);
  void pushListenerPanner(const X3DNode &emitter, NodeHandle handle,
                          double now, const X3DExecutionContext &ctx,
                          const x3d::nodes::ListenerPointSource *listener, const NodeParams &p,
                          const X3DExecutionContext::SoundPlacement *placement = nullptr);

  struct PlacementVoice {
    NodeHandle handle;
    std::vector<NodeHandle> inputs;
  };

  void releasePlacementPanner(NodeHandle handle);
  void updatePlacementInputs(X3DNode &emitter, PlacementVoice &placement);
  void mutePlacement(NodeHandle handle);
  void updateListenerMixes(double now, X3DExecutionContext &ctx,
                           const std::optional<std::vector<X3DExecutionContext::SoundInstance>> &instances);
  static void activeSources(X3DNode *node, std::size_t depth,
                            std::unordered_set<const X3DNode *> &seen, bool &active,
                            double &startTime);

  /// Deepest audio graph followed when looking for a voice's sources.
  static constexpr std::size_t kMaxVoiceDepth = 64;

  using PlacementPanners = std::unordered_map<extract::PathKey, PlacementVoice, extract::PathKeyHash>;

  struct AudibleEmitter {
    X3DNode *node;
    NodeHandle panner;
    extract::PathKey path;
    PlacementPanners additional;
  };

  double updateAudiblePanners(AudibleEmitter &emitter, NodeHandle destination, double now,
                              X3DExecutionContext &ctx,
                              const std::vector<const X3DExecutionContext::SoundInstance *> &instances,
                              bool topologyChanged);
  void rankVoices(double now, X3DExecutionContext &ctx,
                  const std::optional<std::vector<X3DExecutionContext::SoundInstance>> &instances);

  template<class Media>
  struct PendingSource {
    Media *source;
    std::vector<NodeHandle> parents;
  };
  enum class ClipLoad { Ready, Pending, Failed };

  static float bufferAudioRate(x3d::nodes::BufferAudioSource *bas);

  struct AuthoredBuffer {
    MFFloat samples;
    float rate;
    int channels;
  };

  NodeHandle createAuthoredBuffer(x3d::nodes::BufferAudioSource *bas);
  void refreshBufferSources();
  NodeHandle createBuffer(x3d::nodes::BufferAudioSource *bas, std::vector<float> samples,
                          float rate, int sourceChannels);
  ClipLoad decodeAudioUrls(const X3DNode *source, const MFString &urls, extract::AssetKind kind,
                           const AudioDecoder &decoder, DecodedAudio &audio,
                           std::string *selected = nullptr);

  struct UrlBuffer {
    MFString urls;
    std::uint64_t generation;
    bool load;
    bool pending;
    std::string selected;
  };

  template<class Source>
  NodeHandle updateUrlBuffer(Source *source);
  NodeHandle createUrlBuffer(x3d::nodes::BufferAudioSource *source, DecodedAudio audio);
  float audioClipRate(x3d::nodes::AudioClip *clip) const;
  NodeHandle createUrlBuffer(x3d::nodes::AudioClip *clip, DecodedAudio audio);
  ClipLoad loadMovieAudio(x3d::nodes::MovieTexture *movie, NodeHandle &out);

  template<class Media, class Load>
  ClipLoad attachMedia(Media *source, NodeHandle parent, NodeHandle &handle,
                       std::vector<PendingSource<Media>> &pending, Load load);
  void releaseHandle(NodeHandle handle);
  void forgetPendingParent(NodeHandle handle);

  template<class Media, class Load>
  void retryPending(std::vector<PendingSource<Media>> &pending, Load load);
  static NodeParams soundPannerParams(x3d::nodes::Sound *snd, X3DExecutionContext &ctx,
                                     const X3DExecutionContext::SoundPlacement *placement = nullptr,
                                     const x3d::nodes::ListenerPointSource *listener = nullptr);
  void pushPannerPose(NodeHandle h, const NodeParams &p);

  std::vector<AudibleEmitter> audibleEmitters_;
  std::uint64_t audibleMixTopology_ = 0;
  std::size_t maxVoices_ = 0;
  std::vector<SoundVoice> voices_;
  std::vector<PendingSource<x3d::nodes::MovieTexture>> pendingMovies_;
  std::unordered_map<x3d::nodes::AudioClip *, float> fallbackPitch_;
  std::unordered_map<x3d::nodes::MovieTexture *, float> fallbackSpeed_;
  std::unordered_map<x3d::nodes::BufferAudioSource *, float> fallbackRate_;
  std::unordered_map<x3d::nodes::BufferAudioSource *, AuthoredBuffer> authoredBuffers_;
  std::unordered_map<X3DNode *, UrlBuffer> urlBuffers_;
  // Oscillator handle -> the waveform last sent to the backend.
  struct WaveState {
    Waveform waveform = Waveform::Sine;
    std::vector<float> real, imag;
    bool operator==(const WaveState &) const = default;
  };
  std::unordered_map<NodeHandle, WaveState> waveforms_;
  std::unordered_map<NodeHandle, std::uint64_t> impulseRevisions_;
  std::unordered_map<NodeHandle, Motion> spatialMotion_;
  extract::AssetResolver resolver_;
  AudioDecoder decoder_;
  AudioDecoder movieAudioDecoder_;
  AudioInputOpener inputOpener_;
  std::shared_ptr<AudioOutputSink> outputSink_;
  // Stream source handle -> the request its current input was opened for.
  std::unordered_map<NodeHandle, AudioStreamRequest> streamInputs_;
  struct StreamDestination {
    x3d::nodes::StreamAudioDestination *node;
    NodeHandle handle;
  };
  std::vector<StreamDestination> streamDestinations_;
  // Destination handles rendered since the previous update (isActive).
  std::unordered_set<NodeHandle> rendered_;
  std::unordered_set<NodeHandle> zeroCapacity_;
  X3DExecutionContext *ctx_ = nullptr;

  std::shared_ptr<AudioBackend> backend_;
  // §16 node -> backend handle. unordered_map iteration order is unspecified, so
  // update() must stay order-independent (setParam is idempotent per node — it
  // is). Graph construction order (attach) is deterministic: it follows the
  // children recursion, not this map.
  std::unordered_map<X3DNode *, NodeHandle> map_;
  // Graph enrollment follows scene and input order. Keep event publication
  // independent of the iteration order of the pointer-keyed lookup table.
  std::vector<X3DNode *> nodeOrder_;
  std::unordered_map<X3DNode *, NodeHandle> rootDest_;
  std::unordered_map<X3DNode *, std::vector<NodeHandle>> auxiliary_;
  // Merger slots and splitter taps, rebuilt when the node is rewired.
  std::unordered_map<X3DNode *, std::vector<NodeHandle>> ports_;
  // Receiver handle -> the splitter taps that feed it.
  std::unordered_map<NodeHandle, std::vector<NodeHandle>> tapInputs_;
  // url-loaded media -> the UrlRefreshSystem generation of its Buffer's content.
  std::unordered_map<X3DNode *, std::uint64_t> mediaGeneration_;
  // The routing lists each node was last wired from.
  std::unordered_map<X3DNode *, Routing> routing_;
  std::vector<NodeHandle> destinations_;
  // Listener graph node -> its separately positioned scene emitters.
  std::unordered_map<X3DNode *, PlacementPanners> listenerMixes_;
  std::uint64_t listenerMixTopology_ = 0;
  // Listener nodes attach() saw, in scene order.
  std::vector<x3d::nodes::ListenerPointSource *> sceneListeners_;
  // setListener's override, ahead of the scene's listeners.
  x3d::nodes::ListenerPointSource *hostListener_ = nullptr;
  x3d::nodes::ListenerPointSource *defaultListener_ = nullptr;

  x3d::nodes::ListenerPointSource *sceneListenerForLayer(
      const X3DNode *layer, const X3DExecutionContext &ctx) const;
  x3d::nodes::ListenerPointSource *listenerFor(
      const X3DNode &source, const X3DExecutionContext &ctx) const;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SOUND_SYSTEM_HPP
