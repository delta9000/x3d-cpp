"""GeoMetadata.data names the nodes that the metadata is about (ISO/IEC 19775-1 25.3.5).

The scene draws some of three Shapes, and the data list holds some of the three. The model
checks what is drawn and what the list says of itself.
"""

from __future__ import annotations

import random

from .framework import FrameCheck, Model, Prediction, Rule, Send, act, exact

SHAPES = "ABC"


class GeoMetadataData(Model):
    """What a scene draws whose nodes a GeoMetadata names."""

    node = "GeoMetadata"
    root = "Group"
    parts = {"Info": "GeoMetadata"}
    outputs = stored = {"Info.summary": "MFString", "Info.url": "MFString"}
    covers = ("Info.data", "Info.summary", "Info.url")
    ticks = 8
    feed_ticks = tuple(range(8))
    clocks = [(8, 0.0), (16, 100.0)]
    rules = {
        "drawn": Rule("25.3.5", "data says which nodes the metadata describes: a Shape of the scene that it "
                      "names is drawn as before, and once."),
        "only-named": Rule("25.3.5", "A Shape that is in the data list alone is no part of the scene.", "reading"),
        "described": Rule("4.4.8", "summary and url keep the value of an event and send it on."),
    }

    def configure(self, rng: random.Random) -> None:
        self.scene = [x for x in SHAPES if rng.random() < 0.5]
        # Every Shape is written somewhere.
        self.data = [x for x in SHAPES if x not in self.scene or rng.random() < 0.5]
        self.summary, self.url = ("title", "Harbour"), ("harbour.html",)
        some = rng.sample(SHAPES, rng.randint(1, 3))
        self.sends = [act(rng.randint(1, 6), "send {name}_Info.data " + " ".join("{name}_" + x for x in some)),
                      Send(rng.randint(1, 6), "Info.summary", "MFString", ("resolution", "30")),
                      Send(rng.randint(1, 6), "Info.url", "MFString", ("a.html", "b.html"))]

    def xml(self, name: str) -> str:
        def shape(x: str, place: str) -> str:
            return f'<Shape DEF="{name}_{x}"{place}><Box/></Shape>'

        data = "".join(f'<Shape USE="{name}_{x}" containerField="data"/>' if x in self.scene
                       else shape(x, ' containerField="data"') for x in self.data)
        summary = " ".join(f'"{x}"' for x in self.summary)
        return (f"<Group DEF='{name}'>{''.join(shape(x, '') for x in self.scene)}<GeoMetadata DEF='{name}_Info' "
                f"summary='{summary}' url='\"{self.url[0]}\"'>{data}</GeoMetadata></Group>")

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        now = {"Info.summary": self.summary, "Info.url": self.url}
        for tick in range(self.clock.ticks):
            for s in (s for s in sends if s.tick == tick and s.field in now):
                now[s.field] = s.value
                p.emit(tick, s.field, exact(s.value), "described")
            for field, value in now.items():
                p.store(tick, field, exact(value), "described")
            checks = p.frames[tick] = []
            for x in SHAPES:
                drawn = x in self.scene
                checks.append(FrameCheck(x, "drawn" if drawn else "only-named", "drawn" if drawn else "not drawn",
                                         lambda item, drawn=drawn: bool(item) == drawn))
                checks.append(FrameCheck(x + "@2", "drawn", "not drawn twice", lambda item: not item))
        return p


MODELS = [GeoMetadataData]
