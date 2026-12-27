#pragma once

#include "CoreTypes.hpp"
#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

namespace x3d::runtime::extract {

// Indexed by original triangle. An uncached stream pins its source mesh and
// evaluates one coefficient at a time, without evicting any borrowed arrays.
struct NormalFrameStream {
  using Frames = std::vector<SFVec4f>;
  std::shared_ptr<const Frames> cached;
  std::size_t count = 0;
  std::function<SFVec4f(std::size_t)> generate;

  SFVec4f operator[](std::size_t i) const {
    return cached ? cached->at(i) : generate(i);
  }
};

} // namespace x3d::runtime::extract
