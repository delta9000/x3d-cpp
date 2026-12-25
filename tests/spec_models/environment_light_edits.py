"""The shadow fields of an EnvironmentLight (ISO/IEC 19775-1 4.1 draft 17.4.2) in the render feed.

How the shadow of a light from all around is drawn, the draft does not say, and no renderer of this
repository draws one. The model checks the fields as a host reads them, for a light that events turn
on and off.
"""

from __future__ import annotations

import random

from .framework import FrameCheck, Model, Prediction, Rule, Send, exact


class EnvironmentLightShadow(Model):
    """What the feed says about the shadow of a light."""

    node = "EnvironmentLight"
    ticks = 12
    feed_ticks = tuple(range(12))
    clocks = [(32, 0.0), (16, 5.0)]
    outputs = stored = {"shadowIntensity": "SFFloat", "shadows": "SFBool"}
    covers = ("shadowIntensity", "shadows", "on")
    rules = {
        "strength": Rule("17.3.1", "shadowIntensity is how much of the light a shadow takes away."),
        "shadows": Rule("17.3.1", "shadows says whether the light casts any."),
        "off": Rule("17.3.1", "A light with on FALSE is not there."),
        "events": Rule("4.4.8", "An event sets the field and is sent on."),
    }

    def configure(self, rng: random.Random) -> None:
        self.strength, self.shadows, self.on = rng.randint(0, 8) / 8, rng.random() < 0.5, rng.random() < 0.8
        for tick in sorted(rng.sample(range(1, self.ticks), 5)):
            kind = rng.choice(("shadowIntensity", "shadows", "on"))
            self.sends.append(Send(tick, kind, "SFFloat", rng.randint(0, 8) / 8) if kind == "shadowIntensity"
                              else Send(tick, kind, "SFBool", rng.random() < 0.6))

    def xml(self, name: str) -> str:
        return (f'<EnvironmentLight DEF="{name}" on="{str(self.on).lower()}" '
                f'shadows="{str(self.shadows).lower()}" shadowIntensity="{self.strength}"/>')

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        now = {"shadowIntensity": self.strength, "shadows": self.shadows, "on": self.on}
        for tick in range(self.clock.ticks):
            for s in (s for s in sends if s.tick == tick):
                now[s.field] = s.value
                if s.field != "on":
                    p.emit(tick, s.field, exact(s.value), "events")
            for field in self.stored:
                p.store(tick, field, exact(now[field]), "events")
            if now["on"]:
                p.frames[tick] = [
                    FrameCheck("", rule, f"{field} {now[field]}", lambda light, field=field, want=now[field]:
                               light.get(field) == want, "environmentLights")
                    for rule, field in (("strength", "shadowIntensity"), ("shadows", "shadows"))]
            else:
                p.frames[tick] = [FrameCheck("", "off", "no light", lambda light: not light, "environmentLights")]
        return p


MODELS = [EnvironmentLightShadow]
