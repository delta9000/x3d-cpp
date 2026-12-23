#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <functional>
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class X3DSequencerNode
 * @brief Base type from which all Sequencers are derived.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/eventUtilities.html#X3DSequencerNode
 */
class X3DSequencerNode : public virtual X3DChildNode {
public:
  X3DSequencerNode() noexcept;

  virtual ~X3DSequencerNode();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "EventUtilities"; }

  static int componentLevel() { return 1; }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFFloat &getKey() const { return _key.get(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setKey(const MFFloat &value);

  void setKey(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareKey(const X3DSequencerNode &source) { _key = source._key; }

  /**
   * SFBool; access: inputOnly.
   * @details
   *          Dispatches to the handler registered via setOnNextHandler();
   *          a no-op if none is set.
   */
  void onNext(const SFBool &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnNextHandler(std::function<void(const SFBool &)> handler);

  /**
   * SFBool; access: inputOnly.
   * @details
   *          Dispatches to the handler registered via setOnPreviousHandler();
   *          a no-op if none is set.
   */
  void onPrevious(const SFBool &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnPreviousHandler(std::function<void(const SFBool &)> handler);

  /**
   * SFFloat; access: inputOnly.
   * @details
   *          Dispatches to the handler registered via
   * setOnSet_fractionHandler(); a no-op if none is set.
   */
  void onSet_fraction(const SFFloat &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_fractionHandler(std::function<void(const SFFloat &)> handler);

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
  SharedField<MFFloat> _key;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFBool &)> _onNextHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFBool &)> _onPreviousHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFFloat &)> _onSet_fractionHandler;
};

} // namespace x3d::nodes
