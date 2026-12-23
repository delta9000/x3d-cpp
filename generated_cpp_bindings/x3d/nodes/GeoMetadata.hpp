#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DInfoNode.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class GeoMetadata
 * @brief GeoMetadata includes a generic subset of metadata about the geographic
 * data.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geospatial.html#GeoMetadata
 */
class GeoMetadata : public virtual X3DInfoNode, public virtual X3DUrlObject {
public:
  GeoMetadata() noexcept;

  ~GeoMetadata();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Geospatial"; }

  static int componentLevel() { return 1; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details DEF list of all nodes that implement this data.
   */
  const MFNode &getData() const { return _data; }

  /**
   * @details Permitted X3D node types: "X3DNode"
   */
  static const std::vector<std::string> &acceptableDataNodeTypes();

  /**
   * Access: inputOutput.
   * @details DEF list of all nodes that implement this data.
   */
  void setData(const MFNode &value);

  void setData(MFNode &&value);

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details The summary string array contains a set of keyword/value pairs,
   * with each keyword and its subsequent value contained in separate strings.
   */
  const MFString &getSummary() const { return _summary.get(); }

  /**
   * Access: inputOutput.
   * @details The summary string array contains a set of keyword/value pairs,
   * with each keyword and its subsequent value contained in separate strings.
   */
  void setSummary(const MFString &value);

  void setSummary(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareSummary(const GeoMetadata &source) { _summary = source._summary; }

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

private:
  MFNode _data;

  SharedField<MFString> _summary;
};

} // namespace x3d::nodes
