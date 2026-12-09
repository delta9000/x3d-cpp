"""Scripting component (ISO/IEC 19775-1 clause 29), read from the clause.

29.2.3 gives initialize(), 29.2.4 eventsProcessed(), 29.2.5 prepareEvents(),
29.2.6 direct outputs and 29.2.9 the handler a received event calls. A case is
a Group holding an IntegerTrigger and an ECMAScript Script whose SFNode field
names it, with directOutput TRUE so the script can set and read its fields.
"""

from __future__ import annotations

import itertools
import random

from .framework import ANY, MAY, NEVER, Model, Prediction, Rule, Send, encode, exact, one_of

# Author fields of the Script: name -> (type, access).
SCRIPT_FIELDS = {
    "a": ("SFInt32", "inputOnly"), "b": ("SFInt32", "inputOnly"),
    "c": ("SFBool", "inputOnly"), "d": ("SFInt32", "inputOnly"),
    "ready": ("SFInt32", "outputOnly"), "sum": ("SFInt32", "outputOnly"),
    "when": ("SFTime", "outputOnly"), "peek": ("SFInt32", "outputOnly"),
    "batch": ("SFInt32", "outputOnly"), "pulse": ("SFInt32", "outputOnly"),
}
INPUTS = {"S.a": "SFInt32", "S.b": "SFInt32", "S.c": "SFBool", "S.d": "SFInt32",
          "K.set_boolean": "SFBool", "K.set_integerKey": "SFInt32"}

RULES = {
    "initialize": Rule("29.2.3", "initialize() runs before any event is processed, so what it "
                       "sends stands when the scene is presented."),
    "init-direct": Rule("29.2.3", "An event initialize() sends to another node is processed "
                        "before the first frame.", "reading"),
    "handler": Rule("29.2.9", "An event to an inputOnly field calls the function of that name "
                    "with the event's value."),
    "event-time": Rule("29.2.9", "The handler's second argument is the event's timestamp."),
    "state": Rule("29.2.1", "A script keeps its internal state from one call to the next."),
    "once": Rule("4.4.8.3", "An output field sends at most one event per timestamp, with one of "
                 "the values written to it then."),
    "ep-once": Rule("29.2.4", "eventsProcessed() is called at most once per event cascade."),
    "ep-each": Rule("29.2.4", "eventsProcessed() is called once after the events a cascade "
                    "brings the script, and not in a cascade that brings it none.", "reading"),
    "prepare": Rule("29.2.5", "prepareEvents() is called once in every timestamp, from the "
                    "first frame on.", "reading"),
    "direct-output": Rule("29.2.6", "A value a directOutput script sets in another node is an "
                          "input event to that node in the current cascade."),
    "direct-read": Rule("29.2.6", "A directOutput script reads the last value sent from a field "
                        "of a node it has access to."),
    "rekey": Rule("30.4.6", "set_integerKey stores its value and sends integerKey_changed and "
                  "triggerValue with it."),
    "int-trigger": Rule("30.4.6", "A TRUE set_boolean sends triggerValue with integerKey."),
    "int-false": Rule("30.4.6", "A FALSE set_boolean to an IntegerTrigger is not honoured."),
    "same-time": Rule("4.4.8.3", "Two inputs with one timestamp apply in either order.", "open"),
}

FUNCTIONS = {
    "initialize": "function initialize() { acc = base; ready = 2 * base + 1; "
                  "target.set_integerKey = base; }",
    "prepareEvents": "function prepareEvents() { frames = frames + 1; pulse = frames; }",
    "a": "function a(value, ts) { acc = acc + value; sum = acc; when = ts; n = n + 1; }",
    "b": "function b(value, ts) { acc = acc - value; sum = acc; n = n + 1; }",
    "c": "function c(value, ts) { target.set_integerKey = value ? acc : -acc; n = n + 1; }",
    "d": "function d(value, ts) { peek = target.integerKey + value; n = n + 1; }",
    "eventsProcessed": "function eventsProcessed() { batch = n; n = 0; }",
}


class ScriptEvents(Model):
    node = "Script"
    root = "Group"
    parts = {"S": "Script", "K": "IntegerTrigger"}
    script_fields = {"S": SCRIPT_FIELDS}
    outputs = {"S.ready": "SFInt32", "S.sum": "SFInt32", "S.when": "SFTime", "S.peek": "SFInt32",
               "S.batch": "SFInt32", "S.pulse": "SFInt32",
               "K.integerKey": "SFInt32", "K.triggerValue": "SFInt32"}
    stored = {"K.integerKey": "SFInt32"}
    covers = ("S.directOutput", "S.url")
    rules = RULES
    ticks = 32

    def configure(self, rng: random.Random) -> None:
        self.base = rng.randint(-5, 5)
        self.key = rng.randint(-9, 9)
        self.has_ep = rng.random() < 0.8
        self.has_prep = rng.random() < 0.5
        fields = sorted(INPUTS)
        for k in range(self.clock.ticks):
            if rng.random() < 0.5:
                continue
            n = 1 if rng.random() < 0.85 else 2
            for name in rng.sample(fields, n):
                ftype = INPUTS[name]
                value = rng.random() < 0.6 if ftype == "SFBool" else rng.randint(-9, 9)
                self.sends.append(Send(k, name, ftype, value))

    def xml(self, name: str) -> str:
        decl = "".join(f'<field name="{f}" type="{t}" accessType="{a}"/>'
                       for f, (t, a) in SCRIPT_FIELDS.items())
        code = ["var acc = 0; var n = 0; var frames = 0;", FUNCTIONS["initialize"],
                FUNCTIONS["a"], FUNCTIONS["b"], FUNCTIONS["c"], FUNCTIONS["d"]]
        if self.has_prep:
            code.append(FUNCTIONS["prepareEvents"])
        if self.has_ep:
            code.append(FUNCTIONS["eventsProcessed"])
        body = "\n".join(code)
        return (f'<Group DEF="{name}"><IntegerTrigger DEF="{name}_K" integerKey="{self.key}"/>'
                f'<Script DEF="{name}_S" directOutput="true" mustEvaluate="true">'
                f'<field name="base" type="SFInt32" accessType="initializeOnly" value="{self.base}"/>'
                f'<field name="target" type="SFNode" accessType="initializeOnly">'
                f'<IntegerTrigger USE="{name}_K"/></field>{decl}'
                f"<![CDATA[ecmascript:\n{body}\n]]></Script></Group>")

    # ------------------------------------------------------------ predict

    @staticmethod
    def run(state: tuple[int, int], order: tuple[Send, ...], t: float):
        """(state after, writes field -> [(value, rule, also)], refused fields)."""
        acc, key = state
        writes: dict[str, list[tuple]] = {}
        refused: set[str] = set()

        def write(field: str, value, rule: str, *also: str) -> None:
            writes.setdefault(field, []).append((value, rule, also))

        for s in order:
            if s.field == "S.a":
                acc += s.value
                write("S.sum", acc, "state", "handler")
                write("S.when", t, "event-time", "handler")
            elif s.field == "S.b":
                acc -= s.value
                write("S.sum", acc, "state", "handler")
            elif s.field == "S.c":
                key = acc if s.value else -acc
                write("K.integerKey", key, "direct-output", "state", "rekey")
                write("K.triggerValue", key, "direct-output", "state", "rekey")
            elif s.field == "S.d":
                write("S.peek", key + s.value, "direct-read", "handler")
            elif s.field == "K.set_integerKey":
                key = s.value
                write("K.integerKey", key, "rekey")
                write("K.triggerValue", key, "rekey")
            elif s.value:
                write("K.triggerValue", key, "int-trigger")
            else:
                refused.add("K.triggerValue")
        return (acc, key), writes, refused

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        p.initial["S.ready"] = (exact(2 * self.base + 1), "initialize")
        p.initial["K.integerKey"] = (exact(self.base), "init-direct")
        states = {(self.base, self.base)}
        groups: dict[int, list[Send]] = {}
        for s in sends:
            groups.setdefault(s.tick, []).append(s)
        for k in range(self.clock.ticks):
            if self.has_prep:
                p.emit(k, "S.pulse", exact(k + 1), "prepare")
            group = groups.get(k)
            if not group:
                continue
            t = self.clock.time(k)
            runs = [self.run(st, order, t) for st in sorted(states)
                    for order in itertools.permutations(group)]
            scripted = sum(1 for s in group if s.field.startswith("S."))
            if self.has_ep and scripted:
                p.emit(k, "S.batch", exact(scripted), "ep-each")
                p.emit(k, "S.batch", ANY, "ep-once", NEVER)
            for field in sorted({f for _, w, _ in runs for f in w}):
                lists = [w.get(field, []) for _, w, _ in runs]
                values = sorted({v for writes in lists for v, _, _ in writes})
                if all(len(w) == 1 for w in lists) and len(values) == 1:
                    _, rule, also = lists[0][0]
                    for r in also:
                        p.note(r)
                    p.emit(k, field, exact(values[0]), rule)
                elif all(lists):
                    p.emit(k, field, one_of(*values), "same-time", MAY)
                    if any(len(w) > 1 for w in lists):
                        p.emit(k, field, ANY, "once", NEVER)
                else:
                    p.emit(k, field, one_of(*values), "same-time", MAY)
            for field in sorted(set.intersection(*(r for _, _, r in runs))):
                if not any(field in w for _, w, _ in runs):
                    p.emit(k, field, ANY, "int-false", NEVER)
            states = {st for st, _, _ in runs}
            keys = {key for _, key in states}
            if len(keys) == 1 and any("K.integerKey" in w for _, w, _ in runs):
                rule = "direct-output" if any(s.field == "S.c" for s in group) else "rekey"
                p.store(k, "K.integerKey", exact(next(iter(keys))), rule)
        return p


ELEMENT_FIELDS = {
    "shift": ("SFFloat", "inputOnly"),
    "replace": ("SFBool", "inputOnly"),
    "inspect": ("SFBool", "inputOnly"),
    "childrenSeen": ("SFVec3f", "outputOnly"),
}


class ScriptNodeElements(Model):
    """A Script writes components and indices through another node's fields."""

    node = "Transform"
    root = "Group"
    parts = {"Target": "Transform", "S": "Script"}
    script_fields = {"S": ELEMENT_FIELDS}
    outputs = {"Target.translation": "SFVec3f", "S.childrenSeen": "SFVec3f"}
    stored = {"Target.translation": "SFVec3f"}
    covers = ("Target.translation", "Target.children", "S.directOutput")
    rules = {
        "component": Rule("29.2.6", "Direct component writes coalesce and send the complete field at the end of the callback."),
        "element": Rule("29.2.6", "An assigned child index replaces its node, keeping the other children."),
    }
    ticks = 10

    def configure(self, rng):
        self.translation = tuple(float(rng.randint(-4, 4)) for _ in range(3))
        self.children = tuple(rng.sample(range(10, 24), 3))
        self.sends = [
            Send(1, "S.shift", "SFFloat", rng.randint(5, 10)),
            Send(3, "S.inspect", "SFBool", True),
            Send(4, "S.replace", "SFBool", True),
            Send(6, "S.shift", "SFFloat", rng.randint(-10, -5)),
            Send(8, "S.inspect", "SFBool", True),
        ]

    def xml(self, name):
        left, right, replacement = self.children
        translation = encode("SFVec3f", self.translation)
        declarations = "".join(f'<field name="{field}" type="{ftype}" accessType="{access}"/>'
                               for field, (ftype, access) in ELEMENT_FIELDS.items())
        return (
            f'<Group DEF="{name}"><Transform DEF="{name}_Target" translation="{translation}">'
            f'<Transform translation="{left} 0 0"/><Transform translation="{right} 0 0"/></Transform>'
            f'<Transform DEF="{name}_Replacement" translation="{replacement} 0 0"/>'
            f'<Script DEF="{name}_S" directOutput="true" mustEvaluate="true">'
            f'<field name="target" type="SFNode" accessType="initializeOnly"><Transform USE="{name}_Target"/></field>'
            f'<field name="peer" type="SFNode" accessType="initializeOnly"><Transform USE="{name}_Replacement"/></field>'
            f'{declarations}<![CDATA[ecmascript:'
            'function shift(v) { var t = target.translation; t.x = v; '
            'target.translation.z = v + 1; t.x = v + 2; } '
            'function replace(v) { if (v) { target.children[0] = peer; } } '
            'function inspect(v) { var c = target.children; '
            'childrenSeen = new SFVec3f(c.length, c[0].translation.x, c[1].translation.x); }'
            ']]></Script></Group>'
        )

    def predict(self, sends):
        p = Prediction()
        translation = self.translation
        first, second, replacement = self.children
        by_tick = {s.tick: s for s in sends}
        for tick in range(self.clock.ticks):
            event = by_tick.get(tick)
            if event is not None and event.field == "S.shift":
                value = event.value
                translation = (value + 2, translation[1], value + 1)
                p.emit(tick, "Target.translation", exact(translation), "component")
            elif event is not None and event.field == "S.replace" and event.value:
                first = replacement
            elif event is not None and event.field == "S.inspect":
                p.emit(tick, "S.childrenSeen", exact((2, first, second)), "element")
            p.store(tick, "Target.translation", exact(translation), "component")
        return p


MODELS = [ScriptEvents, ScriptNodeElements]
