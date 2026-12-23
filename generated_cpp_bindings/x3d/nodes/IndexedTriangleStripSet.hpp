#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DComposedGeometryNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFInt32;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class IndexedTriangleStripSet
 * @brief IndexedTriangleStripSet is a geometry node containing a
 * Coordinate|CoordinateDouble node, and can also contain Color|ColorRGBA,
 * Normal and TextureCoordinate nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rendering.html#IndexedTriangleStripSet
 */
class IndexedTriangleStripSet : public virtual X3DComposedGeometryNode {
public:
  IndexedTriangleStripSet() noexcept;

  ~IndexedTriangleStripSet();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Rendering"; }

  static int componentLevel() { return 3; }

  /**
   * MFInt32; access: initializeOnly. Borrows the stored value.
   * @details index list specifies triangles by connecting Coordinate vertices
   * for each individual strip, separated by -1 sentinel values.
   */
  const MFInt32 &getIndex() const { return _index.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setIndexUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareIndex(const IndexedTriangleStripSet &source) {
    _index = source._index;
  }

  /**
   * MFInt32; access: inputOnly.
   * @details index list specifies triangles by connecting Coordinate vertices
   * for each individual strip, separated by -1 sentinel values. Dispatches to
   * the handler registered via setOnSet_indexHandler(); a no-op if none is set.
   */
  void onSet_index(const MFInt32 &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_indexHandler(std::function<void(const MFInt32 &)> handler);

  std::string nodeTypeName() const override;

  /**
   * Parent field used when an X3D-XML element omits containerField.
   */
  std::string defaultContainerField() const override;

  /**
   * Earliest X3D version that defines this node type (ADR-0077).
   */
  X3DVersion introducedIn() const override;

  /**
   * Own and inherited fields; the table lives for the lifetime of the program.
   */
  const FieldTable &fields() const override;

  void accept(NodeVisitor &visitor) const override;

  void validateRanges(std::vector<RangeDiagnostic> &out) const override;

protected:
  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesIndex(const MFInt32 &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

private:
  SharedField<MFInt32> _index;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFInt32 &)> _onSet_indexHandler;
};

} // namespace x3d::nodes
