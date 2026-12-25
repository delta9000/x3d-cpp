"""Children put into and taken out of grouping nodes beyond the common ones (clause 10.2.1).

ChildEdits sends addChildren, removeChildren and children to the grouping nodes of the
CAD, geospatial, layout and layering components, and reads from the render feed which
Shapes are drawn. GroupingTree covers Group, Transform and the other usual groups.
"""

from __future__ import annotations

from .framework import FrameCheck, Model, Prediction, Rule, act

PARTS = "ABCD"
# How each node is written: its element, with {} for the children it starts with.
SCENES = {
    "CADAssembly": "{node}", "CADLayer": "{node}",
    "CADPart": "<CADAssembly>{node}</CADAssembly>",
    "GeoLocation": "{node}", "GeoTransform": "{node}",
    "ScreenGroup": "{node}",
    "Viewport": "<LayerSet order='0 1'><Layer>{node}</Layer></LayerSet>",
    "LayoutLayer": "<LayerSet order='0 1'>{node}</LayerSet>",
}
FIELDS = {"GeoLocation": "geoCoords='0 0 0'", "Viewport": "containerField='children'"}


class ChildEdits(Model):
    """Which of four Shapes a grouping node draws."""

    further = True
    solo = True     # one LayerSet in a scene
    root = "Group"
    ticks = 12
    clocks = [(8, 0.0), (16, 100.0)]
    feed_ticks = tuple(range(12))
    rules = {
        "file": Rule("10.2.1", "The children in the file are drawn."),
        "add": Rule("10.2.1", "addChildren appends the nodes, which are drawn from then on; one that is there "
                    "already is ignored."),
        "remove": Rule("10.2.1", "removeChildren takes the nodes out; one that is not there is ignored."),
        "replace": Rule("4.4.2.2", "A new children list replaces the old one."),
    }
    VERBS = {"addChildren": "add", "removeChildren": "remove", "children": "replace"}

    def configure(self, rng):
        self.first = [x for x in PARTS if rng.random() < 0.5]
        for tick in sorted(rng.sample(range(1, self.ticks), 6)):
            verb = rng.choice(list(self.VERBS))
            some = rng.sample(PARTS, rng.randrange(1, 4))
            self.sends.append(act(tick, f"send {{name}}_G.{verb} " + " ".join("{name}_" + x for x in some)))

    def child(self, name, part):
        shape = f'<Shape DEF="{name}_S{part}"><Box/></Shape>'
        if self.node == "CADPart":
            return f'<CADFace DEF="{name}_{part}">{shape}</CADFace>'
        return f'<Group DEF="{name}_{part}">{shape}</Group>'

    def xml(self, name):
        inside = "".join(self.child(name, x) for x in PARTS if x in self.first)
        spare = "".join(self.child(name, x) for x in PARTS if x not in self.first)
        field = f'<field name="spare" type="MFNode" accessType="initializeOnly">{spare}</field>'
        node = f"<{self.node} DEF='{name}_G' {FIELDS.get(self.node, '')}>{inside}</{self.node}>"
        return f'{SCENES[self.node].format(node=node)}<Group DEF="{name}"><Script>{field}</Script></Group>'

    def predict(self, sends):
        p = Prediction()
        now, rule = set(self.first), dict.fromkeys(PARTS, "file")
        for tick in range(self.clock.ticks):
            for s in sends:
                if s.tick != tick:
                    continue
                target, *names = s.value.split()[1:]
                verb, some = target.partition(".")[2], {x[-1] for x in names}
                new = now | some if verb == "addChildren" else now - some if verb == "removeChildren" else some
                for x in PARTS if verb == "children" else some:
                    rule[x] = self.VERBS[verb]
                now = new
            p.frames[tick] = [FrameCheck("S" + x, rule[x], "drawn" if x in now else "not drawn",
                                         lambda item, drawn=x in now: bool(item) == drawn) for x in PARTS]
        return p


def child_edits(node):
    return type(node + "Edits", (ChildEdits,), {
        "node": node, "parts": {"G": node}, "covers": ("G.children", "G.addChildren", "G.removeChildren"),
        "__module__": __name__, "__doc__": f"Which of four Shapes a {node} draws."})


MODELS = [child_edits(node) for node in SCENES]
globals().update({model.__name__: model for model in MODELS})      # so that a worker process finds them
