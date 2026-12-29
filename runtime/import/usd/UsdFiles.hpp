// UsdFiles.hpp — the files a USD model may open, on disk and inside USDZ.
//
// A file is named by a key: its path, or "archive.usdz[path/in/archive]" for a
// member of a USDZ archive. Every key is confined to the model's directory
// tree (ADR-0038).
#ifndef X3D_RUNTIME_IMPORT_USD_USDFILES_HPP
#define X3D_RUNTIME_IMPORT_USD_USDFILES_HPP

#include "asset-resolution.hh"
#include "tinyusdz.hh"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace x3d::runtime::importer {

class UsdFiles {
public:
  /// The bytes of a file. `storage` keeps them alive.
  struct Bytes {
    std::shared_ptr<const std::vector<std::uint8_t>> storage;
    const std::uint8_t *data = nullptr;
    std::size_t size = 0;
  };

  /// `model` itself is always readable; `limit` bounds the bytes read from
  /// every other file.
  UsdFiles(std::string model, std::size_t limit);

  /// The key of the layer a file stands for: a USDZ archive's first layer,
  /// otherwise the file. Empty when it is missing or not allowed.
  std::string layerKey(const std::string &key);

  /// The key of the asset `name` that the layer `layer` mentions. A name that
  /// is no file beside the layer is looked up from the model's directory (or
  /// the archive's root).
  std::string anchor(const std::string &layer, const std::string &name);

  bool exists(const std::string &key);
  std::optional<Bytes> read(const std::string &key);

  /// Starts a new allowance, for the textures after the layers.
  void setLimit(std::size_t limit) { left_ = limit; }

  /// Makes tinyusdz open keys through this object, which must outlive `r`.
  void attach(tinyusdz::AssetResolutionResolver &r);

  /// The files that tinyusdz asked for in vain, relative to the model's directory.
  const std::set<std::string> &unresolved() const { return unresolved_; }

private:
  struct Archive {
    Bytes bytes;
    std::map<std::string, std::pair<std::size_t, std::size_t>> members; ///< begin, end
    std::string firstLayer;
  };

  std::optional<std::string> path(const std::string &key) const;
  std::optional<Bytes> readDisk(const std::string &key);
  const Archive *archive(const std::string &key);

  std::string model_, root_;
  std::size_t left_;
  std::set<std::string> unresolved_;
  std::map<std::string, std::unique_ptr<Archive>> archives_; ///< null: unreadable
};

/// The file extension of a key, lower case and without its dot.
std::string usdKeyExtension(const std::string &key);

/// tinyusdz's error text as one short line, without its source locations.
std::string usdMessage(const std::string &text);

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_USD_USDFILES_HPP
