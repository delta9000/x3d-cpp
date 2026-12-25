"""Scripting component (ISO/IEC 19775-1 clause 29), read from the clause.

29.2.3 gives initialize(), 29.2.4 eventsProcessed(), 29.2.5 prepareEvents(),
29.2.6 direct outputs and 29.2.9 the handler a received event calls. A case is
a Group holding an IntegerTrigger and an ECMAScript Script whose SFNode field
names it, with directOutput TRUE so the script can set and read its fields.
Field values and scene services in a script follow the ECMAScript binding,
ISO/IEC 19777-1.
"""

from __future__ import annotations

import itertools
import math
import random

from . import x3dmath as xm
from .framework import ANY, MAY, NEVER, OPEN, Model, Prediction, Rule, Send, encode, exact, one_of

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
    covers = ("S.directOutput", "S.mustEvaluate", "S.field", "S.sourceCode")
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


# ------------------------------------------------------------- field values

VALUE_FIELDS = {"put": ("MFFloat", "inputOnly"), "echo": ("MFFloat", "outputOnly"),
                "report": ("MFFloat", "outputOnly"), "copied": ("MFFloat", "inputOnly")}


def hue_colour(hue: float, saturation: float, value: float) -> tuple[float, float, float]:
    """The HSV hexcone, with the hue in degrees."""
    def channel(n: int) -> float:
        k = (n + hue / 60) % 6
        return value - value * saturation * max(0.0, min(k, 4 - k, 1.0))
    return channel(5), channel(3), channel(1)


class ScriptValues(Model):
    """One value goes into a script, is taken apart, and is sent on rebuilt.

    The script reports the numbers it reads from the value it received, and
    sends a value of the same type. The harness reads every value as a flat
    list of numbers, so a case can use any numeric field type.
    """

    node = "Script"
    root = "Group"
    solo = True
    parts = {"S": "Script"}
    script_fields = {"S": VALUE_FIELDS}
    outputs = {"S.echo": "MFFloat", "S.report": "MFFloat"}
    covers = ("S.url",)
    ticks = 6
    rules = {
        "components": Rule("29.2.10", "A structured value has its components as named and indexed properties."),
        "construct": Rule("29.2.10", "A value built by its constructor is sent with those components."),
        "elements": Rule("29.2.10", "An MF value has a length and its elements by index, in field order."),
        "matrix": Rule("5.3.1", "A matrix value keeps its elements when a script passes it on."),
        "image": Rule("29.2.10", "An SFImage has x, y and comp, and an array of one number per pixel with the "
                                     "first component in its highest byte."),
        "arithmetic": Rule("29.2.10", "Vector methods return the sum, difference, scaled value, dot and cross "
                                          "product, length and unit vector."),
        "rotation": Rule("29.2.10", "SFRotation turns a vector by the right-hand rule, inverts, interpolates, "
                                        "and is built from an axis and angle or from two directions."),
        "colour": Rule("29.2.10", "SFColor converts from and to hue in degrees, saturation and value.", "reading"),
    }
    STRUCTURED = {"SFVec2f": "xy", "SFVec2d": "xy", "SFVec3f": "xyz", "SFVec3d": "xyz", "SFVec4f": "xyzw",
                  "SFVec4d": "xyzw", "SFColor": "rgb", "SFColorRGBA": "rgba"}
    MATRICES = {"SFMatrix3f": 9, "SFMatrix3d": 9, "SFMatrix4f": 16, "SFMatrix4d": 16}
    SCALARS = ("Int32", "Float", "Double", "Time")

    def configure(self, rng: random.Random) -> None:
        self.rule = rng.choice([r for r in self.rules if r != "components"])
        self.type = {"matrix": rng.choice(sorted(self.MATRICES)), "image": "SFImage",
                     "arithmetic": rng.choice(("SFVec3f", "SFVec3d")), "rotation": "SFVec3f",
                     "colour": "SFColor"}.get(self.rule) or rng.choice(sorted(self.STRUCTURED))
        width = len(self.STRUCTURED.get(self.type, "")) or self.MATRICES.get(self.type, 0)
        scalar = self.rule == "elements" and rng.random() < 0.5
        if scalar:
            self.type = "SF" + rng.choice(self.SCALARS)
            width = 1
        colour = "Color" in self.type
        self.width = width
        for tick in (1, 3):
            count = rng.randint(2, 4) if self.rule == "elements" else 1
            if self.type == "SFImage":
                value = self.draw_image(rng)
            elif self.rule == "colour":
                value = [rng.choice((0, 30, 90, 150, 210, 270, 330)), rng.choice((0.25, 0.5, 1)),
                         rng.choice((0.5, 1))]
            else:
                value = [(rng.randint(1, 9)
                          if self.type in ("SFInt32", "SFTime") else rng.randint(0, 8) / 8 if colour
                          else rng.randint(1, 20) / 4 * rng.choice((1, -1))) for _ in range(count * width)]
            self.sends.append(Send(tick, "S.put", "MFFloat", value))

    @staticmethod
    def draw_image(rng: random.Random) -> list[int]:
        x, y, comp = rng.randint(1, 3), rng.randint(1, 2), rng.randint(1, 4)
        # MFInt32 carries the pixels in the harness, so none reaches its sign bit.
        return [x, y, comp] + [rng.randrange(256 ** min(comp, 3)) for _ in range(x * y)]

    def handlers(self) -> tuple[str, str, str]:
        """The type of `put`, the type of `echo` and the functions."""
        names = self.STRUCTURED.get(self.type, "")
        if self.rule == "construct":
            read = ", ".join([f"v.{n}" for n in names] + [f"v[{i}]" for i in range(len(names))])
            # The components in reverse order, so that a mere copy differs.
            args = ", ".join(f"v.{n}" for n in reversed(names))
            return self.type, self.type, (f"function put(v) {{ report = [{read}]; "
                                          f"echo = new {self.type}({args}); }}")
        if self.rule == "elements":
            many = "M" + self.type[1:]
            each = "".join(f"r.push(v[i].{n});" for n in names) or "r.push(Number(v[i]));"
            return many, many, ("function put(v) { var r = [v.length], back = []; "
                                f"for (var i = 0; i < v.length; ++i) {{ {each} back.unshift(v[i]); }} "
                                "report = r; echo = back; }")
        if self.rule == "matrix":
            return self.type, self.type, "function put(v) { echo = v; }"
        if self.rule == "image":
            # The image leaves the script and comes back through a ROUTE.
            return "MFInt32", "SFImage", (
                "function put(v) { echo = new SFImage(v[0], v[1], v[2], v.slice(3)); } "
                "function copied(i) { report = [i.x, i.y, i.comp].concat(i.array); }")
        if self.rule == "arithmetic":
            return self.type, "MFFloat", (
                f"function put(v) {{ var o = new {self.type}(1, 2, -2); function f(a) {{ return [a.x, a.y, a.z]; }} "
                "report = [v.dot(o), o.length()].concat(f(o.normalize())); "
                "echo = f(v.add(o)).concat(f(v.subtract(o)), f(v.multiply(4)), f(v.divide(2)), "
                "f(v.negate()), f(v.cross(o))); }")
        if self.rule == "rotation":
            return "SFVec3f", "MFFloat", (
                "function put(v) { function f(a) { return [a.x, a.y, a.z]; } "
                f"var r = new SFRotation(new SFVec3f(0, 0, 1), {math.pi / 2}), "
                "s = new SFRotation(new SFVec3f(0, 1, 0), new SFVec3f(0, 0, 2)); "
                "report = [s.x, s.y, s.z, s.angle].concat(f(r.getAxis())); "
                "echo = f(r.multVec(v)).concat(f(r.inverse().multVec(v)), f(s.multVec(v)), "
                f"f(new SFRotation(0, 0, 1, 0).slerp(new SFRotation(0, 0, 1, {math.pi}), 0.5).multVec(v))); }}")
        return "SFVec3f", "SFColor", (
            "function put(v) { var c = new SFColor(0, 0, 0); c.setHSV(v.x, v.y, v.z); "
            "echo = c; report = c.getHSV(); }")

    def xml(self, name: str) -> str:
        put, echo, code = self.handlers()
        types = {"put": put, "echo": echo, "report": "MFFloat", "copied": "SFImage"}
        fields = "".join(f'<field name="{f}" type="{types[f]}" accessType="{access}"/>'
                         for f, (_, access) in VALUE_FIELDS.items())
        script = (f'<Group DEF="{name}"><Script DEF="{name}_S" mustEvaluate="true">{fields}'
                  f"<![CDATA[ecmascript:\n{code}\n]]></Script></Group>")
        if self.rule == "image":
            script += (f'<ROUTE fromNode="{name}_S" fromField="echo" toNode="{name}_S" toField="copied"/>')
        return script

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        for s in sends:
            v, w = list(s.value), self.width
            report, reads = None, self.rule
            if self.rule == "construct":
                report, echo, reads = v + v, v[::-1], "components"
            elif self.rule == "elements":
                rows = [v[i:i + w] for i in range(0, len(v), w)]
                report, echo = [len(rows), *v], [c for row in reversed(rows) for c in row]
            elif self.rule == "matrix":
                echo = v
            elif self.rule == "image":
                report, echo = v, v
            elif self.rule == "arithmetic":
                o = (1.0, 2.0, -2.0)
                report = [xm.dot(v, o), 3.0, 1 / 3, 2 / 3, -2 / 3]
                echo = [*xm.add(v, o), *xm.sub(v, o), *(4 * c for c in v), *(c / 2 for c in v),
                        *(-c for c in v), v[1] * o[2] - v[2] * o[1],
                        v[2] * o[0] - v[0] * o[2], v[0] * o[1] - v[1] * o[0]]
            elif self.rule == "rotation":
                x, y, z = v
                report = [1.0, 0.0, 0.0, math.pi / 2, 0.0, 0.0, 1.0]
                echo = [-y, x, z, y, -x, z, x, -z, y, -y, x, z]
            else:
                report, echo = v if v[1] else [0.0, *v[1:]], list(hue_colour(*v))
            p.emit(s.tick, "S.echo", exact(echo, scale=10.0), self.rule)
            if report is not None:
                p.emit(s.tick, "S.report", exact(report, scale=10.0), reads)
        return p


# ------------------------------------------------------------ scene services

SERVICE_FIELDS = {"op": ("MFInt32", "inputOnly"), "seen": ("MFInt32", "outputOnly"),
                  "a": ("SFNode", "initializeOnly"), "b": ("SFNode", "initializeOnly"),
                  "group": ("SFNode", "initializeOnly")}


class ScriptSceneServices(Model):
    """A script edits routes, names and children of the running scene."""

    node = "Script"
    root = "Group"
    solo = True
    parts = {"S": "Script", "A": "Transform", "B": "Transform"}
    script_fields = {"S": SERVICE_FIELDS}
    outputs = {"S.seen": "MFInt32", "B.translation": "SFVec3f"}
    stored = {"B.translation": "SFVec3f"}
    covers = ("S.directOutput",)
    ticks = 24
    ADD, DROP, NAME, UNNAME, LOOK, CREATE, CHILD, PARSE = range(8)
    rules = {
        "routed": Rule("29.2.6", "A route added by addRoute carries later events."),
        "unrouted": Rule("29.2.6", "A route removed by deleteRoute carries none."),
        "routes": Rule("29.2.6", "routes lists each route once with its nodes and fields."),
        "named": Rule("29.2.10", "getNamedNode returns the node updateNamedNode gave the name."),
        "unnamed": Rule("29.2.10", "getNamedNode throws for a name removeNamedNode took away.", "reading"),
        "create": Rule("29.2.10", "createNode returns a new node that can become a child."),
        "parse": Rule("29.2.10", "createX3DFromString returns the root nodes of the text."),
    }

    def configure(self, rng: random.Random) -> None:
        for tick in range(1, self.clock.ticks):
            if tick % 2:
                self.sends.append(Send(tick, "S.op", "MFInt32", [rng.randrange(8), rng.randint(1, 9)]))
            else:
                self.sends.append(Send(tick, "A.set_translation", "SFVec3f", (rng.randint(1, 99), 0, 0)))

    def xml(self, name: str) -> str:
        fields = "".join(
            f'<field name="{f}" type="{t}" accessType="{access}">' + {
                "a": f'<Transform USE="{name}_A"/>', "b": f'<Transform USE="{name}_B"/>',
                "group": f'<Group USE="{name}_Kids"/>'}.get(f, "") + "</field>"
            for f, (t, access) in SERVICE_FIELDS.items())
        text = '<X3D profile="Full" version="4.0"><Scene>%s</Scene></X3D>'
        # The scale tells the nodes of every case in the scene apart.
        tag = int(name.strip("N") or 0) + 1
        return f"""<Group DEF="{name}"><Transform DEF="{name}_A" scale="{tag} 1 1"/>
          <Transform DEF="{name}_B" scale="{tag} 2 1"/><Group DEF="{name}_Kids"/>
          <Script DEF="{name}_S" directOutput="true" mustEvaluate="true">{fields}
          <![CDATA[ecmascript:
          function which(n) {{ return n.scale && n.scale.x == {tag} ? n.scale.y : 0; }}
          function mine() {{
            var all = Browser.currentScene.routes, n = 0;
            for (var i = 0; i < all.length; ++i)
              if (which(all[i].sourceNode) == 1 && which(all[i].destinationNode) == 2 &&
                  all[i].sourceField.indexOf('translation') == 0 &&
                  all[i].destinationField.indexOf('translation') >= 0) ++n;
            return n;
          }}
          function look() {{
            try {{ return which(Browser.currentScene.getNamedNode('{name}_Alias')); }}
            catch (e) {{ return 0; }}
          }}
          function op(v) {{
            var scene = Browser.currentScene, out = 0;
            if (v[0] == {self.ADD}) {{ Browser.addRoute(a, 'translation_changed', b, 'set_translation'); out = mine(); }}
            if (v[0] == {self.DROP}) {{
              if (mine()) Browser.deleteRoute(a, 'translation_changed', b, 'set_translation');
              out = mine();
            }}
            if (v[0] == {self.NAME}) {{ scene.updateNamedNode('{name}_Alias', v[1] % 2 ? a : b); out = look(); }}
            if (v[0] == {self.UNNAME}) {{ if (look()) scene.removeNamedNode('{name}_Alias'); out = look(); }}
            if (v[0] == {self.LOOK}) out = look();
            if (v[0] == {self.CREATE}) {{
              var t = scene.createNode('IntegerTrigger');
              t.integerKey = v[1];
              group.children = [t];
              out = 1;
            }}
            if (v[0] == {self.CHILD} && group.children.length)
              out = group.children.length * 100 + group.children[0].integerKey;
            if (v[0] == {self.PARSE}) {{
              var body = '';
              for (var i = 0; i < v[1]; ++i) body += '<IntegerTrigger integerKey="' + (i + 5) + '"/>';
              var nodes = Browser.createX3DFromString('{text}'.replace('%s', body)).rootNodes;
              out = nodes.length * 100 + nodes[v[1] - 1].integerKey;
            }}
            seen = [v[0], out];
          }}
          ]]></Script></Group>"""

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        routed, alias, child, place = False, 0, 0, (0.0, 0.0, 0.0)
        for tick in range(self.clock.ticks):
            for s in (s for s in sends if s.tick == tick):
                if s.field == "A.set_translation":
                    if routed:
                        place = s.value
                        p.emit(tick, "B.translation", exact(place), "routed")
                    else:
                        p.emit(tick, "B.translation", ANY, "unrouted", NEVER)
                    continue
                kind, n = s.value
                if kind in (self.ADD, self.DROP):
                    routed, rule = kind == self.ADD, "routes"
                    out = int(routed)
                elif kind in (self.NAME, self.UNNAME, self.LOOK):
                    if kind != self.LOOK:
                        alias = 0 if kind == self.UNNAME else 1 if n % 2 else 2
                    out, rule = alias, "named" if alias else "unnamed"
                elif kind == self.PARSE:
                    out, rule = 100 * n + n + 4, "parse"
                else:
                    child = 100 + n if kind == self.CREATE else child
                    out, rule = 1 if kind == self.CREATE else child, "create"
                p.emit(tick, "S.seen", exact([kind, out]), rule)
            p.store(tick, "B.translation", exact(place), "routed" if routed else "unrouted")
        return p


# ---------------------------------------------------------- whole scenes

SCENE_FIELDS = {"op": ("MFInt32", "inputOnly"), "seen": ("MFInt32", "outputOnly"),
                "shelf": ("SFNode", "initializeOnly"), "first": ("SFNode", "initializeOnly"),
                "second": ("SFNode", "initializeOnly")}


class ScriptScenes(Model):
    """A script makes scenes, hands them to the browser and sets the root nodes.

    Every third tick holds one request. A Group, the shelf, holds two
    Transforms the script can reach by field, by name and as children, and
    takes the nodes of a file createX3DFromURL names.
    """

    node = "Script"
    root = "Group"
    solo = True
    parts = {"S": "Script"}
    script_fields = {"S": SCENE_FIELDS}
    outputs = {"S.seen": "MFInt32", "S.loadURL": "MFString", "S.loadURL.parameter": "MFString",
               "S.replaceWorld": "MFString"}
    # Requests to the browser, which the runner reports as events of the Script.
    requests = ("S.loadURL", "S.loadURL.parameter", "S.replaceWorld")
    covers = ("S.url",)
    ticks = 28
    ROOTS, NAMES, SAME, LOAD, WORLD, BAD, FETCH, SHELF = range(8)
    BAD_TEXTS = ("<X3D", '<X3D profile="Full" version="4.0"><Scene><Group></Scene></X3D>', "",
                 "<Group><NoSuchNode/></Group>")
    rules = {
        "roots": Rule("29.2.10", "ISO/IEC 19777-1 7.3.3: rootNodes is writable, and the nodes assigned become the "
                      "scene's root nodes, in their order."),
        "made-name": Rule("29.2.10", "ISO/IEC 19777-1 7.3.4: A scene made from text answers getNamedNode with the "
                          "node the text gives that DEF name."),
        "made-update": Rule("29.2.10", "ISO/IEC 19777-1 7.3.4: updateNamedNode gives a name of that scene to "
                            "another node, and removeNamedNode takes it away."),
        "equals": Rule("29.2.10", "ISO/IEC 19777-1 4.3.3.1: equals() tells whether two references name one node, "
                       "however the script came by them."),
        "empty-text": Rule("29.2.6", "ISO/IEC 19775-2 6.3.16: Text with X3D statements but no node gives a scene "
                           "with no root nodes."),
        "bad-text": Rule("29.2.6", "ISO/IEC 19775-2 6.3.16: Text that is not valid X3D is an SAI_INVALID_X3D "
                         "error."),
        "load": Rule("29.2.6", "ISO/IEC 19775-2 6.3.14: loadURL asks the browser for the urls in their order."),
        "load-parameter": Rule("29.2.6", "ISO/IEC 19775-2 6.3.14: loadURL hands on its parameter list."),
        "world": Rule("29.2.6", "ISO/IEC 19775-2 6.3.12: replaceWorld replaces the world with the scene's root "
                      "nodes."),
        "no-world": Rule("29.2.6", "ISO/IEC 19775-2 6.3.12: replaceWorld with NULL leaves no content."),
        "from-url": Rule("29.2.6", "ISO/IEC 19775-2 6.3.18: createX3DFromURL brings the root nodes of the first "
                         "url that loads; reading: they reach the field within two ticks.",
                         "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        self.keys = [rng.randint(1, 40) for _ in range(3)]
        for tick in range(1, self.clock.ticks - 2, 3):
            kind = rng.randrange(self.SHELF)
            detail = {
                self.ROOTS: lambda: rng.sample(range(4), rng.randint(1, 4)),
                self.NAMES: lambda: [rng.randrange(3), rng.randint(1, 40)],
                self.SAME: lambda: [rng.randrange(6), rng.randrange(6)],
                self.LOAD: lambda: [rng.randint(1, 3), rng.randrange(2)],
                self.WORLD: lambda: [rng.randrange(4)],
                self.BAD: lambda: [rng.randrange(len(self.BAD_TEXTS) + 1)],
                self.FETCH: lambda: [rng.randrange(3)],
            }[kind]()
            if kind == self.ROOTS and 0 not in detail:
                detail[rng.randrange(len(detail))] = 0      # the script's own root stays
            self.sends.append(Send(tick, "S.op", "MFInt32", [kind, *detail]))
            if kind == self.FETCH:
                self.sends.append(Send(tick + 2, "S.op", "MFInt32", [self.SHELF]))

    def files(self, name: str) -> dict[str, str]:
        return {f"{name}-{i}.x3d": '<X3D profile="Full" version="4.0"><Scene>'
                + f'<Transform translation="{key} 0 0"/>' * (i + 1) + "</Scene></X3D>\n"
                for i, key in enumerate(self.keys)}

    def xml(self, name: str) -> str:
        fields = "".join(
            f'<field name="{f}" type="{t}" accessType="{access}">' + {
                "shelf": f'<Group USE="{name}_Shelf"/>', "first": f'<Transform USE="{name}_First"/>',
                "second": f'<Transform USE="{name}_Second"/>'}.get(f, "") + "</field>"
            for f, (t, access) in SCENE_FIELDS.items())
        text = '<X3D profile="Full" version="4.0"><Scene>%s</Scene></X3D>'
        bad = ", ".join(f"'{t}'" for t in (*self.BAD_TEXTS, text.replace("%s", "")))
        return f"""<Group DEF="{name}"><Group DEF="{name}_Shelf"><Transform DEF="{name}_First"/>
          <Transform DEF="{name}_Second"/></Group>
          <Script DEF="{name}_S" directOutput="true" mustEvaluate="true">{fields}
          <![CDATA[ecmascript:
          var pool, held;
          function make(body) {{ return Browser.createX3DFromString('{text}'.replace('%s', body)); }}
          function initialize() {{
            pool = [Browser.currentScene.getNamedNode('{name}')];
            var made = make('<Transform/><Transform/><Transform/>');
            for (var i = 0; i < 3; ++i) pool.push(made.rootNodes[i]);
            held = [first, second];
            for (i = 0; i < 2; ++i) held.push(shelf.children[i]);
            held.push(Browser.currentScene.getNamedNode('{name}_First'),
                      Browser.currentScene.getNamedNode('{name}_Second'));
          }}
          function key(scene, name) {{
            try {{ return scene.getNamedNode(name).integerKey; }} catch (e) {{ return -1; }}
          }}
          function op(v) {{
            var scene = Browser.currentScene, out = [v[0]], i, j;
            if (v[0] == {self.ROOTS}) {{
              var list = new MFNode();
              for (i = 1; i < v.length; ++i) list[i - 1] = pool[v[i]];
              scene.rootNodes = list;
              var now = scene.rootNodes;
              for (i = 0; i < now.length; ++i)
                for (j = 0; j < 4; ++j) if (now[i].equals(pool[j])) out.push(j);
            }}
            if (v[0] == {self.NAMES}) {{
              var made = make('<Group DEF="Top"><IntegerTrigger DEF="K" integerKey="' + v[2] +
                              '"/><IntegerTrigger DEF="L" integerKey="50"/></Group>');
              if (v[1] == 1) made.updateNamedNode('K', made.getNamedNode('L'));
              if (v[1] == 2) made.removeNamedNode('K');
              out.push(key(made, 'K'), key(made, 'L'), key(made, 'Nobody'));
            }}
            if (v[0] == {self.SAME}) out.push(held[v[1]].equals(held[v[2]]) ? 1 : 0);
            if (v[0] == {self.LOAD}) {{
              var urls = new MFString();
              for (i = 0; i < v[1]; ++i) urls[i] = 'world' + i + '.x3d';
              if (v[2]) Browser.loadURL(urls, new MFString('target=other'));
              else Browser.loadURL(urls, new MFString());
            }}
            if (v[0] == {self.WORLD}) {{
              var body = '';
              for (i = 0; i < v[1]; ++i) body += '<Group DEF="Root' + i + '"/>';
              Browser.replaceWorld(v[1] ? make(body) : null);
            }}
            if (v[0] == {self.BAD}) {{
              try {{ out.push(Browser.createX3DFromString([{bad}][v[1]]).rootNodes.length); }}
              catch (e) {{ out.push(e.code == X3DException.SAI_INVALID_X3D ? -1 : -2); }}
            }}
            if (v[0] == {self.FETCH})
              Browser.createX3DFromURL(new MFString('{name}-none.x3d', '{name}-' + v[1] + '.x3d'),
                                       shelf, 'set_children');
            if (v[0] == {self.SHELF})
              out.push(shelf.children.length, shelf.children[0].translation.x);
            seen = out;
          }}
          ]]></Script></Group>"""

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        fetched = 0
        for s in sends:
            kind, *v = s.value
            out, rule = [], "load"
            if kind == self.ROOTS:
                out, rule = v, "roots"
            elif kind == self.NAMES:
                out = [(v[1], 50, -1), (50, 50, -1), (-1, 50, -1)][v[0]]
                rule = "made-update" if v[0] else "made-name"
            elif kind == self.SAME:
                out, rule = [int(v[0] % 2 == v[1] % 2)], "equals"
            elif kind == self.LOAD:
                p.emit(s.tick, "S.loadURL", exact([f"world{i}.x3d" for i in range(v[0])]), "load")
                if v[1]:
                    p.emit(s.tick, "S.loadURL.parameter", exact(["target=other"]), "load-parameter")
                else:
                    p.emit(s.tick, "S.loadURL.parameter", ANY, "load-parameter", NEVER)
            elif kind == self.WORLD:
                rule = "world" if v[0] else "no-world"
                p.emit(s.tick, "S.replaceWorld", exact([f"Root{i}" for i in range(v[0])]), rule)
            elif kind == self.BAD:
                out, rule = ([0], "empty-text") if v[0] == len(self.BAD_TEXTS) else ([-1], "bad-text")
            elif kind == self.FETCH:
                fetched, rule = v[0], "from-url"
            else:
                out, rule = [fetched + 1, self.keys[fetched]], "from-url"
            p.emit(s.tick, "S.seen", exact([kind, *out]), rule)
        return p


class ScriptReload(Model):
    """A Script read from a file that is read again every autoRefresh seconds."""

    node = "Script"
    root = "Group"
    further = True
    solo = True
    parts = {"S": "Script"}
    script_fields = {"S": {"add": ("SFInt32", "inputOnly"), "kept": ("SFInt32", "inputOutput"),
                           "ready": ("SFInt32", "outputOnly"), "sum": ("SFInt32", "outputOnly"),
                           "seen": ("SFInt32", "outputOnly")}}
    outputs = {"S.ready": "SFInt32", "S.sum": "SFInt32", "S.seen": "SFInt32"}
    stored = {"S.kept": "SFInt32"}
    covers = ("S.url", "S.load", "S.autoRefresh", "S.autoRefreshTimeLimit", "S.field")
    rules = {
        "load": Rule("29.2.3", "initialize() runs once the program is read."),
        "deferred": Rule("9.3.2", "With load FALSE the program is not read, and nothing answers "
                         "an event."),
        "reload": Rule("29.3.1", "autoRefresh seconds after a load the program is read again and "
                       "initialize() runs."),
        "fresh": Rule("29.3.1", "A reload gives every field the value the file defines, and the "
                      "new program starts with none of the old one's state."),
        "running": Rule("29.2.1", "Between loads the program keeps its state, and the fields theirs."),
        "limit": Rule("9.3.2", "autoRefreshTimeLimit seconds after the first load the reloads "
                      "end.", "reading"),
        "off": Rule("9.3.2", "With autoRefresh 0 the program is not read again.", "reading"),
        "reload-tick": Rule("29.3.1", "Whether an event in the tick of a load reaches the old "
                            "program or the new is not stated.", "open"),
    }
    ticks = 32
    clocks = [(4, 0.0), (8, 100.0), (8, 4096.0)]
    PROGRAM = ("ecmascript:\nvar total = 0;\n"
               "function initialize() {{ ready = {start}; }}\n"
               "function add(value) {{ total += value; sum = total; seen = kept; kept = kept + value; }}\n")

    def configure(self, rng: random.Random) -> None:
        self.start, self.kept = rng.randint(1, 9), rng.randint(-9, 9)
        self.every = rng.choice((0, 3, 5, 7))
        self.limit = rng.choice((None, None, 6.5, 11.5))
        self.first = rng.choice((0, 0, rng.randint(2, 8)))      # the tick of the load
        if self.first:
            self.sends.append(Send(self.first, "S.load", "SFBool", True))
        for k in range(1, self.clock.ticks):
            if k != self.first and rng.random() < 0.6:
                self.sends.append(Send(k, "S.add", "SFInt32", rng.randint(1, 9)))

    def files(self, name: str) -> dict[str, str]:
        return {f"{name}-program.js": self.PROGRAM.format(start=self.start)}

    def xml(self, name: str) -> str:
        fields = "".join(f'<field name="{f}" type="{t}" accessType="{a}"'
                         + (f' value="{self.kept}"' if f == "kept" else "") + "/>"
                         for f, (t, a) in self.script_fields["S"].items())
        limit = "" if self.limit is None else \
            f' autoRefreshTimeLimit="{self.limit / self.clock.fps!r}"'
        return (f'<Group DEF="{name}"><Script DEF="{name}_S" url=\'"{name}-program.js"\' '
                f'load="{encode("SFBool", not self.first)}" '
                f'autoRefresh="{self.every / self.clock.fps!r}"{limit}>{fields}</Script></Group>')

    def predict(self, sends) -> Prediction:
        p = Prediction()
        added = {s.tick: s.value for s in sends if s.field == "S.add"}
        first = min((s.tick for s in sends if s.field == "S.load"), default=None) if self.first else 0
        total, kept, reloads = 0, self.kept, 0
        if first == 0:
            p.initial["S.ready"] = (exact(self.start), "load")
        for k in range(self.clock.ticks):
            loaded = first is not None and k >= first
            age = k - first if loaded else 0
            due = bool(self.every and age and age % self.every == 0)
            stopped = self.limit is not None and age > self.limit
            if first and k == first:
                p.emit(k, "S.ready", exact(self.start), "load")
            elif due and not stopped:
                p.emit(k, "S.ready", exact(self.start), "reload")
                total, kept, reloads = 0, self.kept, reloads + 1
                p.store(k, "S.kept", exact(kept), "fresh")
                if k in added:
                    for f in ("S.sum", "S.seen"):
                        p.emit(k, f, ANY, "reload-tick", OPEN)
                    # An event the new program takes leaves its state unknown.
                    p.stored.pop(k)
                    total = None
                continue
            elif due or not self.every:
                p.emit(k, "S.ready", ANY, "limit" if due else "off", NEVER)
            if k not in added:
                continue
            if not loaded:
                p.emit(k, "S.sum", ANY, "deferred", NEVER)
            elif total is None:
                for f in ("S.sum", "S.seen"):
                    p.emit(k, f, ANY, "reload-tick", OPEN)
            else:
                rule = "fresh" if reloads and not total else "running"
                p.emit(k, "S.seen", exact(kept), rule)
                total, kept = total + added[k], kept + added[k]
                p.emit(k, "S.sum", exact(total), rule)
                p.store(k, "S.kept", exact(kept), rule)
        return p


MODELS = [ScriptEvents, ScriptReload, ScriptNodeElements, ScriptValues, ScriptSceneServices, ScriptScenes]
