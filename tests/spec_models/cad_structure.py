"""CADGeometry component (ISO/IEC 19775-1 clause 32): product structure.

A box lies under a chain of one to four CADLayer, CADAssembly and CADPart
nodes ending in a CADFace, whose shape is the box's Shape, a Transform moving
it or an LOD holding it. The model says where the box is drawn, or that it is
not drawn. The quad geometry of the clause is in cad.py.
"""

from __future__ import annotations

import random

from . import x3dmath as xm
from .framework import Rule
from .geometry import MeshModel, MeshPrediction, grid
from .geospatial_placement import OFFSETS, Placement, moved

GROUPS = ("CADLayer", "CADAssembly", "CADPart")


class Group:
    """One grouping node of the chain, with a CADPart's transformation."""

    def __init__(self, rng: random.Random, node: str):
        self.node = node
        self.visible = rng.random() < 0.93
        self.centre = (0.0, 0.0, 0.0)
        self.placement = None
        if node == "CADPart":
            self.placement = Placement(rng)
            if rng.random() < 0.7:
                self.centre = tuple(grid(rng, -8, 8, 4) for _ in range(3))

    def attrs(self) -> str:
        out = "" if self.visible else ' visible="false"'
        if self.placement:
            out += self.placement.attrs()
        if any(self.centre):
            out += ' center="{} {} {}"'.format(*self.centre)
        return out

    def parent(self, q: tuple) -> tuple:
        """Where the point q of the node's children lies in its parent's coordinates."""
        if not self.placement:
            return q
        return xm.add(self.centre, self.placement.about(xm.sub(q, self.centre)))


class CADProductStructure(MeshModel):
    """A box under CADLayer, CADAssembly, CADPart and CADFace nodes."""

    node = "CADPart"
    covers = ("center", "children", "rotation", "scale", "scaleOrientation", "translation",
              "visible")
    also_covers = {"CADAssembly": ("children", "visible"), "CADLayer": ("children", "visible"),
                   "CADFace": ("shape", "visible")}
    texture = False
    rules = {
        "transform": Rule("32.4.4", "A CADPart takes a point P of its children to "
                          "T C R SR S -SR -C P in its parent's coordinates."),
        "grouping": Rule("32.4.1", "CADAssembly, CADLayer (32.4.3) and CADFace (32.4.2) draw what "
                         "they hold in their parent's coordinates."),
        "face": Rule("32.4.2", "CADFace.shape draws a Shape, a Transform relocating it, or the "
                     "active level of an LOD."),
        "hidden": Rule("10.2.1", "Nothing below a node with visible FALSE is drawn."),
    }

    def configure(self, rng: random.Random) -> None:
        self.groups = [Group(rng, rng.choice(GROUPS)) for _ in range(rng.randint(0, 3))]
        self.groups.append(Group(rng, "CADPart"))
        self.face_visible = rng.random() < 0.93
        self.holder = rng.choice(["Shape", "Transform", "LOD"])
        self.shift = tuple(grid(rng, -8, 8, 4) for _ in range(3)) \
            if self.holder == "Transform" else (0.0, 0.0, 0.0)

    def geometry_xml(self) -> str:
        return "<Box/>"

    def xml(self, name: str) -> str:
        shape = super().xml(name)
        if self.holder == "Shape":
            shape = shape.replace("<Shape ", '<Shape containerField="shape" ', 1)
        elif self.holder == "Transform":
            move = "{} {} {}".format(*self.shift)
            shape = f'<Transform containerField="shape" translation="{move}">{shape}</Transform>'
        else:
            shape = f'<LOD containerField="shape">{shape}</LOD>'
        hidden = "" if self.face_visible else ' visible="false"'
        out = f"<CADFace{hidden}>{shape}</CADFace>"
        for group in reversed(self.groups):
            out = f"<{group.node}{group.attrs()}>{out}</{group.node}>"
        return out

    def predict(self) -> MeshPrediction:
        if not self.face_visible or not all(g.visible for g in self.groups):
            return MeshPrediction(extra_rule="hidden")
        only_part = len(self.groups) == 1 and self.holder == "Shape"
        checks = []
        for offset in OFFSETS:
            q = xm.add(offset, self.shift)
            for group in reversed(self.groups):
                q = group.parent(q)
            rules = ["transform"]
            if not only_part:
                rules += ["grouping", "face"]
            tol = 1e-5 * (1.0 + xm.norm(q)) + 2e-4
            checks += [moved(f"{offset} ({rule})", offset, q, tol, rule) for rule in rules]
        return MeshPrediction(checks_only=True, checks=checks)


MODELS = [CADProductStructure]
