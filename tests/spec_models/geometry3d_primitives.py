"""Box, Cone, Cylinder and Sphere meshes (ISO/IEC 19775-1 §13.3.1 to §13.3.3
and §13.3.7), read from the clause.

Random sizes, with each part of Cone and Cylinder on or off. The clause leaves
the tessellation of curved parts to the browser, so those are checked against
the exact surface.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import MUST, Rule, encode, exact, one_of
from .geometry import Check, Corner, MeshModel, MeshPrediction, Primitive, SurfacePart


BOX_RULES = {
    "faces": Rule(
        "13.3.1", "A Box is the six faces of the axis-aligned box from -size/2 to size/2, each "
        "facing outward."),
    "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
    "no-color": Rule("13.3.1", "Box has no color field, so the mesh carries no colours."),
    "face-normal": Rule(
        "13.3.1", "Each face's normals are its outward axis direction: the box's faces are "
        "flat and meet at right angles."),
    "face-texcoord": Rule(
        "13.3.1", "Each face carries the whole texture, upright as an image seen from outside "
        "with +Y up on the side faces, with -Z up from above on the top and +Z up from below "
        "on the bottom."),
    "undefined": Rule("13.3.1", "A size component of zero or less is an error.", "open"),
}

BOX_SIZES = [0.5, 1.0, 1.5, 2.0, 3.0]


class Box(MeshModel):
    node = "Box"
    rules = BOX_RULES
    covers = ("size", "solid")

    def configure(self, rng: random.Random) -> None:
        self.size = tuple(rng.choice(BOX_SIZES) for _ in range(3))
        if rng.random() < 0.03:
            k = rng.randrange(3)
            self.size = tuple(0.0 if i == k else c for i, c in enumerate(self.size))
        self.default_size = rng.random() < 0.1
        if self.default_size:
            self.size = (2.0, 2.0, 2.0)
        self.solid = rng.random() < 0.6

    def geometry_xml(self) -> str:
        size = "" if self.default_size else f' size="{encode("SFVec3f", self.size)}"'
        return f'<Box{size} solid="{str(self.solid).lower()}"/>'

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="faces")
        if min(self.size) <= 0:
            p.open_rule = "undefined"
            return p
        p.checks.append(Check("solid", "SFBool", exact(self.solid), "solid"))
        p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
        h = [c / 2 for c in self.size]
        # Per face: outward axis, the image's right and up directions seen from outside.
        faces = [
            ((0, 0, 1), (1, 0, 0), (0, 1, 0)),      # front, +Z
            ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),    # back, -Z
            ((1, 0, 0), (0, 0, -1), (0, 1, 0)),     # right, +X
            ((-1, 0, 0), (0, 0, 1), (0, 1, 0)),     # left, -X
            ((0, 1, 0), (1, 0, 0), (0, 0, -1)),     # top, +Y, -Z up
            ((0, -1, 0), (1, 0, 0), (0, 0, 1)),     # bottom, -Y, +Z up
        ]
        for out, right, up in faces:
            corners = []
            for s, t in ((0, 0), (1, 0), (1, 1), (0, 1)):          # counter-clockwise from outside
                pos = tuple(out[k] * h[k] + (2 * s - 1) * right[k] * h[k] +
                            (2 * t - 1) * up[k] * h[k] for k in range(3))
                corners.append(Corner(pos, {
                    "normal": (exact(tuple(float(c) for c in out), tol=1e-5), "face-normal", ()),
                    "texcoord": (exact((float(s), float(t)), tol=1e-5), "face-texcoord", ())}))
            p.primitives.append(Primitive(corners, "faces", MUST))
        return p


ROUND_SIZES = [0.5, 1.0, 1.5, 2.0, 3.0]


def wrap_s(x: float, z: float, tol: float):
    """The side texture's S at (x, z): 0 at the back (-Z), growing counter-clockwise
    seen from above; both 0 and 1 on the seam; None on the axis."""
    if math.hypot(x, z) < 1e-3:
        return None
    s = (math.atan2(-x, -z) / (2 * math.pi)) % 1.0
    if abs(x) < tol and z < 0:
        return (0.0, 1.0)
    return (s,)


def _texcoord(ss, t, rule):
    if ss is None or t is None:
        return None
    return one_of(*[(s, t) for s in ss], tol=1e-4), rule, ()


def _round_rules(node: str, clause: str, parts: dict[str, str]) -> dict[str, Rule]:
    rules = {name: Rule(clause, text) for name, text in parts.items()}
    rules.update({
        "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
        "no-color": Rule(clause, f"{node} has no color field, so the mesh carries no colours."),
        "nothing-else": Rule(clause, "No triangle lies off the parts that exist."),
        "undefined": Rule(clause, "A size of zero or less is an error.", "open"),
    })
    return rules


class RoundModel(MeshModel):
    """A primitive whose tessellation the clause leaves to the browser."""

    def tol(self) -> float:
        return 1e-4 * max(1.0, *self.dims())

    def dims(self) -> tuple:
        raise NotImplementedError

    def start(self) -> MeshPrediction | None:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="nothing-else")
        if min(self.dims()) <= 0:
            p.open_rule = "undefined"
            return p
        p.checks.append(Check("solid", "SFBool", exact(self.solid), "solid"))
        p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
        return p

    def disc(self, name, y, radius, up, tex):
        """A flat cap at height y facing up (+1) or down (-1)."""
        tol = self.tol()
        return SurfacePart(
            name, name,
            on=lambda q: abs(q[1] - y) < tol and math.hypot(q[0], q[2]) <= radius + tol,
            rim=lambda a, b: all(abs(math.hypot(q[0], q[2]) - radius) < tol for q in (a, b)),
            outward=lambda q: (0.0, float(up), 0.0),
            values=lambda q: {
                "normal": (exact((0.0, float(up), 0.0), tol=1e-4), "cap-normal", ()),
                "texcoord": (exact(tex(q), tol=1e-4), "cap-texcoord", ())},
            value_rules=("cap-normal", "cap-texcoord"))


CYLINDER_RULES = _round_rules("Cylinder", "13.3.3", {
    "side": "With side TRUE the triangles on the surface of radius `radius` between "
            "y = -height/2 and height/2 cover it once, facing away from the axis.",
    "top": "With top TRUE the triangles on the disc at y = height/2 cover it once, facing +Y.",
    "bottom": "With bottom TRUE the triangles on the disc at y = -height/2 cover it once, "
              "facing -Y.",
})
CYLINDER_RULES.update({
    "cap-normal": Rule("13.3.3", "A cap's normals are its axis direction, +Y on top and -Y "
                       "below."),
    "cap-texcoord": Rule(
        "13.3.3", "A cap vertex has the point of the texture square under it: top (x/2r + 1/2, "
        "-z/2r + 1/2), upright with the top tilted toward +Z; bottom (x/2r + 1/2, z/2r + 1/2), "
        "upright with the top tilted toward -Z."),
    "side-normal": Rule(
        "13.3.3", "A side normal is the surface's: the unit radial direction (the node is a "
        "mathematical surface drawn smooth).", "reading"),
    "side-texcoord": Rule(
        "13.3.3", "A side vertex has S growing counter-clockwise from above from 0 at the back "
        "(-Z) to 1, both on the seam, and T from 0 at the bottom to 1 at the top in "
        "proportion to height.", "reading"),
})


class Cylinder(RoundModel):
    node = "Cylinder"
    rules = CYLINDER_RULES
    covers = ("radius", "height", "side", "top", "bottom", "solid")

    def configure(self, rng: random.Random) -> None:
        self.radius = rng.choice(ROUND_SIZES)
        self.height = rng.choice(ROUND_SIZES)
        if rng.random() < 0.03:
            self.radius = 0.0
        self.side = rng.random() < 0.85
        self.top = rng.random() < 0.75
        self.bottom = rng.random() < 0.75
        self.solid = rng.random() < 0.6
        self.position_tol = self.tol()

    def dims(self):
        return (self.radius, self.height)

    def geometry_xml(self) -> str:
        b = lambda v: str(v).lower()
        return (f'<Cylinder radius="{self.radius!r}" height="{self.height!r}"'
                f' side="{b(self.side)}" top="{b(self.top)}" bottom="{b(self.bottom)}"'
                f' solid="{b(self.solid)}"/>')

    def predict(self) -> MeshPrediction:
        p = self.start()
        if p.open_rule:
            return p
        r, h, tol = self.radius, self.height / 2, self.tol()
        if self.side:
            def values(q):
                rho = math.hypot(q[0], q[2])
                return {"normal": (exact((q[0] / rho, 0.0, q[2] / rho), tol=1e-3),
                                   "side-normal", ()),
                        "texcoord": _texcoord(wrap_s(q[0], q[2], tol), (q[1] + h) / (2 * h),
                                              "side-texcoord")}
            p.surface.append(SurfacePart(
                "side", "side",
                on=lambda q: abs(math.hypot(q[0], q[2]) - r) < tol and abs(q[1]) <= h + tol,
                rim=lambda a, b: abs(abs(a[1]) - h) < tol and abs(b[1] - a[1]) < tol,
                outward=lambda q: xm.normalize((q[0], 0.0, q[2])),
                values=values, value_rules=("side-normal", "side-texcoord")))
        if self.top:
            p.surface.append(self.disc("top", h, r, 1, lambda q: (
                q[0] / (2 * r) + 0.5, -q[2] / (2 * r) + 0.5)))
        if self.bottom:
            p.surface.append(self.disc("bottom", -h, r, -1, lambda q: (
                q[0] / (2 * r) + 0.5, q[2] / (2 * r) + 0.5)))
        return p


CONE_RULES = _round_rules("Cone", "13.3.2", {
    "side": "With side TRUE the triangles on the cone from the base circle of radius "
            "bottomRadius at y = -height/2 to the apex at height/2 cover it once, facing out.",
    "bottom": "With bottom TRUE the triangles on the base disc cover it once, facing -Y.",
})
CONE_RULES.update({
    "cap-normal": Rule("13.3.2", "The base's normals are -Y."),
    "cap-texcoord": Rule(
        "13.3.2", "A base vertex has (x/2r + 1/2, z/2r + 1/2), upright with the top rotated "
        "toward -Z."),
    "side-normal": Rule(
        "13.3.2", "A side normal away from the apex is the surface's: radial and tilted up by "
        "the half-angle (the node is a mathematical surface drawn smooth); at the apex it is "
        "open.", "reading"),
    "side-texcoord": Rule(
        "13.3.2", "A side vertex has S growing counter-clockwise from above from 0 at the back "
        "(-Z), both 0 and 1 on the seam, and T from 0 at the base to 1 at the apex in "
        "proportion to height; S at the apex is open.", "reading"),
})


class Cone(RoundModel):
    node = "Cone"
    rules = CONE_RULES
    covers = ("bottomRadius", "height", "side", "bottom", "solid")

    def configure(self, rng: random.Random) -> None:
        self.radius = rng.choice(ROUND_SIZES)
        self.height = rng.choice(ROUND_SIZES)
        if rng.random() < 0.03:
            self.height = 0.0
        self.side = rng.random() < 0.85
        self.bottom = rng.random() < 0.75
        self.solid = rng.random() < 0.6
        self.position_tol = self.tol()

    def dims(self):
        return (self.radius, self.height)

    def geometry_xml(self) -> str:
        b = lambda v: str(v).lower()
        return (f'<Cone bottomRadius="{self.radius!r}" height="{self.height!r}"'
                f' side="{b(self.side)}" bottom="{b(self.bottom)}" solid="{b(self.solid)}"/>')

    def predict(self) -> MeshPrediction:
        p = self.start()
        if p.open_rule:
            return p
        r, h, tol = self.radius, self.height, self.tol()
        slant = math.hypot(r, h)

        def radius_at(y):                 # the cone's radius at height y
            return r * (h / 2 - y) / h

        def outward(q):
            rho = math.hypot(q[0], q[2])
            if rho < 1e-9:
                return (0.0, 1.0, 0.0)
            return (h / slant * q[0] / rho, r / slant, h / slant * q[2] / rho)

        if self.side:
            def values(q):
                apex = abs(q[1] - h / 2) < tol
                t = (q[1] + h / 2) / h
                return {"normal": None if apex else (exact(outward(q), tol=1e-3),
                                                     "side-normal", ()),
                        "texcoord": (None if apex else
                                     _texcoord(wrap_s(q[0], q[2], tol), t, "side-texcoord"))}
            p.surface.append(SurfacePart(
                "side", "side",
                on=lambda q: abs(q[1]) <= h / 2 + tol and
                abs(math.hypot(q[0], q[2]) - radius_at(q[1])) < tol * 2,
                rim=lambda a, b: all(abs(q[1] + h / 2) < tol for q in (a, b)),
                outward=outward, values=values, value_rules=("side-normal", "side-texcoord")))
        if self.bottom:
            p.surface.append(self.disc("bottom", -h / 2, r, -1, lambda q: (
                q[0] / (2 * r) + 0.5, q[2] / (2 * r) + 0.5)))
        return p


SPHERE_RULES = _round_rules("Sphere", "13.3.7", {
    "surface": "The triangles lie on the sphere of radius `radius` and cover it once, facing "
               "out.",
})
SPHERE_RULES.update({
    "sphere-normal": Rule(
        "13.3.7", "A normal is the surface's, position / radius (the node is a mathematical "
        "surface drawn smooth).", "reading"),
    "sphere-texcoord": Rule(
        "13.3.7", "S grows counter-clockwise from above from 0 at the back (-Z), both 0 and 1 "
        "on the seam; T runs from 0 at the south pole to 1 at the north, by latitude angle or "
        "by height; S at a pole is open.", "reading"),
})


class Sphere(RoundModel):
    node = "Sphere"
    rules = SPHERE_RULES
    covers = ("radius", "solid")

    def configure(self, rng: random.Random) -> None:
        self.radius = rng.choice(ROUND_SIZES)
        if rng.random() < 0.03:
            self.radius = 0.0
        self.solid = rng.random() < 0.6
        self.position_tol = self.tol()

    def dims(self):
        return (self.radius,)

    def geometry_xml(self) -> str:
        return f'<Sphere radius="{self.radius!r}" solid="{str(self.solid).lower()}"/>'

    def predict(self) -> MeshPrediction:
        p = self.start()
        if p.open_rule:
            return p
        r, tol = self.radius, self.tol()

        def values(q):
            y = max(-1.0, min(1.0, q[1] / r))
            ts = sorted({math.asin(y) / math.pi + 0.5, (y + 1) / 2})
            ss = wrap_s(q[0], q[2], tol)
            tex = None
            if ss is not None:
                tex = (one_of(*[(s, t) for s in ss for t in ts], tol=1e-4),
                       "sphere-texcoord", ())
            return {"normal": (exact(xm.scale(q, 1 / r), tol=1e-3), "sphere-normal", ()),
                    "texcoord": tex}
        p.surface.append(SurfacePart(
            "surface", "surface",
            on=lambda q: abs(xm.norm(q) - r) < tol,
            rim=lambda a, b: False,
            outward=lambda q: xm.normalize(q),
            values=values, value_rules=("sphere-normal", "sphere-texcoord")))
        return p


MODELS = [Box, Cone, Cylinder, Sphere]
