"""Grouping spec models: Switch, from ISO/IEC 19775-1 clause 10.

SwitchChoice watches which child a Switch traverses through TouchSensors on
boxes in each child: the pointer is pointed at one box at a time, so a
sensor's isOver says whether its child is chosen. A BooleanToggle inside one
child shows that events still flow under a choice that is not traversed.
"""

from __future__ import annotations

import random

from . import x3dmath as xm
from .framework import ANY, NEVER, Model, Prediction, Rule, Send, act, exact

CHILDREN = 3
SPACING = 3.0           # the boxes sit at x = 0, 3, 6, two units wide
EMPTY = (-6.0, 0.0, 10.0)


class SwitchChoice(Model):
    """A Switch of three children, each a TouchSensor on a box."""

    node = "Switch"
    root = "Group"
    parts = {"S": "Switch", "T0": "TouchSensor", "T1": "TouchSensor", "T2": "TouchSensor",
             "B": "BooleanToggle"}
    outputs = {"S.whichChoice": "SFInt32", "T0.isOver": "SFBool", "T1.isOver": "SFBool",
               "T2.isOver": "SFBool", "B.toggle": "SFBool"}
    stored = {"S.whichChoice": "SFInt32"}
    covers = ("S.whichChoice", "S.children")
    rules = {
        "chosen": Rule("10.4.3", "The Switch traverses the child whichChoice names, so the "
                       "pointer over that child's box sets its TouchSensor's isOver TRUE."),
        "none": Rule("10.4.3", "A negative whichChoice, or one past the last child, chooses "
                     "nothing, and a child not chosen is not traversed, so the pointer over "
                     "its box sets no isOver."),
        "off": Rule("20.4.4", "isOver FALSE is sent when the pointer leaves the geometry of "
                    "a sensor it was over."),
        "events": Rule("10.4.3", "Nodes under a Switch send and receive events whatever "
                       "whichChoice is."),
        "echo": Rule("4.4.2.2", "Setting whichChoice stores the value and sends it as "
                     "whichChoice_changed."),
        "stored": Rule("4.4.2.2", "whichChoice reads back as the last value set, or the "
                       "scene's value."),
        "quiet": Rule("20.4.4", "A pointer that is over no box sets no isOver."),
    }
    solo = True         # one pointer per scene
    ticks = 24

    def configure(self, rng: random.Random) -> None:
        self.choice = rng.choice([-1, 0, 1, 2, 3, 4])
        self.toggle_in = rng.randrange(CHILDREN)
        self.offset = tuple(float(rng.randint(-4, 4)) / 2 for _ in range(2)) + (0.0,)
        choice = self.choice
        # Odd ticks point at empty space, and may change whichChoice to another
        # value; even ticks point at one box. So a choice never changes under a
        # pointer that rests on a box.
        for k in range(1, self.clock.ticks):
            if k % 2:
                self.sends.append(act(k, self.ray(EMPTY)))
                if rng.random() < 0.45:
                    choice = rng.choice([c for c in (-1, 0, 1, 2, 3, 5) if c != choice])
                    self.sends.append(Send(k, "S.whichChoice", "SFInt32", str(choice)))
            else:
                j = rng.randrange(CHILDREN)
                self.sends.append(act(k, self.ray((SPACING * j, rng.uniform(-0.6, 0.6),
                                                   10.0))))
            if rng.random() < 0.15:
                self.sends.append(Send(k, "B.set_boolean", "SFBool", "true"))

    def ray(self, at: tuple) -> str:
        x, y, z = xm.add(at, self.offset)
        return "pointer " + " ".join(xm.fmt32(c) for c in (x, y, z, 0.0, 0.0, -1.0))

    def xml(self, name: str) -> str:
        kids = []
        for j in range(CHILDREN):
            toggle = f'<BooleanToggle DEF="{name}_B"/>' if j == self.toggle_in else ""
            kids.append(f'<Transform translation="{xm.fmt32(SPACING * j)} 0 0">'
                        f'<TouchSensor DEF="{name}_T{j}"/>'
                        f'<Shape><Box size="2 2 2"/></Shape>{toggle}</Transform>')
        x, y, _ = self.offset
        return (f'<Group DEF="{name}"><Transform translation="{xm.fmt32(x)} {xm.fmt32(y)} 0">'
                f'<Switch DEF="{name}_S" whichChoice="{self.choice}">{"".join(kids)}</Switch>'
                f'</Transform></Group>')

    def predict(self, sends) -> Prediction:
        p = Prediction()
        choice, toggle = self.choice, False
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        over = None                     # the sensor the pointer is over
        for k in range(self.clock.ticks):
            target = None
            for s in by_tick.get(k, []):
                if s.field == "S.whichChoice":
                    choice = int(s.value)
                    p.emit(k, "S.whichChoice", exact(choice), "echo")
                elif s.field == "B.set_boolean":
                    toggle = not toggle
                    p.emit(k, "B.toggle", exact(toggle), "events")
                elif s.value.startswith("pointer "):
                    x = float(s.value.split()[1]) - self.offset[0]
                    j = round(x / SPACING)
                    target = j if 0 <= j < CHILDREN and abs(x - SPACING * j) < 1.0 else None
            now = target if target is not None and target == choice else None
            for j in range(CHILDREN):
                field = f"T{j}.isOver"
                if now == j and over != j:
                    p.emit(k, field, exact(True), "chosen")
                elif over == j and now != j:
                    p.emit(k, field, exact(False), "off")
                elif target == j:
                    p.emit(k, field, ANY, "none", NEVER)
                elif over != j:
                    p.emit(k, field, ANY, "quiet", NEVER)
            over = now
            p.store(k, "S.whichChoice", exact(choice), "stored")
        return p


MODELS = [SwitchChoice]
