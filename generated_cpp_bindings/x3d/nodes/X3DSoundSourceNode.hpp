#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundNode.hpp"
#include "x3d/nodes/X3DTimeDependentNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::X3DVersion;

/**
 * @class X3DSoundSourceNode
 * @brief Nodes implementing X3DSoundSourceNode provide signal inputs to the
 * audio graph.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#X3DSoundSourceNode
 */
class X3DSoundSourceNode : public virtual X3DTimeDependentNode,
                           public virtual X3DSoundNode {
public:
  X3DSoundSourceNode() noexcept;

  virtual ~X3DSoundSourceNode();

  static SFBool getDefaultEnabled();

  static SFFloat getDefaultGain();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Sound"; }

  static int componentLevel() { return 1; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getEnabled() const { return X3DSoundNode::getEnabled(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setEnabled(const SFBool &value) { X3DSoundNode::setEnabled(value); }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getGain() const { return _gain; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setGain(const SFFloat &value) { _gain = value; }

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
  SFFloat _gain;
};

} // namespace x3d::nodes
