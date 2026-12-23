"""Displayed bounding boxes (ISO/IEC 19775-1 10.2.2 and 10.3.1).

A Transform with bboxDisplay TRUE holds one or two boxes, each moved by a
Transform of its own, under a scaled and translated parent. The model predicts
the box the host is asked to draw, in world coordinates.
"""

from __future__ import annotations

import random

from .framework import Rule, exact
from .geometry import Check, MeshModel, MeshPrediction, grid
from .shape import attributes

VEC = {name: "SFVec3f" for name in ("translation", "scale", "size", "bboxCenter", "bboxSize")}


def _vector(rng: random.Random, lo: int, hi: int, step: int) -> tuple:
    return tuple(grid(rng, lo, hi, step) for _ in range(3))


class BoundingBoxDisplay(MeshModel):
    node = "Transform"
    covers = ("bboxCenter", "bboxDisplay", "bboxSize")
    texture = False
    rules = {
        "off": Rule("10.3.1", "With bboxDisplay FALSE, the default, no bounding box is drawn."),
        "authored": Rule("10.2.2", "The displayed box is bboxSize large round bboxCenter, in the "
                         "coordinate system of the node's children."),
        "computed": Rule("10.3.1", "With the default bboxSize the displayed box is the one "
                         "calculated to enclose the children."),
        "hidden": Rule("10.3.1", "The bounding box of a child counts whether or not the child is "
                       "visible.", "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        self.outer = (_vector(rng, -8, 8, 2), _vector(rng, 1, 6, 2))
        self.own = (_vector(rng, -8, 8, 2), _vector(rng, 1, 6, 2))
        self.display = rng.choice((True, True, True, False, None))
        self.box = (_vector(rng, -4, 4, 2), _vector(rng, 0, 12, 2)) if rng.random() < 0.5 else None
        self.children = [(_vector(rng, -8, 8, 2), _vector(rng, 1, 8, 2), i == 0 or rng.random() < 0.6)
                         for i in range(rng.randint(1, 2))]

    def xml(self, name: str) -> str:
        parts = []
        for i, (move, size, visible) in enumerate(self.children):
            define = f' DEF="{name}"' if i == 0 else ""
            parts.append(f'<Transform{attributes(VEC, {"translation": move})}>'
                         f'<Shape{define} visible="{str(visible).lower()}">'
                         f"<Box{attributes(VEC, {'size': size})}/></Shape></Transform>")
        fields = {"translation": self.own[0], "scale": self.own[1]}
        if self.box is not None:
            fields |= {"bboxCenter": self.box[0], "bboxSize": self.box[1]}
        display = "" if self.display is None else f' bboxDisplay="{str(self.display).lower()}"'
        outer = attributes(VEC, {"translation": self.outer[0], "scale": self.outer[1]})
        return (f"<Transform{outer}><Transform DEF=\"{name}_Box\"{attributes(VEC, fields)}{display}>"
                f"{''.join(parts)}</Transform></Transform>")

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(checks_only=True)
        if not self.display:
            p.checks.append(Check("boxes", "SFString", None, "off", lambda item: item["boxes"] or None))
            return p
        rule = "authored"
        if self.box is not None:
            center, size = self.box
            low = tuple(c - s / 2 for c, s in zip(center, size))
            high = tuple(c + s / 2 for c, s in zip(center, size))
        else:
            rule = "computed" if all(v for _, _, v in self.children) else "hidden"
            low = tuple(min(m[k] - s[k] / 2 for m, s, _ in self.children) for k in range(3))
            high = tuple(max(m[k] + s[k] / 2 for m, s, _ in self.children) for k in range(3))
        for move, scale in (self.own, self.outer):
            low = tuple(x * s + m for x, s, m in zip(low, scale, move))
            high = tuple(x * s + m for x, s, m in zip(high, scale, move))
        for key, value in (("worldMin", low), ("worldMax", high)):
            p.checks.append(Check(key, "SFVec3f", exact(value), rule, only_box(key)))
        return p


def only_box(key: str):
    def pick(item: dict):
        boxes = list(item["boxes"].values())
        return boxes[0][key] if len(boxes) == 1 else None
    return pick


MODELS = [BoundingBoxDisplay]
