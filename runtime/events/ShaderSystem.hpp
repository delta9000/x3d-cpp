// ShaderSystem.hpp — §31 shader selection outputs (isSelected / isValid) and
// activate handling. The program a renderer binds is assembled by the
// extractor uses the selection from this System so the scene sees the events
// §31.3.2 defines, and so ROUTEs and Scripts can react to them:
//   * isValid: emitted for each evaluated supported candidate when first
//     evaluated, when its validity changes, and after every activate `TRUE`.
//     A candidate whose part url is still Pending emits nothing until it
//     resolves (the System retries each tick).
//   * isSelected: `TRUE` when a shader becomes the selection of at least one
//     Appearance, `FALSE` when it stops being selected anywhere or is first
//     skipped because its language is unsupported (§31.2.2.3).
//   * Annex I GLSL parts are staged after source or part-list edits. The
//     executable is linked on initial availability and on activate TRUE.
//   * A host verdict of pending is asked for again on each tick.
//   * A §9.3.2 autoRefresh of any url node (UrlRefreshSystem) re-evaluates,
//     so a refreshed part's source is fetched and validated again.
// ShaderExtract.hpp declares the selection API. ShaderOptions.hpp defines the host callbacks.
#ifndef X3D_RUNTIME_SHADER_SYSTEM_HPP
#define X3D_RUNTIME_SHADER_SYSTEM_HPP

#include "OrderedNodeMap.hpp"
#include "X3DExecutionContext.hpp"
#include "NodeKind.hpp"
#include "X3DSystem.hpp"
#include "UrlRefreshSystem.hpp"
#include "ShaderExtract.hpp"
#include "ShaderOptions.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/ComposedShader.hpp"
#include "x3d/nodes/ShaderPart.hpp"
#include "x3d/nodes/ShaderProgram.hpp"
#include "x3d/nodes/X3DShaderNode.hpp"

#include <algorithm>
#include <any>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include "CoreTypes.hpp"

namespace x3d::runtime {


class ShaderSystem : public System {
public:
  explicit ShaderSystem(extract::ShaderOptions options = {})
      : options_(std::move(options)) {}
  ~ShaderSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (!hasNodeKind(node, kKindShaderAttachment)) return;
    if (const auto *appearance = dynamic_cast<x3d::nodes::Appearance *>(node)) {
      appearances_.try_emplace(node);
      if (!appearance->getShaders().empty()) dirty_ = true;
      static constexpr std::string_view appearanceFields[]{"shaders"};
      listen(node, ctx, appearanceFields);
    } else if (auto *shader = dynamic_cast<x3d::nodes::X3DShaderNode *>(node)) {
      if (auto *composed = dynamic_cast<x3d::nodes::ComposedShader *>(node)) {
        composed_.try_emplace(composed);
        dirty_ = true;
      }
      shader->setOnActivateHandler(
          ctx.guardCallback(*this, [this, node](const SFBool &v) {
            if (!v) return;
            if (const auto *composed = dynamic_cast<const x3d::nodes::ComposedShader *>(node)) {
              auto &state = composed_[composed];
              state.linkRequested = true;
              state.explicitLink = true;
              for (const auto &part : composed->getParts()) stages_.erase(part.get());
            } else {
              forced_.insert(node);
            }
            dirty_ = true;
          }));
      static constexpr std::string_view shaderFields[]{"parts", "programs", "url", "load"};
      listen(node, ctx, shaderFields);
    } else if (dynamic_cast<x3d::nodes::ShaderPart *>(node) ||
               dynamic_cast<x3d::nodes::ShaderProgram *>(node)) {
      static constexpr std::string_view stageFields[]{"url", "load", "sourceCode", "type"};
      listen(node, ctx, stageFields);
    }
  }

  void detach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (auto *shader = dynamic_cast<x3d::nodes::X3DShaderNode *>(node))
      shader->setOnActivateHandler({});
    if (const auto *composed = dynamic_cast<const x3d::nodes::ComposedShader *>(node))
      composed_.erase(composed);
    stages_.erase(node);
    if (const auto *appearance = dynamic_cast<const x3d::nodes::Appearance *>(node);
        appearances_.erase(node) && !appearance->getShaders().empty())
      dirty_ = true;
    if (std::size_t{lastSelected_.erase(node)} | lastValid_.erase(node) | lastUnsupported_.erase(node))
      dirty_ = true;
    forced_.erase(node);
    ctx.removeFieldWriteListeners(node);
  }

  inline void update(double now, X3DExecutionContext &ctx) override;
  inline extract::ShaderSelection select(const X3DNode *appearance,
                                         const X3DExecutionContext &ctx);
  struct PartLoad {
    extract::shader_detail::SourceState source;
    bool compiled;
    std::uint64_t refreshGeneration;
  };
  /// Compile and link every program again on the next update, for a host whose
  /// compiler changed. A ComposedShader keeps its program until the verdict.
  void revalidate() {
    for (auto &[shader, state] : composed_) state.linkRequested = state.recheck = true;
    stages_.clear();
    dirty_ = true;
  }
  std::optional<PartLoad> partLoad(const X3DNode *part) const {
    if (!options_.compiler) return std::nullopt;
    const auto entry = stages_.find(part);
    if (entry == stages_.end()) return std::nullopt;
    const auto &stage = entry->second;
    return PartLoad{stage.sourceStatus, stage.status == extract::shader_detail::SourceState::Ready,
                    stage.refreshGeneration};
  }

private:
  void listen(X3DNode *node, X3DExecutionContext &ctx,
              std::span<const std::string_view> fields) {
    ctx.addNodeFieldWriteListener(
        node, ctx.guardCallback(*this, [this, fields](const FieldAddress &a) {
          if (std::find(fields.begin(), fields.end(), a.field) == fields.end()) return;
          stages_.erase(a.node);
          dirty_ = true;
        }));
  }

  struct StagedPart {
    extract::ShaderStageDesc stage;
    extract::shader_detail::SourceState sourceStatus = extract::shader_detail::SourceState::Failed;
    extract::shader_detail::SourceState status = extract::shader_detail::SourceState::Failed;
    std::string error;
    std::size_t nextUrl = 0;
    std::uint64_t tick = 0;
    std::uint64_t refreshGeneration = 0;
  };

  struct ComposedProgram {
    std::optional<extract::ShaderProgramDesc> linked;
    extract::ShaderValidation lastLink;
    bool linkRequested = true;
    bool explicitLink = false;
    bool reportLink = false;
    bool recheck = false; // revalidate(): a failure also drops `linked`
  };

  inline const StagedPart &stageFor(const x3d::nodes::ShaderPart &part, const X3DExecutionContext &ctx);
  inline bool selectComposed(const x3d::nodes::ComposedShader &shader,
                             const X3DExecutionContext &ctx,
                             extract::ShaderCandidate &candidate, extract::ShaderProgramDesc &program);

  extract::ShaderOptions options_;
  OrderedNodeMap<X3DNode, std::monostate> appearances_;
  OrderedNodeMap<const x3d::nodes::ComposedShader, ComposedProgram> composed_;
  std::unordered_map<const X3DNode *, StagedPart> stages_;
  OrderedNodeMap<const X3DNode, bool> lastSelected_;
  std::unordered_map<const X3DNode *, bool> lastValid_;
  std::unordered_set<const X3DNode *> lastUnsupported_;
  std::unordered_set<const X3DNode *> forced_; // activate `TRUE` since last update
  bool dirty_ = true;
  bool retry_ = false; // a candidate's url was Pending
  std::uint64_t refreshRevision_ = 0; // UrlRefreshSystem::revision() last seen
};

inline const ShaderSystem::StagedPart &ShaderSystem::stageFor(const x3d::nodes::ShaderPart &part,
                                                              const X3DExecutionContext &ctx) {
  using extract::shader_detail::SourceState;
  const auto tick = ctx.tickGeneration();
  const auto *refresh = ctx.findSystem<UrlRefreshSystem>();
  const auto refreshGeneration = refresh ? refresh->generation(&part) : 0;
  auto [entry, inserted] = stages_.try_emplace(&part);
  auto &stage = entry->second;
  const bool restart = inserted || stage.refreshGeneration != refreshGeneration;
  if (restart || (stage.status == SourceState::Pending && stage.tick != tick)) {
    if (restart) stage = StagedPart{};
    stage.tick = tick;
    stage.refreshGeneration = refreshGeneration;
    if (const auto type = extract::shader_detail::stageOf(part.getType())) {
      stage.stage.stage = *type;
      const extract::RefreshScope refreshing(refreshTickOf(ctx, &part));
      stage.status = extract::shader_detail::resolveStageSource(
          part, part.getSourceCode(), options_, stage.stage, stage.nextUrl, stage.error);
      stage.sourceStatus = stage.status == SourceState::Failed && !stage.error.empty()
          ? SourceState::Ready : stage.status;
    } else {
      stage.error = "unknown part type '" + part.getType() + "'";
    }
  }
  retry_ |= stage.status == SourceState::Pending;
  return stage;
}

inline bool ShaderSystem::selectComposed(const x3d::nodes::ComposedShader &shader,
                                         const X3DExecutionContext &ctx,
                                         extract::ShaderCandidate &candidate,
                                         extract::ShaderProgramDesc &program) {
  using extract::shader_detail::SourceState;
  auto &state = composed_[&shader];
  if (state.linkRequested) {
    extract::ShaderProgramDesc replacement;
    replacement.language = "GLSL";
    bool pending = false;
    std::string failure;
    for (const auto &object : shader.getParts()) {
      const auto *part = dynamic_cast<const x3d::nodes::ShaderPart *>(object.get());
      if (!part || !extract::shader_detail::hasStageSource(*part)) continue;
      const auto &stage = stageFor(*part, ctx);
      if (stage.status == SourceState::Ready) replacement.stages.push_back(stage.stage);
      else if (stage.status == SourceState::Pending) pending = true;
      else if (failure.empty()) failure = stage.error.empty() ? "part source unavailable" : stage.error;
    }
    extract::ShaderValidation link;
    if (!failure.empty()) link.error = std::move(failure);
    else if (pending) link.pending = true;
    else if (replacement.stages.empty()) link.error = "no parts";
    else {
      extract::shader_detail::appendFields(shader, &ctx.authorFields(), replacement.fields);
      link = options_.validator ? options_.validator(replacement)
                                : extract::structuralShaderValidation(replacement);
    }
    if (link.pending) {
      candidate.pending = true;
    } else {
      state.linkRequested = false;
      state.reportLink = std::exchange(state.explicitLink, false);
      state.lastLink = std::move(link);
      const bool recheck = std::exchange(state.recheck, false);
      if (state.lastLink.valid) {
        replacement.fields.clear();  // values are live, independent of link lifetime
        state.linked = std::move(replacement);
      } else if (recheck) {
        state.linked.reset();
      }
    }
  }
  candidate.valid = state.lastLink.valid;
  candidate.error = state.lastLink.error;
  if (!state.linked) return false;
  program = *state.linked;
  extract::shader_detail::appendFields(shader, &ctx.authorFields(), program.fields);
  return true;
}

inline extract::ShaderSelection ShaderSystem::select(const X3DNode *appearance,
                                                       const X3DExecutionContext &ctx) {
  return extract::selectShader(appearance, &ctx.authorFields(), options_,
      [&](const auto &shader, auto &candidate, auto &program) {
        return selectComposed(shader, ctx, candidate, program);
      },
      [&](const X3DNode &part) { return refreshTickOf(ctx, &part); });
}

inline void ShaderSystem::update(double, X3DExecutionContext &ctx) {
  if (const auto *refresh = ctx.findSystem<UrlRefreshSystem>();
      refresh && refresh->revision() != refreshRevision_) {
    refreshRevision_ = refresh->revision();
    dirty_ = true;
  }
  if (!dirty_ && !retry_) return;
  dirty_ = false;
  retry_ = false;

  // Download and compile edits independently of link requests and selection.
  for (const auto &[shader, state] : composed_) {
    if (!extract::isSupportedShaderLanguage(shader->getLanguage())) continue;
    for (const auto &object : shader->getParts())
      if (const auto *part = dynamic_cast<const x3d::nodes::ShaderPart *>(object.get());
          part && extract::shader_detail::hasStageSource(*part))
        stageFor(*part, ctx);
  }

  // Aggregate shared shaders once, in appearance and candidate order.
  struct Result {
    std::optional<bool> valid;
    bool selected = false;
    bool unsupported = false;
  };
  OrderedNodeMap<const X3DNode, Result> results;
  for (const auto &[app, _] : appearances_) {
    const extract::ShaderSelection sel = select(app, ctx);
    for (const auto &c : sel.candidates) {
      auto &result = results[c.node];
      if (!c.languageSupported) result.unsupported = true;
      if (!c.supported) continue;
      if (c.pending) {
        retry_ = true;
        continue;
      }
      result.valid = result.valid.value_or(false) || c.valid;
    }
    if (sel.selected) results[sel.selected].selected = true;
  }

  auto post = [&](const X3DNode *n, const char *field, bool v) {
    ctx.postOutputEvent(const_cast<X3DNode *>(n), field, std::any(SFBool{v}));
  };
  for (const auto &[node, result] : results) {
    if (!result.valid) continue;
    const bool v = *result.valid;
    auto it = lastValid_.find(node);
    auto state = composed_.find(dynamic_cast<const x3d::nodes::ComposedShader *>(node));
    const bool explicitLink = state != composed_.end() && std::exchange(state->second.reportLink, false);
    if (it == lastValid_.end() || it->second != v || explicitLink || forced_.count(node)) {
      lastValid_[node] = v;
      post(node, "isValid", v);
    }
  }
  for (auto &[node, was] : lastSelected_) {
    auto it = results.find(node);
    if (was && (it == results.end() || !it->second.selected)) {
      was = false;
      post(node, "isSelected", false);
      if (it != results.end() && it->second.unsupported) lastUnsupported_.insert(node);
    }
  }
  std::unordered_set<const X3DNode *> unsupported;
  for (const auto &[node, result] : results) {
    if (!result.unsupported) continue;
    unsupported.insert(node);
    if (!lastUnsupported_.contains(node)) post(node, "isSelected", false);
  }
  lastUnsupported_ = std::move(unsupported);
  for (const auto &[node, result] : results) {
    if (!result.selected) continue;
    bool &was = lastSelected_[node];
    if (!was) {
      was = true;
      post(node, "isSelected", true);
    }
  }
  forced_.clear();
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SHADER_SYSTEM_HPP
