// Records AudioBackend operations in receive order for graph assertions.
// Rendering produces silence.
#ifndef X3D_RUNTIME_RECORDING_BACKEND_HPP
#define X3D_RUNTIME_RECORDING_BACKEND_HPP

#include "AudioBackend.hpp"

#include <vector>

namespace x3d::runtime {

/**
 * @brief An AudioBackend that records the ops it receives (no DSP).
 * @details createNode() mints sequential handles (1,2,3,...) and records the
 *          kind + params; connect()/setParam() record their arguments, and
 *          clearInputs() drops the destination's recorded connects. Tests
 *          inspect `ops` (and the typed convenience vectors) to assert the graph
 *          SoundSystem built. render() returns silence.
 */
class RecordingBackend : public AudioBackend {
public:
  struct CreateOp {
    NodeHandle handle;
    NodeKind kind;
    NodeParams params;
  };
  /** @brief One recorded connect call (src feeds into dst). */
  struct ConnectOp {
    NodeHandle dst;
    NodeHandle src;
  };
  struct SetParamOp {
    NodeHandle node;
    Param param;
    float value;
  };

  /** @brief A tagged record of any single op, in receive order (determinism). */
  struct Op {
    enum class Kind { Create, Connect, SetParam, ClearInputs } kind;
    NodeHandle a = kInvalidNodeHandle;  // create:handle  connect:dst  set:node  clear:dst
    NodeHandle b = kInvalidNodeHandle;  // connect:src
    NodeKind nodeKind = NodeKind::Oscillator;
    Param param = Param::Gain;
    float value = 0.0f;
  };

  NodeHandle createNode(NodeKind kind, const NodeParams &params) override {
    NodeHandle h = ++lastHandle_;
    creates.push_back(CreateOp{h, kind, params});
    ops.push_back(Op{Op::Kind::Create, h, kInvalidNodeHandle, kind,
                     Param::Gain, 0.0f});
    return h;
  }

  void connect(NodeHandle dst, NodeHandle src) override {
    connects.push_back(ConnectOp{dst, src});
    ops.push_back(
        Op{Op::Kind::Connect, dst, src, NodeKind::Oscillator, Param::Gain, 0.0f});
  }

  void clearInputs(NodeHandle dst) override {
    std::erase_if(connects, [dst](const ConnectOp &c) { return c.dst == dst; });
    ops.push_back(Op{Op::Kind::ClearInputs, dst, kInvalidNodeHandle, NodeKind::Oscillator,
                     Param::Gain, 0.0f});
  }

  void setParam(NodeHandle node, Param param, float value) override {
    setParams.push_back(SetParamOp{node, param, value});
    ops.push_back(Op{Op::Kind::SetParam, node, kInvalidNodeHandle,
                     NodeKind::Oscillator, param, value});
  }

  void setWaveform(NodeHandle node, const NodeParams &params) override {
    waveforms.push_back(CreateOp{node, NodeKind::Oscillator, params});
  }

  void render(NodeHandle destination, int frames, float sampleRate,
              std::vector<float> &out) override {
    (void)destination;
    (void)sampleRate;
    out.assign(frames < 0 ? 0 : static_cast<std::size_t>(frames), 0.0f);
  }

  void renderStereo(NodeHandle destination, int frames, float sampleRate,
                    std::vector<float> &outLR) override {
    (void)destination;
    (void)sampleRate;
    // Silence — no DSP in the recording tier.
    outLR.assign(frames < 0 ? 0 : static_cast<std::size_t>(frames) * 2, 0.0f);
  }

  std::vector<CreateOp> creates;
  std::vector<ConnectOp> connects;   ///< current edges, after clearInputs
  std::vector<SetParamOp> setParams;
  std::vector<CreateOp> waveforms;  ///< setWaveform calls (handle + new params)
  std::vector<Op> ops;  ///< all ops in receive order (op-sequence determinism)

private:
  NodeHandle lastHandle_ = kInvalidNodeHandle;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_RECORDING_BACKEND_HPP
