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

PrototypeNodes covers interface fields that hold nodes: default nodes, nodes an
instance gives, nodes shared by USE, and nodes sent and read by ROUTEs.
"""

from __future__ import annotations

import random
from dataclasses import dataclass

from .framework import NEVER, FrameCheck, Model, Prediction, Rule, Send, exact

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
    parts = {**{name: "IntegerTrigger" for name in ("V", "OA", "OB", "RA", "RB", "EA", "EB", "T")},
             "IA": "ProtoInstance"}
    outputs = {f"{name}.integerKey": "SFInt32" for name in ("RA", "RB", "EA", "EB", "T")}
    stored = {"RA.integerKey": "SFInt32", "RB.integerKey": "SFInt32"}
    covers = ("IA.fieldValue",)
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

        text = "".join(f'<IntegerTrigger DEF="{name}_{part}"/>' for part, tag in self.parts.items()
                       if tag == "IntegerTrigger")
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


# -------------------------------------------------------- node-valued fields

SHARED, EMPTY = "shared", "empty"


class Drawn:
    """One node: a Material by its transparency, or a Transform by its x."""

    def __init__(self, value: float, rule: str, named: str = ""):
        self.value, self.rule, self.named = value, rule, named


class NodeBody:
    """An instance of the inner prototype: what its interface fields hold."""

    def __init__(self, place: float, mat, kids):
        self.place, self.mat, self.kids = place, mat, kids


class PrototypeNodes(Model):
    """Interface fields of type SFNode and MFNode.

    The inner prototype draws two boxes with the material its field `mat`
    holds and the nodes its field `kids` holds; a Script in the body writes the
    transparency of that material. The outer prototype, when there is one,
    holds two instances of it. The scene draws two materials and two
    Transforms of its own, which instances and events hand to the prototypes.
    """

    node = "ProtoInstance"
    root = "Group"
    parts = {"M1": "Material", "M2": "Material", "T1": "Transform", "T2": "Transform",
             "S": "Script"}
    script_fields = {"S": {"op": ("MFInt32", "inputOnly"), "pokeA": ("SFFloat", "inputOnly"),
                           "pokeB": ("SFFloat", "inputOnly"), "matSeen": ("MFFloat", "outputOnly"),
                           "kidsSeen": ("MFFloat", "outputOnly")}}
    outputs = {"S.matSeen": "MFFloat", "S.kidsSeen": "MFFloat"}
    covers = ()
    ticks = 8
    feed_ticks = (0, 4, 7)
    PLACES = {"A": 100.0, "B": 200.0}
    INNER = 40.0        # the second inner instance's offset
    rules = {
        "default-node": Rule("4.4.4.2", "An instance that leaves out a node-valued field starts "
                             "with the interface's default nodes."),
        "own-default": Rule("4.4.4.2", "Each instance has default nodes of its own: a change in "
                            "one instance's changes no other's."),
        "node-value": Rule("4.4.4.2", "Nodes an instance gives a field take the place of the "
                           "default, in their order."),
        "empty-value": Rule("4.4.4.2", "An MFNode field an instance gives no nodes starts empty."),
        "shared-node": Rule("4.4.3", "A node handed over by USE is the scene's own node: a change "
                            "to it shows in every place that uses it."),
        "same-node": Rule("4.4.4.3", "Every body field with an IS to one interface field holds "
                          "the same node, so a change to it shows in each."),
        "nested-node": Rule("4.4.4.3", "A nested instance's field with an IS holds the node of the "
                            "enclosing interface field, and without one its own default."),
        "set-node": Rule("4.4.4.3", "A node sent to an interface field replaces the node in every "
                         "body field with an IS to it, and in no other instance."),
        "set-null": Rule("4.4.4.3", "NULL, or no nodes, sent to an interface field takes the "
                         "node out of the body."),
        "node-out": Rule("4.4.4.2", "The _changed output of an inputOutput interface field sends "
                         "the node it was set to."),
        "external-node": Rule("4.4.5.2", "Through an EXTERNPROTO the default nodes are those of "
                              "the PROTO its url names."),
    }

    # ------------------------------------------------------------ configure

    def configure(self, rng: random.Random) -> None:
        values = rng.sample(range(1, 16), 9)
        self.mats = [v / 16 for v in values[:2]]            # M1, M2
        self.xs = [float(v) for v in rng.sample(range(2, 15), 6)]   # T1, T2, defaults, own
        self.default_mat = {"inner": values[2] / 16, "outer": values[3] / 16}
        self.own_mat = {"A": values[4] / 16, "B": values[5] / 16}
        self.outer = rng.random() < 0.5
        self.place = rng.choice(("scene", "scene", "external"))
        # Whether each inner instance connects mat and kids to the outer interface.
        self.connect = [(rng.random() < 0.75, rng.random() < 0.75) for _ in range(2)]
        self.given = {who: (rng.choice((DEFAULT, DEFAULT, OWN, SHARED)),
                            rng.choice((DEFAULT, DEFAULT, OWN, SHARED, EMPTY))) for who in "AB"}
        for k in range(2, self.clock.ticks):
            pick = rng.random()
            if pick < 0.35:
                self.sends.append(Send(k, f"S.poke{rng.choice('AB')}", "SFFloat",
                                       rng.randint(1, 15) / 16))
            elif pick < 0.75:
                field = rng.randrange(2)
                self.sends.append(Send(k, "S.op", "MFInt32", [
                    rng.randrange(2), field, rng.randrange(4 if field else 3)]))
            elif pick < 0.88:
                self.sends.append(Send(k, f"M{rng.randint(1, 2)}.set_transparency", "SFFloat",
                                       rng.randint(1, 15) / 16))
            else:
                self.sends.append(Send(k, f"T{rng.randint(1, 2)}.set_translation", "SFVec3f",
                                       (float(rng.randint(2, 14)), 0.0, 0.0)))

    # ---------------------------------------------------------------- xml

    @staticmethod
    def kid(x: float) -> str:
        return (f'<Transform translation="{x:g} 0 0"><Shape><Appearance><Material/></Appearance>'
                "<Box/></Shape></Transform>")

    def interface(self, level: str, external: bool = False) -> str:
        mat = kids = ""
        if not external:
            mat = f'<Material transparency="{self.default_mat[level]}"/>'
            kids = self.kid(self.xs[2 if level == "inner" else 3])
        return (f'<field name="mat" type="SFNode" accessType="inputOutput">{mat}</field>'
                f'<field name="kids" type="MFNode" accessType="inputOutput">{kids}</field>'
                '<field name="poke" type="SFFloat" accessType="inputOnly"/>')

    def declarations(self, name: str) -> str:
        def connect(*names):
            return "<IS>" + "".join(f'<connect nodeField="{a}" protoField="{b}"/>'
                                    for a, b in names) + "</IS>"

        box = f"<Shape><Appearance>{connect(('material', 'mat'))}</Appearance><Box/></Shape>"
        text = (f'<ProtoDeclare name="{name}_In"><ProtoInterface>{self.interface("inner")}'
                f"</ProtoInterface><ProtoBody><Group>{box}"
                f'<Transform translation="0 4 0">{box}</Transform>'
                f"<Transform>{connect(('children', 'kids'))}</Transform>"
                '<Script directOutput="true"><field name="held" type="SFNode" '
                'accessType="inputOutput"/><field name="poke" type="SFFloat" accessType="inputOnly"/>'
                f"{connect(('held', 'mat'), ('poke', 'poke'))}<![CDATA[ecmascript: "
                "function poke(v) { if (held) held.transparency = v; }]]></Script>"
                "</Group></ProtoBody></ProtoDeclare>")
        if self.outer:
            body = ""
            for i, (mat, kids) in enumerate(self.connect):
                names = ([("mat", "mat")] if mat else []) + ([("kids", "kids")] if kids else [])
                body += (f'<Transform translation="{i * self.INNER:g} 0 0"><ProtoInstance '
                         f'name="{name}_In">{connect(*names, ("poke", "poke"))}</ProtoInstance>'
                         "</Transform>")
            text += (f'<ProtoDeclare name="{name}_Out"><ProtoInterface>{self.interface("outer")}'
                     f"</ProtoInterface><ProtoBody><Group>{body}</Group></ProtoBody></ProtoDeclare>")
        return text

    def files(self, name: str) -> dict[str, str]:
        if self.place != "external":
            return {}
        return {f"{name}-nodes.x3d": '<X3D profile="Full" version="4.0"><Scene>'
                                     f"{self.declarations(name)}</Scene></X3D>\n"}

    def xml(self, name: str) -> str:
        used = f"{name}_{'Out' if self.outer else 'In'}"
        text = self.declarations(name)
        if self.place == "external":
            text = (f'<ExternProtoDeclare name="{used}" url=\'"{name}-nodes.x3d#{used}"\'>'
                    f"{self.interface('', external=True)}</ExternProtoDeclare>")
        text += f'<Group DEF="{name}">'
        for i, v in enumerate(self.mats, 1):
            text += (f'<Shape DEF="{name}_R{i}"><Appearance><Material DEF="{name}_M{i}" '
                     f'transparency="{v}"/></Appearance><Box/></Shape>')
        for i, x in enumerate(self.xs[:2], 1):
            text += self.kid(x).replace("<Transform", f'<Transform DEF="{name}_T{i}"', 1)
        for who, (mat, kids) in self.given.items():
            at = "AB".index(who)
            value = {DEFAULT: None, OWN: f'<Material transparency="{self.own_mat[who]}"/>',
                     SHARED: f'<Material USE="{name}_M1"/>'}[mat]
            fields = f'<fieldValue name="mat">{value}</fieldValue>' if value else ""
            value = {DEFAULT: None, EMPTY: "", SHARED: f'<Transform USE="{name}_T1"/>',
                     OWN: f'<Transform USE="{name}_T2"/>{self.kid(self.xs[4 + at])}'}[kids]
            fields += f'<fieldValue name="kids">{value}</fieldValue>' if value is not None else ""
            text += (f'<Transform translation="{self.PLACES[who]:g} 0 0"><ProtoInstance '
                     f'name="{used}" DEF="{name}_I{who}">{fields}</ProtoInstance></Transform>')

        def field(n, kind, access, value=""):
            return f'<field name="{n}" type="{kind}" accessType="{access}">{value}</field>'

        text += f'<Script DEF="{name}_S" directOutput="true">' + field("op", "MFInt32", "inputOnly")
        text += field("mats", "MFNode", "initializeOnly",
                      "".join(f'<Material USE="{name}_M{i}"/>' for i in (1, 2)))
        text += field("kids", "MFNode", "initializeOnly",
                      "".join(f'<Transform USE="{name}_T{i}"/>' for i in (1, 2)))
        for who in "AB":
            text += field(f"mat{who}", "SFNode", "outputOnly") + field(f"kids{who}", "MFNode", "outputOnly")
            text += field(f"gotMat{who}", "SFNode", "inputOnly") + field(f"gotKids{who}", "MFNode", "inputOnly")
            text += field(f"poke{who}", "SFFloat", "inputOnly") + field(f"to{who}", "SFFloat", "outputOnly")
        text += field("matSeen", "MFFloat", "outputOnly") + field("kidsSeen", "MFFloat", "outputOnly")
        text += """<![CDATA[ecmascript:
          function op(v) {
            var m = v[2] ? mats[v[2] - 1] : null;
            var k = [new MFNode(), new MFNode(kids[0]), new MFNode(kids[1]), new MFNode(kids[1], kids[0])][v[2]];
            if (v[1]) { if (v[0]) kidsB = k; else kidsA = k; }
            else { if (v[0]) matB = m; else matA = m; }
          }
          function mat(who, m) { matSeen = m ? [who, m.transparency] : [who]; }
          function list(who, k) {
            var r = [who];
            for (var i = 0; i < k.length; ++i) r.push(k[i].translation.x);
            kidsSeen = r;
          }
          function pokeA(v) { toA = v; } function pokeB(v) { toB = v; }
          function gotMatA(m) { mat(0, m); } function gotMatB(m) { mat(1, m); }
          function gotKidsA(k) { list(0, k); } function gotKidsB(k) { list(1, k); }
          ]]></Script>"""
        for who in "AB":
            text += (f'<ROUTE fromNode="{name}_S" fromField="to{who}" toNode="{name}_I{who}" '
                     'toField="poke"/>')
            for f, got in (("mat", "gotMat"), ("kids", "gotKids")):
                text += (f'<ROUTE fromNode="{name}_S" fromField="{f}{who}" toNode="{name}_I{who}" '
                         f'toField="set_{f}"/><ROUTE fromNode="{name}_I{who}" '
                         f'fromField="{f}_changed" toNode="{name}_S" toField="{got}{who}"/>')
        return text + "</Group>"

    # ------------------------------------------------------------ predict

    def bodies(self, who: str) -> list[NodeBody]:
        """The inner instances of `who`, each with the nodes it starts with."""
        mat, kids = self.given[who]
        default = "external-node" if self.place == "external" else "default-node"
        own = Drawn(self.own_mat[who], "node-value")

        def defaults(level):
            return (Drawn(self.default_mat[level], default),
                    [Drawn(self.xs[2 if level == "inner" else 3], default)])

        base = defaults("outer" if self.outer else "inner")
        held = {DEFAULT: base[0], OWN: own, SHARED: self.scene["M1"]}[mat]
        list_ = {DEFAULT: base[1], EMPTY: [], SHARED: [self.scene["T1"]],
                 OWN: [self.scene["T2"], Drawn(self.xs[4 + "AB".index(who)], "node-value")]}[kids]
        place = self.PLACES[who]
        if not self.outer:
            return [NodeBody(place, held, list_)]
        out = []
        for i, (mat, kids) in enumerate(self.connect):
            inner = defaults("inner")
            out.append(NodeBody(place + i * self.INNER, held if mat else inner[0],
                                list_ if kids else inner[1]))
        return out

    def feed(self, p: Prediction, tick: int, state, emptied) -> None:
        """What each placement draws, in the scene's order."""
        checks = p.frames.setdefault(tick, [])
        seen: dict[str, int] = {}

        def add(key, rule, x, y, transparency):
            seen[key] = n = seen.get(key, 0) + 1

            def check(item):
                if not item:
                    return False
                at, alpha = item["origin"], item["material"]["transparency"]
                return (abs(at[0] - x) < 1e-3 and abs(at[1] - y) < 1e-3
                        and abs(alpha - transparency) < 1e-5)
            checks.append(FrameCheck(key if n == 1 else f"{key}@{n}", rule,
                                     f"at {x:g} {y:g}, transparency {transparency:g}", check))

        for i in (1, 2):
            add(f"R{i}", "shared-node", 0, 0, self.scene[f"M{i}"].value)
            add(f"T{i}", "shared-node", self.scene[f"T{i}"].value, 0, 0)
        for who, bodies in state.items():
            for body in bodies:
                nested = self.outer and tick == 0
                rule = "set-null" if body.mat is None else body.mat.rule
                value = 0 if body.mat is None else body.mat.value
                add(f"I{who}", "nested-node" if nested else rule, body.place, 0, value)
                add(f"I{who}", "same-node", body.place, 4, value)
                for node in body.kids:
                    add(node.named or f"I{who}", "nested-node" if nested else node.rule,
                        body.place + node.value, 0, 0)
        for key in ("T1", "T2", "IA", "IB"):
            n = seen.get(key, 0) + 1
            rule = emptied.get(key, "empty-value" if key[0] == "I" else "shared-node")
            checks.append(FrameCheck(key if n == 1 else f"{key}@{n}", rule, "nothing more drawn",
                                     lambda item: not item))

    def predict(self, sends) -> Prediction:
        p = Prediction()
        self.scene = {f"M{i}": Drawn(v, "set-node", f"M{i}") for i, v in enumerate(self.mats, 1)}
        self.scene.update({f"T{i}": Drawn(x, "set-node", f"T{i}")
                           for i, x in enumerate(self.xs[:2], 1)})
        state = {who: self.bodies(who) for who in "AB"}
        by_tick = {s.tick: s for s in sends}
        emptied: dict[str, str] = {}
        for tick in range(self.clock.ticks):
            s = by_tick.get(tick)
            if s is None:
                pass
            elif s.field == "S.op":
                who, kids, which = "AB"[s.value[0]], s.value[1], s.value[2]
                M, T = ([self.scene[f"{c}{i}"] for i in (1, 2)] for c in "MT")
                connected = [body for i, body in enumerate(state[who])
                             if not self.outer or self.connect[i][kids]]
                if kids:
                    nodes = [[], [T[0]], [T[1]], [T[1], T[0]]][which]
                    for body in connected:
                        body.kids = nodes
                    value = [n.value for n in nodes]
                    emptied[f"I{who}"] = "set-null"
                else:
                    node = M[which - 1] if which else None
                    for body in connected:
                        body.mat = node
                    value = [node.value] if node else []
                p.emit(tick, "S.kidsSeen" if kids else "S.matSeen", exact(["AB".index(who), *value]),
                       "node-out")
            elif s.field.startswith("S.poke"):
                for body in state[s.field[-1]]:
                    if body.mat is not None:
                        body.mat.value = s.value
                        if body.mat.rule in ("default-node", "external-node"):
                            body.mat.rule = "own-default"
            else:
                node = self.scene[s.field[:2]]
                node.value = s.value if s.field[0] == "M" else s.value[0]
            if tick in self.feed_ticks:
                self.feed(p, tick, state, emptied)
        return p


MODELS = [PrototypeTree, PrototypeNodes]
