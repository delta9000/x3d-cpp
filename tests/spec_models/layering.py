"""Layering component (ISO/IEC 19775-1 clause 35), read from the clause.

Each case is a LayerSet of up to four Layers over a grey backdrop. Every Layer
shows one colour across its whole view, cut by the Layer's own viewport and by
up to two Viewports around the content, so a pixel's colour says which layers
were drawn there, in which order, and where each was clipped. How a view is
scaled into a clip rectangle does not show in the image (the clause leaves it
open; ADR-0035).
"""

from __future__ import annotations

import copy
import random
from dataclasses import dataclass, field

from . import x3dmath as xm
from .framework import Rule
from .layout import BACKGROUND, PALETTE
from .pixels import SIZE, PixelModel

FULL = (0.0, 1.0, 0.0, 1.0)
EDGE = 1.0      # a clip edge may move to a whole pixel, which the clause does not discuss


def random_boundary(rng: random.Random) -> tuple:
    out = []
    for _ in (0, 1):
        low, high = sorted(rng.sample(range(17), 2))
        out += [low / 16, high / 16]
    return tuple(out)


@dataclass
class LayerCase:
    """One Layer: its clip rectangles, outermost first, and its colour."""

    colour: tuple
    viewport: tuple | None = None
    inner: list[tuple] = field(default_factory=list)
    visible: bool = True
    inner_visible: bool = True

    def element(self) -> str:
        def viewport(boundary: tuple, slot: str) -> str:
            edges = " ".join(xm.fmt32(v) for v in boundary)
            return f'<Viewport containerField="{slot}" clipBoundary="{edges}"'
        rgb = " ".join(xm.fmt32(c) for c in self.colour)
        out = (f'<Shape><Appearance><Material diffuseColor="0 0 0" emissiveColor="{rgb}"/>'
               '</Appearance><Rectangle2D size="10000 10000"/></Shape>')
        for i, boundary in reversed(list(enumerate(self.inner))):
            hidden = ' visible="false"' if i == 0 and not self.inner_visible else ""
            out = f'{viewport(boundary, "children")}{hidden}>{out}</Viewport>'
        if self.viewport is not None:
            out = viewport(self.viewport, "viewport") + "/>" + out
        hidden = "" if self.visible else ' visible="false"'
        return f'<Layer containerField="layers"{hidden}>{out}</Layer>'

    def narrowest(self) -> float:
        """The smaller side of what the clip rectangles leave, as a fraction of the image."""
        w = h = 1.0
        for left, right, bottom, top in [self.viewport or FULL, *self.inner]:
            w, h = w * (right - left), h * (top - bottom)
        return min(w, h)

    def covers(self, x: float, y: float, broken: str | None) -> bool:
        """Whether the layer draws the point, in fractions from the lower left."""
        if not self.visible and broken != "layer-hidden":
            return False
        if self.inner and not self.inner_visible and broken != "viewport-hidden":
            return False
        x0, x1, y0, y1 = FULL
        clips = [(self.viewport or FULL, "layer-viewport"), *((b, "viewport") for b in self.inner)]
        for depth, ((left, right, bottom, top), rule) in enumerate(clips):
            if broken == rule:
                continue
            if broken == "boundary-order":
                left, right, bottom, top = left, bottom, right, top
            if broken == "nested" and depth:
                box = (left, right, bottom, top)
            else:
                w, h = x1 - x0, y1 - y0
                box = (x0 + left * w, x0 + right * w, y0 + bottom * h, y0 + top * h)
            x0, x1, y0, y1 = box
            if not (x0 <= x < x1 and y0 <= y < y1):
                return False
        return True


class LayerViewports(PixelModel):
    """Layers drawn in order, each clipped to its Viewports (35.2.2 to 35.4.3)."""

    covers = {
        "Layer": ("children", "viewport", "visible"),
        "Viewport": ("children", "clipBoundary", "visible"),
        "LayerSet": ("layers", "order"),
    }
    rules = {
        "order": Rule("35.2.2", "Layers are drawn in the order LayerSet.order lists them, the "
                      "last on top."),
        "unlisted": Rule("35.4.2", "A layer order does not list is not drawn."),
        "not-ordinal": Rule("35.4.2", "A number in order that is no layer's ordinal is "
                            "ignored."),
        "ordinals": Rule("35.4.2", "Ordinal 1 is the first entry of layers; 0 is the content "
                         "outside the LayerSet (finding LAY-ORDINAL-BASE).", "reading"),
        "layer-viewport": Rule("35.4.1", "A Layer's content appears only inside the clipBoundary "
                               "of its viewport."),
        "viewport": Rule("35.4.3", "A Viewport's children appear only inside its clipBoundary."),
        "boundary-order": Rule("35.4.3", "clipBoundary holds left, right, bottom and top, as "
                               "fractions of the surface from its lower left corner."),
        "nested": Rule("35.4.3", "Inside another Viewport the render surface that clipBoundary "
                       "divides is the outer Viewport's rectangle.", "reading"),
        "layer-hidden": Rule("35.4.1", "A Layer with visible FALSE is not drawn."),
        "viewport-hidden": Rule("35.4.3", "The children of a Viewport with visible FALSE are not "
                                "drawn."),
    }

    def configure(self, rng: random.Random) -> None:
        self.layers = []
        for colour in rng.sample(PALETTE, rng.randint(1, 4)):
            layer = LayerCase(colour)
            layer.viewport = random_boundary(rng) if rng.random() < 0.6 else None
            layer.inner = [random_boundary(rng) for _ in range(rng.choice([0, 1, 1, 2]))]
            while layer.narrowest() < 4 / SIZE:     # too thin to find between its edges
                layer.inner = [random_boundary(rng) for _ in layer.inner]
                layer.viewport = random_boundary(rng) if layer.viewport else None
            layer.visible = rng.random() < 0.9
            layer.inner_visible = rng.random() < 0.9
            self.layers.append(layer)
        # Ordinal 1 is the backdrop's.
        self.order = rng.sample(range(2, len(self.layers) + 2), len(self.layers))
        if len(self.order) > 1 and rng.random() < 0.3:
            self.order.pop()
        if rng.random() < 0.3:              # past the last layer
            self.order.insert(rng.randint(0, len(self.order)), len(self.layers) + 2)
        self.samples = self.choose_samples(rng)

    def choose_samples(self, rng: random.Random) -> list[tuple[int, int]]:
        return sorted({(rng.randrange(SIZE), rng.randrange(SIZE)) for _ in range(160)})

    def scene(self) -> str:
        order = " ".join(str(i) for i in [1, *self.order])
        layers = "\n".join(c.element() for c in [LayerCase(BACKGROUND), *self.layers])
        return ('<?xml version="1.0" encoding="UTF-8"?>\n'
                '<X3D profile="Full" version="4.0">\n<Scene>\n'
                f'<LayerSet order="{order}">\n{layers}\n</LayerSet>\n</Scene>\n</X3D>\n')

    def pixels(self) -> list[tuple[int, int]]:
        return self.samples

    def at(self, x: float, y: float, broken: str | None):
        order = list(self.order)
        if broken == "order":
            order.sort()
        if broken == "unlisted":
            order += [i for i in range(2, len(self.layers) + 2) if i not in order]
        for ordinal in reversed(order):
            index = ordinal - (1 if broken == "ordinals" else 2)
            if index >= len(self.layers):
                if broken != "not-ordinal":
                    continue
                index = len(self.layers) - 1        # clamped to the last layer
            if self.layers[index].covers(x / SIZE, y / SIZE, broken):
                return self.layers[index].colour
        return BACKGROUND

    def colour(self, x: int, y: int, broken: str | None = None):
        cx, cy = x + 0.5, SIZE - (y + 0.5)
        found = self.at(cx, cy, broken)
        for dx, dy in ((-EDGE, -EDGE), (-EDGE, EDGE), (EDGE, -EDGE), (EDGE, EDGE)):
            if self.at(cx + dx, cy + dy, broken) != found:
                return None         # a clip edge is within a pixel
        return found

    def simpler(self) -> list["LayerViewports"]:
        out: list[LayerViewports] = []

        def variant(change) -> None:
            other = copy.deepcopy(self)
            change(other)
            out.append(other)

        for i, layer in enumerate(self.layers):
            if i + 2 in self.order and len(self.order) > 1:
                variant(lambda o, i=i: o.order.remove(i + 2))
            if layer.viewport is not None:
                variant(lambda o, i=i: setattr(o.layers[i], "viewport", None))
            if layer.inner:
                variant(lambda o, i=i: o.layers[i].inner.pop())
        if len(self.samples) > 1:
            variant(lambda o: setattr(o, "samples", o.samples[:len(o.samples) // 2]))
            variant(lambda o: setattr(o, "samples", o.samples[len(o.samples) // 2:]))
        return out


MODELS = [LayerViewports]
