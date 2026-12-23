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
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class IndexedFaceSet
 * @brief IndexedFaceSet defines polygons using index lists corresponding to
 * vertex coordinates.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geometry3D.html#IndexedFaceSet
 */
class IndexedFaceSet : public virtual X3DComposedGeometryNode {
public:
  IndexedFaceSet() noexcept;

  ~IndexedFaceSet();

  static SFBool getDefaultConvex();

  static SFFloat getDefaultCreaseAngle();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Geometry3D"; }

  static int componentLevel() { return 2; }

  /**
   * MFInt32; access: initializeOnly. Borrows the stored value.
   * @details colorIndex values define the order in which Color|ColorRGBA values
   * are applied to polygons (or vertices), interspersed by -1 if
   * colorlPerVertex=true.
   */
  const MFInt32 &getColorIndex() const { return _colorIndex.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setColorIndexUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareColorIndex(const IndexedFaceSet &source) {
    _colorIndex = source._colorIndex;
  }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details The convex field is a hint to renderers whether all polygons in a
   * shape are convex (true), or possibly concave (false).
   */
  const SFBool &getConvex() const { return _convex; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setConvexUnchecked(const SFBool &value) { _convex = value; }

  /**
   * MFInt32; access: initializeOnly. Borrows the stored value.
   * @details coordIndex indices provide the order in which coordinates are
   * applied to construct each polygon face.
   */
  const MFInt32 &getCoordIndex() const { return _coordIndex.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCoordIndexUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareCoordIndex(const IndexedFaceSet &source) {
    _coordIndex = source._coordIndex;
  }

  /**
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details creaseAngle defines angle (in radians) for determining whether
   * adjacent polygons are drawn with sharp edges or smooth shading.
   */
  const SFFloat &getCreaseAngle() const { return _creaseAngle; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCreaseAngleUnchecked(const SFFloat &value) { _creaseAngle = value; }

  /**
   * MFInt32; access: initializeOnly. Borrows the stored value.
   * @details normalIndex values define the order in which normal vectors are
   * applied to polygons (or vertices), interspersed by -1 if
   * normalPerVertex=true.
   */
  const MFInt32 &getNormalIndex() const { return _normalIndex.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setNormalIndexUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareNormalIndex(const IndexedFaceSet &source) {
    _normalIndex = source._normalIndex;
  }

  /**
   * MFInt32; access: inputOnly.
   * @details colorIndex values define the order in which Color|ColorRGBA values
   * are applied to polygons (or vertices), interspersed by -1 if
   * colorlPerVertex=true. Dispatches to the handler registered via
   * setOnSet_colorIndexHandler(); a no-op if none is set.
   */
  void onSet_colorIndex(const MFInt32 &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_colorIndexHandler(std::function<void(const MFInt32 &)> handler);

  /**
   * MFInt32; access: inputOnly.
   * @details coordIndex indices provide the order in which coordinates are
   * applied to construct each polygon face. Dispatches to the handler
   * registered via setOnSet_coordIndexHandler(); a no-op if none is set.
   */
  void onSet_coordIndex(const MFInt32 &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_coordIndexHandler(std::function<void(const MFInt32 &)> handler);

  /**
   * MFInt32; access: inputOnly.
   * @details normalIndex values define the order in which normal vectors are
   * applied to polygons (or vertices), interspersed by -1 if
   * normalPerVertex=true. Dispatches to the handler registered via
   * setOnSet_normalIndexHandler(); a no-op if none is set.
   */
  void onSet_normalIndex(const MFInt32 &value);

  /**
   * Replaces the prior event callback.
   */
  void
  setOnSet_normalIndexHandler(std::function<void(const MFInt32 &)> handler);

  /**
   * MFInt32; access: inputOnly.
   * @details List of texture-coordinate indices mapping attached texture to
   * corresponding coordinates. Dispatches to the handler registered via
   * setOnSet_texCoordIndexHandler(); a no-op if none is set.
   */
  void onSet_texCoordIndex(const MFInt32 &value);

  /**
   * Replaces the prior event callback.
   */
  void
  setOnSet_texCoordIndexHandler(std::function<void(const MFInt32 &)> handler);

  /**
   * MFInt32; access: initializeOnly. Borrows the stored value.
   * @details List of texture-coordinate indices mapping attached texture to
   * corresponding coordinates.
   */
  const MFInt32 &getTexCoordIndex() const { return _texCoordIndex.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setTexCoordIndexUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareTexCoordIndex(const IndexedFaceSet &source) {
    _texCoordIndex = source._texCoordIndex;
  }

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
  static void checkRangesColorIndex(const MFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesCoordIndex(const MFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesCreaseAngle(const SFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesNormalIndex(const MFInt32 &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesTexCoordIndex(const MFInt32 &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out);

private:
  SharedField<MFInt32> _colorIndex;

  SFBool _convex;

  SharedField<MFInt32> _coordIndex;

  SFFloat _creaseAngle;

  SharedField<MFInt32> _normalIndex;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFInt32 &)> _onSet_colorIndexHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFInt32 &)> _onSet_coordIndexHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFInt32 &)> _onSet_normalIndexHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFInt32 &)> _onSet_texCoordIndexHandler;

  SharedField<MFInt32> _texCoordIndex;
};

} // namespace x3d::nodes
