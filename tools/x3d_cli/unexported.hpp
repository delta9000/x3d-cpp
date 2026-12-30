// What `x3d extract` leaves out of its output, by content and with the nodes.
#ifndef X3D_CLI_UNEXPORTED_HPP
#define X3D_CLI_UNEXPORTED_HPP

#include "loss_report.hpp"

#include "x3d/extract.hpp"

#include <map>
#include <string>
#include <vector>

namespace x3d::cli {

/// `items` are the placements the snapshot holds, `skippedTypes` the
/// extractor's skippedGeometryCounts(). `extras` is what the GLB holds beside the
/// items; null for STL, which lists geometry only.
std::vector<Loss> unexportedContent(const sdk::X3DDocument &doc, const sdk::X3DExecutionContext &ctx,
                                    const std::vector<const sdk::RenderItem *> &items,
                                    const std::map<std::string, int> &skippedTypes,
                                    const sdk::GltfSceneExtras *extras,
                                    const sdk::GltfWriteReport &report);

} // namespace x3d::cli

#endif
