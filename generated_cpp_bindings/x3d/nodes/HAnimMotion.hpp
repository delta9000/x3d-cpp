#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFBool;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFInt32;
using x3d::core::SFString;
using x3d::core::SFTime;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class HAnimMotion
 * @brief An HAnimMotion node supports discrete frame-by-frame playback for
 * HAnim motion data animation.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/hanim.html#HAnimMotion
 */
class HAnimMotion : public virtual X3DChildNode {
public:
  HAnimMotion() noexcept;

  ~HAnimMotion();

  /// An omitted endFrame follows the last available frame (ISO/IEC 19774-2
  /// §6.3).
  bool hasExplicitEndFrame() const { return _hasExplicitEndFrame; }
  /// Playback begins at startFrame if no frameIndex value has been supplied.
  bool hasExplicitFrameIndex() const { return _hasExplicitFrameIndex; }

  static SFBool getDefaultEnabled();

  static SFInt32 getDefaultEndFrame();

  static SFTime getDefaultFrameDuration();

  static SFInt32 getDefaultFrameIncrement();

  static SFInt32 getDefaultFrameIndex();

  static SFInt32 getDefaultLoa();

  static SFBool getDefaultLoop();

  static SFInt32 getDefaultStartFrame();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "motions"; }

  static std::string componentName() { return "HAnim"; }

  static int componentLevel() { return 3; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details list of number of channels for transformation, followed by
   * transformation type of each channel of data.
   */
  const SFString &getChannels() const { return _channels; }

  /**
   * Access: inputOutput.
   * @details list of number of channels for transformation, followed by
   * transformation type of each channel of data.
   */
  void setChannels(const SFString &value);

  void setChannels(SFString &&value);

  /**
   * MFBool; access: inputOutput. Borrows the stored value.
   * @details boolean values for each channel indicating whether enabled.
   */
  const MFBool &getChannelsEnabled() const { return _channelsEnabled.get(); }

  /**
   * Access: inputOutput.
   * @details boolean values for each channel indicating whether enabled.
   */
  void setChannelsEnabled(const MFBool &value);

  void setChannelsEnabled(MFBool &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareChannelsEnabled(const HAnimMotion &source) {
    _channelsEnabled = source._channelsEnabled;
  }

  /**
   * SFTime; access: outputOnly. Borrows the stored value.
   * @details cycleTime sends a time event at initial starting time and at
   * beginning of each new cycle.
   */
  const SFTime &getCycleTime() const { return _cycleTime; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details cycleTime sends a time event at initial starting time and at
   * beginning of each new cycle.
   */
  void emitCycleTime(const SFTime &value) { _cycleTime = value; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Author-provided prose that describes intended purpose of this
   * node.
   */
  const SFString &getDescription() const { return _description; }

  /**
   * Access: inputOutput.
   * @details Author-provided prose that describes intended purpose of this
   * node.
   */
  void setDescription(const SFString &value);

  void setDescription(SFString &&value);

  /**
   * SFTime; access: outputOnly. Borrows the stored value.
   * @details elapsedTime is computed elapsed time since the Motion object was
   * activated and running, counting all traversed frames (as if frameIndex
   * equaled 1) and multiplied by frameDuration, cumulative in seconds.
   */
  const SFTime &getElapsedTime() const { return _elapsedTime; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details elapsedTime is computed elapsed time since the Motion object was
   * activated and running, counting all traversed frames (as if frameIndex
   * equaled 1) and multiplied by frameDuration, cumulative in seconds.
   */
  void emitElapsedTime(const SFTime &value) { _elapsedTime = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Enables/disables node operation.
   */
  const SFBool &getEnabled() const { return _enabled; }

  /**
   * Access: inputOutput.
   * @details Enables/disables node operation.
   */
  void setEnabled(const SFBool &value) { _enabled = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details endFrame indicates final index of animated frame.
   */
  const SFInt32 &getEndFrame() const { return _endFrame; }

  /**
   * Access: inputOutput.
   * @details endFrame indicates final index of animated frame.
   */
  void setEndFrame(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setEndFrame() for range validation.
   */

  void setEndFrameUnchecked(const SFInt32 &value);

  /**
   * SFInt32; access: outputOnly. Borrows the stored value.
   * @details frameCount is computed at run time and indicates the total number
   * of frames present in the animation, equaling the number of sets of channel
   * data rows present in the values array.
   */
  const SFInt32 &getFrameCount() const { return _frameCount; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details frameCount is computed at run time and indicates the total number
   * of frames present in the animation, equaling the number of sets of channel
   * data rows present in the values array.
   */
  void emitFrameCount(const SFInt32 &value);

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details frameDuration specifies the duration of each frame in seconds.
   */
  const SFTime &getFrameDuration() const { return _frameDuration; }

  /**
   * Access: inputOutput.
   * @details frameDuration specifies the duration of each frame in seconds.
   */
  void setFrameDuration(const SFTime &value);

  void setFrameDuration(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setFrameDuration() for range validation.
   */

  void setFrameDurationUnchecked(const SFTime &value);

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details frameIncrement field controls whether playback direction is
   * forwards or backwards, and also whether frames are skipped (for example,
   * subsampled replay).
   */
  const SFInt32 &getFrameIncrement() const { return _frameIncrement; }

  /**
   * Access: inputOutput.
   * @details frameIncrement field controls whether playback direction is
   * forwards or backwards, and also whether frames are skipped (for example,
   * subsampled replay).
   */
  void setFrameIncrement(const SFInt32 &value) { _frameIncrement = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details frameIndex indicates index of current frame.
   */
  const SFInt32 &getFrameIndex() const { return _frameIndex; }

  /**
   * Access: inputOutput.
   * @details frameIndex indicates index of current frame.
   */
  void setFrameIndex(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setFrameIndex() for range validation.
   */

  void setFrameIndexUnchecked(const SFInt32 &value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details joints field lists names of joints that raw motion data is to be
   * applied to.
   */
  const SFString &getJoints() const { return _joints; }

  /**
   * Access: inputOutput.
   * @details joints field lists names of joints that raw motion data is to be
   * applied to.
   */
  void setJoints(const SFString &value);

  void setJoints(SFString &&value);

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Level Of Articulation 0.
   */
  const SFInt32 &getLoa() const { return _loa; }

  /**
   * Access: inputOutput.
   * @details Level Of Articulation 0.
   */
  void setLoa(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setLoa() for range validation.
   */

  void setLoaUnchecked(const SFInt32 &value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Repeat indefinitely when loop=true, repeat only once when
   * loop=false.
   */
  const SFBool &getLoop() const { return _loop; }

  /**
   * Access: inputOutput.
   * @details Repeat indefinitely when loop=true, repeat only once when
   * loop=false.
   */
  void setLoop(const SFBool &value) { _loop = value; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Unique name attribute must be defined so that HAnimMotion node can
   * be identified at run time for animation purposes.
   */
  const SFString &getName() const { return _name; }

  /**
   * Access: inputOutput.
   * @details Unique name attribute must be defined so that HAnimMotion node can
   * be identified at run time for animation purposes.
   */
  void setName(const SFString &value);

  void setName(SFString &&value);

  /**
   * SFBool; access: inputOnly.
   * @details Send next output value in values array, using/updating various
   * frame values as appropriate. Dispatches to the handler registered via
   * setOnNextHandler(); a no-op if none is set.
   */
  void onNext(const SFBool &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnNextHandler(std::function<void(const SFBool &)> handler);

  /**
   * SFBool; access: inputOnly.
   * @details Send previous output value in values array, using/updating various
   * frame values as appropriate. Dispatches to the handler registered via
   * setOnPreviousHandler(); a no-op if none is set.
   */
  void onPrevious(const SFBool &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnPreviousHandler(std::function<void(const SFBool &)> handler);

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details startFrame indicates initial index of animated frame.
   */
  const SFInt32 &getStartFrame() const { return _startFrame; }

  /**
   * Access: inputOutput.
   * @details startFrame indicates initial index of animated frame.
   */
  void setStartFrame(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setStartFrame() for range validation.
   */

  void setStartFrameUnchecked(const SFInt32 &value);

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details values field contains all transformation values, ordered first by
   * frame, then by joint, and then by transformation Sets of floats in the
   * values array matching the order listed in joints and channels fields.
   */
  const MFFloat &getValues() const { return _values.get(); }

  /**
   * Access: inputOutput.
   * @details values field contains all transformation values, ordered first by
   * frame, then by joint, and then by transformation Sets of floats in the
   * values array matching the order listed in joints and channels fields.
   */
  void setValues(const MFFloat &value);

  void setValues(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareValues(const HAnimMotion &source) { _values = source._values; }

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
  static void checkRangesEndFrame(const SFInt32 &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesFrameDuration(const SFTime &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesFrameIndex(const SFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesLoa(const SFInt32 &value, const std::string &nodeType,
                             const std::string &defName,
                             std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesStartFrame(const SFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

private:
  bool _hasExplicitEndFrame{false};
  bool _hasExplicitFrameIndex{false};

  static void validateEndFrame(const SFInt32 &value);

  static void validateFrameDuration(const SFTime &value);

  static void validateFrameIndex(const SFInt32 &value);

  static void validateLoa(const SFInt32 &value);

  static void validateStartFrame(const SFInt32 &value);

  SFString _channels;

  SharedField<MFBool> _channelsEnabled;

  SFTime _cycleTime;

  SFString _description;

  SFTime _elapsedTime;

  SFBool _enabled;

  SFInt32 _endFrame;

  SFInt32 _frameCount;

  SFTime _frameDuration;

  SFInt32 _frameIncrement;

  SFInt32 _frameIndex;

  SFString _joints;

  SFInt32 _loa;

  SFBool _loop;

  SFString _name;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFBool &)> _onNextHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFBool &)> _onPreviousHandler;

  SFInt32 _startFrame;

  SharedField<MFFloat> _values;
};

} // namespace x3d::nodes
