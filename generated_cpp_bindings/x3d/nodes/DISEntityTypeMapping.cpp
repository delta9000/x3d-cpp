#include "x3d/nodes/DISEntityTypeMapping.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

DISEntityTypeMapping::DISEntityTypeMapping() noexcept
    : _category{getDefaultCategory()}, _country{getDefaultCountry()},
      _domain{getDefaultDomain()}, _extra{getDefaultExtra()},
      _kind{getDefaultKind()}, _specific{getDefaultSpecific()},
      _subcategory{getDefaultSubcategory()} {}

DISEntityTypeMapping::~DISEntityTypeMapping() = default;

std::string DISEntityTypeMapping::getContainerFieldType() {
  return "containerFieldChoicesDISEntityTypeMapping";
}

SFInt32 DISEntityTypeMapping::getDefaultCategory() { return 0; }

SFInt32 DISEntityTypeMapping::getDefaultCountry() { return 0; }

SFInt32 DISEntityTypeMapping::getDefaultDomain() { return 0; }

SFInt32 DISEntityTypeMapping::getDefaultExtra() { return 0; }

SFInt32 DISEntityTypeMapping::getDefaultKind() { return 0; }

SFInt32 DISEntityTypeMapping::getDefaultSpecific() { return 0; }

SFInt32 DISEntityTypeMapping::getDefaultSubcategory() { return 0; }

std::string DISEntityTypeMapping::nodeTypeName() const {
  return "DISEntityTypeMapping";
}

std::string DISEntityTypeMapping::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion DISEntityTypeMapping::introducedIn() const {
  return X3DVersion{3, 2};
}

const FieldTable &DISEntityTypeMapping::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoRefresh", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityTypeMapping>(n)
                              .X3DUrlObject::getAutoRefresh());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n)
              .X3DUrlObject::setAutoRefreshUnchecked(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n)
                       .X3DUrlObject::getAutoRefresh(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "autoRefreshTimeLimit", X3DFieldType::SFTime, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityTypeMapping>(n)
                              .X3DUrlObject::getAutoRefreshTimeLimit());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n)
              .X3DUrlObject::setAutoRefreshTimeLimitUnchecked(
                  std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n)
                       .X3DUrlObject::getAutoRefreshTimeLimit(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "category", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).getCategory());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).setCategoryUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).getCategory(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "country", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityTypeMapping>(n).getCountry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).setCountryUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).getCountry(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityTypeMapping>(n)
                              .X3DUrlObject::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).X3DUrlObject::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n)
                       .X3DUrlObject::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "domain", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityTypeMapping>(n).getDomain());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).setDomainUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).getDomain(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "extra", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityTypeMapping>(n).getExtra());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).setExtraUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).getExtra(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "kind", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DISEntityTypeMapping>(n).getKind());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).setKindUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).getKind(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "load", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).X3DUrlObject::getLoad());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).X3DUrlObject::setLoad(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const DISEntityTypeMapping>(n).X3DUrlObject::getLoad(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const DISEntityTypeMapping>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "specific", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).getSpecific());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).setSpecificUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).getSpecific(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "subcategory", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).getSubcategory());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).setSubcategoryUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).getSubcategory(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "url", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).X3DUrlObject::getUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).X3DUrlObject::setUrl(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const DISEntityTypeMapping>(n).X3DUrlObject::getUrl(),
              &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DISEntityTypeMapping>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DISEntityTypeMapping>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DISEntityTypeMapping>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void DISEntityTypeMapping::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void DISEntityTypeMapping::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  X3DUrlObject::checkRangesAutoRefresh(X3DUrlObject::getAutoRefresh(),
                                       nodeTypeName(), getDEF(), out);

  X3DUrlObject::checkRangesAutoRefreshTimeLimit(
      X3DUrlObject::getAutoRefreshTimeLimit(), nodeTypeName(), getDEF(), out);

  checkRangesCategory(getCategory(), nodeTypeName(), getDEF(), out);

  checkRangesCountry(getCountry(), nodeTypeName(), getDEF(), out);

  checkRangesDomain(getDomain(), nodeTypeName(), getDEF(), out);

  checkRangesExtra(getExtra(), nodeTypeName(), getDEF(), out);

  checkRangesKind(getKind(), nodeTypeName(), getDEF(), out);

  checkRangesSpecific(getSpecific(), nodeTypeName(), getDEF(), out);

  checkRangesSubcategory(getSubcategory(), nodeTypeName(), getDEF(), out);
}

void DISEntityTypeMapping::checkRangesCategory(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "category",
        x3d::core::rangeDetail("category", value, "must be at least 0")});
  if (value > 255)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "category",
        x3d::core::rangeDetail("category", value, "must be at most 255")});
}

void DISEntityTypeMapping::checkRangesCountry(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "country",
        x3d::core::rangeDetail("country", value, "must be at least 0")});
  if (value > 65535)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "country",
        x3d::core::rangeDetail("country", value, "must be at most 65535")});
}

void DISEntityTypeMapping::checkRangesDomain(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "domain",
        x3d::core::rangeDetail("domain", value, "must be at least 0")});
  if (value > 255)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "domain",
        x3d::core::rangeDetail("domain", value, "must be at most 255")});
}

void DISEntityTypeMapping::checkRangesExtra(const SFInt32 &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "extra",
        x3d::core::rangeDetail("extra", value, "must be at least 0")});
  if (value > 255)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "extra",
        x3d::core::rangeDetail("extra", value, "must be at most 255")});
}

void DISEntityTypeMapping::checkRangesKind(const SFInt32 &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "kind",
        x3d::core::rangeDetail("kind", value, "must be at least 0")});
  if (value > 255)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "kind",
        x3d::core::rangeDetail("kind", value, "must be at most 255")});
}

void DISEntityTypeMapping::checkRangesSpecific(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "specific",
        x3d::core::rangeDetail("specific", value, "must be at least 0")});
  if (value > 255)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "specific",
        x3d::core::rangeDetail("specific", value, "must be at most 255")});
}

void DISEntityTypeMapping::checkRangesSubcategory(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "subcategory",
        x3d::core::rangeDetail("subcategory", value, "must be at least 0")});
  if (value > 255)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "subcategory",
        x3d::core::rangeDetail("subcategory", value, "must be at most 255")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createDISEntityTypeMapping() {
  return std::make_shared<DISEntityTypeMapping>();
}

static void cloneFields(const DISEntityTypeMapping &src,
                        DISEntityTypeMapping &dst, Remap &remap) {
  dst.X3DUrlObject::setAutoRefreshUnchecked(src.X3DUrlObject::getAutoRefresh());
  dst.X3DUrlObject::setAutoRefreshTimeLimitUnchecked(
      src.X3DUrlObject::getAutoRefreshTimeLimit());
  dst.setCategoryUnchecked(src.getCategory());
  dst.setCountryUnchecked(src.getCountry());
  dst.X3DUrlObject::setDescription(src.X3DUrlObject::getDescription());
  dst.setDomainUnchecked(src.getDomain());
  dst.setExtraUnchecked(src.getExtra());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setKindUnchecked(src.getKind());
  dst.X3DUrlObject::setLoad(src.X3DUrlObject::getLoad());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setSpecificUnchecked(src.getSpecific());
  dst.setSubcategoryUnchecked(src.getSubcategory());
  dst.X3DUrlObject::shareUrl(src);
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneDISEntityTypeMapping(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(DISEntityTypeMapping))
    return nullptr;
  auto dst = std::make_shared<DISEntityTypeMapping>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const DISEntityTypeMapping>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
