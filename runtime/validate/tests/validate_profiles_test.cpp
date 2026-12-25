#include "validate_test_detail.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace validate_test_detail;

TEST_SUITE_BEGIN("validate_profiles");

TEST_CASE("a component above the declared profile is an error naming its nodes") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Interchange"><Scene>)"
                         R"(<TouchSensor/><Shape><Box/></Shape></Scene></X3D>)");
  const auto diags = only(doc, Category::ProfileExceeded);
  REQUIRE(diags.size() == 1);
  CHECK(diags[0].severity == Severity::Error);
  CHECK(bare(diags[0].message) ==
        "component PointingDeviceSensor:1 exceeds declared profile Interchange (nodes: TouchSensor)");
  CHECK(sdk::categoryName(diags[0].category) == "profile");
  const auto report = sdk::validate(doc);
  REQUIRE(report.profileFit);
  CHECK((*report.profileFit == sdk::Profile::Interactive));

  const auto without = sdk::validate(doc, {.fits = false});
  CHECK_FALSE(without.profileFit);
  CHECK(without.diagnostics.size() == report.diagnostics.size());
}

TEST_CASE("a component statement extends the declared profile") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Interchange"><head>)"
                         R"(<component name="PointingDeviceSensor" level="1"/></head><Scene>)"
                         R"(<TouchSensor/></Scene></X3D>)");
  CHECK(only(doc, Category::ProfileExceeded).empty());
  const auto low = parse(R"(<X3D version="4.0" profile="Interchange"><head>)"
                         R"(<component name="Grouping" level="3"/></head><Scene>)"
                         R"(<TouchSensor/></Scene></X3D>)");
  CHECK(only(low, Category::ProfileExceeded).size() == 1);
}

TEST_CASE("component declarations cover only their own component") {
  const auto missingShape = parse(
      R"(<X3D version="4.0" profile="Core"><head><component name="Geometry3D" level="1"/>)"
      R"(</head><Scene><Shape><Box/></Shape></Scene></X3D>)");
  const auto exceeded = only(missingShape, Category::ProfileExceeded);
  REQUIRE(exceeded.size() == 1);
  CHECK(exceeded.front().severity == Severity::Error);
  CHECK(bare(exceeded.front().message) ==
        "component Shape:1 exceeds declared profile Core (nodes: Shape)");

  const auto declared = parse(
      R"(<X3D version="4.0" profile="Core"><head><component name="Geometry3D" level="1"/>)"
      R"(<component name="Shape" level="1"/></head><Scene><Shape><Box/></Shape></Scene></X3D>)");
  CHECK(sdk::validate(declared).valid());
}

TEST_CASE("a lower component declaration preserves the profile's support level") {
  const auto doc = parse(
      R"(<X3D version="4.0" profile="Immersive"><head><component name="Lighting" level="1"/>)"
      R"(</head><Scene><SpotLight/></Scene></X3D>)");
  CHECK(only(doc, Category::ProfileExceeded).empty());
}

TEST_CASE("Inline declarations extend the root's required component levels") {
  const x3d::runtime::InlineResolver resolver = [&](const auto &urls, const auto &) {
    const char *xml = urls.front() == "child.x3d"
        ? R"(<X3D version="4.0" profile="Interchange"><head><component name="Networking" level="2"/><component name="Sound" level="3"/></head><Scene><Inline url='"leaf.x3d"'/></Scene></X3D>)"
        : R"(<X3D version="4.0" profile="Interchange"><head><component name="Sound" level="3"/></head><Scene/></X3D>)";
    auto doc = sdk::parseDocument(xml, sdk::Encoding::XML, "", {}, resolver);
    return std::make_shared<x3d::runtime::Scene>(std::move(doc.scene));
  };
  const auto root = [&](int level) {
    return sdk::parseDocument(
        R"(<X3D version="4.0" profile="Interchange"><head><component name="Networking" level="2"/><component name="Sound" level=")" +
        std::to_string(level) +
        R"("/></head><Scene><Inline url='"child.x3d"'/></Scene></X3D>)",
        sdk::Encoding::XML, "", {}, resolver);
  };

  const auto low = root(1);
  CHECK(low.scene.expandedInlineScenes.empty());
  const auto diags = only(low, Category::ProfileExceeded);
  REQUIRE(diags.size() == 1);
  CHECK(diags.front().severity == Severity::Error);
  CHECK(bare(diags.front().message) ==
        "Inline declarations require component Sound:3 above the containing profile "
        "Interchange and its component declarations");
  sdk::ValidateOptions options;
  options.profile = false;
  CHECK(sdk::validate(low, options).valid());
  CHECK(sdk::validate(root(3)).valid());
}

TEST_CASE("Inline profile requirements apply to an empty child scene") {
  const auto resolver = [](const auto &, const auto &) {
    auto doc = parse(R"(<X3D version="4.0" profile="Interactive"><Scene/></X3D>)");
    return std::make_shared<x3d::runtime::Scene>(std::move(doc.scene));
  };
  const auto root = [&](const std::string &profile) {
    return sdk::parseDocument(
        R"(<X3D version="4.0" profile=")" + profile +
        R"("><head><component name="Networking" level="2"/></head><Scene><Inline url='"child.x3d"'/></Scene></X3D>)",
        sdk::Encoding::XML, "", {}, resolver);
  };
  const auto diags = only(root("Interchange"), Category::ProfileExceeded);
  CHECK(std::ranges::any_of(diags, [](const auto &d) {
    return d.message.starts_with("Inline declarations require component PointingDeviceSensor:");
  }));
  CHECK(sdk::validate(root("Interactive")).valid());
}

TEST_CASE("host prerequisites audit covers the published X3D 4.0 support levels") {
  // The source inventory compares this generated table with the published
  // support rows. Check the public result for each row, merged with the
  // prerequisites of all lower levels.
  const std::map<std::string, std::vector<std::vector<sdk::Component>>> table = {
#include "component_prerequisites_4_0.gen.inc"
  };
  REQUIRE(table.size() == 36);
  unsigned levels = 0;
  for (const auto &unboundPair : table) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &name = std::get<0>(unboundPair);
    const auto &rows = std::get<1>(unboundPair);
    std::map<std::string, int> expected;
    for (std::size_t i = 0; i < rows.size(); ++i) {
      ++levels;
      const auto level = static_cast<int>(i + 1);
      CAPTURE(name);
      CAPTURE(level);
      for (const auto &[dependency, minimum] : rows[i])
        expected[dependency] = std::max(expected[dependency], minimum);
      const sdk::HostCapabilities advertised{{{name, level}}, {}};
      const auto audit = sdk::hostPrerequisiteShortfalls(advertised, {4, 0});
      REQUIRE(audit);
      REQUIRE(audit->size() == expected.size());
      std::size_t j = 0;
      for (const auto &[dependency, minimum] : expected) {
        CHECK((*audit)[j].claim.name == name);
        CHECK((*audit)[j].claim.level == level);
        CHECK((*audit)[j].prerequisite.name == dependency);
        CHECK((*audit)[j].prerequisite.level == minimum);
        CHECK((*audit)[j].prerequisiteDefined ==
              (static_cast<std::size_t>(minimum) <= table.at(dependency).size()));
        ++j;
      }
    }
  }
  CHECK(levels == 94);
}

TEST_CASE("X3D 4.0 HAnim support levels use the Table 26.2 prerequisites") {
  const std::vector<sdk::Component> required{{"Core", 1}, {"Geometry3D", 2},
      {"Grouping", 1}, {"Navigation", 2}, {"Shape", 1}, {"Texturing", 1}};
  for (int level = 1; level <= 3; ++level) {
    CAPTURE(level);
    sdk::HostCapabilities host{{{"HAnim", level}}, {}};
    const auto missing = sdk::hostPrerequisiteShortfalls(host, {4, 0});
    REQUIRE(missing);
    REQUIRE(missing->size() == required.size());
    for (std::size_t i = 0; i < required.size(); ++i) {
      CHECK((*missing)[i].prerequisite.name == required[i].name);
      CHECK((*missing)[i].prerequisite.level == required[i].level);
      CHECK((*missing)[i].prerequisiteDefined);
    }
    host.components.insert(host.components.end(), required.begin(), required.end());
    const auto complete = sdk::hostPrerequisiteShortfalls(host, {4, 0});
    REQUIRE(complete);
    CHECK(std::ranges::none_of(*complete, [](const auto &entry) { return entry.claim.name == "HAnim"; }));
  }
}

TEST_CASE("X3D 4.0 Sound levels use Table 16.3 nodes and prerequisites") {
  constexpr x3d::core::X3DVersion edition{4, 0};
  const auto document = [](int level, const std::string &contents) {
    return sdk::parseDocument(
        "<X3D version='4.0' profile='Core'><head><component name='Sound' level='" +
        std::to_string(level) + "'/></head><Scene>" + contents + "</Scene></X3D>");
  };

  CHECK(only(document(1, "<AudioClip/><Sound/>"), Category::ProfileExceeded).empty());
  // An optional field at level 1 may still be authored and supplied by a host.
  CHECK(only(document(1, "<Sound><AudioClip/></Sound>"), Category::ProfileExceeded).empty());
  CHECK(only(document(2, "<Sound><AudioClip/></Sound>"), Category::ProfileExceeded).empty());

  for (const std::string type : {"Analyser", "AudioDestination", "BiquadFilter",
                                "BufferAudioSource", "ChannelMerger", "ChannelSelector",
                                "ChannelSplitter", "Convolver", "Delay", "DynamicsCompressor",
                                "Gain", "ListenerPointSource", "MicrophoneSource", "OscillatorSource",
                                "PeriodicWave", "SpatialSound", "StreamAudioDestination",
                                "StreamAudioSource", "WaveShaper"}) {
    CAPTURE(type);
    const bool offersDoppler = type == "ListenerPointSource" || type == "SpatialSound";
    const auto node = "<" + type + (offersDoppler ? " dopplerEnabled='true'" : "") + "/>";
    const auto missing = only(document(1, node), Category::ProfileExceeded);
    REQUIRE(missing.size() == 1);
    CHECK(missing.front().message.find("component Sound:2") != std::string::npos);
    CHECK(only(document(2, node), Category::ProfileExceeded).empty());
    CHECK(only(document(3, node), Category::ProfileExceeded).empty());
  }

  for (int level = 1; level <= 3; ++level) {
    CAPTURE(level);
    sdk::HostCapabilities host{{{"Sound", level}}, {}};
    const auto missing = sdk::hostPrerequisiteShortfalls(host, edition);
    REQUIRE(missing);
    REQUIRE(missing->size() == 2);
    CHECK((*missing)[0].prerequisite.name == "Core");
    CHECK((*missing)[0].prerequisite.level == 1);
    CHECK((*missing)[1].prerequisite.name == "Time");
    CHECK((*missing)[1].prerequisite.level == 1);
    host.components.insert(host.components.end(), {{"Core", 1}, {"Time", 1}});
    const auto complete = sdk::hostPrerequisiteShortfalls(host, edition);
    REQUIRE(complete);
    CHECK(complete->empty());

    for (int requested = 1; requested <= 3; ++requested) {
      sdk::SessionOptions options;
      options.hostCapabilities = host;
      if (requested <= level) {
        CHECK(sdk::RuntimeSession::create(document(requested, ""), options));
      } else {
        const auto required = "Sound:" + std::to_string(requested);
        CHECK_THROWS_WITH_AS(sdk::RuntimeSession::create(document(requested, ""), options),
                             doctest::Contains(required.c_str()), std::invalid_argument);
      }
    }
  }
}

TEST_CASE("X3D 4.0 Shape declarations follow Table 12.4 node levels") {
  const auto document = [](int level, std::string_view children) {
    return sdk::parseDocument("<X3D version='4.0' profile='Core'><head><component name='Shape' level='" +
        std::to_string(level) + "'/></head><Scene><Shape><Appearance>" +
        std::string(children) + "</Appearance></Shape></Scene></X3D>");
  };
  const std::array<std::pair<int, const char *>, 8> cases{{
      {1, "<UnlitMaterial/>"}, {1, "<Material/>"},
      {2, "<LineProperties/>"}, {2, "<PhysicalMaterial/>"},
      {3, "<FillProperties/>"}, {3, "<PointProperties/>"},
      {3, "<TwoSidedMaterial/>"}, {4, "<AcousticProperties/>"},
  }};
  for (const auto &unboundPair : cases) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &minimum = std::get<0>(unboundPair);
    const auto &children = std::get<1>(unboundPair);
    CAPTURE(children);
    for (int offered = 1; offered <= 4; ++offered) {
      CAPTURE(offered);
      const auto issues = only(document(offered, children), Category::ProfileExceeded);
      if (offered < minimum) {
        REQUIRE(issues.size() == 1);
        CHECK(issues.front().message.find("Shape:" + std::to_string(minimum)) != std::string::npos);
      } else {
        CHECK(issues.empty());
      }
    }
  }
  for (int level = 1; level <= 4; ++level) {
    const sdk::HostCapabilities host{
        {{"Core", 1}, {"Rendering", 1}, {"Texturing", 1}, {"Grouping", 1}, {"Lighting", 3}, {"Shape", level}},
        {}};
    const auto missing = sdk::hostPrerequisiteShortfalls(host, {4, 0});
    REQUIRE(missing);
    const auto lighting = std::ranges::find_if(*missing, [](const auto &entry) {
      return entry.claim.name == "Shape" && entry.prerequisite.name == "Lighting";
    });
    if (level == 1) {
      CHECK(lighting == missing->end());
    } else {
      REQUIRE(lighting != missing->end());
      CHECK(lighting->prerequisite.level == 4);
      CHECK_FALSE(lighting->prerequisiteDefined);
    }
  }
}

TEST_CASE("X3D 4.0 Lighting admission follows Table 17.6 node levels and prerequisites") {
  constexpr x3d::core::X3DVersion edition{4, 0};
  const auto document = [](int level, std::string_view version, std::string_view nodes) {
    return sdk::parseDocument("<X3D version='" + std::string(version) + "' profile='Core'>"
        "<head><component name='Lighting' level='" + std::to_string(level) +
        "'/></head><Scene>" + std::string(nodes) + "</Scene></X3D>");
  };
  for (int level = 1; level <= 3; ++level) {
    CAPTURE(level);
    CHECK(only(document(level, "4.0", "<DirectionalLight global='false'/>"),
               Category::ProfileExceeded).empty());
    const auto positional = only(document(level, "4.0",
        "<PointLight radius='4' attenuation='1 2 3'/>"
        "<SpotLight radius='4' beamWidth='0.4' attenuation='1 2 3'/>"),
        Category::ProfileExceeded);
    if (level == 1) {
      REQUIRE(positional.size() == 1);
      CHECK(positional.front().message.find("component Lighting:2") != std::string::npos);
    } else {
      CHECK(positional.empty());
    }

    sdk::HostCapabilities capabilities{{{"Lighting", level}}, {}};
    const int shapeLevel = level == 3 ? 2 : 1;
    const auto missing = sdk::hostPrerequisiteShortfalls(capabilities, edition);
    REQUIRE(missing);
    REQUIRE(missing->size() == 2);
    CHECK((*missing)[0].prerequisite.name == "Core");
    CHECK((*missing)[0].prerequisite.level == 1);
    CHECK((*missing)[1].prerequisite.name == "Shape");
    CHECK((*missing)[1].prerequisite.level == shapeLevel);
    capabilities.components.insert(capabilities.components.end(), {{"Core", 1}, {"Shape", shapeLevel}});
    const auto complete = sdk::hostPrerequisiteShortfalls(capabilities, edition);
    REQUIRE(complete);
    CHECK(std::ranges::none_of(*complete, [](const auto &shortfall) {
      return shortfall.claim.name == "Lighting";
    }));

    sdk::SessionOptions options;
    options.hostCapabilities = capabilities;
    CHECK(sdk::RuntimeSession::create(document(level, "4.0", ""), options));
    if (level < 3) {
      const auto required = "Lighting:" + std::to_string(level + 1);
      CHECK_THROWS_WITH_AS(sdk::RuntimeSession::create(document(level + 1, "4.0", ""), options),
                           doctest::Contains(required.c_str()), std::invalid_argument);
    }
  }

  const auto tooNew = only(document(3, "4.0", "<EnvironmentLight/>"), Category::Version);
  REQUIRE(tooNew.size() == 1);
  CHECK(bare(tooNew.front().message) == "EnvironmentLight needs X3D 4.1 but the document declares 4.0");
  CHECK(only(document(3, "4.1", "<EnvironmentLight/>"), Category::Version).empty());
  CHECK(only(document(3, "4.1", "<EnvironmentLight/>"), Category::ProfileExceeded).empty());
}

TEST_CASE("host prerequisite audit compares levels and reports undefined published requirements") {
  const sdk::HostCapabilities incomplete{{{"Sound", 3}, {"Core", 2}}, {}};
  const auto missing = sdk::hostPrerequisiteShortfalls(incomplete, {4, 0});
  REQUIRE(missing);
  REQUIRE(missing->size() == 1);
  CHECK(missing->front().claim.name == "Sound");
  CHECK(missing->front().prerequisite.name == "Time");
  CHECK(missing->front().prerequisite.level == 1);
  CHECK(missing->front().prerequisiteDefined);

  auto complete = incomplete;
  complete.components.push_back({"Time", 2});
  const auto covered = sdk::hostPrerequisiteShortfalls(complete, {4, 0});
  REQUIRE(covered);
  CHECK(covered->empty());
  CHECK_FALSE(sdk::hostPrerequisiteShortfalls(complete, {4, 1}));

  sdk::HostCapabilities full{{}, {sdk::Profile::Full}};
  for (const int suppliedLighting : {3, 4}) {
    full.components = {{"Lighting", suppliedLighting}};
    const auto published = sdk::hostPrerequisiteShortfalls(full, {4, 0});
    REQUIRE(published);
    REQUIRE(published->size() == 1);
    CHECK(published->front().claim.name == "Shape");
    CHECK(published->front().claim.level == 4);
    CHECK(published->front().prerequisite.name == "Lighting");
    CHECK(published->front().prerequisite.level == 4);
    CHECK_FALSE(published->front().prerequisiteDefined);
  }
}

TEST_CASE("host prerequisite audit includes profile claims without extending authored profiles") {
  for (const auto profile : {sdk::Profile::CADInterchange, sdk::Profile::MedicalInterchange}) {
    sdk::HostCapabilities host{{}, {profile}};
    const auto uncovered = sdk::hostPrerequisiteShortfalls(host, {4, 0});
    REQUIRE(uncovered);
    REQUIRE(uncovered->size() == 2);
    CHECK((*uncovered)[0].claim.name == "Navigation");
    CHECK((*uncovered)[0].prerequisite.name == "EnvironmentalSensor");
    CHECK((*uncovered)[0].prerequisite.level == 2);
    CHECK((*uncovered)[0].prerequisiteDefined);

    host.components = {{"EnvironmentalSensor", 2}, {"Time", 1}};
    const auto covered = sdk::hostPrerequisiteShortfalls(host, {4, 0});
    REQUIRE(covered);
    REQUIRE(covered->size() == 1);
    CHECK_FALSE(covered->front().prerequisiteDefined);
  }
}

TEST_CASE("Host admission requires every inherited X3D 4.0 profile component level") {
  constexpr x3d::core::X3DVersion edition{4, 0};
  for (const auto profile : {sdk::Profile::Core, sdk::Profile::Interchange,
                             sdk::Profile::CADInterchange, sdk::Profile::Interactive,
                             sdk::Profile::Immersive, sdk::Profile::MedicalInterchange,
                             sdk::Profile::MPEG4Interactive, sdk::Profile::Full}) {
    CAPTURE(x3d::runtime::toString(profile));
    const auto requirements = x3d::runtime::profileComponents(profile, edition);
    REQUIRE_FALSE(requirements.empty());
    const x3d::runtime::ModelCapabilities model{profile, edition, {}};
    CHECK(x3d::runtime::hostComponentShortfalls({{}, {profile}}, model).empty());

    for (std::size_t i = 0; i < requirements.size(); ++i) {
      auto supported = requirements;
      auto &below = supported[i];
      CAPTURE(below.name);
      CAPTURE(below.level);
      --below.level;
      const auto absent = x3d::runtime::hostComponentShortfalls({supported, {}}, model);
      CHECK(std::ranges::any_of(absent, [&](const auto &shortfall) {
        return shortfall.component == below.name && shortfall.level == requirements[i].level;
      }));
    }
  }
}

TEST_CASE("Full profile uses the published levels for the source edition") {
  const auto makeRoot = [](const std::string &version, const std::string &childVersion) {
    const auto loader = [&](const auto &, const auto &) {
      auto child = sdk::parseDocument(
          "<X3D version='" + childVersion + "' profile='Full'><Scene/></X3D>");
      return std::make_shared<x3d::runtime::Scene>(std::move(child.scene));
    };
    return sdk::parseDocument(
        "<X3D version='" + version + "' profile='Full'><Scene>"
        "<Inline url='&quot;child.x3d&quot;'/></Scene></X3D>",
        sdk::Encoding::XML, "", {}, loader);
  };
  CHECK(only(makeRoot("4.0", "4.0"), Category::ProfileExceeded).empty());
  CHECK(only(makeRoot("4.1", "4.0"), Category::ProfileExceeded).empty());
  CHECK(only(makeRoot("4.1", "4.1"), Category::ProfileExceeded).empty());
  const auto mixed = only(makeRoot("4.0", "4.1"), Category::ProfileExceeded);
  REQUIRE(mixed.size() == 2);
  CHECK(mixed[0].message.starts_with("Inline declarations require component GaussianSplats:1"));
  CHECK(mixed[1].message.starts_with("Inline declarations require component Text:2"));

  const auto oldDoc = parse(R"(<X3D version="4.0" profile="Full"><Scene><FontLibrary/></Scene></X3D>)");
  CHECK(only(oldDoc, Category::ProfileExceeded).size() == 1);
  const auto newDoc = parse(R"(<X3D version="4.1" profile="Full"><Scene><FontLibrary/></Scene></X3D>)");
  CHECK(only(newDoc, Category::ProfileExceeded).empty());
}

TEST_CASE("MPEG4Interactive uses Annex D component levels and named node exceptions") {
  const auto grid = parse(R"(<X3D version="4.0" profile="MPEG4Interactive"><Scene>)"
                          R"(<Shape><ElevationGrid/></Shape></Scene></X3D>)");
  CHECK((grid.profile == sdk::Profile::MPEG4Interactive));
  CHECK(grid.profileName() == "MPEG4Interactive");
  CHECK(only(grid, Category::ProfileToken).empty());
  CHECK(only(grid, Category::ProfileExceeded).empty());
  const sdk::Profile candidates[] = {sdk::Profile::MPEG4Interactive};
  CHECK((sdk::fittingProfile(grid.scene, candidates) == sdk::Profile::MPEG4Interactive));

  const auto sound = parse(R"(<X3D version="4.0" profile="MPEG4Interactive"><Scene>)"
                           R"(<Sound/></Scene></X3D>)");
  const auto diags = only(sound, Category::ProfileExceeded);
  REQUIRE(diags.size() == 1);
  CHECK(bare(diags[0].message) == "component Sound:1 exceeds declared profile MPEG4Interactive (nodes: Sound)");

  const auto classic = sdk::parseDocument(
      "#X3D V4.0 utf8\nPROFILE MPEG4Interactive\n", sdk::Encoding::ClassicVRML);
  const auto json = sdk::parseDocument(
      R"({"X3D":{"@version":"4.0","@profile":"MPEG4Interactive","Scene":{}}})",
      sdk::Encoding::JSON);
  CHECK((classic.profile == sdk::Profile::MPEG4Interactive));
  CHECK((json.profile == sdk::Profile::MPEG4Interactive));
}

TEST_CASE("fittingProfile picks the first candidate that covers the scene") {
  const auto doc = parse(R"(<X3D version="4.0"><Scene><TouchSensor/></Scene></X3D>)");
  const sdk::Profile general[] = {sdk::Profile::Interchange, sdk::Profile::Interactive};
  CHECK((sdk::fittingProfile(doc.scene, general) == sdk::Profile::Interactive));
  const sdk::Profile narrow[] = {sdk::Profile::Core, sdk::Profile::Interchange};
  CHECK_FALSE(sdk::fittingProfile(doc.scene, narrow));
  const auto shortfalls = sdk::profileShortfalls(doc.scene, sdk::Profile::Interchange);
  REQUIRE(shortfalls.size() == 1);
  CHECK(shortfalls[0].component == "PointingDeviceSensor");
  CHECK(shortfalls[0].level == 1);
  CHECK(shortfalls[0].nodeTypes == std::vector<std::string>{"TouchSensor"});
}

TEST_CASE("a node an annex node table names fits its profile above the component level") {
  // C.3 lists StringSensor (KeyDeviceSensor 2) although C.2 gives KeyDeviceSensor 1;
  // E.3 lists MovieTexture (Texturing 4) although E.2 gives Texturing 3.
  CHECK(only(parse(R"(<X3D version="4.0" profile="Interactive"><Scene>)"
                   R"(<StringSensor/></Scene></X3D>)"),
             Category::ProfileExceeded)
            .empty());
  CHECK(only(parse(R"(<X3D version="4.0" profile="Immersive"><Scene><Shape><Appearance>)"
                   R"(<MovieTexture/></Appearance></Shape></Scene></X3D>)"),
             Category::ProfileExceeded)
            .empty());
  // The exception is per node: EnvironmentLight (Lighting 3) is above Immersive.
  const auto light = only(parse(R"(<X3D version="4.1" profile="Immersive"><Scene>)"
                                R"(<EnvironmentLight/></Scene></X3D>)"),
                          Category::ProfileExceeded);
  REQUIRE(light.size() == 1);
  CHECK(bare(light[0].message) ==
        "component Lighting:3 exceeds declared profile Immersive (nodes: EnvironmentLight)");
}

TEST_CASE("X3D 4.0 profiles require Texturing3D level 2 for ImageTexture3D") {
  const std::string body = "<Scene><Shape><Appearance>"
      "<ImageTexture3D url='\"volume.nrrd\"'/>"
      "</Appearance><Box/></Shape></Scene></X3D>";
  const auto document = [&](const char *level) {
    const std::string xml = std::string{"<X3D profile='Interchange' version='4.0'><head>"
        "<component name='Texturing3D' level='"} + level + "'/></head>" + body;
    return parse(xml.c_str());
  };
  const auto tooLow = only(document("1"), Category::ProfileExceeded);
  REQUIRE(tooLow.size() == 1);
  CHECK(bare(tooLow.front().message) ==
        "component Texturing3D:2 exceeds declared profile Interchange (nodes: ImageTexture3D)");
  CHECK(sdk::validate(document("2")).valid());
}

TEST_CASE("EnvironmentLight is rejected when Lighting is declared below level 3") {
  const auto document = [](int level, std::string_view version) {
    return sdk::parseDocument("<X3D version='" + std::string(version) + "' profile='Core'>"
        "<head><component name='Lighting' level='" + std::to_string(level) +
        "'/></head><Scene><EnvironmentLight/></Scene></X3D>");
  };
  // Table 17.6 places EnvironmentLight at Lighting level 3 only.
  for (int level = 1; level <= 2; ++level) {
    CAPTURE(level);
    const auto diags = only(document(level, "4.1"), Category::ProfileExceeded);
    REQUIRE(diags.size() == 1);
    CHECK(bare(diags.front().message) ==
          "component Lighting:3 exceeds declared profile Core (nodes: EnvironmentLight)");
  }
  // Level 3 admits EnvironmentLight (4.1 edition).
  CHECK(only(document(3, "4.1"), Category::ProfileExceeded).empty());
}

TEST_SUITE_END();
