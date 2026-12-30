#include "validate_test_detail.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace validate_test_detail;

TEST_SUITE_BEGIN("validate_sound");

TEST_CASE("validate diagnoses invalid custom PeriodicWave coefficient lengths") {
  const auto scene = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <OscillatorSource><PeriodicWave type='CUSTOM' optionsReal='0 1' optionsImag='0 0 1'/></OscillatorSource>
    <OscillatorSource><PeriodicWave type='CUSTOM' optionsReal='1'/></OscillatorSource>
    <OscillatorSource><PeriodicWave type='CUSTOM' optionsImag='0 1'/></OscillatorSource>
    <OscillatorSource><PeriodicWave type='CUSTOM'/></OscillatorSource>
    <OscillatorSource><PeriodicWave type='SINE' optionsReal='1'/></OscillatorSource>
    </Scene></X3D>)");
  const auto ranges = only(scene, Category::Range);
  REQUIRE(ranges.size() == 2);
  for (const auto &issue : ranges)
    CHECK(bare(issue.message) == "PeriodicWave CUSTOM requires equally sized supplied coefficient arrays of at least two entries");
}

TEST_CASE("validate requires a zero tail on X3D 4.0 Gain and Analyser") {
  const auto scene = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <AudioDestination><Gain tailTime='1'/><Analyser tailTime='2'/></AudioDestination>
    <AudioDestination><Gain tailTime='0'/><Analyser/><Convolver tailTime='1'/></AudioDestination>
    </Scene></X3D>)");
  const auto ranges = only(scene, Category::Range);
  REQUIRE(ranges.size() == 2);
  for (const std::string_view message : {"Gain.tailTime must be zero", "Analyser.tailTime must be zero"})
    CHECK(std::ranges::any_of(ranges, [message](const auto &issue) { return bare(issue.message) == message; }));
}

TEST_CASE("validate diagnoses out-of-range acoustic coefficients") {
  const auto valid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Appearance><AcousticProperties enabled='false' absorption='0'
      diffuse='1' refraction='0' specular='1'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  CHECK(sdk::validate(valid).valid());

  const auto invalid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Appearance><AcousticProperties absorption='-0.25'
      diffuse='1.25' refraction='-0.5' specular='1.5'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  const auto issues = only(invalid, Category::Range);
  REQUIRE(issues.size() == 4);
  for (const std::string field : {"absorption", "diffuse", "refraction", "specular"}) {
    CAPTURE(field);
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
      return issue.message.starts_with("AcousticProperties." + field + ":");
    }));
  }
}

TEST_CASE("validate diagnoses nonpositive AudioClip pitch") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene>)"
      R"(<Sound><AudioClip pitch='0'/></Sound><Sound><AudioClip pitch='-1'/></Sound>)"
      R"(<Sound><AudioClip pitch='2'/></Sound></Scene></X3D>)");
  const auto ranges = only(doc, Category::Range);
  REQUIRE(ranges.size() == 2);
  for (const auto &issue : ranges)
    CHECK(issue.message.starts_with("AudioClip.pitch:"));
}

TEST_CASE("validate enforces the concrete media types of Sound.source") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene>)"
      R"(<Sound><AudioClip containerField='source'/><OscillatorSource containerField='children'/></Sound>)"
      R"(<Sound><MovieTexture containerField='source'/></Sound>)"
      R"(<Sound><OscillatorSource containerField='source'/></Sound><Sound/>)"
      R"(</Scene></X3D>)");
  const auto values = only(doc, Category::Value);
  REQUIRE(values.size() == 1);
  CHECK(values.front().severity == Severity::Error);
  CHECK(bare(values.front().message) == "Sound.source must be an AudioClip or MovieTexture");
}

TEST_CASE("validate checks nested sound attenuation regions") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><Sound/>)"
      R"(<Sound minFront='2' maxFront='2' minBack='2' maxBack='2'/>)"
      R"(<Sound minFront='2' maxFront='1' minBack='2' maxBack='1'/>)"
      R"(<SpatialSound coneInnerAngle='1' coneOuterAngle='1'/>)"
      R"(<SpatialSound coneInnerAngle='2' coneOuterAngle='1'/></Scene></X3D>)");
  const auto ranges = only(doc, Category::Range);
  REQUIRE(ranges.size() == 3);
  CHECK(std::ranges::all_of(ranges, [](const auto &issue) { return issue.severity == Severity::Error; }));
  for (const std::string_view expected : {"Sound.minFront must not exceed maxFront",
                                         "Sound.minBack must not exceed maxBack",
                                         "SpatialSound.coneInnerAngle must not exceed coneOuterAngle"})
    CHECK(std::ranges::any_of(ranges, [&](const auto &issue) { return bare(issue.message) == expected; }));
}

namespace {

using x3d::runtime::extract::AssetKind;
using x3d::runtime::extract::AssetResult;
using x3d::runtime::extract::ResourceRequest;
using ResourceReason = x3d::runtime::extract::ResourceDiagnostic::Reason;

std::vector<std::uint8_t> profileWav(std::uint32_t frames, std::uint16_t tag = 1,
                                     std::uint16_t channels = 1) {
  constexpr std::uint32_t rate = 8000;
  const std::uint16_t bits = tag == 3 ? 32 : 16;
  const auto frameBytes = channels * (bits / 8);
  const auto dataSize = frames * frameBytes;
  std::vector<std::uint8_t> bytes(44 + dataSize, 0);
  const auto write = [&](std::size_t at, std::uint32_t value, int width) {
    for (int i = 0; i < width; ++i) bytes[at + i] = std::uint8_t(value >> (i * 8));
  };
  std::copy_n("RIFF", 4, bytes.begin());
  std::copy_n("WAVEfmt ", 8, bytes.begin() + 8);
  std::copy_n("data", 4, bytes.begin() + 36);
  write(4, 36 + dataSize, 4);
  write(16, 16, 4);
  write(20, tag, 2);
  write(22, channels, 2);
  write(24, rate, 4);
  write(28, rate * frameBytes, 4);
  write(32, frameBytes, 2);
  write(34, bits, 2);
  write(40, dataSize, 4);
  return bytes;
}

std::vector<sdk::Diagnostic> audioAssetIssues(const sdk::X3DDocument &doc,
                                              const sdk::ValidateOptions &options) {
  auto issues = sdk::validate(doc, options).diagnostics;
  std::erase_if(issues, [](const auto &issue) {
    return !issue.resource || issue.resource->nodeType != "AudioClip";
  });
  return issues;
}

} // namespace

TEST_CASE("Profile validation checks resolved AudioClip WAV duration in every encoding") {
  constexpr std::uint32_t limit = 30 * 8000;
  sdk::ValidateOptions options;
  std::uint32_t frames = limit;
  std::uint16_t sampleFormat = 1;
  options.resourceResolver = [&](const ResourceRequest &request) {
    CHECK(request.kind == AssetKind::Audio);
    CHECK(request.field == "url");
    CHECK(request.baseUrl == "/world");
    CHECK(request.url == "sound.asset");
    CHECK(request.candidate == 0);
    REQUIRE(request.source);
    CHECK(request.source->getDEF() == "Clip");
    return AssetResult::makeReady(profileWav(frames, sampleFormat, 2));
  };
  for (const std::string profile : {"Immersive", "Full"}) {
    CAPTURE(profile);
    const auto original = sdk::parseDocument(
        "<X3D profile='" + profile + "' version='4.0'><Scene><Sound>"
        "<AudioClip DEF='Clip' pitch='2' load='false' url='&quot;sound.asset&quot;'/>"
        "</Sound></Scene></X3D>");
    for (const auto &encoded : {sdk::XmlWriter().writeDocument(original),
                                sdk::VrmlWriter().writeDocument(original),
                                sdk::JsonWriter().writeDocument(original)}) {
      const auto doc = sdk::parseDocument(encoded, sdk::Encoding::Unknown, "/world");
      for (const auto accepted : {limit - 1, limit}) {
        frames = accepted;
        for (const std::uint16_t tag : {1, 3}) {
          sampleFormat = tag;
          CHECK(audioAssetIssues(doc, options).empty());
        }
      }
      frames = limit + 1;
      const auto rejected = audioAssetIssues(doc, options);
      REQUIRE(rejected.size() == 1);
      CHECK(rejected.front().category == Category::ProfileExceeded);
      CHECK(rejected.front().severity == Severity::Error);
      CHECK(rejected.front().resource->url == "sound.asset");
      CHECK(bare(rejected.front().message).ends_with("exceeds the 30-second PCM WAV file limit"));
      CHECK(audioAssetIssues(doc, {}).empty());
    }
  }

  auto newer = sdk::parseDocument(
      R"(<X3D profile='Full' version='4.1'><Scene><AudioClip DEF='Clip' url='"sound.asset"'/></Scene></X3D>)",
      sdk::Encoding::XML, "/world");
  CHECK(audioAssetIssues(newer, options).empty());
}

TEST_CASE("Profile validation follows AudioClip candidate order and defers pending assets") {
  const auto doc = parse(
      R"(<X3D profile='Full' version='4.0'><Scene><Sound><AudioClip)"
      R"( url='"" "missing.wav" "compressed.wav" "fallback.wav" "unused.wav"'/></Sound></Scene></X3D>)");
  std::vector<std::string> requested;
  auto fallback = AssetResult::makeReady(profileWav(4));
  bool pending = false;
  sdk::ValidateOptions options;
  options.resourceResolver = [&](const ResourceRequest &request) {
    requested.push_back(request.url);
    CHECK(request.candidates == 5);
    if (request.url == "missing.wav")
      return pending ? AssetResult::makePending() : AssetResult::makeFailed();
    if (request.url == "compressed.wav")
      return AssetResult::makeReady(profileWav(4, 6));
    if (request.url == "fallback.wav") return fallback;
    FAIL("requested a candidate after the first supported PCM WAV");
    return AssetResult::makeFailed();
  };
  CHECK(audioAssetIssues(doc, options).empty());
  CHECK(requested == std::vector<std::string>{"missing.wav", "compressed.wav", "fallback.wav"});
  requested.clear();
  fallback = AssetResult::makeReady(profileWav(30 * 8000 + 1));
  const auto overlong = audioAssetIssues(doc, options);
  REQUIRE(overlong.size() == 1);
  CHECK(overlong[0].resource->url == "fallback.wav");
  CHECK(overlong[0].resource->reason == ResourceReason::CapabilityMismatch);
  CHECK(requested == std::vector<std::string>{"missing.wav", "compressed.wav", "fallback.wav"});
  requested.clear();
  pending = true;
  const auto issues = audioAssetIssues(doc, options);
  REQUIRE(issues.size() == 1);
  CHECK(issues[0].severity == Severity::Warning);
  CHECK(issues[0].resource->reason == ResourceReason::Pending);
  CHECK(requested == std::vector<std::string>{"missing.wav"});

  options.resourceResolver = [](const ResourceRequest &) {
    auto truncated = profileWav(4);
    truncated.pop_back();
    return AssetResult::makeReady(std::move(truncated));
  };
  const auto malformed = audioAssetIssues(doc, options);
  REQUIRE(malformed.size() == 1);
  CHECK(malformed[0].resource->reason == ResourceReason::Unsupported);
}

TEST_CASE("Profile validation uses Inline and PROTO AudioClip asset origins") {
  const auto doc = sdk::parseDocument(
      R"(<X3D profile='Full' version='4.0'><Scene><Inline url='"sub/child.x3d"'/></Scene></X3D>)",
      sdk::Encoding::XML, "/parent", {},
      [](const auto &, const auto &) {
        auto child = sdk::parseDocument(
            R"(<X3D profile='Immersive' version='4.0'><Scene>)"
            R"(<ProtoDeclare name='Cue'><ProtoInterface>)"
            R"(<field name='media' type='MFString' accessType='initializeOnly' value='"default.wav"'/>)"
            R"(</ProtoInterface><ProtoBody><Sound><AudioClip><IS>)"
            R"(<connect nodeField='url' protoField='media'/></IS></AudioClip></Sound></ProtoBody></ProtoDeclare>)"
            R"(<ProtoInstance name='Cue'><fieldValue name='media' value='"override.wav"'/></ProtoInstance>)"
            R"(</Scene></X3D>)",
            sdk::Encoding::XML, "/parent/sub");
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
  std::vector<std::string> requested;
  sdk::ValidateOptions options;
  options.resourceResolver = [&](const ResourceRequest &request) {
    CHECK(request.baseUrl == "/parent/sub");
    requested.push_back(request.url);
    return AssetResult::makeReady(profileWav(request.url == "override.wav" ? 30 * 8000 + 1 : 4));
  };
  const auto issues = audioAssetIssues(doc, options);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().resource->url == "override.wav");
  CHECK(issues.front().message.starts_with("Immersive AudioClip.url"));
  CHECK(std::ranges::find(requested, "default.wav") != requested.end());
  CHECK(std::ranges::find(requested, "override.wav") != requested.end());
  requested.clear();
  options.profile = false;
  CHECK(audioAssetIssues(doc, options).empty());
  CHECK(requested.empty());
}

TEST_SUITE_END();

TEST_CASE("assetFiles reports local url lists that resolve nothing") {
  const auto doc = parse(
      R"(<X3D profile='Full' version='3.3'><Scene>)"
      R"(<Shape><Appearance><ImageTexture DEF='Skin' url='"a.png" "b.png"'/></Appearance></Shape>)"
      R"(<Shape><Appearance><ImageTexture url='"c.png" "http://example.org/c.png"'/></Appearance></Shape>)"
      R"(<Shape><Appearance><ImageTexture url='"ok.png"'/></Appearance></Shape>)"
      R"(<Shape><Appearance><ImageTexture load='false' url='"off.png"'/></Appearance></Shape>)"
      R"(<Script url='"ecmascript:function f(){}"'/>)"
      R"(<Script url='"file:gone.js"'/>)"
      R"(<Sound><AudioClip url='"gone.wav"'/></Sound>)"
      R"(</Scene></X3D>)");
  sdk::ValidateOptions options;
  options.resourceResolver = [](const ResourceRequest &request) {
    return request.url == "ok.png" ? AssetResult::makeReady({}) : AssetResult::makeFailed();
  };
  const auto assets = [&] {
    std::vector<std::string> messages;
    for (const auto &d : sdk::validate(doc, options).diagnostics)
      if (sdk::categoryName(d.category) == "asset") messages.push_back(d.message);
    return messages;
  };
  CHECK(assets().empty()); // off unless asked for
  options.assetFiles = true;
  CHECK(assets() == std::vector<std::string>{
                        "ImageTexture.url could not be resolved: a.png (or 1 more) (DEF 'Skin', line 1)",
                        "Script.url could not be resolved: file:gone.js (line 1)",
                        "AudioClip.url could not be resolved: gone.wav (line 1)"});

  // Every node that names a missing file is reported.
  const auto twice = parse(R"(<X3D profile='Full' version='3.3'><Scene><Shape><Appearance><ImageTexture DEF='A' url='"a.png"'/>)"
                           R"(</Appearance></Shape><Shape><Appearance><ImageTexture DEF='B' url='"a.png"'/></Appearance></Shape></Scene></X3D>)");
  CHECK(sdk::validate(twice, options).diagnostics.size() == 2);

  // The Immersive and Full profile check of X3D 4.0 reads sound files too and
  // reports the clip first.
  const auto full = parse(R"(<X3D profile='Full' version='4.0'><Scene><Sound><AudioClip url='"gone.wav"'/></Sound></Scene></X3D>)");
  std::vector<std::string> clips;
  for (const auto &d : sdk::validate(full, options).diagnostics) clips.push_back(d.message);
  CHECK(clips == std::vector<std::string>{"Full AudioClip.url could not be resolved: gone.wav (line 1)"});
}
