#include "X3DRangeValidate.hpp"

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
