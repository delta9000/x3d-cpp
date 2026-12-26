// Recover logged steaming distance from a gzip-compressed X3D track.
// Two watches are separated by a gap in the ship's log. X and Z are metres.
#include "x3d/extract.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
constexpr char logText[] = R"(#X3D V4.0 utf8
PROFILE Interchange
Shape {
  geometry DEF Watches LineSet {
    vertexCount [3 3]
    coord DEF Fixes Coordinate {
      point [0 0 0, 300 0 400, 600 0 0,
             9600 0 0, 9600 0 0, 9600 0 -750]
    }
  }
}
)";

// gzip.compress(logText.encode(), mtime=0) on the text above, with LF endings.
constexpr char packed[] =
    "\x1f\x8b\x08\x00\x00\x00\x00\x00\x02\x03\x65\x8d\xcd\x0a\xc2"
    "\x30\x10\x84\xef\x79\x8a\x01\xaf\x2a\x81\xd4\xbf\xb3\x6d\xa1"
    "\x50\x50\x2c\xa8\x20\x1e\x42\x5d\xdb\x1c\x4c\x4a\x4c\xa5\x22"
    "\x7d\x77\x9b\xb6\x9e\xdc\x65\x61\x76\x98\x8f\x99\x9c\x45\x88"
    "\x63\x30\xe7\xa8\xdd\x7d\xcd\xf6\x87\x5d\x9c\xa4\x11\x12\xed"
    "\xc8\xe6\xa5\xd4\x05\xb1\xac\x94\x15\xe1\xc3\x80\x82\xcc\x83"
    "\x9c\x7d\x23\x8c\x62\x9c\xa4\xcb\x4b\x7a\x22\x55\x9a\x32\x72"
    "\x7d\x00\x78\x91\x75\xd4\x6c\x4d\xad\x1d\x2e\x02\xe2\xda\xbb"
    "\xb9\x31\xf6\xd6\x53\xb1\x6a\x3a\x66\xeb\x7f\xa5\xa5\xa3\x11"
    "\x03\x2a\xa3\x3c\xc2\xd1\xed\x14\x82\x7b\x11\xf0\x4e\x2e\xf9"
    "\xe0\x8d\xb9\x71\x36\x3f\xfb\x5f\xcd\x56\x0b\x3e\xd4\xb6\xcc"
    "\x5f\xcb\xbe\x75\x4d\x76\x48\xe5\x00\x00\x00";
} // namespace

int main() try {
  const std::string delivery(packed, sizeof(packed) - 1);
  // The in-memory loader charges both the delivery and the expanded text.
  sdk::ParseLimits limits;
  const auto budget = delivery.size() + sizeof(logText) - 1;
  limits.maxInputBytes = budget - 1;
  const auto shortRead =
      sdk::loadDocument(delivery, sdk::Encoding::Unknown, "", limits);
  if (shortRead.status != sdk::LoadResult::Status::LimitExceeded)
    throw std::runtime_error("missed input limit at one byte under budget");
  limits.maxInputBytes = budget;
  const auto log =
      sdk::loadDocument(delivery, sdk::Encoding::Unknown, "", limits);
  if (!log)
    throw std::runtime_error(log.message);
  auto damaged = delivery;
  damaged[damaged.size() - 8] ^= 1; // First byte of the gzip checksum.
  if (sdk::loadDocument(damaged).status != sdk::LoadResult::Status::ParseError)
    throw std::runtime_error("damaged delivery was not flagged");

  const auto &defs = log.document.scene.defs;
  const auto watches =
      sdk::readField<x3d::core::MFInt32>(*defs.at("Watches"), "vertexCount")
          .value();
  const auto fixes =
      sdk::readField<x3d::core::MFVec3f>(*defs.at("Fixes"), "point").value();
  std::size_t first = 0;
  double distance = 0;
  int stops = 0;
  for (int count : watches) {
    if (count < 2 || static_cast<std::size_t>(count) > fixes.size() - first)
      throw std::runtime_error("incomplete watch");
    for (int i = 1; i < count; ++i) {
      const auto &a = fixes[first + i - 1], &b = fixes[first + i];
      const auto leg = std::hypot(b.x - a.x, b.z - a.z);
      distance += leg;
      if (leg == 0)
        ++stops;
    }
    first += count; // Never connect the two watches across the 9 km gap.
  }
  if (first != fixes.size() || watches.size() != 2 || stops != 1 ||
      !(std::abs(distance - 1750) < 0.001))
    throw std::runtime_error("expected two 500 m legs, a stop and 750 m");
  std::cout << delivery.size() << " compressed bytes, " << budget
            << " bytes charged\n"
            << watches.size() << " watches, " << stops
            << " stationary interval, " << distance << " m logged\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Ship log failed: " << e.what() << '\n';
  return 1;
}
