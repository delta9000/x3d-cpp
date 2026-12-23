#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::MFString;
using x3d::core::SharedField;

/**
 * @class X3DUrlOutputObject
 * @brief X3DUrlOutputObject indicates that a node publish data on the local
 * file system or to a network address.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/networking.html#X3DUrlOutputObject
 */
class X3DUrlOutputObject {
public:
  X3DUrlOutputObject() noexcept;

  virtual ~X3DUrlOutputObject();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Networking"; }

  static int componentLevel() { return 4; }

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
  void shareUrl(const X3DUrlOutputObject &source) { _url = source._url; }

private:
  SharedField<MFString> _url;
};

} // namespace x3d::nodes
