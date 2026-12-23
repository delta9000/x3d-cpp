"""Core component metadata nodes (ISO/IEC 19775-1 clause 7), read from the
clause.

7.2.4.3 makes a metadata node's fields reachable by routing; 4.4.2.2 says an
inputOutput field that receives an event sends one with the same value and
timestamp. A case is a WorldInfo holding a MetadataSet in its metadata field,
with two metadata nodes of the type under test in the set's value, the first
sometimes routed to the second.
"""

from __future__ import annotations

import random
from html import escape

from .framework import Model, Prediction, Rule, Send, encode, exact

LABELS = ("name", "reference")
RULES = {
    "initial": Rule("4.4.2.2", "value holds the value the file gives, or its default, the empty "
                    "list."),
    "echo": Rule("4.4.2.2", "An event to value stores it and sends value_changed with the same "
                 "value in the same timestamp."),
    "unchanged": Rule("4.4.2.2", "An event equal to the value already held is still stored and "
                      "sent."),
    "route": Rule("7.2.4.3", "A metadata node's fields can be accessed using routing: a routed "
                  "value_changed sets the destination's value in the same timestamp."),
    "label": Rule("4.4.2.2", "name and reference hold the file's text, or the empty string, and an "
                  "event to either stores it and sends it on in the same timestamp."),
}


class MetadataValue(Model):
    """One model per metadata node type; subclasses set node and the value type."""

    root = "WorldInfo"
    value_type = ""
    rules = RULES
    covers = ("M.value", "M.name", "M.reference")
    ticks = 24

    def __init_subclass__(cls, **kwargs):
        super().__init_subclass__(**kwargs)
        cls.parts = {"S": "MetadataSet", "M": cls.node, "R": cls.node}
        cls.outputs = {"M.value": cls.value_type, "R.value": cls.value_type,
                       "M.name": "SFString", "M.reference": "SFString"}
        cls.stored = dict(cls.outputs)

    def item(self, rng: random.Random):
        raise NotImplementedError

    def values(self, rng: random.Random) -> list:
        return [self.item(rng) for _ in range(rng.choice([0, 1, 1, 2, 3, 5]))]

    def configure(self, rng: random.Random) -> None:
        self.initial = {"M": self.values(rng), "R": self.values(rng)}
        self.explicit = {sub: bool(v) or rng.random() < 0.5 for sub, v in self.initial.items()}
        self.labels = {f: rng.choice(("", "https://example.org/a", "a b")) for f in LABELS}
        self.routed = rng.random() < 0.6
        held = list(self.initial["M"])
        for k in range(self.clock.ticks):
            pick = rng.random()
            if pick < 0.35:
                value = self.values(rng)
            elif pick < 0.45:
                value = list(held)                  # the value already held
            else:
                if pick < 0.55:
                    self.sends.append(Send(k, "R.set_value", self.value_type, self.values(rng)))
                continue
            held = value
            self.sends.append(Send(k, "M.set_value", self.value_type, value))
            if rng.random() < 0.3:
                self.sends.append(Send(k, f"M.{rng.choice(LABELS)}", "SFString",
                                       f"{rng.choice(('unit', 'made by'))} {rng.randint(0, 99)}"))

    def xml(self, name: str) -> str:
        def meta(sub: str, container: str) -> str:
            attr = (f' value="{escape(encode(self.value_type, self.initial[sub]))}"'
                    if self.explicit[sub] else "")
            if sub == "M":
                attr += "".join(f' {f}="{self.labels[f]}"' for f in LABELS if self.labels[f])
            return f'<{self.node} DEF="{name}_{sub}" containerField="{container}"{attr}/>'

        route = (f'<ROUTE fromNode="{name}_M" fromField="value_changed" toNode="{name}_R" '
                 f'toField="set_value"/>' if self.routed else "")
        return (f'<WorldInfo DEF="{name}"><MetadataSet DEF="{name}_S" containerField="metadata">'
                f'{meta("M", "value")}{meta("R", "value")}</MetadataSet>{route}</WorldInfo>')

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        held = {sub: list(v) for sub, v in self.initial.items()}
        for sub in held:
            p.initial[f"{sub}.value"] = (exact(held[sub]), "initial")
        for f in LABELS:
            p.initial[f"M.{f}"] = (exact(self.labels[f]), "label")
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        for k, group in sorted(by_tick.items()):
            for s in group:
                sub, fname = s.field.split(".")
                if fname in LABELS:
                    p.emit(k, s.field, exact(s.value), "label")
                    p.store(k, s.field, exact(s.value), "label")
                    continue
                if s.value == held[sub]:
                    p.note("unchanged")
                held[sub] = list(s.value)
                p.emit(k, f"{sub}.value", exact(held[sub]), "echo")
                p.store(k, f"{sub}.value", exact(held[sub]), "echo")
                if sub == "M" and self.routed:     # configure() never sends to R then
                    held["R"] = list(s.value)
                    p.emit(k, "R.value", exact(held["R"]), "route")
                    p.store(k, "R.value", exact(held["R"]), "route")
        return p


class MetadataBooleanValue(MetadataValue):
    node, value_type = "MetadataBoolean", "MFBool"

    def item(self, rng):
        return rng.random() < 0.5


class MetadataDoubleValue(MetadataValue):
    node, value_type = "MetadataDouble", "MFDouble"

    def item(self, rng):
        return rng.randint(-10 ** 9, 10 ** 9) / 64.0


class MetadataFloatValue(MetadataValue):
    node, value_type = "MetadataFloat", "MFFloat"

    def item(self, rng):
        return rng.randint(-4096, 4096) / 16.0


class MetadataIntegerValue(MetadataValue):
    node, value_type = "MetadataInteger", "MFInt32"

    def item(self, rng):
        return rng.choice([0, -1, 2147483647, -2147483648, rng.randint(-1000, 1000)])


class MetadataStringValue(MetadataValue):
    node, value_type = "MetadataString", "MFString"

    def item(self, rng):
        return rng.choice(("", "one", "two words", 'a "quoted" word', "back\\slash", "\u00e9"))


MODELS = [MetadataBooleanValue, MetadataDoubleValue, MetadataFloatValue, MetadataIntegerValue,
          MetadataStringValue]
