// UsdCompose.hpp — USD composition: one layer from a stack of layers and arcs.
//
// tinyusdz reads single layers. This file resolves what connects them:
// sublayers, inherits, variants, references, payloads and specializes, in
// USD's strength order (LIVERPS without relocates).
#ifndef X3D_RUNTIME_IMPORT_USD_USDCOMPOSE_HPP
#define X3D_RUNTIME_IMPORT_USD_USDCOMPOSE_HPP

#include "ImportScene.hpp"

#include "prim-types.hh"

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace x3d::runtime::importer {

class UsdFiles;

struct UsdComposition {
  tinyusdz::Layer layer;
  /// `instanceable` prims without children -> the prim whose children they
  /// show. Both are stage paths.
  std::map<std::string, std::string> instances;
};

/// The composed prims of the layer `rootKey` with its stage metadata. Asset
/// paths in the result are UsdFiles keys, relationship targets and connections
/// are stage paths, and time samples are in the root layer's time codes.
///
/// An arc whose file or prim is missing adds a line to `warnings` and is
/// skipped, as USD does. Throws std::runtime_error when the root layer cannot
/// be read, when arcs nest without end, or when the result would hold more
/// than about `maxBytes`.
UsdComposition composeUsd(UsdFiles &files, const std::string &rootKey, std::size_t maxBytes,
                          ImportWarnings &warnings);

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_USD_USDCOMPOSE_HPP
