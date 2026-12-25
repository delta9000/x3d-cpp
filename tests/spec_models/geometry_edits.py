"""Geometry changed by events: the mesh is the one the new values describe.

Each model draws a configuration, authors the node with other values in some
of the fields that take events, then sends the drawn values and reads the mesh.
The prediction is that of the configuration, whatever the node held before:
values that leave the result undefined are drawn on purpose, as a list shorter
than an index asks for is what a scene shows between two events.
"""

from __future__ import annotations

import random
import xml.etree.ElementTree as ET
from collections.abc import Iterator

from . import geometry2d, geometry_streams
from .framework import Rule
from .geometry import MeshModel, MeshPrediction
from .geometry3d_extrusion import Extrusion

EVENT_RULE = Rule(
    "4.4.2.2", "An event to a field sets it: the mesh is the one the node's present values "
    "describe, whatever they were before.")

# Fields sent to the geometry node: name -> (numbers in one value, the default sent
# when the configuration leaves the field out).
VALUES = {
    "coordIndex": (1, ""), "colorIndex": (1, ""), "normalIndex": (1, ""),
    "texCoordIndex": (1, ""), "index": (1, ""), "vertexCount": (1, ""), "fanCount": (1, ""),
    "stripCount": (1, ""), "height": (1, ""), "point": (2, ""), "vertices": (2, ""),
    "crossSection": (2, ""), "spine": (3, ""), "scale": (2, "1 1"),
    "orientation": (4, "0 0 1 0"),
}
PLAIN = {"vertexCount", "fanCount", "stripCount", "point", "vertices"}    # inputOutput: no set_
# Property nodes: element -> (field of the geometry node, data field, numbers in one value).
PROPERTIES = {
    "Coordinate": ("coord", "point", 3), "CoordinateDouble": ("coord", "point", 3),
    "Color": ("color", "color", 3), "ColorRGBA": ("color", "color", 4),
    "Normal": ("normal", "vector", 3), "TextureCoordinate": ("texCoord", "point", 2),
    "FogCoordinate": ("fogCoord", "depth", 1), "Tangent": ("tangent", "vector", 4),
}
ATTRIBUTE = "VertexAttribute"


def stale(rng: random.Random, text: str, width: int) -> str:
    """Another value of the field: the list reversed, shortened, extended or emptied."""
    tokens = text.split()
    values = [tokens[i:i + width] for i in range(0, len(tokens), width)]
    kind = rng.choice(["reversed", "short", "long", "empty", "rotated"])
    if kind == "reversed":
        values.reverse()
    elif kind == "short":
        values = values[:len(values) // 2]
    elif kind == "long":
        values = values + values[:rng.randint(1, 3)]
    elif kind == "rotated":
        values = values[1:] + values[:1]
    else:
        values = []
    return " ".join(x for v in values for x in v)


class EditModel(MeshModel):
    """Mixed in before the model whose configuration the events arrive at."""

    further = True
    sent: tuple[str, ...] = ()        # fields of the node itself that take events

    def configure(self, rng: random.Random) -> None:
        super().configure(rng)
        self.edit_seed = rng.random()

    def edits(self) -> tuple[ET.Element, list[ET.Element], list[tuple[int, str, str, str]]]:
        """The node as authored, spare property nodes, and the events (tick, DEF
        suffix, field, value) that turn it into the configuration drawn."""
        rng = random.Random(self.edit_seed)
        geom = ET.fromstring(super().geometry_xml())
        geom.set("DEF", "G")
        spares: list[ET.Element] = []
        events: list[tuple[int, str, str, str]] = []

        def send(sub: str, fname: str, value: str, old: str | None = None) -> None:
            ticks = sorted(rng.sample([1, 2, 3], 2))
            if old is not None and rng.random() < 0.2:            # one more value on the way
                events.append((ticks[0], sub, fname, old))
            events.append((ticks[1], sub, fname, value))

        for fname in self.sent:
            width, default = VALUES[fname]
            if rng.random() < 0.5:
                continue
            final = geom.get(fname)
            source = final or ("2 2 0.5 1" if fname == "scale" else
                               "0 1 0 0.5" if fname == "orientation" else
                               geom.get("coordIndex", ""))
            geom.set(fname, stale(rng, source, width))
            send("G", fname if fname in PLAIN else f"set_{fname}",
                 default if final is None else final, stale(rng, source, width))
        self.edit_properties(rng, geom, spares, send)
        return geom, spares, events

    def edit_properties(self, rng, geom, spares, send) -> None:
        attributes = []
        for k, child in enumerate(list(geom)):
            name = f"P{k}"
            child.set("DEF", name)
            if child.tag.endswith(ATTRIBUTE):
                attributes.append(child)
                fname, width = "value", int(child.get("numComponents", 4)) \
                    if child.tag.startswith("Float") else (9 if "3" in child.tag else 16)
                field_name = None
            else:
                field_name, fname, width = PROPERTIES[child.tag]
            roll = rng.random()
            if roll < 0.35:                          # the property node's own list
                final = child.get(fname)
                old = stale(rng, final, width)
                child.set(fname, old)
                send(name, fname, final, stale(rng, final, width))
            elif roll < 0.65 and field_name:         # the whole node, or a first one
                spares.append(child)
                geom.remove(child)
                if rng.random() < 0.6:
                    other = ET.Element(child.tag, dict(child.attrib))
                    other.set("DEF", f"{name}old")
                    other.set(fname, stale(rng, child.get(fname), width))
                    geom.append(other)
                send("G", field_name, name)
        present = {PROPERTIES[c.tag][0] for c in [*geom, *spares] if c.tag in PROPERTIES}
        for tag, value in (("Color", "1 0 0 0 1 0"), ("Normal", "0 0 1 0 1 0"),
                           ("FogCoordinate", "0.5 1"), ("Tangent", "1 0 0 1"),
                           ("TextureCoordinate", "0 0 1 1")):
            field_name, fname, _ = PROPERTIES[tag]
            if field_name in self.properties and field_name not in present and rng.random() < 0.25:
                geom.append(ET.Element(tag, {"DEF": f"X{tag}", fname: value}))
                send("G", field_name, "NULL")        # a node taken away again
        if attributes and rng.random() < 0.3:        # the list of attribute nodes
            for child in attributes[len(attributes) // 2:]:
                geom.remove(child)
                spares.append(child)
            send("G", "attrib", " ".join(c.get("DEF") for c in attributes))

    properties: tuple[str, ...] = ()

    def xml(self, name: str) -> str:
        geom, spares, _ = self.edits()
        for element in _elements(geom, spares):
            element.set("DEF", f"{name}_{element.get('DEF')}")
        spare = "".join(f"<Shape><{h}>{ET.tostring(s, encoding='unicode')}</{h}></Shape>"
                        for s in spares for h in [self.node])
        shape = (f'<Shape DEF="{name}">{self.appearance_xml()}'
                 f'{ET.tostring(geom, encoding="unicode")}</Shape>')
        return (f'<Switch whichChoice="-1">{spare}</Switch>' if spare else "") + shape

    def events(self, name: str) -> list[tuple[int, str]]:
        out = []
        for tick, sub, fname, value in self.edits()[2]:
            if sub == "G" and fname in NODE_FIELDS:
                value = " ".join(v if v == "NULL" else f"{name}_{v}" for v in value.split())
            out.append((tick, f"send {name}_{sub}.{fname} {value}"))
        return out

    def predict(self) -> MeshPrediction:
        p = super().predict()
        for prim in p.primitives:
            prim.also += ("event",)
        return p


NODE_FIELDS = {"attrib", *(f for f, _, _ in PROPERTIES.values())}


def _elements(geom: ET.Element, spares: list[ET.Element]) -> Iterator[ET.Element]:
    yield from geom.iter()
    yield from spares


def _edits(base: type[MeshModel], *sent: str) -> type[MeshModel]:
    fields = [f for c in base.__mro__ for f in vars(c).get("covers", ())]
    properties = tuple(dict.fromkeys(f for f in fields if f in NODE_FIELDS))
    # A property node's list is covered by the model of the node that holds it.
    lists = {tag: (data,) for tag, (f, data, _) in PROPERTIES.items() if f in properties}
    return type(f"{base.node}Edits", (EditModel, base), {
        "__module__": __name__, "sent": sent, "properties": properties,
        "rules": {**base.rules, "event": EVENT_RULE},
        "covers": tuple(f if f in PLAIN else f"set_{f}" for f in sent) + properties,
        "also_covers": lists})


_INDEXED = {"IndexedQuadSet", "IndexedTriangleSet", "IndexedTriangleFanSet", "IndexedTriangleStripSet"}
_SENT = {
    "IndexedFaceSet": ("coordIndex", "colorIndex", "normalIndex", "texCoordIndex"),
    "IndexedLineSet": ("coordIndex", "colorIndex"), "ElevationGrid": ("height",),
    "LineSet": ("vertexCount",), "TriangleFanSet": ("fanCount",),
    "TriangleStripSet": ("stripCount",), **{node: ("index",) for node in _INDEXED},
}

MODELS = [
    *(_edits(base, *_SENT.get(base.node, ())) for base in geometry_streams.MODELS),
    _edits(Extrusion, "crossSection", "spine", "scale", "orientation"),
    _edits(geometry2d.Polypoint2D, "point"),
    _edits(geometry2d.TriangleSet2D, "vertices"),
]
globals().update({cls.__name__: cls for cls in MODELS})     # worker processes look a model up by name
