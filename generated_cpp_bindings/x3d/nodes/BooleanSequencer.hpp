#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSequencerNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFBool;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class BooleanSequencer
 * @brief BooleanSequencer generates periodic discrete Boolean values.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/eventUtilities.html#BooleanSequencer
 */
class BooleanSequencer : public virtual X3DSequencerNode {
public:
  BooleanSequencer() noexcept;

  ~BooleanSequencer();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "EventUtilities"; }

  static int componentLevel() { return 1; }

  /**
   * MFBool; access: inputOutput. Borrows the stored value.
   * @details Output values for linear sequencing, each corresponding to an
   * input-fraction value in the key array.
   */
  const MFBool &getKeyValue() const { return _keyValue.get(); }

  /**
   * Access: inputOutput.
   * @details Output values for linear sequencing, each corresponding to an
   * input-fraction value in the key array.
   */
  void setKeyValue(const MFBool &value);

  void setKeyValue(MFBool &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareKeyValue(const BooleanSequencer &source) {
    _keyValue = source._keyValue;
  }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details Single intermittent output value determined by current key time
   * and corresponding keyValue entry.
   */
  const SFBool &getValue_changed() const { return _value_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Single intermittent output value determined by current key time
   * and corresponding keyValue entry.
   */
  void emitValue_changed(const SFBool &value) { _value_changed = value; }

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
  SharedField<MFBool> _keyValue;

  SFBool _value_changed;
};

} // namespace x3d::nodes
