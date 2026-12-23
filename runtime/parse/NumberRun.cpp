#include "NumberRun.hpp"

#include "FromChars.hpp"
#include "ResourceBudget.hpp"
#include "VrmlTokenizer.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace x3d::codec {
namespace {

class NumberCursor {
public:
  NumberCursor(std::string_view text, std::size_t pos)
      : begin_(text.data()), p_(begin_ + pos), end_(begin_ + text.size()) {}

  std::size_t position() const { return static_cast<std::size_t>(p_ - begin_); }

  void skipSeparators() {
    while (p_ != end_) {
      if (isVrmlSpace(*p_)) {
        ++p_;
      } else if (*p_ == '#') {
        while (p_ != end_ && *p_ != '\n') ++p_;
      } else {
        return;
      }
    }
  }

  /// At a `]` (consumed) or the end of the text.
  bool closed() {
    if (p_ == end_) return true;
    if (*p_ != ']') return false;
    ++p_;
    return true;
  }

  template <class Number> bool read(Number &out) {
    skipSeparators();
    const auto [next, error] = fromChars(p_, end_, out);
    if (error != std::errc{} || (next != end_ && !isVrmlDelimiter(*next))) return false;
    if constexpr (std::is_same_v<Number, float>) {
      // A spelling that rounds to +/-max can still be outside float range
      // when checked as a double. Leave those boundary cases to the codec.
      constexpr float max = std::numeric_limits<float>::max();
      if (!(out > -max && out < max)) return false;
    } else if constexpr (std::is_same_v<Number, double>) {
      if (!std::isfinite(out)) return false;
    }
    p_ = next;
    return true;
  }

  template <class Number, std::size_t Width> bool read(std::array<Number, Width> &out) {
    for (Number &number : out)
      if (!read(number)) return false;
    return true;
  }

private:
  const char *begin_;
  const char *p_;
  const char *end_;
};

template <class Tuple, class Number, std::size_t Width>
Tuple makeTuple(const std::array<Number, Width> &numbers) {
  if constexpr (Width == 1)
    return numbers[0];
  else
    return std::apply([](auto... n) { return Tuple{n...}; }, numbers);
}

template <class Tuple, class Number, std::size_t Width>
std::any readOne(std::string_view text, std::size_t &pos) {
  NumberCursor cursor(text, pos);
  std::array<Number, Width> numbers{};
  if (!cursor.read(numbers)) return {};
  parse_meter::checkFieldElements(Width);
  pos = cursor.position();
  return std::any(makeTuple<Tuple>(numbers));
}

template <class Tuple, class Number, std::size_t Width>
std::any readMany(std::string_view text, std::size_t &pos, std::size_t elements) {
  parse_meter::checkFieldElements(elements);
  const auto *meter = parse_meter::active();
  const std::size_t limit =
      (meter ? meter->limits.maxFieldElements : std::numeric_limits<std::size_t>::max()) / Width;
  NumberCursor cursor(text, pos);
  std::array<Number, Width> numbers{};
  std::vector<Tuple> values;
  values.reserve(elements / Width);
  for (cursor.skipSeparators(); !cursor.closed(); cursor.skipSeparators()) {
    if (!cursor.read(numbers)) return {};
    if (values.size() == limit) parse_meter::checkFieldElements((values.size() + 1) * Width);
    values.push_back(makeTuple<Tuple>(numbers));
  }
  pos = cursor.position();
  return std::any(std::move(values));
}

} // namespace

std::any readNumbers(X3DFieldType type, std::string_view text, std::size_t &pos,
                     std::size_t elements) {
  using T = X3DFieldType;
  switch (type) {
  case T::SFInt32: return readOne<SFInt32, SFInt32, 1>(text, pos);
  case T::SFFloat: return readOne<float, float, 1>(text, pos);
  case T::SFDouble:
  case T::SFTime: return readOne<double, double, 1>(text, pos);
  case T::SFVec2f: return readOne<SFVec2f, float, 2>(text, pos);
  case T::SFVec3f: return readOne<SFVec3f, float, 3>(text, pos);
  case T::SFVec4f: return readOne<SFVec4f, float, 4>(text, pos);
  case T::SFColor: return readOne<SFColor, float, 3>(text, pos);
  case T::SFColorRGBA: return readOne<SFColorRGBA, float, 4>(text, pos);
  case T::SFRotation: return readOne<SFRotation, float, 4>(text, pos);
  case T::SFVec2d: return readOne<SFVec2d, double, 2>(text, pos);
  case T::SFVec3d: return readOne<SFVec3d, double, 3>(text, pos);
  case T::SFVec4d: return readOne<SFVec4d, double, 4>(text, pos);
  case T::MFInt32: return readMany<SFInt32, SFInt32, 1>(text, pos, elements);
  case T::MFFloat: return readMany<float, float, 1>(text, pos, elements);
  case T::MFDouble:
  case T::MFTime: return readMany<double, double, 1>(text, pos, elements);
  case T::MFVec2f: return readMany<SFVec2f, float, 2>(text, pos, elements);
  case T::MFVec3f: return readMany<SFVec3f, float, 3>(text, pos, elements);
  case T::MFVec4f: return readMany<SFVec4f, float, 4>(text, pos, elements);
  case T::MFColor: return readMany<SFColor, float, 3>(text, pos, elements);
  case T::MFColorRGBA: return readMany<SFColorRGBA, float, 4>(text, pos, elements);
  case T::MFRotation: return readMany<SFRotation, float, 4>(text, pos, elements);
  case T::MFVec2d: return readMany<SFVec2d, double, 2>(text, pos, elements);
  case T::MFVec3d: return readMany<SFVec3d, double, 3>(text, pos, elements);
  case T::MFVec4d: return readMany<SFVec4d, double, 4>(text, pos, elements);
  default: return {};
  }
}

} // namespace x3d::codec
