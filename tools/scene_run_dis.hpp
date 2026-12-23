// The DIS network of a scenario: injected PDUs in, a JSON record of sent ones out.
#ifndef X3D_SCENE_RUN_DIS_HPP
#define X3D_SCENE_RUN_DIS_HPP

#include "DisPdu.hpp"

#include <memory>
#include <string>
#include <vector>

namespace x3d::scene_run::detail {

/** An in-process DIS network that records what the scene sends. */
class ScenarioDis : public runtime::dis::Network {
public:
  std::shared_ptr<runtime::dis::Channel> open(const runtime::dis::Endpoint &endpoint) override;

  /**
   * Deliver one PDU as from a remote host. `words` are ADDRESS PORT TYPE and
   * then field=value; the numbers of one value are separated by commas.
   * Throws std::invalid_argument on a word it cannot use.
   */
  void inject(const std::vector<std::string> &words);

  /** The PDUs sent since the last call as a JSON array, in the order sent. */
  std::string takeSent();

private:
  runtime::dis::LoopbackNetwork network_;
  std::string sent_;
};

} // namespace x3d::scene_run::detail

#endif
