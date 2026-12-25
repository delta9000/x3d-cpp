"""Layout component (ISO/IEC 19775-1 clause 36), read from the clause.

Each case stacks one to three LayoutLayer nodes in a LayerSet. A layer holds a
chain of up to two nested LayoutGroup nodes and, at the end of the chain, one
emissive Rectangle2D, sometimes moved by a Transform and sometimes inside a
ScreenGroup. 36.4.1 gives every layout rectangle and content scale in closed
form, so the pixels each rectangle covers follow from the Layout fields.

The clause names no colour for a pixel no layer draws, so the first layer is a
grey backdrop that fills the image and every pixel has a predicted colour.

LayoutViewports gives the same layers and groups a Viewport of their own.

Positions are in pixels from the bottom left corner of the image.
"""

from __future__ import annotations

import copy
import random
from dataclasses import dataclass, field

from . import x3dmath as xm
from .framework import Rule
from .pixels import SIZE, PixelModel

FIELDS = ("align", "offset", "offsetUnits", "scaleMode", "size", "sizeUnits")
DEFAULTS = {
    "align": ("CENTER", "CENTER"), "offset": (0.0, 0.0), "offsetUnits": ("WORLD", "WORLD"),
    "scaleMode": ("NONE", "NONE"), "size": (1.0, 1.0), "sizeUnits": ("WORLD", "WORLD"),
}
LOW, HIGH = ("LEFT", "BOTTOM"), ("RIGHT", "TOP")
MIRROR = {"LEFT": "RIGHT", "RIGHT": "LEFT", "BOTTOM": "TOP", "TOP": "BOTTOM", "CENTER": "CENTER"}
PALETTE = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (1.0, 1.0, 0.0),
           (0.0, 1.0, 1.0), (1.0, 0.0, 1.0), (1.0, 1.0, 1.0), (1.0, 0.5, 0.0))
BACKGROUND = (0.25, 0.25, 0.25)     # the backdrop layer's colour
ORTHO = SIZE / 2            # pixels per unit of the default OrthoViewpoint (fieldOfView -1 -1 1 1)
OTHER_SURFACE = (800, 600)  # a surface size other than the image's, for falsified pixel rules
EDGE = 0.3                  # a pixel centre this close to an edge is left open


def grid(value: float, step: int = 64) -> float:
    """value on a grid of 1 / step, so it is exact in single precision."""
    return round(value * step) / step


@dataclass
class Layout:
    """The fields a scene writes on one Layout node; the rest take their defaults."""

    given: dict = field(default_factory=dict)      # field -> tuple of one or two values

    def get(self, name: str, axis: int, broken: str | None):
        if name not in self.given:
            if broken == "defaults" and name in ("offsetUnits", "sizeUnits", "scaleMode"):
                return "FRACTION"
            return DEFAULTS[name][axis]
        values = self.given[name]
        if len(values) == 1:
            if axis == 1 and broken == "one-value":
                return DEFAULTS[name][1]
            return values[0]
        return values[axis]

    def element(self) -> str:
        attrs = []
        for name in FIELDS:
            if name not in self.given:
                continue
            values = self.given[name]
            if isinstance(values[0], str):
                attrs.append(f"{name}='{' '.join(chr(34) + v + chr(34) for v in values)}'")
            else:
                attrs.append(f'{name}="{" ".join(xm.fmt32(v) for v in values)}"')
        return f'<Layout containerField="layout" {" ".join(attrs)}/>'


@dataclass(frozen=True)
class Frame:
    """A layout rectangle and the scale of its content, in pixels."""

    x0: float
    y0: float
    w: float
    h: float
    sx: float           # pixels per content unit, horizontally
    sy: float
    outermost: bool = False     # the image itself, the parent of a LayoutLayer

    def low(self, axis: int) -> float:
        return self.x0 if axis == 0 else self.y0

    def dim(self, axis: int) -> float:
        return self.w if axis == 0 else self.h

    def scale(self, axis: int) -> float:
        return self.sx if axis == 0 else self.sy

    def contains(self, x: float, y: float) -> bool:
        return self.x0 <= x <= self.x0 + self.w and self.y0 <= y <= self.y0 + self.h


IMAGE = Frame(0.0, 0.0, float(SIZE), float(SIZE), float(SIZE), float(SIZE), outermost=True)


def units(layout: Layout, name: str, axis: int, ancestors: list[Layout],
          broken: str | None) -> str:
    """The units a sizeUnits or offsetUnits value stands for (36.4.1).

    WORLD is the parent's world units. A LayoutLayer has no parent, so WORLD
    there is FRACTION; in a LayoutGroup it is read as the units the nearest
    enclosing Layout gives that field, FRACTION when every one says WORLD.
    """
    unit = layout.get(name, axis, broken)
    if unit != "WORLD":
        return unit
    if ancestors and broken == "world-nested":
        return "CONTENT"
    for above in reversed(ancestors):
        unit = above.get(name, axis, broken)
        if unit != "WORLD":
            return unit
    if not ancestors and broken == "world-outermost":
        return "ORTHO"
    return "FRACTION"


def amount(unit: str, value: float, parent: Frame, axis: int, broken: str | None,
           what: str) -> float:
    """A size or offset value in pixels."""
    if unit == "FRACTION":
        if broken == "size-fraction" and what == "size":
            return value * IMAGE.dim(axis)
        return value * parent.dim(axis)
    if unit == "PIXEL":
        if broken == "size-pixel":
            return value * SIZE / OTHER_SURFACE[axis]
        return value
    if unit == "ORTHO":         # the default OrthoViewpoint's units
        return value * ORTHO
    return value * parent.scale(axis)      # CONTENT: the parent's content units


def place(layout: Layout, parent: Frame, ancestors: list[Layout], broken: str | None) -> Frame:
    """The rectangle and content scale a Layout gives within its parent (36.4.1)."""
    low, dims = [0.0, 0.0], [0.0, 0.0]
    for axis in (0, 1):
        unit = units(layout, "sizeUnits", axis, ancestors, broken)
        dims[axis] = amount(unit, layout.get("size", axis, broken), parent, axis, broken, "size")
        align = layout.get("align", axis, broken)
        if broken == "align-edges":
            align = MIRROR[align]
        if broken == "align-centre" and align == "CENTER":
            align = LOW[axis]
        start = parent.low(axis)
        if align == "CENTER":
            start += (parent.dim(axis) - dims[axis]) / 2
        elif align == HIGH[axis]:
            start += parent.dim(axis) - dims[axis]
        if broken != "offset":
            unit = units(layout, "sizeUnits" if broken == "offset-units" else "offsetUnits",
                         axis, ancestors, broken)
            start += amount(unit, layout.get("offset", axis, broken), parent, axis, broken,
                            "offset")
        low[axis] = start

    modes = [layout.get("scaleMode", axis, broken) for axis in (0, 1)]
    scales: list[float | None] = [None, None]
    for axis in (0, 1):
        mode = modes[axis]
        if mode == "NONE":
            if parent.outermost:
                scales[axis] = ORTHO if broken == "scale-none-outermost" else dims[axis]
            else:
                scales[axis] = dims[axis] if broken == "scale-none-inherit" \
                    else parent.scale(axis)
        elif mode == "FRACTION":
            scales[axis] = parent.dim(axis) if broken == "scale-fraction" else dims[axis]
        elif mode == "PIXEL":
            scales[axis] = SIZE / OTHER_SURFACE[axis] if broken == "scale-pixel" else 1.0
    if modes == ["STRETCH", "STRETCH"]:
        big = min(dims) if broken == "stretch-both" else max(dims)
        scales = [big, big]
    else:
        for axis in (0, 1):
            if modes[axis] == "STRETCH":
                scales[axis] = dims[axis] if broken == "stretch-one" else scales[1 - axis]
    return Frame(low[0], low[1], dims[0], dims[1], scales[0], scales[1])


@dataclass
class Stack:
    """One LayoutLayer: its layout, nested LayoutGroup layouts and the shape at the end."""

    layouts: list[Layout]           # [LayoutLayer's, LayoutGroup's, ...]
    colour: tuple
    size: tuple = (1.0, 1.0)        # Rectangle2D size, in content units (pixels in a ScreenGroup)
    translation: tuple | None = None    # Transform translation in content units, if any
    screen: bool = False            # the Rectangle2D sits in a ScreenGroup
    viewports: dict[int, tuple] = field(default_factory=dict)   # clipBoundary by index in layouts

    def regions(self, broken: str | None) -> dict[int, Frame]:
        """The part of the image each viewport leaves, by index in layouts."""
        out, around = {}, IMAGE
        for i, (left, right, bottom, top) in sorted(self.viewports.items()):
            if broken == "viewport-nested":
                around = IMAGE
            w, h = (right - left) * around.w, (top - bottom) * around.h
            around = out[i] = Frame(around.x0 + left * around.w, around.y0 + bottom * around.h, w, h, w, h,
                                    outermost=True)
        return out

    def frames(self, broken: str | None) -> list[Frame]:
        out, parent, first = [], IMAGE, 0
        regions = {} if broken == "viewport-layout" else self.regions(broken)
        for i, layout in enumerate(self.layouts):
            if i in regions:
                parent, first = regions[i], i
            parent = place(layout, parent, self.layouts[first:i], broken)
            out.append(parent)
        return out

    def covers(self, x: float, y: float, broken: str | None) -> bool:
        frames = self.frames(broken)
        if broken != "layer-clip" and not frames[0].contains(x, y):
            return False
        if broken == "group-unclipped" and not all(f.contains(x, y) for f in frames[1:]):
            return False
        if broken != "viewport-clip" and not all(r.contains(x, y) for r in self.regions(broken).values()):
            return False
        inner = frames[-1]
        cx, cy = inner.x0 + inner.w / 2, inner.y0 + inner.h / 2
        if broken == "origin-centre":
            cx, cy = inner.x0, inner.y0
        if self.translation is not None:
            cx += self.translation[0] * inner.sx
            cy += self.translation[1] * inner.sy
        sx, sy = (1.0, 1.0) if self.screen and broken != "screen-group" else (inner.sx, inner.sy)
        return abs(x - cx) <= self.size[0] * sx / 2 and abs(y - cy) <= self.size[1] * sy / 2

    def element(self) -> str:
        r, g, b = (xm.fmt32(c) for c in self.colour)
        shape = (f'<Shape><Appearance><Material diffuseColor="0 0 0" emissiveColor="{r} {g} {b}"/>'
                 f'</Appearance><Rectangle2D size="{xm.fmt32(self.size[0])} '
                 f'{xm.fmt32(self.size[1])}"/></Shape>')
        if self.screen:
            shape = f"<ScreenGroup>{shape}</ScreenGroup>"
        if self.translation is not None:
            t = " ".join(xm.fmt32(v) for v in self.translation)
            shape = f'<Transform translation="{t} 0">{shape}</Transform>'

        def viewport(i: int) -> str:
            if i not in self.viewports:
                return ""
            return f'<Viewport containerField="viewport" clipBoundary="{" ".join(map(str, self.viewports[i]))}"/>'

        for i, layout in reversed(list(enumerate(self.layouts))[1:]):
            shape = f"<LayoutGroup>{viewport(i)}{layout.element()}{shape}</LayoutGroup>"
        return (f'<LayoutLayer containerField="layers">{viewport(0)}{self.layouts[0].element()}{shape}'
                "</LayoutLayer>")


def random_units(rng: random.Random) -> str:
    return rng.choice(["FRACTION", "FRACTION", "PIXEL", "WORLD", "WORLD"])


def random_value(rng: random.Random, unit: str, parent: Frame, axis: int, lo: float,
                 hi: float) -> float:
    """A value in `unit` whose length is a fraction in [lo, hi] of the parent's dimension."""
    pixels = rng.randint(round(lo * 16), round(hi * 16)) / 16 * parent.dim(axis)
    if unit == "PIXEL":
        return float(round(pixels))
    return pixels / parent.dim(axis)


def written(rng: random.Random, name: str, values: tuple) -> tuple | None:
    """How a scene writes a pair: left out, one value for both directions, or both."""
    if rng.random() < 0.15:
        return None                     # left out: the default applies
    if values[0] == values[1] and rng.random() < 0.5:
        return values[:1]               # one value applies to both directions
    if rng.random() < 0.15 and name != "align":
        return values[:1]               # one value, whatever the second would have been
    return values


def random_layout(rng: random.Random, parent: Frame, ancestors: list[Layout]) -> Layout:
    layout = Layout()

    def give(name: str, values: tuple) -> None:
        form = written(rng, name, values)
        if form is not None:
            layout.given[name] = form

    give("sizeUnits", (random_units(rng), random_units(rng)))
    give("offsetUnits", (random_units(rng), random_units(rng)))
    give("size", tuple(
        max(random_value(rng, units(layout, "sizeUnits", a, ancestors, None), parent, a,
                         0.25, 1.0), 1 / 64) for a in (0, 1)))
    give("offset", tuple(
        0.0 if rng.random() < 0.3 else rng.choice([1, -1]) * random_value(
            rng, units(layout, "offsetUnits", a, ancestors, None), parent, a, 0.0, 0.25)
        for a in (0, 1)))
    give("align", (rng.choice(["LEFT", "CENTER", "RIGHT"]), rng.choice(["BOTTOM", "CENTER", "TOP"])))
    modes = ["NONE", "FRACTION", "FRACTION", "PIXEL", "STRETCH"]
    give("scaleMode", (rng.choice(modes), rng.choice(modes)))
    return layout


class LayoutRectangles(PixelModel):
    """Layout rectangles, alignment, offsets, units and content scales (36.4.1 to 36.4.5)."""

    covers = {
        "Layout": FIELDS,
        "LayoutLayer": ("layout", "children"),
        "LayoutGroup": ("layout", "children"),
        "ScreenGroup": ("children",),
        "LayerSet": ("order", "layers"),
    }

    rules = {
        "size-fraction": Rule(
            "36.4.1", "A FRACTION size is that fraction of the parent's width or height; the "
            "parent of a LayoutGroup is the rectangle of the layout node above it."),
        "size-pixel": Rule("36.4.1", "A PIXEL size or offset is a number of pixels of the "
                           "image drawn."),
        "world-outermost": Rule(
            "36.4.1", "WORLD units on a LayoutLayer's Layout are FRACTION, since a LayoutLayer "
            "has no parent."),
        "world-nested": Rule(
            "36.4.1", "WORLD units on a LayoutGroup's Layout take the units the nearest "
            "enclosing Layout gives that field, FRACTION when every one says WORLD.",
            "reading"),
        "align-edges": Rule(
            "36.4.1", "LEFT, RIGHT, BOTTOM and TOP put that side of the rectangle on the same "
            "side of the parent rectangle."),
        "align-centre": Rule("36.4.1", "CENTER centres the rectangle in its parent along that "
                             "direction."),
        "offset": Rule("36.4.1", "After alignment the rectangle moves by offset."),
        "offset-units": Rule("36.4.1", "offset is measured in offsetUnits, independently of "
                             "sizeUnits."),
        "scale-fraction": Rule(
            "36.4.1", "scaleMode FRACTION makes one content unit the rectangle's own width or "
            "height."),
        "scale-pixel": Rule("36.4.1", "scaleMode PIXEL makes one content unit one pixel."),
        "scale-none-outermost": Rule(
            "36.4.1", "scaleMode NONE on a LayoutLayer's Layout reverts to FRACTION."),
        "scale-none-inherit": Rule(
            "36.4.1", "scaleMode NONE on a LayoutGroup's Layout keeps the content scale of the "
            "layout node above it."),
        "stretch-one": Rule(
            "36.4.1", "STRETCH in one direction takes the scale computed for the other "
            "direction, so the scale is uniform."),
        "stretch-both": Rule(
            "36.4.1", "STRETCH in both directions makes one unit the rectangle's larger "
            "dimension, in both directions."),
        "one-value": Rule("36.4.1", "A Layout field with one value applies it to both "
                          "directions."),
        "defaults": Rule(
            "36.4.1", "A Layout field the scene leaves out takes its default: align CENTER, "
            "offset 0, offsetUnits and sizeUnits WORLD, scaleMode NONE, size 1."),
        "origin-centre": Rule(
            "36.4.2", "The origin of a layout node's content is the centre of its rectangle."),
        "layer-clip": Rule("36.4.3", "A LayoutLayer's content is clipped to its rectangle."),
        "group-unclipped": Rule(
            "36.4.2", "A LayoutGroup's content is not clipped to its rectangle: the clause "
            "clips it by its viewport only.", "reading"),
        "screen-group": Rule(
            "36.4.5", "Inside a ScreenGroup one unit is one pixel in both directions."),
        "layer-order": Rule(
            "35.4.2", "Layers are drawn in the order LayerSet.order lists them, each over the "
            "ones before."),
    }

    def configure(self, rng: random.Random) -> None:
        colours = rng.sample(PALETTE, 3)
        self.stacks: list[Stack] = []
        for i in range(rng.choice([1, 1, 2, 2, 3])):
            layouts, parent = [], IMAGE
            for _ in range(rng.choice([1, 1, 2, 2, 3])):
                layout = random_layout(rng, parent, layouts)
                parent = place(layout, parent, layouts, None)
                layouts.append(layout)
            stack = Stack(layouts, colours[i])
            stack.screen = rng.random() < 0.2
            sx, sy = (1.0, 1.0) if stack.screen else (parent.sx, parent.sy)
            # The shape spans a random share of its rectangle, sometimes more than all of it.
            stack.size = tuple(
                max(grid(rng.randint(4, 24) / 16 * dim / s), 1 / 64)
                for dim, s in ((parent.w, sx), (parent.h, sy)))
            if rng.random() < 0.6:
                stack.translation = tuple(
                    grid(rng.randint(-6, 6) / 16 * dim / s)
                    for dim, s in ((parent.w, parent.sx), (parent.h, parent.sy)))
            self.stacks.append(stack)
        self.samples = self.choose_samples(rng)

    def choose_samples(self, rng: random.Random) -> list[tuple[int, int]]:
        """Random pixels, and pixels just either side of every rectangle's edges."""
        chosen = {(rng.randrange(SIZE), rng.randrange(SIZE)) for _ in range(48)}
        for stack in self.stacks:
            for f in (*stack.frames(None), *stack.regions(None).values()):
                for _ in range(2):
                    along_x = f.x0 + rng.random() * f.w
                    along_y = f.y0 + rng.random() * f.h
                    for d in (-1.5, 1.5):
                        for x, y in ((f.x0 + d, along_y), (f.x0 + f.w + d, along_y),
                                     (along_x, f.y0 + d), (along_x, f.y0 + f.h + d)):
                            px, py = int(x), SIZE - 1 - int(y)
                            if 0 <= px < SIZE and 0 <= py < SIZE and x >= 0 and y >= 0:
                                chosen.add((px, py))
        return sorted(chosen)

    def scene(self) -> str:
        order = " ".join(str(i + 1) for i in range(len(self.stacks) + 1))
        grey = " ".join(xm.fmt32(c) for c in BACKGROUND)
        backdrop = ('<LayoutLayer containerField="layers"><Layout containerField="layout" '
                    'size="1" sizeUnits=\'"FRACTION"\' scaleMode=\'"FRACTION"\'/><Shape>'
                    f'<Appearance><Material diffuseColor="0 0 0" emissiveColor="{grey}"/>'
                    '</Appearance><Rectangle2D size="1 1"/></Shape></LayoutLayer>')
        layers = "\n".join([backdrop] + [stack.element() for stack in self.stacks])
        return ('<?xml version="1.0" encoding="UTF-8"?>\n'
                '<X3D profile="Full" version="4.0">\n<Scene>\n'
                f'<LayerSet order="{order}">\n{layers}\n</LayerSet>\n</Scene>\n</X3D>\n')

    def pixels(self) -> list[tuple[int, int]]:
        return self.samples

    def at(self, x: float, y: float, broken: str | None):
        stacks = self.stacks[::-1] if broken != "layer-order" else self.stacks
        for stack in stacks:
            if stack.covers(x, y, broken):
                return stack.colour
        return BACKGROUND

    def colour(self, x: int, y: int, broken: str | None = None):
        cx, cy = x + 0.5, SIZE - (y + 0.5)
        found = self.at(cx, cy, broken)
        for dx, dy in ((-EDGE, -EDGE), (-EDGE, EDGE), (EDGE, -EDGE), (EDGE, EDGE)):
            if self.at(cx + dx, cy + dy, broken) != found:
                return None         # an edge crosses the pixel's centre
        return found

    def simpler(self) -> list["LayoutRectangles"]:
        out: list[LayoutRectangles] = []

        def variant(change) -> None:
            other = copy.deepcopy(self)
            change(other)
            out.append(other)

        if len(self.stacks) > 1:
            for i in range(len(self.stacks)):
                variant(lambda o, i=i: o.stacks.pop(i))
        for i, stack in enumerate(self.stacks):
            if len(stack.layouts) > 1:
                variant(lambda o, i=i: o.stacks[i].layouts.pop())
            if stack.translation is not None:
                variant(lambda o, i=i: setattr(o.stacks[i], "translation", None))
            for j, layout in enumerate(stack.layouts):
                for name in layout.given:
                    variant(lambda o, i=i, j=j, name=name: o.stacks[i].layouts[j].given.pop(name))
        if len(self.samples) > 1:
            variant(lambda o: setattr(o, "samples", o.samples[:len(o.samples) // 2]))
            variant(lambda o: setattr(o, "samples", o.samples[len(o.samples) // 2:]))
        return out


class LayoutViewports(LayoutRectangles):
    """Layout layers and groups with a viewport."""

    covers = {"LayoutLayer": ("viewport",), "LayoutGroup": ("viewport",)}
    rules = {
        "viewport-clip": Rule("36.4.2", "The content of a LayoutGroup, and of a LayoutLayer as of any layer, "
                              "appears only inside the clipBoundary of its viewport."),
        "viewport-nested": Rule("35.4.3", "The clipBoundary of a LayoutGroup's viewport is a part of what the "
                                "layer's viewport leaves."),
        "viewport-layout": Rule("36.4.1", "A layout under a viewport is an outermost one, and its parent rectangle "
                                "is what the viewport leaves.", "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        super().configure(rng)

        def boundary() -> tuple:
            # Even widths in both directions, so that every nested edge falls between two pixels.
            out: list[float] = []
            for _ in range(2):
                width = rng.randrange(8, 17, 2)
                low = rng.randint(0, 16 - width)
                out += [low / 16, (low + width) / 16]
            return tuple(out)

        for stack in self.stacks:
            if rng.random() < 0.6:
                stack.viewports[0] = boundary()
            if len(stack.layouts) > 1 and rng.random() < 0.75:
                nested = [rng.randint(0, 3), rng.randint(5, 8), rng.randint(0, 3), rng.randint(5, 8)]
                stack.viewports[rng.randrange(1, len(stack.layouts))] = tuple(v / 8 for v in nested)
        self.samples = self.choose_samples(rng)

    def simpler(self) -> list["LayoutRectangles"]:
        out = [other for other in super().simpler()
               if all(max(stack.viewports, default=0) < len(stack.layouts) for stack in other.stacks)]
        for i, stack in enumerate(self.stacks):
            for at in stack.viewports:
                other = copy.deepcopy(self)
                del other.stacks[i].viewports[at]
                out.append(other)
        return out


MODELS = [LayoutRectangles, LayoutViewports]
