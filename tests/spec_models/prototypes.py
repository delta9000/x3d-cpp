"""Prototypes (ISO/IEC 19775-1 4.4.4 and 4.4.5), read from the clause.

PrototypeTree declares up to four prototypes, each built from instances of the
one before, inside a Group or as the body's own first nodes. The first holds a
Script that answers an integer v with gain * v + offset and, routed from it, an
IntegerTrigger that sends the answer. Every later body holds one or two
instances: each of their fields has the interface's default, a value of its
own, or an IS to the enclosing interface, and the second instance takes the
enclosing input or a ROUTE from the first. Two instances of the last prototype
stand in the scene and share one input.
The declarations stand in the scene, each inside the body that uses it, or in
a file an EXTERNPROTO names.

Every body reuses the same DEF names, so an answer also depends on each
instance having names, nodes and state of its own.
"""

from __future__ import annotations

import random
from dataclasses import dataclass

from .framework import NEVER, Model, Prediction, Rule, Send, exact

DEFAULT, OWN, IS = "default", "own", "is"
VALUE_ACCESS = ("initializeOnly", "inputOutput")


@dataclass(frozen=True)
class Inner:
    """How a body writes one instance of the prototype before."""

    gain: tuple                 # (DEFAULT, None), (OWN, value) or (IS, None)
    offset: tuple
    chained: bool               # its input is the first instance's output


@dataclass(frozen=True)
class Declaration:
    gain: int                   # interface defaults
    offset: int
    offset_access: str
    inners: tuple[Inner, ...] = ()   # none: the Script itself
    shown: int = 0              # the instance whose output is the interface's
    peer: bool = False          # the IntegerTrigger stands beside the first node
    bare: bool = False          # no Group: the first instance is the body's first node


class Instance:
    """One instance with its own copy of the body's state (4.4.4.2)."""

    def __init__(self, decls, gain=None, offset=None):
        self.decl = decl = decls[-1]
        self.gain = decl.gain if gain is None else gain
        self.offset = decl.offset if offset is None else offset
        self.inner = []
        for spec in decl.inners:
            below = decls[-2]
            gain = {DEFAULT: None, OWN: spec.gain[1], IS: self.gain}[spec.gain[0]]
            offset = {DEFAULT: None, OWN: spec.offset[1], IS: self.offset}[spec.offset[0]]
            # An inputOnly interface field brings events and no initial value.
            if spec.offset[0] == IS and decl.offset_access not in VALUE_ACCESS:
                offset = below.offset
            self.inner.append(Instance(decls[:-1], gain, offset))

    def answer(self, v: int) -> int:
        if not self.inner:
            return self.gain * v + self.offset
        out = []
        for spec, inner in zip(self.decl.inners, self.inner):
            out.append(inner.answer(out[0] if spec.chained else v))
        return out[self.decl.shown]

    def set_offset(self, v: int) -> int:
        """The number of Scripts whose offset the event reaches."""
        if not self.inner:
            self.offset = v
            return 1
        return sum(inner.set_offset(v) for spec, inner in zip(self.decl.inners, self.inner)
                   if spec.offset[0] == IS)


class PrototypeTree(Model):
    node = "ProtoDeclare"
    root = "Group"
    parts = {name: "IntegerTrigger" for name in ("V", "OA", "OB", "RA", "RB", "EA", "EB", "T")}
    outputs = {f"{name}.integerKey": "SFInt32" for name in ("RA", "RB", "EA", "EB", "T")}
    stored = {"RA.integerKey": "SFInt32", "RB.integerKey": "SFInt32"}
    covers = ()
    ticks = 16
    rules = {
        "definition": Rule("4.4.4.3", "An event into an inputOnly interface field reaches the "
                           "body field its IS names, the body's own ROUTEs carry it on, and an "
                           "outputOnly interface field sends what its body field sends."),
        "instance-value": Rule("4.4.4.2", "A field the instance gives a value starts with it."),
        "default-value": Rule("4.4.4.2", "A field the instance leaves out starts with the "
                              "interface's default."),
        "nested-value": Rule("4.4.4.3", "A nested instance's field with an IS takes the enclosing "
                             "interface field's value, the enclosing instance's own or the "
                             "default, in place of its own prototype's default."),
        "input-only": Rule("4.4.4.3", "Table 4.4 lets an inputOnly interface field name an "
                           "inputOutput body field; it carries no value, so the body field starts "
                           "with its own prototype's default.", "reading"),
        "copies": Rule("4.4.4.2", "Each instance is a complete copy: an offset set on one "
                       "changes no other instance of any level."),
        "set-field": Rule("4.4.4.2", "An event sent to an inputOutput interface field sets every "
                          "body field with an IS to it, at any depth."),
        "changed": Rule("4.4.4.2", "An inputOutput interface field also stands for its _changed "
                        "output: a value set is sent on."),
        "peer": Rule("4.4.4.3", "A node or instance after the first in a body is not rendered "
                     "but takes and sends events."),
        "scope": Rule("4.4.4.4", "DEF names in a body are its own: a scene node of the same name "
                      "receives none of its events."),
        "local-prototype": Rule("4.4.4.4", "A PROTO nested in a body is known to that body."),
        "external": Rule("4.4.5.2", "An EXTERNPROTO's instance works as the PROTO its url names, "
                         "defaults included; reading: a local file has loaded by the fourth "
                         "tick.", "reading"),
        "last": Rule("4.4.2.2", "An IntegerTrigger keeps the last integerKey it received."),
    }

    # ------------------------------------------------------------ configure

    def configure(self, rng: random.Random) -> None:
        def value():
            return rng.randint(-9, 9)

        def source(has_is):
            kind = rng.choice((DEFAULT, OWN, IS, IS) if has_is else (DEFAULT, OWN))
            return kind, value() if kind == OWN else None

        decls = [Declaration(rng.randint(2, 4), value(), "inputOutput", peer=rng.random() < 0.4)]
        for _ in range(rng.choice((0, 1, 1, 2, 2, 3))):
            access = rng.choice(("inputOutput", "inputOutput", "initializeOnly", "inputOnly"))
            below = decls[-1]
            # Table 4.4: only an inputOutput body field takes any interface access.
            possible = access == below.offset_access or below.offset_access == "inputOutput"
            count = rng.choice((1, 2))
            inners = tuple(Inner(source(True) if rng.random() < 0.9 else (DEFAULT, None),
                                 source(possible) if below.offset_access in VALUE_ACCESS
                                 else ((IS, None) if possible else (DEFAULT, None)),
                                 i == 1 and rng.random() < 0.6)
                           for i in range(count))
            decls.append(Declaration(rng.randint(2, 4), value(), access, inners,
                                     count - 1 if inners[-1].chained else rng.randrange(count),
                                     bare=rng.random() < 0.4))
        self.decls = tuple(decls)
        self.place = rng.choice(("scene", "scene", "nested", "external"))
        top = decls[-1]
        takes_value = top.offset_access in VALUE_ACCESS
        self.own = tuple((rng.randint(2, 4) if rng.random() < 0.6 else None,
                          value() if takes_value and rng.random() < 0.6 else None)
                         for _ in "AB")
        for k in range(3, self.clock.ticks):
            pick = rng.random()
            if pick < 0.6 or top.offset_access == "initializeOnly":
                self.sends.append(Send(k, "V.set_integerKey", "SFInt32", value()))
            elif pick < 0.9:
                self.sends.append(Send(k, f"O{rng.choice('AB')}.set_integerKey", "SFInt32",
                                       value()))

    # ---------------------------------------------------------------- xml

    @staticmethod
    def interface(decl: Declaration, external=False) -> str:
        def field(name, kind, access, value=None):
            text = "" if value is None or external else f' value="{value}"'
            return f'<field name="{name}" type="{kind}" accessType="{access}"{text}/>'

        offset = decl.offset if decl.offset_access in VALUE_ACCESS else None
        return (field("gain", "SFInt32", "initializeOnly", decl.gain)
                + field("offset", "SFInt32", decl.offset_access, offset)
                + field("ask", "SFInt32", "inputOnly") + field("answer", "SFInt32", "outputOnly"))

    def body(self, name: str, level: int) -> str:
        decl = self.decls[level]
        if not level:
            trigger = (f'<IntegerTrigger DEF="{name}_T"><IS>'
                       '<connect nodeField="integerKey" protoField="answer"/></IS></IntegerTrigger>')
            text = (f'<Group><Script DEF="{name}_S">'
                    '<field name="gain" type="SFInt32" accessType="initializeOnly"/>'
                    '<field name="offset" type="SFInt32" accessType="inputOutput"/>'
                    '<field name="ask" type="SFInt32" accessType="inputOnly"/>'
                    '<field name="sum" type="SFInt32" accessType="outputOnly"/>'
                    '<IS><connect nodeField="gain" protoField="gain"/>'
                    '<connect nodeField="offset" protoField="offset"/>'
                    '<connect nodeField="ask" protoField="ask"/></IS>'
                    '<![CDATA[ecmascript: function ask(v) { sum = gain * v + offset; }]]></Script>')
            text += f"</Group>{trigger}" if decl.peer else f"{trigger}</Group>"
            return text + (f'<ROUTE fromNode="{name}_S" fromField="sum" toNode="{name}_T" '
                           'toField="set_integerKey"/>')
        text = routes = ""
        for i, spec in enumerate(decl.inners):
            values = connects = ""
            for field, (kind, value) in (("gain", spec.gain), ("offset", spec.offset)):
                if kind == OWN:
                    values += f'<fieldValue name="{field}" value="{value}"/>'
                elif kind == IS:
                    connects += f'<connect nodeField="{field}" protoField="{field}"/>'
            if spec.chained:
                routes += (f'<ROUTE fromNode="{name}_S" fromField="answer" '
                           f'toNode="{name}_T" toField="ask"/>')
            else:
                connects += '<connect nodeField="ask" protoField="ask"/>'
            if i == decl.shown:
                connects += '<connect nodeField="answer" protoField="answer"/>'
            text += (f'<ProtoInstance name="{name}_P{level - 1}" DEF="{name}_{"ST"[i]}">{values}'
                     + (f"<IS>{connects}</IS>" if connects else "") + "</ProtoInstance>")
        return (text if decl.bare else f"<Group>{text}</Group>") + routes

    def declarations(self, name: str) -> str:
        nested = ""
        for level, decl in enumerate(self.decls):
            before = nested if self.place == "nested" else ""
            text = (f'<ProtoDeclare name="{name}_P{level}"><ProtoInterface>{self.interface(decl)}'
                    f"</ProtoInterface><ProtoBody>{before}{self.body(name, level)}</ProtoBody>"
                    "</ProtoDeclare>")
            nested = text if self.place == "nested" else nested + text
        return nested

    def files(self, name: str) -> dict[str, str]:
        if self.place != "external":
            return {}
        return {f"{name}-prototypes.x3d":
                f'<X3D profile="Full" version="4.0"><Scene>{self.declarations(name)}</Scene></X3D>\n'}

    def xml(self, name: str) -> str:
        top = len(self.decls) - 1
        if self.place == "external":
            declare = (f'<ExternProtoDeclare name="{name}_P{top}" '
                       f"url='\"{name}-prototypes.x3d#{name}_P{top}\"'>"
                       f"{self.interface(self.decls[-1], external=True)}</ExternProtoDeclare>")
        else:
            declare = self.declarations(name)

        def route(a, x, b, y):
            return (f'<ROUTE fromNode="{name}_{a}" fromField="{x}" '
                    f'toNode="{name}_{b}" toField="{y}"/>')

        text = "".join(f'<IntegerTrigger DEF="{name}_{part}"/>' for part in self.parts)
        for who, (gain, offset) in zip("AB", self.own):
            text += f'<ProtoInstance name="{name}_P{top}" DEF="{name}_I{who}">'
            text += f'<fieldValue name="gain" value="{gain}"/>' if gain is not None else ""
            text += f'<fieldValue name="offset" value="{offset}"/>' if offset is not None else ""
            text += "</ProtoInstance>"
        for who in "AB":
            text += route("V", "integerKey_changed", f"I{who}", "ask")
            text += route(f"I{who}", "answer", f"R{who}", "set_integerKey")
            access = self.decls[-1].offset_access
            if access != "initializeOnly":
                text += route(f"O{who}", "integerKey_changed", f"I{who}",
                              "set_offset" if access == "inputOutput" else "offset")
            if access == "inputOutput" and Instance(self.decls).set_offset(0) == 1:
                text += route(f"I{who}", "offset_changed", f"E{who}", "set_integerKey")
        return f'{declare}<Group DEF="{name}">{text}</Group>'

    # ------------------------------------------------------------ predict

    def value_rules(self, own) -> set[str]:
        """The rules that decide where the Scripts' values come from."""
        rules = {"default-value" if v is None else "instance-value" for v in own}
        for decl in self.decls[1:]:
            for spec in decl.inners:
                for field in ("gain", "offset"):
                    kind = getattr(spec, field)[0]
                    if kind == IS and field == "offset" and decl.offset_access == "inputOnly":
                        rules.add("input-only")
                    else:
                        rules.add({DEFAULT: "default-value", OWN: "instance-value",
                                   IS: "nested-value"}[kind])
        return rules

    def predict(self, sends) -> Prediction:
        p = Prediction()
        state = {who: Instance(self.decls, *own) for who, own in zip("AB", self.own)}
        touched: set[str] = set()
        last = {}
        for s in sends:
            if s.field.startswith("V."):
                for who in "AB":
                    if self.decls[0].peer or any(d.bare and d.shown for d in self.decls):
                        p.note("peer")
                    if self.place != "scene":
                        p.note("local-prototype" if self.place == "nested" else "external")
                    if touched - {who}:
                        p.note("copies")
                    if who in touched:
                        p.note("set-field")
                    else:
                        for rule in sorted(self.value_rules(self.own["AB".index(who)])):
                            p.note(rule)
                    last[who] = state[who].answer(s.value)
                    p.emit(s.tick, f"R{who}.integerKey", exact(last[who]), "definition")
                    p.store(s.tick, f"R{who}.integerKey", exact(last[who]), "last")
                p.emit(s.tick, "T.integerKey", exact(0), "scope", NEVER)
            else:
                who = s.field[1]
                reached = state[who].set_offset(s.value)
                if reached:
                    touched.add(who)
                if self.decls[-1].offset_access == "inputOutput" and reached == 1:
                    p.emit(s.tick, f"E{who}.integerKey", exact(s.value), "changed")
        return p


MODELS = [PrototypeTree]
