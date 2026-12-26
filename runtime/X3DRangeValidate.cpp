#include "X3DRangeValidate.hpp"

#include "UnitConversion.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <numbers>

namespace x3d::runtime {

namespace range_detail {

std::optional<x3d::core::SFVec4f> orthoFieldOfView4(
    const x3d::nodes::OrthoViewpoint &node) {
  const auto &v = node.getFieldOfView();
  if (v.size() != 4) return std::nullopt;
  return x3d::core::SFVec4f{v[0], v[1], v[2], v[3]};
}

void add(const x3d::nodes::X3DNode &node, const std::string &field,
         const std::string &code, const std::string &detail,
         std::vector<x3d::core::RangeDiagnostic> &out) {
  out.push_back({node.nodeTypeName(), node.getDEF(), field, code + ": " + detail});
}

std::optional<x3d::core::RangeDiagnostic> spotAngleIssue(
    const x3d::nodes::SpotLight &node, std::string_view field, float value, double radiansPerUnit) {
  const auto radians = static_cast<float>(value * radiansPerUnit);
  if (radians > 0.0f && radians <= std::numbers::pi_v<float> / 2.0f) return std::nullopt;
  return x3d::core::RangeDiagnostic{node.nodeTypeName(), node.getDEF(), std::string(field),
      "SPOT_LIGHT_ANGLE: expected an angle above zero and at most pi/2"};
}

namespace {

/// The generated bounds on angles are in radians. Check the authored angles of
/// `node` again after conversion, in place of the warnings from `firstWarning`
/// on that compared the raw values.
void recheckAuthoredAngles(const nodes::X3DNode &node, const auto &angleScaleOf,
                           std::vector<core::RangeDiagnostic> &out, std::size_t firstWarning) {
  const auto type = node.nodeTypeName();
  core::SFNode converted;
  std::unordered_set<std::string_view> angles;
  for (const auto &field : node.fields()) {
    if (!field.get || !field.set ||
        (field.type != core::X3DFieldType::SFFloat && field.type != core::X3DFieldType::MFFloat) ||
        unit_detail::dimension(type, field.x3dName).angle != 1)
      continue;
    const double scale = angleScaleOf(field.x3dName.c_str());
    if (scale == 1.0) continue;
    if (!converted && !(converted = nodes::X3DNodeFactory::create(type))) return;
    auto value = field.get(node);
    unit_detail::convert<float>(value, scale);
    field.set(*converted, value);
    angles.insert(field.x3dName);
  }
  if (!converted) return;
  converted->setDEF(node.getDEF());
  std::erase_if(out, [&, index = std::size_t{0}](const auto &warning) mutable {
    return index++ >= firstWarning && angles.contains(warning.fieldName);
  });
  std::vector<core::RangeDiagnostic> issues;
  converted->validateRanges(issues);
  for (auto &issue : issues) {
    if (!angles.contains(issue.fieldName)) continue;
    issue.detail += " (radians)";
    out.push_back(std::move(issue));
  }
}

} // namespace

void collect(Walk &walk, const nodes::X3DNode &root, std::vector<core::RangeDiagnostic> &out,
             const core::SFNode &rootOwner,
             const AuthoredScalarFields *authored, double angleScale) {
  if (!walk.seen.insert(&root).second)
    return;
  const auto visit = [&](const x3d::nodes::X3DNode &node, const core::SFNode &owner) {
    const auto firstWarning = out.size();
    node.validateRanges(out);
    const auto angleScaleOf = [&](const char *field) {
      return angleScale != 1.0 && authored && authored->contains(owner, field) ? angleScale : 1.0;
    };
    if (angleScale != 1.0 && authored) recheckAuthoredAngles(node, angleScaleOf, out, firstWarning);
    validateSpecial(walk.checks(node), out, firstWarning, angleScaleOf);
    for (auto i = firstWarning; i < out.size(); ++i) out[i].line = node.sourceLine();
    walk.children.clear();
    forEachChildNode(node, [&](const auto &, const core::SFNode &child) {
      // Only the root, or a node with a second owner, can be reached twice.
      walk.children.push_back({child, child.use_count() > 1 || child.get() == &root});
    });
    // Reverse onto the stack so diagnostics come out in depth-first field order.
    for (auto it = walk.children.rbegin(); it != walk.children.rend(); ++it)
      if (!it->shared || walk.seen.insert(it->node.get()).second)
        walk.stack.push_back(std::move(it->node));
  };
  visit(root, rootOwner);
  while (!walk.stack.empty()) {
    auto node = std::move(walk.stack.back());
    walk.stack.pop_back();
    visit(*node, node);
  }
}

} // namespace range_detail

void collectRangeWarnings(const x3d::nodes::X3DNode &node,
                          std::vector<x3d::core::RangeDiagnostic> &out) {
  range_detail::Walk walk;
  range_detail::collect(walk, node, out);
}

void collectRangeWarnings(const std::vector<std::shared_ptr<x3d::nodes::X3DNode>> &roots,
                          std::vector<x3d::core::RangeDiagnostic> &out,
                          const AuthoredScalarFields *authored,
                          double angleScale) {
  range_detail::Walk walk;
  for (const auto &root : roots)
    if (root)
      range_detail::collect(walk, *root, out, root, authored, angleScale);
}

std::vector<x3d::core::RangeDiagnostic> collectRangeWarnings(const x3d::nodes::X3DNode &root) {
  std::vector<x3d::core::RangeDiagnostic> out;
  collectRangeWarnings(root, out);
  return out;
}

} // namespace x3d::runtime
