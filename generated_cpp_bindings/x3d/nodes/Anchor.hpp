#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class Anchor
 * @brief Anchor is a Grouping node that can contain most nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/networking.html#Anchor
 */
class Anchor : public virtual X3DGroupingNode, public virtual X3DUrlObject {
public:
  Anchor() noexcept;

  ~Anchor();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Networking"; }

  static int componentLevel() { return 2; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details If provided, parameter tells the X3D player where to to redirect
   * the loaded url.
   */
  const MFString &getParameter() const { return _parameter.get(); }

  /**
   * Access: inputOutput.
   * @details If provided, parameter tells the X3D player where to to redirect
   * the loaded url.
   */
  void setParameter(const MFString &value);

  void setParameter(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareParameter(const Anchor &source) { _parameter = source._parameter; }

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
  SharedField<MFString> _parameter;
};

} // namespace x3d::nodes
