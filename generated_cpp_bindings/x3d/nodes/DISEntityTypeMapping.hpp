#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DInfoNode.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFInt32;
using x3d::core::X3DVersion;

/**
 * @class DISEntityTypeMapping
 * @brief DISEntityTypeMapping provides a best-match mapping from DIS ESPDU
 * entity type information to a specific X3D model, thus providing a visual and
 * behavioral representation that best matches the entity type.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/dis.html#DISEntityTypeMapping
 */
class DISEntityTypeMapping : public virtual X3DInfoNode,
                             public virtual X3DUrlObject {
public:
  DISEntityTypeMapping() noexcept;

  ~DISEntityTypeMapping();

  static SFInt32 getDefaultCategory();

  static SFInt32 getDefaultCountry();

  static SFInt32 getDefaultDomain();

  static SFInt32 getDefaultExtra();

  static SFInt32 getDefaultKind();

  static SFInt32 getDefaultSpecific();

  static SFInt32 getDefaultSubcategory();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "DIS"; }

  static int componentLevel() { return 2; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Integer enumerations value for main category that describes the
   * entity, semantics of each code varies according to domain.
   */
  const SFInt32 &getCategory() const { return _category; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCategoryUnchecked(const SFInt32 &value) { _category = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Integer enumerations value for country to which the design of the
   * entity or its design specification is attributed.
   */
  const SFInt32 &getCountry() const { return _country; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCountryUnchecked(const SFInt32 &value) { _country = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Integer enumerations value for domain in which the entity
   * operates: LAND, AIR, SURFACE, SUBSURFACE, SPACE or OTHER.
   */
  const SFInt32 &getDomain() const { return _domain; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setDomainUnchecked(const SFInt32 &value) { _domain = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Any extra information required to describe a particular entity.
   */
  const SFInt32 &getExtra() const { return _extra; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setExtraUnchecked(const SFInt32 &value) { _extra = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Integer enumerations value for whether entity is a PLATFORM,
   * MUNITION, LIFE_FORM, ENVIRONMENTAL, CULTURAL_FEATURE, SUPPLY, RADIO,
   * EXPENDABLE, SENSOR_EMITTER or OTHER.
   */
  const SFInt32 &getKind() const { return _kind; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setKindUnchecked(const SFInt32 &value) { _kind = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Specific information about an entity based on the subcategory
   * field.
   */
  const SFInt32 &getSpecific() const { return _specific; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSpecificUnchecked(const SFInt32 &value) { _specific = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Integer enumerations value for particular subcategory to which an
   * entity belongs based on the category field.
   */
  const SFInt32 &getSubcategory() const { return _subcategory; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSubcategoryUnchecked(const SFInt32 &value) { _subcategory = value; }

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
  static void checkRangesCategory(const SFInt32 &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesCountry(const SFInt32 &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesDomain(const SFInt32 &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesExtra(const SFInt32 &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesKind(const SFInt32 &value, const std::string &nodeType,
                              const std::string &defName,
                              std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSpecific(const SFInt32 &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSubcategory(const SFInt32 &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

private:
  SFInt32 _category;

  SFInt32 _country;

  SFInt32 _domain;

  SFInt32 _extra;

  SFInt32 _kind;

  SFInt32 _specific;

  SFInt32 _subcategory;
};

} // namespace x3d::nodes
