#ifndef X3D_RUNTIME_HANIM_MOTION_LAYOUT_HPP
#define X3D_RUNTIME_HANIM_MOTION_LAYOUT_HPP

#include "x3d/nodes/HAnimMotion.hpp"

#include <algorithm>
#include <charconv>
#include <limits>
#include <optional>
#include <string_view>

namespace x3d::runtime::hanim {

inline std::string_view takeMotionToken(std::string_view &list) {
  constexpr std::string_view separators = ", \t\n\r\f\v";
  const auto begin = list.find_first_not_of(separators);
  if (begin == std::string_view::npos) {
    list = {};
    return {};
  }
  list.remove_prefix(begin);
  const auto end = list.find_first_of(separators);
  const auto size = std::min(end, list.size());
  const auto token = list.substr(0, size);
  list.remove_prefix(size);
  return token;
}

// ISO/IEC 19774-2 §6.3. Each joint entry consumes a counted group of channels.
template <typename Joint, typename Channel>
std::optional<std::size_t> visitMotionLayout(const nodes::HAnimMotion &motion,
                                             Joint &&joint, Channel &&channel) {
  std::string_view names = motion.getJoints();
  std::string_view words = motion.getChannels();
  std::size_t width = 0;
  for (auto name = takeMotionToken(names); !name.empty(); name = takeMotionToken(names)) {
    auto count = takeMotionToken(words);
    if (count.starts_with('+')) count.remove_prefix(1);
    if (count.empty()) return std::nullopt;
    std::size_t groupWidth = 0;
    const auto *end = count.data() + count.size();
    const auto parsed = std::from_chars(count.data(), end, groupWidth);
    if (parsed.ec != std::errc{} || parsed.ptr != end || groupWidth > words.size())
      return std::nullopt;
    joint(name);
    for (std::size_t i = 0; i < groupWidth; ++i) {
      const auto word = takeMotionToken(words);
      if (word.empty()) return std::nullopt;
      channel(word);
    }
    width += groupWidth;
  }
  if (!takeMotionToken(words).empty()) return std::nullopt;
  return width;
}

inline int motionFrameCount(const nodes::HAnimMotion &motion, std::size_t width) {
  if (!width) return 0;
  constexpr auto limit = static_cast<std::size_t>(std::numeric_limits<core::SFInt32>::max());
  return static_cast<int>(std::min(motion.getValues().size() / width, limit));
}

inline std::size_t motionFrameWidth(const nodes::HAnimMotion &motion) {
  const auto ignore = [](std::string_view) {};
  return visitMotionLayout(motion, ignore, ignore).value_or(0);
}

inline int motionFrameCount(const nodes::HAnimMotion &motion) {
  return motionFrameCount(motion, motionFrameWidth(motion));
}

} // namespace x3d::runtime::hanim

#endif // X3D_RUNTIME_HANIM_MOTION_LAYOUT_HPP
