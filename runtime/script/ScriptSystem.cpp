#include "ScriptSystem.hpp"

#include "FieldValueIO.hpp"
#include "InlineExpand.hpp"
#include "X3DSceneBridge.hpp"

namespace x3d::runtime {
namespace {

// A field value for a one-line message, or nothing for a type whose values can
// be long to write out.
std::string shortText(X3DFieldType type, const std::any &value) {
  constexpr std::size_t kMost = 60;
  if (!value.has_value() || type == X3DFieldType::SFNode || type == X3DFieldType::SFImage || codec::isMF(type)) return {};
  std::string text;
  try {
    text = codec::formatValue(type, value);
  } catch (const std::bad_alloc &) {
    throw;
  } catch (const std::exception &) {
    return {};
  }
  std::ranges::replace_if(text, [](unsigned char c) { return c < 0x20; }, ' ');
  if (text.size() <= kMost) return text;
  std::size_t end = kMost;
  while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end; // whole UTF-8 characters
  return text.substr(0, end) + "...";
}

} // namespace

ModelCapabilities ScriptSystem::sceneCapabilitiesFor(const X3DNode *script,
                                                    const X3DExecutionContext &ctx) const {
  if (!scene_) return {};
  const auto owner = ctx.sceneNodeRef(script);
  const auto &scope = inline_detail::containingScene(*scene_, owner);
  return {scope.sourceProfile, scope.sourceVersion, scope.sourceComponents};
}

std::size_t ScriptSystem::attachTo(const std::shared_ptr<ScriptSystem> &system, Scene &scene,
                                   X3DExecutionContext &ctx) {
  // Collect first: an initialize() may add or remove nodes, which a walk in
  // progress must not see.
  std::vector<std::shared_ptr<X3DNode>> found;
  detail::forEachLiveNode(scene, ctx, [&](X3DNode *n) {
    if (dynamic_cast<const x3d::nodes::Script *>(n))
      if (auto owned = ctx.sceneNodeRef(n)) found.push_back(std::move(owned));
  });
  ctx.addScriptSystem(system);
  for (const auto &node : found)
    if (ctx.sceneNodeRef(node.get()) == node) system->attach(node.get(), ctx);
  // §29.2.3: the events initialize() sends have timestamps less than any other
  // event of the Script, so they are delivered now, in a cascade of their own
  // stamped just before now() (the first tick may come at now() itself), and
  // not in the first tick's, where an event of that tick to the same field
  // would be dropped as a second event in one timestamp.
  if (!found.empty()) {
    ctx.processBeforeNow([&] { system->runEventsProcessed(ctx); });
  }
  return found.size();
}

void ScriptSystem::runPrepareEvents(double now, X3DExecutionContext &ctx) {
  // Reset receivers once per host tick, even across repeated cascade passes.
  // §29.2.5 independently limits prepareEvents to once per timestamp.
  const std::uint64_t gen = ctx.tickGeneration();
  if (havePrepared_ && gen == preparedGen_) return;
  havePrepared_ = true;
  preparedGen_ = gen;
  IterationGuard guard(*this);
  for (std::size_t i = 0; i < scripts_.size(); ++i) {
    const std::size_t index = walkIndex(i);
    Entry &e = *scripts_[index];
    if (e.handle == kInvalidScriptHandle) continue;
    e.receivedEventThisTick = false; // clear the per-tick receiver flag
    if (e.lastPrepareTime == now) continue;
    if (outOfTime()) {
      stopAt(index);
      continue;
    }
    e.lastPrepareTime = now;
    runScript(e, [&] { e.engine->prepareEvents(e.handle, now); });
  }
}

void ScriptSystem::runEventsProcessed(X3DExecutionContext &ctx) {
  // Outputs of one Script's eventsProcessed() can deliver events to another
  // Script in the same cascade; that Script's deferred inputs are flushed and
  // its eventsProcessed() runs in a further pass, at the same timestamp. Each
  // Script's eventsProcessed() runs at most once per tick, which bounds the
  // passes by the number of Scripts.
  IterationGuard guard(*this);
  std::unordered_set<const Entry *> processed;
  for (std::size_t pass = 0; pass <= scripts_.size(); ++pass) {
    bool ran = false;
    for (std::size_t i = 0; i < scripts_.size(); ++i) {
      const std::size_t index = walkIndex(i);
      Entry &e = *scripts_[index];
      if (e.handle == kInvalidScriptHandle) continue;
      // Flush deferred (lazy / mustEvaluate=FALSE) inputs.
      if (runDeferred(e, index)) ran = true;
      if (e.handle == kInvalidScriptHandle) continue;
      if (!e.deferred.empty() && !overTime(e)) ran = true; // handled in the next pass
      if (e.receivedEventThisTick && !processed.contains(&e)) {
        if (outOfTime() || (overTime(e) && !e.deferred.empty())) {
          if (outOfTime()) stopAt(index);
          e.owesProcessed = true;
          carry(e);
        } else {
          processed.insert(&e);
          runLastProcessed(e);
          if (e.deferred.empty()) e.carried = e.owesProcessed = false;
          ran = true;
        }
      }
      e.receivedEventThisTick = false; // at most once per cascade
    }
    ctx.process(); // drain any events eventsProcessed()/the flush produced
    if (!ran || outOfTime()) break;
  }
  for (std::size_t i = 0; i < scripts_.size(); ++i) {
    scripts_[i]->sai.clearSelfPosts();
    if (!scripts_[i]->deferred.empty() && (outOfTime() || overTime(*scripts_[i]))) carry(*scripts_[i]);
  }
}

bool ScriptSystem::outOfTime() const {
  auto limit = tickBudget_;
  if (limit.count() <= 0) return false;
  if (ticks_ == 0) // the Scripts of a new session start
    for (const auto &engine : engines_) {
      if (engine->callBudget().count() <= 0) return false;
      limit = std::max(limit, engine->callBudget());
    }
  auto taken = spent_;
  if (calls_ > 0) taken += std::chrono::steady_clock::now() - callsStart_;
  return taken >= limit;
}

std::size_t ScriptSystem::walkIndex(std::size_t i) const { return (first_ + i) % scripts_.size(); }

void ScriptSystem::stopAt(std::size_t index) {
  if (!stopped_) stopped_ = index;
  if (std::exchange(lateLogged_, true)) return;
  scripts_[index]->sai.print("Scripts used their " + std::to_string(tickBudget_.count()) +
                             " ms of this tick; the rest runs in the next ones\n");
}

bool ScriptSystem::overTime(const Entry &e) const {
  if (!e.engine || e.eventTick != ticks_) return false;
  const auto limit = e.engine->callBudget();
  return limit.count() > 0 && e.eventTime >= limit;
}

void ScriptSystem::noteOverTime(Entry &e) {
  if (std::exchange(e.overTimeLogged, true)) return;
  e.sai.print("event functions used " + std::to_string(e.engine->callBudget().count()) +
              " ms of one tick; the other events wait for the next\n");
}

void ScriptSystem::onUnsent(X3DNode *node, const FieldInfo &info, const std::any &value) {
  auto *script = dynamic_cast<x3d::nodes::Script *>(node);
  Entry *e = script ? entryFor(script) : nullptr;
  if (!e || e->unsentLogged.contains(info.x3dName)) return;
  const bool kept = info.access == AccessType::InputOutput;
  if (kept && !e->sai.ownPost(info.x3dName, info.type, value)) return; // sent to the Script
  // An engine stores a new inputOutput value before it posts the event, and
  // posts none for the value the field already has.
  const std::any current = !kept && info.get ? info.get(*node) : std::any{};
  if (current.has_value() && SaiContext::sameValue(info.type, current, value)) return;
  e->unsentLogged.insert(info.x3dName);
  const auto lost = shortText(info.type, value), sent = shortText(info.type, current);
  e->sai.printError(info.x3dName + (lost.empty() ? ": a later value" : ": the later value " + lost) +
                    (kept ? " is stored but goes to no ROUTE" : " is dropped") +
                    ", because a field sends one event per timestamp and this one" +
                    (sent.empty() ? " had its event" : " sent " + sent) +
                    ". Keep the value in a variable and assign the field once, in eventsProcessed(). "
                    "Not reported again for this field\n");
}

void ScriptSystem::runEvent(Entry &e, const std::string &name, const std::any &value, X3DFieldType type,
                            double timestamp) {
  if (std::exchange(e.eventTick, ticks_) != ticks_) e.eventTime = {};
  // `e` can be erased by its own call unless a walk is in progress.
  const IterationGuard guard(*this);
  const struct Timed {
    Entry &e;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    ~Timed() { e.eventTime += std::chrono::steady_clock::now() - start; }
  } timed{e};
  runScript(e, [&] { e.engine->invoke(e.handle, name, value, type, timestamp); });
}

// Run the inputs waiting for `e`, in arrival order, while there is time.
// Returns whether any ran.
bool ScriptSystem::runDeferred(Entry &e, std::size_t index) {
  // Take the batch first: a handler can defer further events to this script.
  auto batch = std::exchange(e.deferred, {});
  for (std::size_t i = 0; i < batch.size(); ++i) {
    if (e.handle == kInvalidScriptHandle) return true; // retired mid-flush
    if (outOfTime() || overTime(e)) {
      e.deferred.insert(e.deferred.begin(), std::make_move_iterator(batch.begin() + static_cast<std::ptrdiff_t>(i)),
                        std::make_move_iterator(batch.end()));
      if (outOfTime()) stopAt(index);
      else noteOverTime(e);
      return i > 0;
    }
    auto &ev = batch[i];
    if (!ev.updateField.empty()) {
      e.engine->updateField(e.handle, ev.updateField, ev.value, ev.type);
      if (e.handle == kInvalidScriptHandle) return true;
    }
    runEvent(e, ev.eventName, ev.value, ev.type, ev.timestamp);
    e.receivedEventThisTick = true;
    e.lastEventTimestamp = ev.timestamp;
  }
  return !batch.empty();
}

void ScriptSystem::runLastProcessed(Entry &e) {
  runScript(e, [&] { e.engine->eventsProcessed(e.handle, e.lastEventTimestamp); });
}

// Keep what waits for `e` until the next tick.
void ScriptSystem::carry(Entry &e) {
  e.carried = carrying_ = true;
  if (e.deferred.size() <= kMaxCarried) return;
  e.deferred.erase(e.deferred.begin(), e.deferred.end() - static_cast<std::ptrdiff_t>(kMaxCarried));
  if (!std::exchange(e.dropped, true))
    e.sai.print("events dropped: more than " + std::to_string(kMaxCarried) + " wait for this Script\n");
}

// A program from the network can arrive after the events a world sends as it
// opens. The last event of each field waits for it; the others are out of date.
void ScriptSystem::awaitProgram(Entry &e, DeferredEvent event) {
  if (!e.pendingFetch) return;
  std::erase_if(e.deferred, [&](const DeferredEvent &old) { return old.eventName == event.eventName; });
  e.deferred.push_back(std::move(event));
  carry(e);
}

// A new tick has its full time, and what the last one left goes first.
void ScriptSystem::startTick() {
  ++ticks_;
  spent_ = {};
  first_ = std::exchange(stopped_, std::nullopt).value_or(0);
  if (!std::exchange(carrying_, false)) return;
  IterationGuard guard(*this);
  for (std::size_t i = 0; i < scripts_.size(); ++i) {
    const std::size_t index = walkIndex(i);
    Entry &e = *scripts_[index];
    if (!e.carried) continue;
    if (e.pendingFetch && e.handle == kInvalidScriptHandle) {
      carrying_ = true;
      continue;
    }
    if (e.handle != kInvalidScriptHandle) runDeferred(e, index);
    if (e.handle != kInvalidScriptHandle && e.deferred.empty() && !outOfTime()) {
      e.owesProcessed = e.receivedEventThisTick = false;
      runLastProcessed(e);
    }
    if (e.handle == kInvalidScriptHandle) {
      e.deferred.clear();
      e.owesProcessed = false;
    }
    e.carried = !e.deferred.empty() || e.owesProcessed || e.receivedEventThisTick;
    if (!e.carried) continue;
    e.owesProcessed = true;
    carrying_ = true;
    if (outOfTime()) stopAt(index);
  }
}

std::vector<ScriptSyntaxError> scriptSyntaxErrors(const Scene &scene, ScriptEngine &engine) {
  std::vector<ScriptSyntaxError> errors;
  detail::forEachNode(scene, [&](X3DNode *n) {
    auto *script = dynamic_cast<x3d::nodes::Script *>(n);
    if (!script) return;
    const std::string name =
        script->getDEF().empty() ? std::string("Script") : "Script '" + script->getDEF() + "'";
    auto check = [&](const std::string &program, const std::string &where) {
      if (!engine.acceptsSource(program)) return;
      const std::string error = engine.syntaxError(program);
      if (error.empty()) return;
      const auto line = script->sourceLine();
      errors.push_back({name + where + ": " + error +
                            (line ? " (line " + std::to_string(line) + ")" : std::string()), line});
    };
    if (!script->getSourceCode().empty()) {
      check(script->getSourceCode(), "");
      return;
    }
    const auto &url = script->getUrl();
    for (std::size_t i = 0; i < url.size(); ++i)
      if (isInlineScriptUrl(url[i]))
        check(url[i].substr(url[i].find(':') + 1), " url[" + std::to_string(i) + "]");
  });
  return errors;
}

} // namespace x3d::runtime
