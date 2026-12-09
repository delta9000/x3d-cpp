// §21.4.1/§21.4.2: drain discrete KeyState events for enabled keyboard sensors,
// then clear the queue. Navigation uses the separate held-key set.
#ifndef X3D_RUNTIME_KEY_DEVICE_SENSOR_SYSTEM_HPP
#define X3D_RUNTIME_KEY_DEVICE_SENSOR_SYSTEM_HPP

#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/KeySensor.hpp"
#include "x3d/nodes/StringSensor.hpp"

#include <any>
#include <algorithm>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

class KeyDeviceSensorSystem : public System {
public:
  ~KeyDeviceSensorSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    // attach can run twice for a node (a context re-attach); enroll it once.
    const auto enroll = [](auto &list, auto *sensor) {
      if (std::find(list.begin(), list.end(), sensor) == list.end()) list.push_back(sensor);
    };
    if (auto *k = dynamic_cast<x3d::nodes::KeySensor *>(node)) enroll(keySensors_, k);
    else if (auto *s = dynamic_cast<x3d::nodes::StringSensor *>(node)) enroll(stringSensors_, s);
    else return;
    // §21.2: "Only one key device sensor may be active at a time"; when one is
    // enabled, "any other key device sensor which may be active will be sent
    // an enabled event with value `FALSE`".
    if (!focusListener_) {
      focusListener_ = true;
      ctx.addFieldWriteListener(ctx.guardCallback(*this, [this, &ctx](const FieldAddress &a) {
        if (a.field != "enabled" && a.field != "set_enabled") return;
        if (!isKeyDevice(a.node)) return;
        const bool enabled = enabledOf(a.node);
        // §21.2: enabling "causes the isActive field of the key device sensor
        // to be set to TRUE", before any key is typed; a sensor that loses
        // enabled is no longer the active one.
        if (enabled != isActiveOf(a.node))
          ctx.postPhysicalEvent(a.node, "isActive", std::any(SFBool{enabled}));
        if (auto *s = dynamic_cast<x3d::nodes::StringSensor *>(a.node))
          strings_[s].active = enabled;
        if (!enabled) return;
        for (X3DNode *other : devices())
          if (other != a.node && enabledOf(other))
            ctx.postPhysicalEvent(other, "enabled", std::any(SFBool{false}));
      }));
    }
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    keySensors_.erase(std::remove(keySensors_.begin(), keySensors_.end(), node), keySensors_.end());
    stringSensors_.erase(std::remove(stringSensors_.begin(), stringSensors_.end(), node), stringSensors_.end());
    strings_.erase(dynamic_cast<x3d::nodes::StringSensor *>(node));
  }

  void update(double now, X3DExecutionContext &ctx) override {
    (void)now;
    const auto &events = ctx.keyState().events;
    if (events.empty()) return;
    for (auto *k : keySensors_)
      if (k->getEnabled()) driveKeySensor(k, events, ctx);
    for (auto *s : stringSensors_)
      if (s->getEnabled()) driveStringSensor(s, events, ctx);
    ctx.clearKeyEvents();
  }

private:
  bool focusListener_ = false;
  std::vector<X3DNode *> devices() const {
    std::vector<X3DNode *> all(keySensors_.begin(), keySensors_.end());
    all.insert(all.end(), stringSensors_.begin(), stringSensors_.end());
    return all;
  }
  bool isKeyDevice(const X3DNode *n) const {
    for (X3DNode *d : devices()) if (d == n) return true;
    return false;
  }
  static bool isActiveOf(const X3DNode *n) {
    if (auto *k = dynamic_cast<const x3d::nodes::KeySensor *>(n)) return k->getIsActive();
    if (auto *s = dynamic_cast<const x3d::nodes::StringSensor *>(n)) return s->getIsActive();
    return false;
  }
  static bool enabledOf(const X3DNode *n) {
    if (auto *k = dynamic_cast<const x3d::nodes::KeySensor *>(n)) return k->getEnabled();
    if (auto *s = dynamic_cast<const x3d::nodes::StringSensor *>(n)) return s->getEnabled();
    return false;
  }

  static void driveKeySensor(x3d::nodes::KeySensor *k,
                             const std::vector<KeyState::KeyEvent> &events,
                             X3DExecutionContext &ctx) {
    // Coalesce to one net event per output field per tick: a field reached by
    // several events this timestamp must produce a single (last-wins) event so
    // the field value and its ROUTE consumers agree (§4.4.8.3 one-event-per-
    // field-per-timestamp). Posting per-event would fan out only the first value.
    std::optional<std::string> keyPress, keyRelease;
    std::optional<int> actionPress, actionRelease;
    std::optional<bool> shift, control, alt, isActive;
    for (const auto &e : events) {
      isActive = e.down;
      if (!e.character.empty()) (e.down ? keyPress : keyRelease) = e.character;
      if (e.actionKey != 0) (e.down ? actionPress : actionRelease) = e.actionKey;
      if (e.modifier == 1) shift = e.down;
      else if (e.modifier == 2) control = e.down;
      else if (e.modifier == 3) alt = e.down;
    }
    if (keyPress) ctx.postPhysicalEvent(k, "keyPress", std::any(SFString{*keyPress}));
    if (keyRelease) ctx.postPhysicalEvent(k, "keyRelease", std::any(SFString{*keyRelease}));
    if (actionPress) ctx.postPhysicalEvent(k, "actionKeyPress", std::any(SFInt32{*actionPress}));
    if (actionRelease) ctx.postPhysicalEvent(k, "actionKeyRelease", std::any(SFInt32{*actionRelease}));
    if (shift) ctx.postPhysicalEvent(k, "shiftKey", std::any(SFBool{*shift}));
    if (control) ctx.postPhysicalEvent(k, "controlKey", std::any(SFBool{*control}));
    if (alt) ctx.postPhysicalEvent(k, "altKey", std::any(SFBool{*alt}));
    if (isActive) ctx.postPhysicalEvent(k, "isActive", std::any(SFBool{*isActive}));
  }

  void driveStringSensor(x3d::nodes::StringSensor *s,
                         const std::vector<KeyState::KeyEvent> &events,
                         X3DExecutionContext &ctx) {
    auto &st = strings_[s];
    // Coalesce to one net event per field per tick (see driveKeySensor): the
    // accumulator absorbs every char/deletion in order, but enteredText/finalText/
    // isActive each emit at most once with the final value.
    std::optional<std::string> finalText;
    std::optional<bool> isActive;
    bool textChanged = false;
    for (const auto &e : events) {
      if (!e.down) continue; // typing happens on press
      if (e.terminator) {
        finalText = st.text;  // §21.4.2 finalText = current enteredText
        isActive = false;
        st.text.clear();      // reset; no enteredText event
        st.active = false;
        textChanged = false;  // the reset is silent
        continue;
      }
      if (e.deletion) {
        if (s->getDeletionAllowed() && !st.text.empty()) {
          // §21.4.2 deletes one UTF-8 character, not one byte.
          while (!st.text.empty()) {
            const auto byte = static_cast<unsigned char>(st.text.back());
            st.text.pop_back();
            if ((byte & 0xC0) != 0x80) break;
          }
          textChanged = true;
        }
        continue; // deletionAllowed=`FALSE` -> ignored
      }
      if (e.character.empty()) continue; // non-text key (e.g. modifier) -> no effect
      if (!st.active) {
        st.active = true;
        isActive = true; // typing begins
      }
      st.text += e.character;
      textChanged = true;
    }
    if (finalText) {
      ctx.postPhysicalEvent(s, "finalText", std::any(SFString{*finalText}));
      // §21.4.2 resets the stored output field without an enteredText event.
      s->emitEnteredText(SFString{});
    }
    if (isActive) ctx.postPhysicalEvent(s, "isActive", std::any(SFBool{*isActive}));
    if (textChanged) ctx.postPhysicalEvent(s, "enteredText", std::any(SFString{st.text}));
  }

  struct StringState {
    std::string text;
    bool active = false;
  };

  std::vector<x3d::nodes::KeySensor *> keySensors_;
  std::vector<x3d::nodes::StringSensor *> stringSensors_;
  std::unordered_map<x3d::nodes::StringSensor *, StringState> strings_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_KEY_DEVICE_SENSOR_SYSTEM_HPP
