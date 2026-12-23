#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DInfoNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::SFString;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class WorldInfo
 * @brief WorldInfo contains a title and simple persistent metadata information
 * about an X3D scene. This node is strictly for documentation purposes and has
 * no effect on the visual appearance or behaviour of the world.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/core.html#WorldInfo
 */
class WorldInfo : public virtual X3DInfoNode {
public:
  WorldInfo() noexcept;

  ~WorldInfo();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Core"; }

  static int componentLevel() { return 1; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Additional information about this model.
   */
  const MFString &getInfo() const { return _info.get(); }

  /**
   * Access: inputOutput.
   * @details Additional information about this model.
   */
  void setInfo(const MFString &value);

  void setInfo(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareInfo(const WorldInfo &source) { _info = source._info; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details title of this world, placed in window title.
   */
  const SFString &getTitle() const { return _title; }

  /**
   * Access: inputOutput.
   * @details title of this world, placed in window title.
   */
  void setTitle(const SFString &value);

  void setTitle(SFString &&value);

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

private:
  SharedField<MFString> _info;

  SFString _title;
};

} // namespace x3d::nodes
