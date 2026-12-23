#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::PeriodicWaveTypeChoices;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class PeriodicWave
 * @brief PeriodicWave defines a periodic waveform that can be used to shape the
 * output of an Oscillator.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#PeriodicWave
 */
class PeriodicWave : public virtual X3DSoundNode {
public:
  PeriodicWave() noexcept;

  ~PeriodicWave();

  static PeriodicWaveTypeChoices getDefaultType();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "periodicWave"; }

  static std::string componentName() { return "Sound"; }

  static int componentLevel() { return 2; }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details imaginary coefficients for defining a waveform.
   */
  const MFFloat &getOptionsImag() const { return _optionsImag.get(); }

  /**
   * Access: inputOutput.
   * @details imaginary coefficients for defining a waveform.
   */
  void setOptionsImag(const MFFloat &value);

  void setOptionsImag(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareOptionsImag(const PeriodicWave &source) {
    _optionsImag = source._optionsImag;
  }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details real coefficients for defining a waveform.
   */
  const MFFloat &getOptionsReal() const { return _optionsReal.get(); }

  /**
   * Access: inputOutput.
   * @details real coefficients for defining a waveform.
   */
  void setOptionsReal(const MFFloat &value);

  void setOptionsReal(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareOptionsReal(const PeriodicWave &source) {
    _optionsReal = source._optionsReal;
  }

  /**
   * PeriodicWaveTypeChoices; access: inputOutput. Borrows the stored value.
   * @details The type field specifies shape of waveform to play, which can be
   * one of several provided values or else 'custom' to indicate that real and
   * imaginary coefficient arrays define a custom waveform.
   */
  const PeriodicWaveTypeChoices &getType() const { return _type; }

  /**
   * Access: inputOutput.
   * @details The type field specifies shape of waveform to play, which can be
   * one of several provided values or else 'custom' to indicate that real and
   * imaginary coefficient arrays define a custom waveform.
   */
  void setType(const PeriodicWaveTypeChoices &value) { _type = value; }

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
  SharedField<MFFloat> _optionsImag;

  SharedField<MFFloat> _optionsReal;

  PeriodicWaveTypeChoices _type{PeriodicWaveTypeChoices::SQUARE};
};

} // namespace x3d::nodes
