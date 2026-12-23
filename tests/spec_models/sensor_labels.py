"""The description and metadata every sensor carries (ISO/IEC 19775-1 clauses 4.4.2.2 and 7.2.4).

A case is a Group holding one of each pointing, key, environmental and pick
sensor, with two metadata nodes that events put in their metadata fields. The
model predicts the values the fields hold and the events they send.
"""

from __future__ import annotations

import random

from .framework import ACT, Model, Prediction, Rule, Send, act, encode, exact

SENSORS = ("TouchSensor", "PlaneSensor", "CylinderSensor", "SphereSensor", "KeySensor",
           "StringSensor", "ProximitySensor", "TransformSensor", "VisibilitySensor",
           "LinePickSensor", "PointPickSensor", "PrimitivePickSensor", "VolumePickSensor")
LABELLED = (*SENSORS, "PickableGroup")
TEXTS = ("", "Turn the knob", "2 words", "caf\u00e9")


class SensorLabels(Model):
    node = "TouchSensor"
    root = "Group"
    parts = {n: n for n in LABELLED}
    outputs = {**{f"{n}.description": "SFString" for n in LABELLED},
               **{f"{n}.metadata": "SFNode" for n in LABELLED}}
    stored = outputs
    covers = tuple(outputs)
    ticks = 24
    rules = {
        "initial": Rule("4.4.2.2", "description and metadata hold the file's values, or the "
                        "defaults, the empty string and NULL."),
        "description": Rule("4.4.2.2", "An event to description stores the text and sends it on "
                            "in the same timestamp."),
        "metadata": Rule("7.2.4.3", "An event to metadata stores the metadata node, or NULL, and "
                         "sends it on in the same timestamp."),
    }

    def configure(self, rng: random.Random) -> None:
        self.tag = "N0"             # the DEF prefix of the instance, set by xml()
        self.texts = {n: rng.choice(TEXTS) for n in LABELLED}
        self.notes = {n: rng.choice(("", "", "A", "B")) for n in LABELLED}
        held = dict(self.notes)
        for k in range(self.clock.ticks):
            n = rng.choice(LABELLED)
            if rng.random() < 0.5:
                self.sends.append(Send(k, f"{n}.set_description", "SFString", rng.choice(TEXTS)))
            else:
                # The runner shows an event's node only when the field changes.
                held[n] = rng.choice([note for note in ("", "A", "B") if note != held[n]])
                node = f"{{name}}_{held[n]}" if held[n] else "NULL"
                self.sends.append(act(k, f"send {{name}}_{n}.set_metadata {node}"))

    def xml(self, name: str) -> str:
        self.tag = name
        out = [f'<WorldInfo><MetadataSet containerField="metadata">'
               f'<MetadataString DEF="{name}_A" containerField="value"/>'
               f'<MetadataFloat DEF="{name}_B" containerField="value"/></MetadataSet></WorldInfo>']
        for n in LABELLED:
            text = f' description="{encode("SFString", self.texts[n])}"' if self.texts[n] else ""
            note = {"": "", "A": f'<MetadataString USE="{name}_A" containerField="metadata"/>',
                    "B": f'<MetadataFloat USE="{name}_B" containerField="metadata"/>'}[self.notes[n]]
            out.append(f'<{n} DEF="{name}_{n}"{text}>{note}</{n}>')
        return f'<Group DEF="{name}">{"".join(out)}</Group>'

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        for n in LABELLED:
            p.initial[f"{n}.description"] = (exact(self.texts[n]), "initial")
            note = self.notes[n]
            p.initial[f"{n}.metadata"] = (exact(f"{self.tag}_{note}" if note else "NULL"), "initial")
        for s in sends:
            if s.type == ACT:
                _, field, value = str(s.value).replace("{name}", self.tag).split()
                name, rule = field.split("_", 1)[1].replace("set_", ""), "metadata"
            else:
                name, value, rule = s.field.replace("set_", ""), s.value, "description"
            p.emit(s.tick, name, exact(value), rule)
            p.store(s.tick, name, exact(value), rule)
        return p


MODELS = [SensorLabels]
