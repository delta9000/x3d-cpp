"""Key device sensors (ISO/IEC 19775-1 clause 21), read from the clause.

Each case is a Group of three key device sensors: the one under test, and two
more that start disabled, one of each type. Enabling any of them hands the
keyboard over (21.2), so the model follows all three: a key reaches every
enabled sensor, and an enabled event to one sends enabled FALSE to the others.

Inputs: at most one per tick, from tick 1: a key pressed or released
(x3d_scene_run's key-char, key-action and key-modifier actions), the string
terminator or deletion key (key-enter, key-delete), or an event to one of the
sensors. One input per tick keeps 4.4.8.3's insignificant order of
simultaneous events out of the predictions. A key is never pressed twice
without a release.
"""

from __future__ import annotations

import random

from .framework import ANY, MAY, NEVER, OPEN, Model, Prediction, Rule, Send, act, exact

CHARACTERS = ["a", "Z", "7", ".", ",", ";", "!", "?", "-", "_", "/", "é", "ß", "Ω", "界", "🙂",
              "SPACE"]
ACTIONS = list(range(1, 21))            # Table 21.2: F1-F12 1-12, HOME..RIGHT 13-20
MODIFIERS = {1: "shiftKey", 2: "controlKey", 3: "altKey"}

KEY_OUTPUTS = {"enabled": "SFBool", "isActive": "SFBool", "keyPress": "SFString",
               "keyRelease": "SFString", "actionKeyPress": "SFInt32",
               "actionKeyRelease": "SFInt32", "shiftKey": "SFBool", "controlKey": "SFBool",
               "altKey": "SFBool"}
STRING_OUTPUTS = {"enabled": "SFBool", "isActive": "SFBool", "enteredText": "SFString",
                  "finalText": "SFString"}


def character(token: str) -> str:
    return " " if token == "SPACE" else token


class KeyDeviceModel(Model):
    """Three key device sensors; `lineup` names them, the one under test first."""

    solo = True
    lineup: list[tuple[str, str]] = []      # (Sub, node type); Sub "" is the sensor tested
    p_string_keys = 0.2                     # share of inputs that are key-enter or key-delete

    rules = {
        "echo": Rule(
            "4.4.2.2", "An event to set_enabled is stored and sent on as an enabled event with "
            "the same value."),
        "store": Rule("21.3.1", "enabled and deletionAllowed hold the last value received."),
        "exclusive": Rule(
            "21.2", "Enabling a key device sensor sends enabled FALSE to every other enabled key "
            "device sensor, so only one is active at a time."),
        "enable-active": Rule(
            "21.2", "Enabling a disabled key device sensor sends isActive TRUE (finding "
            "KEYSENSOR-ENABLE-ACTIVATES).", "reading"),
        "disable-active": Rule(
            "21.2", "A key device sensor disabled while its isActive is TRUE sends isActive "
            "FALSE.", "reading"),
        "load-inactive": Rule(
            "21.2", "A sensor enabled in the file starts with isActive FALSE and sends nothing "
            "until an input; only an enabled event activates it before typing.", "reading"),
        "disabled": Rule(
            "21.4.1", "A disabled key device sensor does not track keyboard input or send "
            "events for it."),
        "re-enable": Rule(
            "21.2", "Whether enabling an enabled sensor sends isActive TRUE again is not "
            "stated.", "open"),
        "active-unknown": Rule(
            "21.2", "isActive on disabling a sensor whose isActive an open rule left unknown is "
            "not compared.", "open"),
        # KeySensor
        "key-press": Rule(
            "21.4.1", "Pressing a key that produces a character sends keyPress, a string of "
            "length 1 holding that character."),
        "key-release": Rule(
            "21.4.1", "Releasing it sends keyRelease with the same character."),
        "action-press": Rule(
            "21.4.1", "Pressing an action key sends actionKeyPress with its Table 21.2 value."),
        "action-release": Rule(
            "21.4.1", "Releasing an action key sends actionKeyRelease with its Table 21.2 value."),
        "modifier": Rule(
            "21.4.1", "Pressing shift, control or alt sends shiftKey, controlKey or altKey TRUE; "
            "releasing it sends FALSE."),
        "press-active": Rule("21.4.1", "A key press sends isActive TRUE."),
        "release-inactive": Rule("21.4.1", "A key release sends isActive FALSE."),
        "each-key": Rule(
            "21.4.1", "With another key held, a press still sends isActive TRUE and a release "
            "isActive FALSE: each key's press and release is reported.", "reading"),
        "modifier-active": Rule(
            "21.4.1", "Shift, control and alt are keys for isActive like any other.", "reading"),
        "held-across": Rule(
            "21.4.1", "The release of a key pressed while the sensor was disabled is not "
            "compared.", "open"),
        "string-keys": Rule(
            "21.4.2", "What a KeySensor sends for the string terminator and deletion keys, which "
            "the clause leaves to the browser, is not compared.", "open"),
        # StringSensor
        "entered": Rule(
            "21.4.2", "Pressing a key that produces a character appends it to the string and "
            "sends enteredText with the whole string."),
        "release-silent": Rule(
            "21.4.2", "A StringSensor sends nothing for a key release."),
        "non-character": Rule(
            "21.4.2", "A StringSensor sends nothing for an action or modifier key."),
        "begin": Rule(
            "21.4.2", "The first character of a string sends isActive TRUE."),
        "mid-string": Rule(
            "21.4.2", "Later characters of the same string send no isActive."),
        "final": Rule(
            "21.4.2", "The terminator sends finalText with the value of enteredText."),
        "final-reset": Rule(
            "21.4.2", "After finalText, enteredText is empty and no enteredText event is sent."),
        "terminate": Rule(
            "21.4.2", "Terminating a string that was begun sends isActive FALSE."),
        "delete": Rule(
            "21.4.2", "With deletionAllowed TRUE the deletion key removes the last character, "
            "a whole UTF-8 character, and sends enteredText."),
        "no-delete": Rule(
            "21.4.2", "With deletionAllowed FALSE the deletion key is ignored."),
        "idle-terminate": Rule(
            "21.4.2", "Whether a terminator with no string begun sends isActive FALSE is not "
            "stated.", "open"),
        "delete-empty": Rule(
            "21.4.2", "Whether deleting from an empty string sends enteredText is not stated.",
            "open"),
        "repeat-begin": Rule(
            "21.4.2", "Whether a character sends isActive TRUE when isActive is already TRUE, "
            "or after deletion emptied the string, is not stated.", "open"),
        "text-unknown": Rule(
            "21.4.2", "Whether a string survives its sensor being disabled is not stated, so "
            "the text is not compared until a terminator clears it.", "open"),
    }

    # ---- generation

    def configure(self, rng: random.Random) -> None:
        self.enabled0 = {sub: (rng.random() < 0.75 if not sub else False)
                         for sub, _ in self.lineup}
        self.deletion0 = {sub: rng.random() < 0.75
                          for sub, kind in self.lineup if kind == "StringSensor"}
        down: list[tuple[str, object]] = []
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.6:
                release = down and rng.random() < (0.85 if len(down) > 1 else 0.6)
                if release:
                    key = down.pop(rng.randrange(len(down)))
                    self.sends.append(act(k, self.key_text(key, "up")))
                    continue
                kind = rng.random()
                if kind < 0.55:
                    key = ("char", rng.choice(CHARACTERS))
                elif kind < 0.8:
                    key = ("action", rng.choice(ACTIONS))
                else:
                    key = ("modifier", rng.choice(list(MODIFIERS)))
                if key in down:
                    continue
                down.append(key)
                self.sends.append(act(k, self.key_text(key, "down")))
            elif pick < 0.6 + self.p_string_keys:
                self.sends.append(act(k, "key-enter" if rng.random() < 0.55 else "key-delete"))
            elif pick < 0.93:
                sub = rng.choice([s for s, _ in self.lineup])
                self.sends.append(Send(k, self.at(sub, "set_enabled"), "SFBool",
                                       rng.random() < 0.7))
            elif pick < 0.96:
                sub = rng.choice(list(self.deletion0))
                self.sends.append(Send(k, self.at(sub, "set_deletionAllowed"), "SFBool",
                                       rng.random() < 0.5))

    @staticmethod
    def key_text(key, edge: str) -> str:
        kind, value = key
        verb = {"char": "key-char", "action": "key-action", "modifier": "key-modifier"}[kind]
        return f"{verb} {value} {edge}"

    @staticmethod
    def at(sub: str, fname: str) -> str:
        return f"{sub}.{fname}" if sub else fname

    def xml(self, name: str) -> str:
        nodes = []
        for sub, kind in self.lineup:
            attrs = [f'DEF="{name}_{sub}"' if sub else f'DEF="{name}"']
            if not self.enabled0[sub]:
                attrs.append('enabled="false"')
            if kind == "StringSensor" and not self.deletion0[sub]:
                attrs.append('deletionAllowed="false"')
            nodes.append(f"<{kind} {' '.join(attrs)}/>")
        return f"<Group>{''.join(nodes)}</Group>"

    # ---- prediction

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        state = {}
        for sub, kind in self.lineup:
            st = {"kind": kind, "enabled": self.enabled0[sub], "active": False}
            if kind == "KeySensor":
                st["held"] = set()
            else:
                st.update(text="", typing=False, deletion=self.deletion0[sub])
                p.initial[self.at(sub, "deletionAllowed")] = (exact(st["deletion"]), "store")
            state[sub] = st
            p.initial[self.at(sub, "enabled")] = (exact(st["enabled"]), "store")
            p.initial[self.at(sub, "isActive")] = (exact(False), "load-inactive")
            p.emit(0, self.at(sub, "isActive"), ANY, "load-inactive", NEVER)
        down: set = set()
        for s in sends:
            k = s.tick
            if s.type == "act":
                words = s.value.split()
                verb = words[0]
                if verb in ("key-enter", "key-delete"):
                    for sub, st in state.items():
                        self.string_key(p, k, sub, st, verb)
                    continue
                kind = {"key-char": "char", "key-action": "action", "key-modifier": "modifier"}[verb]
                value = words[1] if kind == "char" else int(words[1])
                key = (kind, value)
                pressed = words[2] == "down"
                others = bool(down - {key})
                for sub, st in state.items():
                    if st["kind"] == "KeySensor":
                        self.key_edge(p, k, sub, st, key, pressed, others)
                    else:
                        self.string_edge(p, k, sub, st, key, pressed)
                if pressed:
                    down.add(key)
                else:
                    down.discard(key)
                continue
            sub, _, fname = s.field.rpartition(".")
            st = state[sub]
            if fname == "set_deletionAllowed":
                st["deletion"] = s.value
                p.store(k, self.at(sub, "deletionAllowed"), exact(s.value), "store")
                continue
            p.emit(k, self.at(sub, "enabled"), exact(s.value), "echo")
            p.store(k, self.at(sub, "enabled"), exact(s.value), "store")
            if not s.value:
                if st["enabled"]:
                    self.disable(p, k, sub, st)
                continue
            if st["enabled"]:
                p.emit(k, self.at(sub, "isActive"), exact(True), "re-enable", MAY)
                st["active"] = None
                continue
            for other, ost in state.items():
                if other != sub and ost["enabled"]:
                    p.emit(k, self.at(other, "enabled"), exact(False), "exclusive")
                    p.store(k, self.at(other, "enabled"), exact(False), "exclusive")
                    self.disable(p, k, other, ost)
            st["enabled"] = True
            p.emit(k, self.at(sub, "isActive"), exact(True), "enable-active")
            st["active"] = True
        return p

    def disable(self, p, k, sub, st):
        st["enabled"] = False
        if st["active"] is None:
            p.emit(k, self.at(sub, "isActive"), exact(False), "active-unknown", MAY)
        elif st["active"]:
            p.emit(k, self.at(sub, "isActive"), exact(False), "disable-active")
        st["active"] = False
        if st["kind"] == "KeySensor":
            st["held"] = set()
        elif st["text"] != "" or st["typing"] is not False:
            st["text"], st["typing"] = None, None

    def key_edge(self, p, k, sub, st, key, pressed, others):
        kind, value = key
        if kind == "char":
            fname, want = ("keyPress" if pressed else "keyRelease"), character(value)
            rule = "key-press" if pressed else "key-release"
        elif kind == "action":
            fname, want = ("actionKeyPress" if pressed else "actionKeyRelease"), value
            rule = "action-press" if pressed else "action-release"
        else:
            fname, want, rule = MODIFIERS[value], pressed, "modifier"
        name = self.at(sub, fname)
        if not st["enabled"]:
            p.emit(k, name, ANY, "disabled", NEVER)
            return
        active = self.at(sub, "isActive")
        if not pressed and key not in st["held"]:
            p.emit(k, name, exact(want), "held-across", MAY)
            p.emit(k, active, exact(False), "held-across", MAY)
            st["active"] = None
            return
        p.emit(k, name, exact(want), rule)
        if others:
            p.note("each-key")
        if kind == "modifier":
            p.note("modifier-active")
        p.emit(k, active, exact(pressed), "press-active" if pressed else "release-inactive")
        st["active"] = pressed
        if pressed:
            st["held"].add(key)
        else:
            st["held"].discard(key)

    def string_edge(self, p, k, sub, st, key, pressed):
        entered = self.at(sub, "enteredText")
        if not st["enabled"]:
            p.emit(k, entered, ANY, "disabled", NEVER)
            return
        if not pressed:
            p.emit(k, entered, ANY, "release-silent", NEVER)
            return
        if key[0] != "char":
            p.emit(k, entered, ANY, "non-character", NEVER)
            return
        active = self.at(sub, "isActive")
        if st["typing"] is True:
            p.emit(k, active, ANY, "mid-string", NEVER)
        elif st["typing"] is False and st["active"] is False:
            p.emit(k, active, exact(True), "begin")
        else:
            p.emit(k, active, exact(True), "repeat-begin", MAY)
        st["typing"], st["active"] = True, True
        if st["text"] is None:
            p.emit(k, entered, ANY, "text-unknown", OPEN)
            return
        st["text"] += character(key[1])
        p.emit(k, entered, exact(st["text"]), "entered")

    def string_key(self, p, k, sub, st, verb):
        if st["kind"] == "KeySensor":
            if st["enabled"]:
                for fname in KEY_OUTPUTS:
                    if fname != "enabled":
                        p.emit(k, self.at(sub, fname), ANY, "string-keys", OPEN)
                st["active"] = None
            return
        entered = self.at(sub, "enteredText")
        if verb == "key-enter":
            final = self.at(sub, "finalText")
            if not st["enabled"]:
                p.emit(k, final, ANY, "disabled", NEVER)
                return
            if st["text"] is None:
                p.emit(k, final, ANY, "text-unknown", OPEN)
            else:
                p.emit(k, final, exact(st["text"]), "final")
            p.emit(k, entered, ANY, "final-reset", NEVER)
            active = self.at(sub, "isActive")
            if st["typing"] is True:
                p.emit(k, active, exact(False), "terminate")
                st["active"] = False
            else:
                p.emit(k, active, exact(False), "idle-terminate", MAY)
                if st["active"] is not False:
                    st["active"] = None
            st["text"], st["typing"] = "", False
            return
        if not st["enabled"]:
            p.emit(k, entered, ANY, "disabled", NEVER)
            return
        if not st["deletion"]:
            p.emit(k, entered, ANY, "no-delete", NEVER)
            return
        if st["text"] is None:
            p.emit(k, entered, ANY, "text-unknown", OPEN)
            return
        if st["text"] == "":
            p.emit(k, entered, ANY, "delete-empty", OPEN)
            st["typing"] = None if st["typing"] is not False else False
            return
        st["text"] = st["text"][:-1]
        p.emit(k, entered, exact(st["text"]), "delete")
        if st["text"] == "":
            st["typing"] = None


def outputs_of(lineup) -> dict[str, str]:
    out = {}
    for sub, kind in lineup:
        for fname, ftype in (KEY_OUTPUTS if kind == "KeySensor" else STRING_OUTPUTS).items():
            out[f"{sub}.{fname}" if sub else fname] = ftype
    return out


def stored_of(lineup) -> dict[str, str]:
    out = {}
    for sub, kind in lineup:
        prefix = f"{sub}." if sub else ""
        out[prefix + "enabled"] = "SFBool"
        if kind == "StringSensor":
            out[prefix + "deletionAllowed"] = "SFBool"
    return out


class KeySensor(KeyDeviceModel):
    node = "KeySensor"
    lineup = [("", "KeySensor"), ("Peer", "KeySensor"), ("Text", "StringSensor")]
    parts = {"Peer": "KeySensor", "Text": "StringSensor"}
    outputs = outputs_of(lineup)
    stored = stored_of(lineup)
    covers = ("enabled", "isActive", "keyPress", "keyRelease", "actionKeyPress",
              "actionKeyRelease", "shiftKey", "controlKey", "altKey")
    p_string_keys = 0.08


class StringSensor(KeyDeviceModel):
    node = "StringSensor"
    lineup = [("", "StringSensor"), ("Peer", "StringSensor"), ("Keys", "KeySensor")]
    parts = {"Peer": "StringSensor", "Keys": "KeySensor"}
    outputs = outputs_of(lineup)
    stored = stored_of(lineup)
    covers = ("enabled", "deletionAllowed", "isActive", "enteredText", "finalText")
    p_string_keys = 0.25


MODELS = [KeySensor, StringSensor]
