// Dependency-free AudioBackend implementation. DSP state is private to Impl.
// See ADR-0026.
#ifndef X3D_RUNTIME_BUILTIN_DSP_BACKEND_HPP
#define X3D_RUNTIME_BUILTIN_DSP_BACKEND_HPP

#include "AudioBackend.hpp"

#include <memory>
#include <vector>

namespace x3d::runtime {

/**
 * @brief Dependency-free DSP backend implementing AudioBackend.
 * @details Owns an audio-processing graph of oscillators / biquads / gains /
 *          a summing destination; render() does a topological pull from the
 *          destination through the graph for `frames` samples at sampleRate.
 *          Deterministic: a fixed graph + params + sampleRate yields a
 *          byte-reproducible buffer.
 *
 *          BuiltinDspBackend.cpp traverses the graph and mixes channels.
 *          BuiltinDspBackendSources.cpp renders oscillators, buffers and streams.
 *          BuiltinDspBackendSpatial.cpp handles panning and attenuation.
 *          BuiltinDspBackendProcessing.cpp applies filters and effects.
 *          BuiltinDspBackendAnalysis.cpp provides spectra and meter readings.
 *          BuiltinDspBackendDetail.hpp defines the shared DSP state.
 */
class BuiltinDspBackend : public AudioBackend {
public:
  BuiltinDspBackend();
  ~BuiltinDspBackend() override;

  NodeHandle createNode(NodeKind kind, const NodeParams &params) override;
  void removeNode(NodeHandle node) override;
  void connect(NodeHandle dst, NodeHandle src) override;
  void clearInputs(NodeHandle dst) override;
  void setParam(NodeHandle node, Param param, float value) override;
  void setWaveform(NodeHandle node, const NodeParams &params) override;
  void setImpulseResponse(NodeHandle node, const std::vector<float> &samples) override;
  void setWaveShaperCurve(NodeHandle node, const std::vector<float> &curve) override;
  void setBufferClock(NodeHandle node, double elapsed) override;
  void setAudioInput(NodeHandle node, AudioInputCallback input) override;
  std::optional<AnalyserData> analyserData(NodeHandle node) const override;
  AudioMeasurements measurements(NodeHandle node) const override;
  void render(NodeHandle destination, int frames, float sampleRate,
              std::vector<float> &out) override;
  void renderStereo(NodeHandle destination, int frames, float sampleRate,
                    std::vector<float> &outLR) override;
  void renderChannels(NodeHandle destination, int frames, float sampleRate, int channels,
                      std::vector<float> &out) override;

  void renderChannelsBatch(std::span<const NodeHandle> destinations,
                           int frames, float sampleRate, int channels,
                           std::vector<std::vector<float>> &out) override;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_BUILTIN_DSP_BACKEND_HPP
