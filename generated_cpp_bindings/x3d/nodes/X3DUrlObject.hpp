#pragma once

#include "x3d/core/X3DFieldStorage.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::MFString;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFString;
using x3d::core::SFTime;
using x3d::core::SharedField;

/**
 * @class X3DUrlObject
 * @brief X3DUrlObject indicates that a node has content loaded from a Uniform
 * Resource Locator (URL) and can be tracked via a LoadSensor. Such child nodes
 * have containerField='children' to indicate their relationship to the parent
 * LoadSensor node.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/networking.html#X3DUrlObject
 */
class X3DUrlObject : protected virtual core::field_storage::DescriptionStorage {
public:
  X3DUrlObject() noexcept;

  virtual ~X3DUrlObject();

  static SFTime getDefaultAutoRefresh();

  static SFTime getDefaultAutoRefreshTimeLimit();

  static SFBool getDefaultLoad();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Networking"; }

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
  void shareUrl(const X3DUrlObject &source) { _url = source._url; }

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

  SFBool _load;

  SharedField<MFString> _url;
};

} // namespace x3d::nodes
