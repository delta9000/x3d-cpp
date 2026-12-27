// §21.2/§21.4: drain discrete KeyState events for the keyboard owner,
// then clear the queue. Navigation uses the separate held-key set.
#ifndef X3D_RUNTIME_KEY_DEVICE_SENSOR_SYSTEM_HPP
#define X3D_RUNTIME_KEY_DEVICE_SENSOR_SYSTEM_HPP

#include "X3DExecutionContext.hpp"
#include "NodeKind.hpp"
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
    if (!hasNodeKind(node, kKindKeyDeviceSensor)) return;
    auto *device = dynamic_cast<Device *>(node);
    if (!device || std::find(devices_.begin(), devices_.end(), device) != devices_.end()) return;
    devices_.push_back(device);
    if (!focusListener_) {
      focusListener_ = true;
      ctx.addFieldWriteListener(ctx.guardCallback(*this, [this, &ctx](const FieldAddress &a) {
        if (a.field != "enabled" && a.field != "set_enabled") return;
        auto *device = dynamic_cast<Device *>(a.node);
        if (!device || std::find(devices_.begin(), devices_.end(), device) == devices_.end()) return;
        if (device->getEnabled()) {
          owner_ = device;
          activateOwner_ = true;
          return;
        }
        if (owner_ == device) {
          owner_ = nullptr;
          activateOwner_ = false;
        }
        if (device->getIsActive()) ctx.postPhysicalEvent(device, "isActive", std::any(SFBool{false}));
        if (auto *text = dynamic_cast<x3d::nodes::StringSensor *>(device)) strings_[text].active = false;
      }));
    }
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    auto *device = dynamic_cast<Device *>(node);
    if (!device) return;
    std::erase(devices_, device);
    if (owner_ == device) {
      owner_ = nullptr;
      activateOwner_ = false;
    }
    strings_.erase(dynamic_cast<x3d::nodes::StringSensor *>(node));
  }

  void update(double, X3DExecutionContext &ctx) override {
    // §21.2 allows one active sensor. After the initial cascade, use its last
    // explicit enable or resolve multiple authored enabled defaults in scene
    // attachment order.
    if (!owner_ || !owner_->getEnabled()) {
      const auto first = std::find_if(devices_.begin(), devices_.end(),
                                     [](const auto *device) { return device->getEnabled(); });
      owner_ = first == devices_.end() ? nullptr : *first;
      activateOwner_ = false;
    }
    for (auto *device : devices_) {
      if (device == owner_ || !device->getEnabled()) continue;
      ctx.postPhysicalEvent(device, "enabled", std::any(SFBool{false}));
      if (device->getIsActive()) ctx.postPhysicalEvent(device, "isActive", std::any(SFBool{false}));
    }
    // The cascade accepts one isActive per timestamp. Seed the batch with
    // activation so a release or terminator can still supply its final value.
    std::optional<bool> isActive;
    if (activateOwner_) {
      activateOwner_ = false;
      if (!owner_->getIsActive()) isActive = true;
      if (auto *text = dynamic_cast<x3d::nodes::StringSensor *>(owner_)) strings_[text].active = true;
    }
    const auto &events = ctx.keys().events;
    if (events.empty() && !isActive) return;
    if (auto *key = dynamic_cast<x3d::nodes::KeySensor *>(owner_)) driveKeySensor(key, events, ctx, isActive);
    else if (auto *text = dynamic_cast<x3d::nodes::StringSensor *>(owner_)) driveStringSensor(text, events, ctx, isActive);
    ctx.keys().clearEvents();
  }

private:
  using Device = x3d::nodes::X3DKeyDeviceSensorNode;
  bool focusListener_ = false;
  Device *owner_ = nullptr;
  bool activateOwner_ = false;

  static void driveKeySensor(x3d::nodes::KeySensor *k,
                             const std::vector<KeyState::KeyEvent> &events,
                             X3DExecutionContext &ctx, std::optional<bool> isActive) {
    // Coalesce to one net event per output field per tick: a field reached by
    // several events this timestamp must produce a single (last-wins) event so
    // the field value and its ROUTE consumers agree (§4.4.8.3 one-event-per-
    // field-per-timestamp). Posting per-event would fan out only the first value.
    std::optional<std::string> keyPress, keyRelease;
    std::optional<int> actionPress, actionRelease;
    std::optional<bool> shift, control, alt;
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
                         X3DExecutionContext &ctx, std::optional<bool> isActive) {
    auto &st = strings_[s];
    // Coalesce to one net event per field per tick (see driveKeySensor): the
    // accumulator absorbs every char/deletion in order, but enteredText/finalText/
    // isActive each emit at most once with the final value.
    std::optional<std::string> finalText;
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

  std::vector<Device *> devices_;
  std::unordered_map<x3d::nodes::StringSensor *, StringState> strings_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_KEY_DEVICE_SENSOR_SYSTEM_HPP
