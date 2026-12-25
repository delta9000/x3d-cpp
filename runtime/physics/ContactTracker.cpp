#include "ContactTracker.hpp"

#include "X3DExecutionContext.hpp"

#include <algorithm>
#include <tuple>

namespace x3d::runtime {

void ContactTracker::update(const std::vector<ResolvedContact> &contacts,
                            X3DExecutionContext &ctx) {
  contacts_.clear();
  if (contacts.empty() && touching_.empty()) return;

  struct Pair {
    const ResolvedContact *strongest = nullptr;
    float impulse = 0.0f;
    float approachSpeed = 0.0f;
    bool met = false;
  };
  std::map<Key, Pair> pairs;
  for (const ResolvedContact &c : contacts) {
    Pair &pair = pairs[Key{c.pairKey, c.partKey}];
    if (!pair.strongest || std::tie(c.impulse, c.depth) >
                               std::tie(pair.strongest->impulse, pair.strongest->depth))
      pair.strongest = &c;
    pair.impulse += c.impulse;
    pair.approachSpeed = std::max(pair.approachSpeed, c.approachSpeed);
    pair.met = pair.met || c.impulse > 0.0f || c.depth > 0.0f;
  }

  std::map<Key, BodyContact> touching;
  for (const auto &[key, pair] : pairs) {
    const auto before = touching_.find(key);
    const ResolvedContact &c = *pair.strongest;
    BodyContact contact{BodyContact::Phase::Began, c.body1, c.body2, c.geometry1, c.geometry2, {},
                        c.position, c.normal, c.depth, pair.impulse, pair.approachSpeed};
    if (before != touching_.end()) {
      contact.phase = BodyContact::Phase::Touching;
      contact.ids = before->second.ids;
      touching_.erase(before);
    } else if (pair.met) {
      contact.ids = {ctx.idOf(c.body1), ctx.idOf(c.body2), ctx.idOf(c.geometry1),
                     ctx.idOf(c.geometry2)};
    } else {
      continue; // close, but not in touch yet
    }
    contacts_.push_back(std::move(contact));
    touching.emplace_hint(touching.end(), key, contacts_.back());
  }
  for (auto &[key, contact] : touching_) { // what is left was not reported again
    contact.phase = BodyContact::Phase::Ended;
    contact.impulse = 0.0f;
    contact.approachSpeed = 0.0f;
    contacts_.push_back(std::move(contact));
  }
  touching_ = std::move(touching);
}

void ContactTracker::idle() {
  contacts_.clear();
  for (auto &[key, contact] : touching_) {
    contact.phase = BodyContact::Phase::Touching;
    contact.impulse = 0.0f;
    contact.approachSpeed = 0.0f;
    contacts_.push_back(contact);
  }
}

} // namespace x3d::runtime
