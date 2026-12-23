"""Event Utilities component (ISO/IEC 19775-1 clause 30), read from the clause.

30.4 gives each filter and trigger in a sentence or two. 30.2.4 defines the
step function a sequencer evaluates and 30.3.1 its next and previous inputs.
"""

from __future__ import annotations

import random

from . import x3dmath as xm
from .framework import (
    ANY,
    MAY,
    NEVER,
    OPEN,
    Model,
    Prediction,
    Rule,
    Send,
    encode,
    exact,
    one_of,
)
from .interpolation import grid, random_fraction, random_keys

STORE = Rule("4.4.2.2", "An inputOutput field holds the value it last received.")
SAME_TIME = Rule(
    "4.4.8.3", "Two inputs with one timestamp apply in either order.", "open")


def by_tick(sends: list[Send]) -> dict[int, list[Send]]:
    out: dict[int, list[Send]] = {}
    for s in sends:
        out.setdefault(s.tick, []).append(s)
    return dict(sorted(out.items()))


class BooleanFilter(Model):
    node = "BooleanFilter"
    outputs = {"inputTrue": "SFBool", "inputFalse": "SFBool", "inputNegate": "SFBool"}
    covers = ("set_boolean", "inputTrue", "inputFalse", "inputNegate")
    rules = {
        "true": Rule("30.4.1", "A TRUE set_boolean sends inputTrue, and not inputFalse."),
        "false": Rule("30.4.1", "A FALSE set_boolean sends inputFalse, and not inputTrue."),
        "negate": Rule("30.4.1", "Every set_boolean sends inputNegate with the opposite value."),
    }

    def configure(self, rng: random.Random) -> None:
        for k in range(self.clock.ticks):
            if rng.random() < 0.5:
                self.sends.append(Send(k, "set_boolean", "SFBool", rng.random() < 0.5))

    def xml(self, name: str) -> str:
        return f'<BooleanFilter DEF="{name}"/>'

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        for s in sends:
            if s.value:
                p.emit(s.tick, "inputTrue", exact(True), "true")
                p.emit(s.tick, "inputFalse", ANY, "true", NEVER)
            else:
                p.emit(s.tick, "inputFalse", exact(False), "false")
                p.emit(s.tick, "inputTrue", ANY, "false", NEVER)
            p.emit(s.tick, "inputNegate", exact(not s.value), "negate")
        return p


class BooleanToggle(Model):
    node = "BooleanToggle"
    outputs = {"toggle": "SFBool"}
    stored = {"toggle": "SFBool"}
    covers = ("set_boolean", "toggle")
    rules = {
        "default": Rule("30.4.3", "toggle is FALSE unless the scene gives a value."),
        "flip": Rule("30.4.3", "A TRUE set_boolean negates toggle and sends toggle_changed."),
        "ignore-false": Rule("30.4.3", "A FALSE set_boolean is ignored."),
        "reset": Rule(
            "30.4.3", "Setting toggle directly stores that value and sends toggle_changed with it."),
        "same-time": SAME_TIME,
    }

    def configure(self, rng: random.Random) -> None:
        self.toggle = rng.random() < 0.4
        self.explicit = self.toggle or rng.random() < 0.3
        for k in range(self.clock.ticks):
            pick = rng.random()
            if pick < 0.4:
                self.sends.append(Send(k, "set_boolean", "SFBool", rng.random() < 0.65))
            elif pick < 0.5:
                self.sends.append(Send(k, "set_toggle", "SFBool", rng.random() < 0.5))
            elif pick < 0.53:
                self.sends.append(Send(k, "set_toggle", "SFBool", rng.random() < 0.5))
                self.sends.append(Send(k, "set_boolean", "SFBool", True))

    def xml(self, name: str) -> str:
        attr = f' toggle="{encode("SFBool", self.toggle)}"' if self.explicit else ""
        return f'<BooleanToggle DEF="{name}"{attr}/>'

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        toggle: bool | None = self.toggle
        p.initial["toggle"] = (exact(self.toggle), "default")
        for k, group in by_tick(sends).items():
            if len(group) > 1:
                p.emit(k, "toggle", ANY, "same-time", OPEN)
                toggle = None           # the order decides the stored value
                continue
            s = group[0]
            if s.field == "set_toggle":
                toggle = s.value
                p.emit(k, "toggle", exact(toggle), "reset")
                p.store(k, "toggle", exact(toggle), "reset")
            elif not s.value:
                p.emit(k, "toggle", ANY, "ignore-false", NEVER)
                if toggle is not None:
                    p.store(k, "toggle", exact(toggle), "ignore-false")
            elif toggle is None:
                p.emit(k, "toggle", ANY, "same-time", MAY)
            else:
                toggle = not toggle
                p.emit(k, "toggle", exact(toggle), "flip")
                p.store(k, "toggle", exact(toggle), "flip")
        return p


class BooleanTrigger(Model):
    node = "BooleanTrigger"
    outputs = {"triggerTrue": "SFBool", "triggerFalse": "SFBool"}
    covers = ("set_triggerTime", "triggerTrue", "triggerFalse")
    rules = {
        "trigger": Rule("30.4.4", "Every set_triggerTime sends triggerTrue, always TRUE."),
        "trigger-false": Rule("30.4.4", "In X3D 4.1 it sends triggerFalse too, always FALSE."),
    }

    def configure(self, rng: random.Random) -> None:
        for k in range(self.clock.ticks):
            if rng.random() < 0.4:
                value = rng.choice([0.0, -1.0, self.clock.time(k), grid(rng, -64, 4096, 8)])
                self.sends.append(Send(k, "set_triggerTime", "SFTime", value))

    def xml(self, name: str) -> str:
        return f'<BooleanTrigger DEF="{name}"/>'

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        for s in sends:
            p.emit(s.tick, "triggerTrue", exact(True), "trigger")
            p.emit(s.tick, "triggerFalse", exact(False), "trigger-false")
        return p


class IntegerTrigger(Model):
    node = "IntegerTrigger"
    outputs = {"triggerValue": "SFInt32", "integerKey": "SFInt32"}
    stored = {"integerKey": "SFInt32"}
    covers = ("set_boolean", "integerKey", "triggerValue")
    rules = {
        "default": Rule("30.4.6", "integerKey is -1 unless the scene gives a value."),
        "trigger": Rule("30.4.6", "A TRUE set_boolean sends triggerValue with the value of integerKey."),
        "ignore-false": Rule("30.4.6", "A FALSE set_boolean is not honoured."),
        "rekey": Rule(
            "30.4.6", "Setting integerKey stores it and sends integerKey_changed and triggerValue "
            "with that value."),
        "same-time": SAME_TIME,
    }

    def configure(self, rng: random.Random) -> None:
        self.explicit = rng.random() < 0.7
        self.key = rng.choice([0, 1, -1, 7, -2147483648, 2147483647, rng.randint(-1000, 1000)]) \
            if self.explicit else -1
        for k in range(self.clock.ticks):
            pick = rng.random()
            if pick < 0.4:
                self.sends.append(Send(k, "set_boolean", "SFBool", rng.random() < 0.65))
            elif pick < 0.5:
                self.sends.append(Send(k, "set_integerKey", "SFInt32", rng.randint(-50, 50)))
            elif pick < 0.53:
                self.sends.append(Send(k, "set_integerKey", "SFInt32", rng.randint(-50, 50)))
                self.sends.append(Send(k, "set_boolean", "SFBool", True))

    def xml(self, name: str) -> str:
        attr = f' integerKey="{self.key}"' if self.explicit else ""
        return f'<IntegerTrigger DEF="{name}"{attr}/>'

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        key = self.key
        p.initial["integerKey"] = (exact(key), "default")
        for k, group in by_tick(sends).items():
            rekey = [s for s in group if s.field == "set_integerKey"]
            fire = [s for s in group if s.field == "set_boolean"]
            if rekey:
                key = rekey[0].value
                p.emit(k, "integerKey", exact(key), "rekey")
                p.store(k, "integerKey", exact(key), "rekey")
                if fire:        # two causes for one output field in one timestamp
                    p.emit(k, "triggerValue", ANY, "same-time", OPEN)
                else:
                    p.emit(k, "triggerValue", exact(key), "rekey")
            elif fire[0].value:
                p.emit(k, "triggerValue", exact(key), "trigger")
            else:
                p.emit(k, "triggerValue", ANY, "ignore-false", NEVER)
        return p


class TimeTrigger(Model):
    node = "TimeTrigger"
    outputs = {"triggerTime": "SFTime"}
    covers = ("set_boolean", "triggerTime")
    rules = {
        "trigger": Rule(
            "30.4.7", "Every set_boolean, TRUE or FALSE, sends triggerTime with the time it was "
            "received."),
    }

    def configure(self, rng: random.Random) -> None:
        for k in range(self.clock.ticks):
            if rng.random() < 0.4:
                self.sends.append(Send(k, "set_boolean", "SFBool", rng.random() < 0.5))

    def xml(self, name: str) -> str:
        return f'<TimeTrigger DEF="{name}"/>'

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        for s in sends:
            p.emit(s.tick, "triggerTime", exact(self.clock.time(s.tick)), "trigger")
        return p


class SequencerModel(Model):
    """30.2.4 and 30.3.1: a step function of the fraction, plus next and previous."""

    value_type = "SFBool"
    rules = {
        "interval": Rule(
            "30.2.4", "A fraction in [key[i], key[i+1]) selects keyValue[i]; below the first key "
            "it selects the first value and at or above the last key the last."),
        "repeated-key": Rule(
            "30.2.4", "A fraction equal to a key given more than once selects the first value "
            "given for that key."),
        "once-per-interval": Rule(
            "30.2.4", "A fraction that selects the value already selected sends no event: one "
            "value_changed per key interval."),
        "next": Rule(
            "30.3.1", "A TRUE next sends the following key value, wrapping from the last to the "
            "first; the count starts at the first key."),
        "previous": Rule(
            "30.3.1", "A TRUE previous sends the preceding key value, wrapping from the first to "
            "the last."),
        "ignore-false": Rule("30.3.1", "A FALSE next or previous has no effect."),
        "first-fraction": Rule(
            "30.3.1", "The internal fraction starts at the first key, so whether a first "
            "fraction in the first interval is a new selection is not stated.", "open"),
        "after-step": Rule(
            "30.3.1", "next and previous move the internal fraction to the selected key, so a "
            "fraction that then selects the same value need not send it again.", "open"),
        "last-repeated": Rule(
            "30.2.4", "At a last key given more than once the first-value rule and the "
            "last-key rule name different values.", "reading"),
        "past-last-repeated": Rule(
            "30.2.4", "A fraction past a last key given more than once selects the last key "
            "value, as f(t) = v(n-1) for t >= t(n-1) states; the note that only the first value "
            "of a repeated key is used is read as covering a fraction equal to that key"
            " (finding SEQ-PAST-REPEATED-LAST-KEY).",
            "reading"),
        "undefined": Rule(
            "30.2.4", "No keys, or key and key value counts that differ, leave the result "
            "undefined.", "open"),
        "store": STORE,
        "same-time": SAME_TIME,
    }
    covers = ("set_fraction", "next", "previous", "key", "keyValue", "value_changed")

    def random_value(self, rng: random.Random):
        return rng.random() < 0.5

    def configure(self, rng: random.Random) -> None:
        n = rng.choice([0, 1, 2, 2, 3, 3, 4, 5, 6])
        self.key = random_keys(rng, n)
        self.key_value = [self.random_value(rng) for _ in range(n)]
        key = self.key
        ticks = self.clock.ticks
        mf = "M" + self.value_type[1:]
        rekey = {rng.randrange(1, ticks) for _ in range(rng.choice([0, 0, 0, 1, 2]))}
        mode = rng.choice(["fraction", "steps", "mixed", "mixed"])
        for k in range(ticks):
            if k in rekey:
                n2 = rng.choice([1, 2, 3, 4])
                key = random_keys(rng, n2)
                self.sends.append(Send(k, "set_key", "MFFloat", key))
                self.sends.append(Send(k, "set_keyValue", mf,
                                       [self.random_value(rng) for _ in range(n2)]))
                continue
            pick = rng.random()
            step = mode == "steps" or (mode == "mixed" and pick < 0.3)
            if pick > 0.7:
                continue
            if step:
                self.sends.append(Send(k, rng.choice(["next", "next", "previous"]), "SFBool",
                                       rng.random() < 0.8))
            else:
                self.sends.append(Send(k, "set_fraction", "SFFloat",
                                       xm.f32(random_fraction(rng, key))))

    def xml(self, name: str) -> str:
        mf = "M" + self.value_type[1:]
        return (f'<{self.node} DEF="{name}" key="{encode("MFFloat", self.key)}" '
                f'keyValue="{encode(mf, self.key_value)}"/>')

    @staticmethod
    def select(key: list[float], t: float) -> tuple[list[int], str]:
        """The key value indices 30.2.4 allows for a fraction, and the rule."""
        n = len(key)
        if t < key[0]:
            return [0], "interval"
        if t in key:
            first = key.index(t)
            last = n - 1 - key[::-1].index(t)
            if last == n - 1 and first != last:
                return [first, last], "last-repeated"
            return [first], "repeated-key" if first != last else "interval"
        if t > key[-1]:
            return [n - 1], "past-last-repeated" if n > 1 and key[-2] == key[-1] else "interval"
        return [max(j for j in range(n) if key[j] < t)], "interval"

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        key, values = list(self.key), list(self.key_value)
        # The selected index: a set when the clause allows more than one, None when unknown.
        current: set[int] | None = {0}
        fresh = True            # no fraction, next or previous has arrived yet
        stepped = False         # the last selection came from next or previous
        out = "value_changed"
        for k, group in by_tick(sends).items():
            rekeyed = False
            for s in group:
                if s.field == "set_key":
                    key, rekeyed = list(s.value), True
                    p.store(k, "key", exact(key), "store")
                elif s.field == "set_keyValue":
                    values, rekeyed = list(s.value), True
                    p.store(k, "keyValue", exact(values), "store")
            if rekeyed:
                current = None
                continue
            s = group[0]
            n = len(key)
            if n == 0 or len(values) != n:
                p.emit(k, out, ANY, "undefined", OPEN)
                current = None
                continue
            if s.field in ("next", "previous"):
                if not s.value:
                    p.emit(k, out, ANY, "ignore-false", NEVER)
                    continue
                if current is None or len(current) != 1:
                    p.emit(k, out, ANY, "same-time", OPEN)
                    current = None
                    continue
                i = (next(iter(current)) + (1 if s.field == "next" else -1)) % n
                p.emit(k, out, exact(values[i]), s.field)
                current, fresh, stepped = {i}, False, True
                continue
            allowed, rule = self.select(key, s.value)
            want = one_of(*[values[i] for i in allowed])
            if current is None:
                p.emit(k, out, want, "same-time", MAY)
            elif current == set(allowed) and len(allowed) == 1:
                if fresh:
                    p.emit(k, out, want, "first-fraction", MAY)
                elif stepped:
                    p.emit(k, out, want, "after-step", MAY)
                else:
                    p.emit(k, out, ANY, "once-per-interval", NEVER)
            elif current & set(allowed):
                p.emit(k, out, want, rule, MAY)
            else:
                p.emit(k, out, want, rule)
            current, fresh, stepped = set(allowed), False, False
        return p


class BooleanSequencer(SequencerModel):
    node = "BooleanSequencer"
    value_type = "SFBool"
    outputs = {"value_changed": "SFBool"}
    stored = {"key": "MFFloat", "keyValue": "MFBool"}


class IntegerSequencer(SequencerModel):
    node = "IntegerSequencer"
    value_type = "SFInt32"
    outputs = {"value_changed": "SFInt32"}
    stored = {"key": "MFFloat", "keyValue": "MFInt32"}

    def random_value(self, rng: random.Random):
        return rng.randint(-9, 9)


MODELS = [BooleanFilter, BooleanToggle, BooleanTrigger, IntegerTrigger, TimeTrigger,
          BooleanSequencer, IntegerSequencer]
