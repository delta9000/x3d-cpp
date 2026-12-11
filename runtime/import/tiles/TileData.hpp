// Private data shared by the bounded readers and the streaming controller.
#pragma once

#include "x3d/tiles.hpp"
#include "JsonLite.hpp"

#include <stdexcept>
#include <string_view>

namespace x3d::tiles::detail {

using Bytes = std::span<const std::uint8_t>;
using json::Value;
using core::SFVec3d;
using core::MFVec3f;
using core::MFColorRGBA;

[[noreturn]] inline void invalid(std::string_view reason) {
  throw std::runtime_error("3D Tiles: " + std::string(reason));
}
const Value &field(const Value &object, std::string_view name);
double numeric(const Value &value);
std::size_t count(const Value &value, std::size_t maximum);
std::string uri(const Value &value);
json::Document readJson(Bytes bytes, const Limits &limits);
template<std::size_t N> std::array<double,N> numbers(const Value &v) {
  if (!v.isArray() || v.array().size() != N) invalid("wrong array length");
  std::array<double,N> result;
  for (std::size_t i = 0; i < N; ++i) result[i] = numeric(v.at(i));
  return result;
}

Matrix product(const Matrix &a, const Matrix &b);
Matrix translation(const SFVec3d &t);
SFVec3d point(const Matrix &m, const SFVec3d &v);
inline constexpr Matrix yToZ{1,0,0,0, 0,0,1,0, 0,-1,0,0, 0,0,0,1};

struct Bound {
  SFVec3d center{};
  SFVec3d half{}; // axis-aligned enclosure for degenerate or sheared boxes
  std::array<SFVec3d,3> axes{}; // world-space half axes
  std::array<double,3> lengths{};
  bool orthogonal = false;
  double radius = -1; // nonnegative for a sphere
  double distance(const SFVec3d &eye) const;
  bool visible(const runtime::Mat4 &clip) const;
};

struct Resident;
struct Source {
  std::string uri;
  std::optional<std::size_t> group;
  std::optional<Bound> bound;
  std::shared_ptr<Resident> resident;
};
struct Tile {
  Matrix transform = identity; // tile to ECEF
  Bound bound;
  std::optional<Bound> requestVolume;
  double error = 0;
  bool add = false;
  std::vector<Source> sources;
  std::vector<Tile> children;
};

Tile readTree(const Value &doc, const Limits &limits, std::size_t depth,
              std::size_t &remaining, const Matrix &parent,
              const runtime::geo::OriginFrame &origin);
Matrix relative(const Matrix &ecef, const runtime::geo::OriginFrame &origin);

struct Part {
  Bytes model; // borrowed embedded GLB
  std::string modelUri;
  bool pointCloud = false;
  MFVec3f positions, normals;
  MFColorRGBA colors;
  std::vector<Matrix> instances; // model to tile, including RTC and axis conversion
};

std::vector<Part> readContainer(Bytes bytes, const Limits &limits);
void checkGlb(Bytes bytes, const Limits &limits);
} // namespace x3d::tiles::detail
