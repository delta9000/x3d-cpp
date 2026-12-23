#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFNode;
using x3d::core::SFString;
using x3d::core::SFTime;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class X3DScriptNode
 * @brief Base type for scripting nodes (but not shader nodes).
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/scripting.html#X3DScriptNode
 */
class X3DScriptNode : public virtual X3DChildNode, public virtual X3DUrlObject {
public:
  X3DScriptNode() noexcept;

  virtual ~X3DScriptNode();

  static SFTime getDefaultAutoRefresh();

  static SFTime getDefaultAutoRefreshTimeLimit();

  static SFNode getDefaultIS();

  static SFBool getDefaultLoad();

  static SFNode getDefaultMetadata();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Scripting"; }

  static int componentLevel() { return 1; }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFTime &getAutoRefresh() const { return _autoRefresh; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setAutoRefresh(const SFTime &value);

  void setAutoRefresh(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setAutoRefresh() for range validation.
   */

  void setAutoRefreshUnchecked(const SFTime &value);

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFTime &getAutoRefreshTimeLimit() const {
    return _autoRefreshTimeLimit;
  }

  /**
   * Access: inputOutput.
   * @details
   */
  void setAutoRefreshTimeLimit(const SFTime &value);

  void setAutoRefreshTimeLimit(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setAutoRefreshTimeLimit() for range validation.
   */

  void setAutoRefreshTimeLimitUnchecked(const SFTime &value);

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
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getIS() const { return _IS; }

  /**
   * @details Permitted X3D node types: "IS"
   */
  static const std::vector<std::string> &acceptableISNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setIS(const SFNode &value);

  void setIS(SFNode &&value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getLoad() const { return _load; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setLoad(const SFBool &value) { _load = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getMetadata() const { return _metadata; }

  /**
   * @details Permitted X3D node types: "X3DMetadataObject"
   */
  static const std::vector<std::string> &acceptableMetadataNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setMetadata(const SFNode &value);

  void setMetadata(SFNode &&value);

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFString &getUrl() const { return _url.get(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setUrl(const MFString &value);

  void setUrl(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareUrl(const X3DScriptNode &source) { _url = source._url; }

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
  static void checkRangesAutoRefresh(const SFTime &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesAutoRefreshTimeLimit(
      const SFTime &value, const std::string &nodeType,
      const std::string &defName, std::vector<RangeDiagnostic> &out);

private:
  static void validateAutoRefresh(const SFTime &value);

  static void validateAutoRefreshTimeLimit(const SFTime &value);

  SFTime _autoRefresh;

  SFTime _autoRefreshTimeLimit;

  SFString _description;

  SFNode _IS;

  SFBool _load;

  SFNode _metadata;

  SharedField<MFString> _url;
};

} // namespace x3d::nodes
