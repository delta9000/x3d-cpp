#include "ConstrainedTriangulation.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <utility>

namespace x3d::runtime::extract::triangulation {
namespace {

struct Edge {
  Point left, right;
  int boundaryStep, contourStep;

  long double yAt(long double x) const {
    if (x <= left.x)
      return left.y;
    if (x >= right.x)
      return right.y;
    const long double width = static_cast<long double>(right.x) - left.x;
    const auto fraction = std::isfinite(width) ? (x - left.x) / width
                                               : (x / 2 - left.x / 2) /
                                                     (right.x / 2 - left.x / 2);
    return std::lerp(static_cast<long double>(left.y),
                     static_cast<long double>(right.y), fraction);
  }
};

struct Crossing {
  std::size_t first, second;
  double y;
};

struct Event {
  long double x;
  std::optional<Crossing> crossing = std::nullopt;
};

struct Intersection {
  double y;
  std::uint32_t index = std::numeric_limits<std::uint32_t>::max();
};

struct Cut {
  double x;
  std::vector<Intersection> points;
  std::vector<double> edgeY;

  std::size_t at(std::size_t edge) const {
    return std::lower_bound(points.begin(), points.end(), edgeY[edge],
                            [](const Intersection &p, double lower) {
                              return p.y < lower;
                            }) -
           points.begin();
  }

  std::uint32_t vertex(Triangulation &out, std::size_t i) {
    auto &p = points[i];
    if (p.index == std::numeric_limits<std::uint32_t>::max()) {
      if (out.vertices.size() == std::numeric_limits<std::uint32_t>::max())
        throw std::length_error("triangulation exceeds the mesh index range");
      p.index = static_cast<std::uint32_t>(out.vertices.size());
      out.vertices.push_back({x, p.y});
    }
    return p.index;
  }
};

void addLoop(std::vector<Edge> &edges, const Loop &loop, bool boundary) {
  if (loop.size() < 3 || !std::all_of(loop.begin(), loop.end(), [](Point p) {
        return std::isfinite(p.x) && std::isfinite(p.y);
      }))
    return;
  Point a = loop.back();
  for (Point b : loop) {
    if (a != b) {
      const bool forward = a.x <= b.x;
      const int step = forward ? 1 : -1;
      edges.push_back({forward ? a : b, forward ? b : a, boundary ? step : 0,
                       boundary ? 0 : step});
    }
    a = b;
  }
}

Cut makeCut(std::span<const Event> events, const std::vector<Edge> &edges) {
  const long double x = events.front().x;
  Cut cut{static_cast<double>(x), {}, std::vector<double>(edges.size())};
  std::vector<double> ys;
  for (std::size_t i = 0; i < edges.size(); ++i) {
    const auto &edge = edges[i];
    if (events.back().x < edge.left.x || x > edge.right.x)
      continue;
    if (edge.left.x == edge.right.x) {
      ys.push_back(edge.left.y);
      ys.push_back(edge.right.y);
    } else {
      cut.edgeY[i] = static_cast<double>(edge.yAt(x));
    }
  }
  // A rounded intersection x can produce very different y values on a steep
  // edge and its crossing edge. Give both boundaries the same intersection.
  for (const auto &event : events)
    if (const auto &crossing = event.crossing) {
      cut.edgeY[crossing->first] = crossing->y;
      cut.edgeY[crossing->second] = crossing->y;
    }
  for (std::size_t i = 0; i < edges.size(); ++i)
    if (edges[i].left.x < edges[i].right.x &&
        events.back().x >= edges[i].left.x && x <= edges[i].right.x)
      ys.push_back(cut.edgeY[i]);

  std::sort(ys.begin(), ys.end());
  ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
  cut.points.reserve(ys.size());
  for (double y : ys)
    cut.points.push_back({y});
  return cut;
}

void emitBand(Triangulation &out, Cut &left, Cut &right, std::size_t low,
              std::size_t high) {
  const auto lowerLeft = left.at(low);
  const auto upperLeft = left.at(high);
  const auto lowerRight = right.at(low);
  const auto upperRight = right.at(high);

  // Clip ears up the right side from the lower-left corner, then up the
  // left side from the upper-right. Each ear retains a shared side subedge.
  for (auto i = lowerRight; i < upperRight; ++i) {
    out.indices.push_back(left.vertex(out, lowerLeft));
    out.indices.push_back(right.vertex(out, i));
    out.indices.push_back(right.vertex(out, i + 1));
  }
  for (auto i = lowerLeft; i < upperLeft; ++i) {
    out.indices.push_back(right.vertex(out, upperRight));
    out.indices.push_back(left.vertex(out, i + 1));
    out.indices.push_back(left.vertex(out, i));
  }
}

} // namespace

Triangulation triangulate(const Loop &boundary, std::span<const Loop> contours,
                          bool includeBoundary, int columns, int rows) {
  if (boundary.size() < 3 || columns < 1 || rows < 1)
    return {};
  std::vector<Edge> edges;
  addLoop(edges, boundary, true);
  if (edges.empty())
    return {};
  Point min = boundary.front(), max = min;
  for (Point p : boundary) {
    min = {std::min(min.x, p.x), std::min(min.y, p.y)};
    max = {std::max(max.x, p.x), std::max(max.y, p.y)};
  }
  if (max.x <= min.x || max.y <= min.y)
    return {};
  for (const Loop &loop : contours)
    addLoop(edges, loop, false);
  // The sweep is quadratic in edges and crossings; refuse inputs past the
  // documented limits instead of running without bound.
  if (edges.size() > kMaxTriangulationEdges || columns > kMaxTriangulationGrid ||
      rows > kMaxTriangulationGrid)
    return {};

  for (int j = 1; j < rows; ++j) {
    const double y = std::lerp(min.y, max.y, double(j) / rows);
    edges.push_back({{min.x, y}, {max.x, y}, 0, 0});
  }
  std::vector<Event> events{{min.x}, {max.x}};
  for (int i = 1; i < columns; ++i)
    events.push_back({std::lerp(min.x, max.x, double(i) / columns)});
  for (const Edge &edge : edges) {
    if (min.x < edge.left.x && edge.left.x < max.x)
      events.push_back({edge.left.x});
    if (min.x < edge.right.x && edge.right.x < max.x)
      events.push_back({edge.right.x});
  }

  // Between consecutive cuts the edge order is constant. Add a cut wherever
  // two edges exchange order, including at clipping and grid intersections.
  std::sort(edges.begin(), edges.end(),
            [](const Edge &a, const Edge &b) { return a.left.x < b.left.x; });
  std::size_t crossings = 0;
  for (std::size_t i = 0; i < edges.size(); ++i) {
    const Edge &a = edges[i];
    const double right = std::min(max.x, a.right.x);
    for (std::size_t j = i + 1; j < edges.size() && edges[j].left.x < right;
         ++j) {
      const Edge &b = edges[j];
      const long double lo = std::max(min.x, b.left.x);
      const long double hi = std::min(right, b.right.x);
      if (lo >= hi)
        continue;
      const auto dl = a.yAt(lo) - b.yAt(lo);
      const auto dh = a.yAt(hi) - b.yAt(hi);
      if ((dl < 0 && dh > 0) || (dl > 0 && dh < 0)) {
        const auto x = std::lerp(lo, hi, dl / (dl - dh));
        const auto &flatter =
            std::abs(a.yAt(hi) - a.yAt(lo)) < std::abs(b.yAt(hi) - b.yAt(lo))
                ? a
                : b;
        if (++crossings > kMaxTriangulationCrossings)
          return {};
        events.push_back(
            {x, Crossing{i, j, static_cast<double>(flatter.yAt(x))}});
      }
    }
  }
  std::sort(events.begin(), events.end(),
            [](const Event &a, const Event &b) { return a.x < b.x; });

  Triangulation out;
  std::vector<std::pair<long double, std::size_t>> active;
  const auto sweeps = std::span<const Event>(events);
  auto cutEnd = [&](std::size_t begin) {
    auto end = begin + 1;
    while (end < events.size() && static_cast<double>(events[end].x) ==
                                      static_cast<double>(events[begin].x))
      ++end;
    return end;
  };
  auto begin = cutEnd(0);
  Cut left = makeCut(sweeps.first(begin), edges);
  while (begin < events.size()) {
    const auto end = cutEnd(begin);
    Cut right = makeCut(sweeps.subspan(begin, end - begin), edges);
    const auto lo = events[begin - 1].x, hi = events[begin].x;
    active.clear();
    for (std::size_t i = 0; i < edges.size() && edges[i].left.x <= lo; ++i)
      if (hi <= edges[i].right.x)
        active.emplace_back(std::midpoint(edges[i].yAt(lo), edges[i].yAt(hi)),
                            i);
    std::sort(active.begin(), active.end());
    int boundaryWinding = 0, contourWinding = includeBoundary ? 1 : 0;
    for (std::size_t j = 1; j < active.size(); ++j) {
      const auto [lowerY, lowerEdge] = active[j - 1];
      const auto [upperY, upperEdge] = active[j];
      boundaryWinding += edges[lowerEdge].boundaryStep;
      contourWinding += edges[lowerEdge].contourStep;
      if (boundaryWinding != 0 && contourWinding > 0 && upperY > lowerY)
        emitBand(out, left, right, lowerEdge, upperEdge);
    }
    left = std::move(right);
    begin = end;
  }
  return out;
}

} // namespace x3d::runtime::extract::triangulation
