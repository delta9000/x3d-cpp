#include "BvhSource.hpp"

#include "AssetImport.hpp"
#include "RecursionLimits.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <streambuf>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace x3d::runtime::importer {
namespace {

class Reader {
public:
  Reader(std::istream &in, double metresPerUnit) : input_(*in.rdbuf()), metres_(metresPerUnit) {}

  void read(ImportBvh &bvh) {
    expect("HIERARCHY");
    expect("ROOT");
    readJoint(bvh, -1, {});
    expect("MOTION");
    label("Frames");
    const int frames = number<int>("frame count");
    if (frames <= 0) fail("frame count must be positive");
    expect("Frame");
    label("Time");
    bvh.frameDuration = number<double>("frame time");
    if (bvh.frameDuration <= 0) fail("frame time must be positive");

    // HAnimMotion composes any sequence of the three Euler axes in the
    // listed order, in degrees, so the source rotation columns pass through.
    std::vector<double> scale;
    for (const auto &joint : bvh.joints)
      for (const auto &channel : joint.channels)
        scale.push_back(channel.ends_with("position") ? metres_ : 1.0);
    if (scale.empty()) fail("the hierarchy has no motion channels");
    // Grow from values read, so an invalid frame count cannot reserve memory.
    for (int frame = 0; frame < frames; ++frame)
      for (double factor : scale)
        bvh.values.push_back(asFloat(number<double>("motion value") * factor));
    if (!token().empty()) fail("extra data after the declared frames");
  }

private:
  std::streambuf &input_;
  double metres_;
  std::size_t depth_ = 0;
  std::unordered_set<std::string> names_;

  [[noreturn]] static void fail(const std::string &message) {
    throw std::runtime_error("BVH: " + message);
  }

  std::string token(bool splitColon = false) {
    constexpr int eof = std::char_traits<char>::eof();
    const auto delimiter = [splitColon](int c) {
      return c == '{' || c == '}' || (splitColon && c == ':');
    };
    int c = input_.sgetc();
    while (c != eof && std::isspace(static_cast<unsigned char>(c))) c = input_.snextc();
    if (c == eof) return {};
    if (delimiter(c)) {
      input_.sbumpc();
      return std::string(1, static_cast<char>(c));
    }
    std::string text;
    do {
      text.push_back(static_cast<char>(c));
      c = input_.snextc();
    } while (c != eof && !delimiter(c) && !std::isspace(static_cast<unsigned char>(c)));
    return text;
  }

  void expect(std::string_view word, bool splitColon = false) {
    const std::string found = token(splitColon);
    if (found != word)
      fail("expected '" + std::string(word) + "', found " +
           (found.empty() ? "end of file" : "'" + found + "'"));
  }

  void label(std::string_view word) {
    expect(word, true);
    expect(":", true);
  }

  template <class T>
  T number(const char *what) {
    const std::string text = token();
    const char *begin = text.data();
    const char *end = begin + text.size();
    if (text.starts_with('+') && !text.starts_with("+-")) ++begin;
    T value{};
    const auto [at, err] = std::from_chars(begin, end, value);
    if (err != std::errc{} || at != end || !std::isfinite(value))
      fail(std::string("invalid ") + what + (text.empty() ? " at end of file" : " '" + text + "'"));
    return value;
  }

  static float asFloat(double value) {
    if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max())
      fail("scaled value is outside the X3D float range");
    return static_cast<float>(value);
  }

  Vec3 readCenter(Vec3 parent) {
    expect("OFFSET");
    return {asFloat(parent.x + metres_ * number<double>("offset")),
            asFloat(parent.y + metres_ * number<double>("offset")),
            asFloat(parent.z + metres_ * number<double>("offset"))};
  }

  void readJoint(ImportBvh &bvh, int parent, Vec3 parentCenter) {
    NestingGuard guard(depth_, "BVH hierarchy");
    ImportBvhJoint joint;
    joint.name = token();
    if (joint.name.empty() || joint.name == "{" || joint.name == "}" ||
        joint.name == "IGNORED" || joint.name.find(',') != std::string::npos)
      fail("invalid joint name for HAnimMotion '" + joint.name + "'");
    if (!names_.insert(joint.name).second) fail("duplicate joint name '" + joint.name + "'");
    joint.parent = parent;
    expect("{");
    const Vec3 center = joint.center = readCenter(parentCenter);
    expect("CHANNELS");
    const int count = number<int>("channel count");
    if (count < 0 || count > 6) fail("a joint must declare between 0 and 6 channels");
    for (int i = 0; i < count; ++i) {
      std::string channel = token();
      if (channel.empty() || std::string_view("XYZ").find(channel[0]) == std::string_view::npos ||
          (channel.substr(1) != "position" && channel.substr(1) != "rotation"))
        fail("unknown channel '" + channel + "'");
      if (std::find(joint.channels.begin(), joint.channels.end(), channel) != joint.channels.end())
        fail("duplicate channel '" + channel + "' on joint '" + joint.name + "'");
      joint.channels.push_back(std::move(channel));
    }
    const auto index = bvh.joints.size();
    bvh.joints.push_back(std::move(joint));
    for (std::string child = token(); child != "}"; child = token()) {
      if (child == "JOINT") {
        readJoint(bvh, static_cast<int>(index), center);
      } else if (child == "End") {
        expect("Site");
        expect("{");
        bvh.joints[index].endSites.push_back(readCenter(center));
        expect("}");
      } else {
        fail(child.empty() ? "unexpected end of hierarchy" : "unexpected joint child '" + child + "'");
      }
    }
  }
};

} // namespace

ImportScene BvhSource::load(const std::string &path) {
  return loadWithOptions(path, {});
}

ImportScene BvhSource::loadWithOptions(const std::string &path, const ImportOptions &options) {
  if (!std::isfinite(options.bvhMetresPerUnit) || options.bvhMetresPerUnit <= 0)
    throw std::runtime_error("BVH: bvhMetresPerUnit must be finite and positive");
  const std::filesystem::path file(path);
  std::ifstream input(file);
  if (!input) throw std::runtime_error("BVH: cannot open '" + path + "'");
  ImportScene scene;
  ImportBvh &bvh = scene.bvh.emplace();
  bvh.name = file.stem().string();
  Reader(input, options.bvhMetresPerUnit).read(bvh);
  return scene;
}

} // namespace x3d::runtime::importer
