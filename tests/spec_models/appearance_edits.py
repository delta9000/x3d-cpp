"""An Appearance whose property nodes and shaders arrive, change and leave by event
(ISO/IEC 19775-1 clauses 12.4.2 and 31.2.2.3).

The Appearance is authored with some of its nodes. Events then put another node
in a field, take one away with NULL, or write the fields of one in place. The
host's record must be the one a scene authored in the final state gives.
"""

from __future__ import annotations

import random

from .framework import Rule, encode, exact
from .geometry import Check, MeshModel, MeshPrediction
from .shape import (GEOMETRY, MATERIALS, AcousticProperties, FillProperties, LineProperties,
                    PointProperties, attributes)

PROPERTIES = {"acousticProperties": AcousticProperties, "fillProperties": FillProperties,
              "lineProperties": LineProperties, "pointProperties": PointProperties}
# What the record holds of a property while its field is NULL (12.4.2).
WITHOUT = {"fillProperties": {**FillProperties.defaults, "hatched": False},
           "lineProperties": LineProperties.defaults, "pointProperties": PointProperties.defaults}


class AppearanceEdits(MeshModel):
    node = "Appearance"
    further = True
    covers = (*PROPERTIES, "shaders")
    also_covers = {model.node: model.covers for model in PROPERTIES.values()}
    rules = {
        "node": Rule("12.4.2", "An event to acousticProperties, fillProperties, lineProperties or "
                     "pointProperties puts its node's values in place of the last one's."),
        "null": Rule("12.4.2", "NULL takes the property away: solid lines, unhatched fill, points of "
                     "the default size, and no acoustic surface."),
        "field": Rule("12.4.2", "An event to a field of a property node changes what is drawn."),
        "shader": Rule("31.2.2.3", "An event to shaders gives the shape the first shader of the new "
                       "list, or its default rendering when the list is empty."),
    }

    def configure(self, rng: random.Random) -> None:
        self.material = rng.choice(MATERIALS)
        self.edits = []                 # (tick, DEF suffix, field, text)
        self.authored, self.final = {}, {}      # field -> (node index, values)
        for field, model in PROPERTIES.items():
            draws = [{k: v for k, v in model.draw(rng).items() if rng.random() < 0.7}
                     for _ in range(2)]
            start = rng.random() < 0.7
            self.authored[field] = draws, start
            ticks = sorted(rng.sample((1, 2, 3), 2))
            roll = rng.random()
            if start and roll < 0.4:                    # the node's own fields
                values = dict(draws[0])
                for name in rng.sample(tuple(model.types), 2):
                    values[name] = model.draw(rng)[name]
                    self.edits.append((ticks[0], f"{field}0", name,
                                       encode(model.types[name], values[name])))
                self.final[field] = "field", values
            elif roll < 0.7:                            # another node, perhaps on the way to it NULL
                if rng.random() < 0.3:
                    self.edits.append((ticks[0], "A", field, "NULL"))
                self.edits.append((ticks[1], "A", field, f"{field}1"))
                self.final[field] = "node", draws[1]
            else:
                if not start:
                    self.edits.append((ticks[0], "A", field, f"{field}1"))
                self.edits.append((ticks[1], "A", field, "NULL"))
                self.final[field] = "null", None
        self.shader, self.shaders = rng.choice((None, 0)), rng.choice(("", "1", "1 0", "0 1"))
        self.edits.append((rng.randint(1, 3), "A", "shaders", self.shaders))

    def geometry_xml(self) -> str:
        return GEOMETRY["points"]

    @staticmethod
    def source(n: int, stage: str) -> str:
        return f"// {stage} {n}"

    def xml(self, name: str) -> str:
        def shader(n):
            parts = "".join(f'<ShaderPart type="{stage}"><![CDATA[{self.source(n, stage)}]]></ShaderPart>'
                            for stage in ("VERTEX", "FRAGMENT"))
            return f'<ComposedShader DEF="{name}_S{n}" language="GLSL">{parts}</ComposedShader>'

        inside, spare = "", ""
        for field, (draws, start) in self.authored.items():
            model = PROPERTIES[field]
            nodes = [f'<{model.node} DEF="{name}_{field}{i}"{attributes(model.types, values)}/>'
                     for i, values in enumerate(draws)]
            inside += nodes[0] if start else ""
            spare += f"<Shape><Appearance>{nodes[1]}</Appearance></Shape>"
        inside += shader(0) if self.shader == 0 else ""
        spare += "".join(f"<Shape><Appearance>{shader(n)}</Appearance></Shape>"
                         for n in (0, 1) if n != self.shader)
        return (f'<Switch whichChoice="-1">{spare}</Switch><Shape DEF="{name}"><Appearance DEF="{name}_A">'
                f"{self.material}{inside}</Appearance>{self.geometry_xml()}</Shape>")

    def events(self, name: str) -> list[tuple[int, str]]:
        def text(field, value):
            if field == "shaders":
                return " ".join(f"{name}_S{n}" for n in value.split())
            return f"{name}_{value}" if field in PROPERTIES and value != "NULL" else value

        return [(tick, f"send {name}_{sub}.{field} {text(field, value)}".rstrip())
                for tick, sub, field, value in sorted(self.edits, key=lambda e: e[0])]

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(checks_only=True)
        for field, (rule, values) in self.final.items():
            model = PROPERTIES[field]
            if values is None and field not in WITHOUT:
                p.checks.append(Check("material", "SFBool", exact(False), rule,
                                      lambda item, record=model.record: record in item["material"]))
                continue
            held = WITHOUT[field] if values is None else {**model.defaults, **values}
            for name, ftype in model.types.items():
                p.checks.append(Check(f"material.{model.record}.{name}", ftype, exact(held[name]), rule))
        first = self.shaders.split()[:1]
        if first:
            p.checks.append(Check("program.stages.FRAGMENT", "SFString",
                                  exact(self.source(int(first[0]), "FRAGMENT")), "shader"))
        else:
            p.checks.append(Check("program", "SFString", None, "shader"))
        return p


MODELS = [AppearanceEdits]
