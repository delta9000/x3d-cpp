// Document-level authoring queries: profile and version fit, and model import.
#include "c_api_internal.hpp"

#include "x3d/import.hpp"

#include <filesystem>
#include <fstream>

using namespace x3d::c_api;

struct x3d_shortfalls {
  struct Entry {
    std::string component;
    int32_t level;
    std::string nodeTypes;
  };
  std::vector<Entry> entries;
};

namespace {

#define X3D_IMPORT_OPTION(opts, field)                                                            \
  optionField(opts, offsetof(x3d_import_options, field), (opts)->field)

runtime::importer::ImportOptions importOptions(const x3d_import_options *opts) {
  runtime::importer::ImportOptions options;
  if (!opts) return options;
  require(opts->struct_size >= offsetof(x3d_import_options, backend) + sizeof(const char *),
          X3D_ERR_ARGUMENT, "x3d_import_options.struct_size is too small");
  const auto text = [](const char *value) { return value ? std::string(value) : std::string(); };
  options.backend = text(X3D_IMPORT_OPTION(opts, backend).value_or(nullptr));
  options.outputPath = text(X3D_IMPORT_OPTION(opts, output_path).value_or(nullptr));
  options.assetsRoot = text(X3D_IMPORT_OPTION(opts, assets_root).value_or(nullptr));
  options.textureRoot = text(X3D_IMPORT_OPTION(opts, texture_root).value_or(nullptr));
  options.textures = X3D_IMPORT_OPTION(opts, no_textures).value_or(0) == 0;
  options.hanim = X3D_IMPORT_OPTION(opts, hanim).value_or(0) != 0;
  switch (X3D_IMPORT_OPTION(opts, autoplay).value_or(X3D_AUTOPLAY_FIRST)) {
  case X3D_AUTOPLAY_FIRST: options.autoplay = runtime::importer::Autoplay::First; break;
  case X3D_AUTOPLAY_ALL: options.autoplay = runtime::importer::Autoplay::All; break;
  case X3D_AUTOPLAY_NONE: options.autoplay = runtime::importer::Autoplay::None; break;
  default: throw Error{X3D_ERR_ARGUMENT, "unknown autoplay value"};
  }
  if (const auto samples = X3D_IMPORT_OPTION(opts, samples_per_interval).value_or(0)) {
    require(samples > 0, X3D_ERR_ARGUMENT, "samples_per_interval must be positive");
    options.samplesPerInterval = samples;
  }
  if (const double unit = X3D_IMPORT_OPTION(opts, bvh_metres_per_unit).value_or(0.0); unit != 0) {
    require(std::isfinite(unit) && unit > 0, X3D_ERR_ARGUMENT,
            "bvh_metres_per_unit must be positive and finite");
    options.bvhMetresPerUnit = unit;
  }
  return options;
}
#undef X3D_IMPORT_OPTION

void finishImport(runtime::importer::ImportResult &&imported, std::string base, x3d_doc **out,
                  x3d_diagnostics **warnings) {
  std::unique_ptr<x3d_diagnostics> report;
  if (warnings) {
    report = std::make_unique<x3d_diagnostics>();
    for (auto &w : imported.report.warnings)
      report->entries.push_back({X3D_DIAGNOSTIC_IMPORT, X3D_DIAGNOSTIC_WARNING, std::move(w)});
  }
  *out = new x3d_doc{std::move(imported.document), std::move(base)};
  if (warnings) *warnings = report.release();
}

} // namespace

extern "C" {

x3d_status x3d_doc_fitting_profile(const x3d_doc *doc, const char **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto profile = sdk::fittingProfile(required(doc).doc().scene);
    require(profile.has_value(), X3D_ERR_NOT_FOUND, "no profile covers the scene");
    // Static names: the profile list is fixed.
    static const std::array<std::string, 8> names{
        runtime::toString(sdk::Profile::Core),          runtime::toString(sdk::Profile::Interchange),
        runtime::toString(sdk::Profile::CADInterchange), runtime::toString(sdk::Profile::Interactive),
        runtime::toString(sdk::Profile::Immersive),     runtime::toString(sdk::Profile::MedicalInterchange),
        runtime::toString(sdk::Profile::Full),          runtime::toString(sdk::Profile::MPEG4Interactive)};
    result = names[static_cast<std::size_t>(*profile)].c_str();
  });
}

x3d_status x3d_doc_required_version(const x3d_doc *doc, uint32_t *major, uint32_t *minor) {
  return boundary([&] {
    auto &ma = output(major);
    auto &mi = output(minor);
    const auto version = sdk::requiredVersion(required(doc).doc().scene);
    ma = static_cast<uint32_t>(version.major);
    mi = static_cast<uint32_t>(version.minor);
  });
}

x3d_status x3d_doc_profile_shortfalls(const x3d_doc *pointer, const char *profile,
                                      x3d_shortfalls **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &doc = required(pointer).doc();
    auto target = doc.profile;
    if (profile) {
      require(runtime::isKnownProfileToken(profile), X3D_ERR_ARGUMENT, "unknown profile name");
      target = runtime::profileFromString(profile);
    }
    auto list = std::make_unique<x3d_shortfalls>();
    for (auto &s : sdk::profileShortfalls(doc.scene, target, doc.head.components,
                                          runtime::parseX3DVersion(doc.version))) {
      std::string types;
      for (const auto &t : s.nodeTypes) types += (types.empty() ? "" : ",") + t;
      list->entries.push_back({std::move(s.component), s.level, std::move(types)});
    }
    result = list.release();
  });
}

x3d_status x3d_shortfalls_count(const x3d_shortfalls *shortfalls, size_t *out) {
  return boundary([&] {
    auto &count = output(out);
    count = required(shortfalls).entries.size();
  });
}

x3d_status x3d_shortfalls_get(const x3d_shortfalls *shortfalls, size_t index,
                              x3d_component_shortfall *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &entries = required(shortfalls).entries;
    require(index < entries.size(), X3D_ERR_NOT_FOUND, "shortfall index is out of range");
    const auto &e = entries[index];
    result = {e.component.c_str(), e.level, e.nodeTypes.c_str()};
  });
}

void x3d_shortfalls_free(x3d_shortfalls *shortfalls) { delete shortfalls; }

x3d_status x3d_doc_import_file(const char *path, const x3d_import_options *options, x3d_doc **out,
                               x3d_diagnostics **warnings) {
  if (warnings) *warnings = nullptr;
  return boundary(
      [&] {
        auto &result = output(out);
        require(path && *path, X3D_ERR_ARGUMENT, "file path is empty");
        const auto opts = importOptions(options);
        require(std::ifstream(path, std::ios::binary).is_open(), X3D_ERR_IO,
                "the model file cannot be opened");
        auto imported = sdk::importFile(path, opts);
        // Texture urls are relative to the output document's directory.
        auto base = (opts.outputPath.empty()
                         ? std::filesystem::current_path()
                         : std::filesystem::absolute(opts.outputPath).parent_path())
                        .string();
        finishImport(std::move(imported), std::move(base), &result, warnings);
      },
      X3D_ERR_PARSE);
}

x3d_status x3d_doc_import_gltf(const uint8_t *data, size_t size, const char *name,
                               const char *base_url, x3d_resource_handler handler, void *user,
                               const x3d_import_options *options, x3d_doc **out,
                               x3d_diagnostics **warnings) {
  if (warnings) *warnings = nullptr;
  return boundary(
      [&] {
        auto &result = output(out);
        require(data || size == 0, X3D_ERR_ARGUMENT, "data is null");
        const auto opts = importOptions(options);
        const std::string base = base_url ? base_url : "";
        auto assets = assetResolverFor(handler, user);
        if (!assets) assets = runtime::extract::makeNullAssetResolver();
        try {
          auto imported = sdk::importGltf({data, size}, name ? name : "", base, assets, opts);
          finishImport(std::move(imported), base, &result, warnings);
        } catch (const runtime::InlinePendingError &e) {
          throw OwnedError{X3D_PENDING, e.what()};
        }
      },
      X3D_ERR_PARSE);
}

} // extern "C"
