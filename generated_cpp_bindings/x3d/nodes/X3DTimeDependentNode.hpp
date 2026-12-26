#pragma once

#include "x3d/core/X3DFieldStorage.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>
#include <utility>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFString;
using x3d::core::SFTime;
using x3d::core::X3DVersion;

/**
 * @class X3DTimeDependentNode
 * @brief Base type from which all time-dependent nodes are derived.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/time.html#X3DTimeDependentNode
 */
class X3DTimeDependentNode : public virtual X3DChildNode,
                             protected virtual detail::DescriptionStorage,
                             protected virtual detail::IsActiveStorage {
public:
  X3DTimeDependentNode() noexcept;

  virtual ~X3DTimeDependentNode();

  static SFTime getDefaultPauseTime();

  static SFTime getDefaultResumeTime();

  static SFTime getDefaultStartTime();

  static SFTime getDefaultStopTime();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Time"; }

  static int componentLevel() { return 1; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFString &getDescription() const { return _description; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setDescription(const SFString &value);

  void setDescription(SFString &&value);

  /**
   * SFTime; access: outputOnly. Borrows the stored value.
   * @details
   */
  const SFTime &getElapsedTime() const { return _elapsedTime; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details
   */
  void emitElapsedTime(const SFTime &value) { _elapsedTime = value; }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getIsActive() const { return _isActive; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details
   */
  void emitIsActive(const SFBool &value) { _isActive = value; }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getIsPaused() const { return _isPaused; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details
   */
  void emitIsPaused(const SFBool &value) { _isPaused = value; }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFTime &getPauseTime() const { return _pauseTime; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setPauseTime(const SFTime &value) { _pauseTime = value; }

  void setPauseTime(SFTime &&value) { _pauseTime = std::move(value); }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFTime &getResumeTime() const { return _resumeTime; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setResumeTime(const SFTime &value) { _resumeTime = value; }

  void setResumeTime(SFTime &&value) { _resumeTime = std::move(value); }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFTime &getStartTime() const { return _startTime; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setStartTime(const SFTime &value) { _startTime = value; }

  void setStartTime(SFTime &&value) { _startTime = std::move(value); }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFTime &getStopTime() const { return _stopTime; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setStopTime(const SFTime &value) { _stopTime = value; }

  void setStopTime(SFTime &&value) { _stopTime = std::move(value); }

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
  SFTime _elapsedTime;

  SFBool _isPaused;

  SFTime _pauseTime;

  SFTime _resumeTime;

  SFTime _startTime;

  SFTime _stopTime;
};

} // namespace x3d::nodes
