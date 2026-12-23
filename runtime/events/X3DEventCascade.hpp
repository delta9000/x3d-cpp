// Retained input and continuous sampling share the cascade's pending queue.
#ifndef X3D_RUNTIME_EVENT_CASCADE_HPP
#define X3D_RUNTIME_EVENT_CASCADE_HPP

#include "X3DEventCascadeDecl.hpp"
#include "DynamicField.hpp"

#include <iterator>
#include <stdexcept>
#include <utility>

namespace x3d::runtime {

struct EventCascade::DepthGuard {
  std::size_t &depth;
  explicit DepthGuard(std::size_t &value);
  ~DepthGuard();
};

template <class Admit, class TrackPlacement>
std::vector<EventCascade::IngressOutcome> EventCascade::stageRetained(
    const std::vector<RetainedInput> &batch, Admit admit, TrackPlacement trackPlacement) {
  DepthGuard hold{heldQueues_};
  for (std::size_t i = 0; i < batch.size(); ++i)
    if (auto why = checkRetained(batch[i], authorFields_.get()); !why.empty())
      throw std::invalid_argument("retained ingress input " + std::to_string(i) + ": " + why);
  std::vector<IngressOutcome> outcomes;
  outcomes.reserve(batch.size());
  std::deque<Delivery> staged;
  for (const auto &input : batch) {
    const auto &a = input.target;
    if (!admit(a, input.value) || !acceptsInput(a, input.value)) {
      outcomes.push_back(IngressOutcome::Filtered);
      continue;
    }
    const auto f = findEffectiveField(*a.node, *authorFields_, a.field);
    auto value = input.value;
    if (normalizeInput_) normalizeInput_(a, value);
    std::any previousNodes = f->isNode() && f->get ? f->get(*a.node) : std::any{};
    if (f->isEnum() && carriesEnumTokens(value)) {
      auto normalized = value;
      if (!normalizeEnumList(*a.node, *f, normalized))
        throw std::logic_error("validated retained enum input could not be normalized");
      setEnumInput(*a.node, *f, std::any_cast<const std::string &>(normalized));
    } else
      f->set(*a.node, value);
    if (f->isNode()) trackPlacement(a, value);
    staged.push_back({endpoints_.intern(a.node, a.field), std::move(value), Origin::Staged, std::move(previousNodes)});
    outcomes.push_back(IngressOutcome::Applied);
  }
  pending_.insert(pending_.begin(), staged.begin(), staged.end());
  return outcomes;
}

template <class Sample> void EventCascade::sampleBeforePending(Sample sample) {
  if (pending_.empty()) {
    sample();
    return;
  }
  holdPending(sample);
  process(false);
}

template <class Run> void EventCascade::holdPending(Run &&run) {
  // The held deliveries keep their endpoint indexes while the hold lasts.
  DepthGuard hold{heldQueues_};
  auto inputs = std::exchange(pending_, {});
  const auto requeue = [&] {
    if (pending_.empty()) pending_.swap(inputs);
    else
      pending_.insert(pending_.end(), std::make_move_iterator(inputs.begin()),
                      std::make_move_iterator(inputs.end()));
  };
  try {
    run();
  } catch (...) {
    requeue();
    throw;
  }
  requeue();
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EVENT_CASCADE_HPP
