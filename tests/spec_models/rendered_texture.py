"""RenderedTexture (ISO/IEC 19775-1 4.1 draft 18.4.7), read from the clause.

A box wears a RenderedTexture whose children are a box and, in some cases, a
Viewpoint, which otherwise stands in the scene unbound; another Viewpoint is the
scene's bound one. The model predicts on
every frame whether the texture's image is captured, its size and the viewpoint
it is drawn from, and when `update` goes back to NONE. A texture updated
ALWAYS has singleFrame FALSE and any other has it TRUE, since the draft does not
say which field wins when they disagree.

RenderedOutput follows the image files that a texture with a url saves. The draft
clause has no text about them, so its rules read the field descriptions of the X3D
Unified Object Model.
"""

from __future__ import annotations

import random

from .framework import FrameCheck, Model, Prediction, Rule, Send, exact


class RenderedCapture(Model):
    node = "RenderedTexture"
    root = "Group"
    solo = True
    parts = {"T": "RenderedTexture", "Eye": "Viewpoint", "Main": "Viewpoint"}
    outputs = {"T.update": "SFString"}
    stored = {"T.update": "SFString"}
    covers = ("T.update", "T.updateInterval", "T.dimensions", "T.enabled", "T.children")
    ticks = 16
    feed_ticks = tuple(range(16))
    clocks = [(32, 0.0), (16, 5.0), (64, 1000.0)]
    rules = {
        "initial": Rule("18.4.7", "With update NONE one image is captured, at initialization."),
        "none": Rule("18.4.7", "With update NONE nothing is captured after initialization."),
        "next-frame": Rule("18.4.7", "NEXT_FRAME_ONLY captures one image."),
        "back-to-none": Rule("34.4.2", "At the start of the frame after that image, update goes "
                             "back to NONE and sends that value."),
        "interval": Rule("18.4.7", "ALWAYS captures at intervals of updateInterval seconds."),
        "between": Rule("18.4.7", "ALWAYS captures nothing before updateInterval has passed."),
        "full-rate": Rule("18.4.7", "ALWAYS with updateInterval 0 captures every frame."),
        "disabled": Rule("18.4.7", "While enabled is FALSE nothing is captured."),
        "resume": Rule("18.4.7", "ALWAYS captures in the frame that enables the node again.",
                       "reading"),
        "own-viewpoint": Rule("18.4.7", "The Viewpoint among the children is the one the image is "
                              "drawn from, where it stands now."),
        "bound-viewpoint": Rule("18.4.7", "Without one the scene's bound Viewpoint is used."),
        "dimensions": Rule("18.4.7", "dimensions gives the width, height and number of "
                           "components."),
    }

    def configure(self, rng: random.Random) -> None:
        def place():
            return tuple(float(rng.randint(-9, 9)) for _ in range(3))

        def size():
            return [8 * rng.randint(1, 15), 8 * rng.randint(1, 15), rng.randint(1, 4)]

        self.running = rng.random() < 0.5
        self.first = "ALWAYS" if self.running else rng.choice(("NONE", "NONE", "NEXT_FRAME_ONLY"))
        self.interval = rng.choice((0, 1, 2, 3, 5))     # in frames
        self.enabled = not self.running or rng.random() < 0.8
        self.inside, self.eye = rng.random() < 0.6, place()
        self.main, self.size = place(), size()
        k = 2
        while k < self.clock.ticks:
            pick = rng.random()
            if pick < 0.2:
                self.sends.append(Send(k, "Eye.set_position", "SFVec3f", place()))
            elif pick < 0.35:
                self.sends.append(Send(k, "Main.set_position", "SFVec3f", place()))
            elif pick < 0.5 and not self.running:
                self.sends.append(Send(k, "T.set_dimensions", "MFInt32", size()))
            elif self.running:
                self.sends.append(Send(k, "T.set_enabled", "SFBool", rng.random() < 0.5))
            else:
                self.sends.append(Send(k, "T.set_update", "SFString", "NEXT_FRAME_ONLY"))
            k += rng.randint(2, 4)

    def xml(self, name: str) -> str:
        def at(v):
            return " ".join(f"{c:g}" for c in v)

        eye = f'<Viewpoint DEF="{name}_Eye" position="{at(self.eye)}"/>'
        inside, outside = (eye, "") if self.inside else ("", eye)
        return (f'<Group DEF="{name}"><Viewpoint DEF="{name}_Main" position="{at(self.main)}"/>{outside}'
                f'<Shape><Appearance><Material/><RenderedTexture DEF="{name}_T" '
                f'update="{self.first}" updateInterval="{self.interval / self.clock.fps!r}" '
                f'singleFrame="{str(not self.running).lower()}" enabled="{str(self.enabled).lower()}" '
                f'dimensions="{" ".join(map(str, self.size))}">{inside}<Shape><Appearance><Material/>'
                "</Appearance><Box/></Shape></RenderedTexture></Appearance><Box/></Shape></Group>")

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        update, enabled, size = self.first, self.enabled, self.size
        eye, main = self.eye, self.main
        reset = resumed = False
        last = None
        by_tick = {s.tick: s for s in sends}
        for k in range(self.clock.ticks):
            s = by_tick.get(k)
            resized = False
            if reset:
                p.emit(k, "T.update", exact("NONE"), "back-to-none")
                update, reset = "NONE", False
            if s and s.field == "Eye.set_position":
                eye = s.value
            elif s and s.field == "Main.set_position":
                main = s.value
            elif s and s.field == "T.set_dimensions":
                size, resized = s.value, True
            elif s and s.field == "T.set_enabled":
                resumed = s.value
                enabled = s.value
            elif s:
                update = s.value
                p.emit(k, "T.update", exact(update), "next-frame")
            if not enabled:
                capture, rule = False, "disabled"
            elif update == "ALWAYS":
                if resumed:
                    capture, rule = True, "resume"
                elif self.interval == 0:
                    capture, rule = True, "full-rate"
                else:
                    capture = last is None or k - last >= self.interval
                    rule = "interval" if capture else "between"
            elif update == "NEXT_FRAME_ONLY":
                capture, rule, reset = True, "next-frame", True
            else:
                capture, rule = k == 0, "none" if k else "initial"
            resumed = False
            if capture:
                last = k
            p.store(k, "T.update", exact(update), "back-to-none")
            place, seen_from = (eye, "own-viewpoint") if self.inside else (main, "bound-viewpoint")
            checks = p.frames.setdefault(k, [])

            def add(rule, expected, check):
                checks.append(FrameCheck("T", rule, expected, check, "renderedTextures"))

            # Whether a new size captures a new image, the draft leaves open.
            if not resized:
                add(rule, "captured" if capture else "not captured",
                    lambda t, want=capture: bool(t) and t["render"] == want)
            add(seen_from, f"drawn from {place}",
                lambda t, want=place: bool(t) and all(
                    abs(a - b) < 1e-4 for a, b in zip(t["camera"]["position"], want)))
            add("dimensions", f"{size}",
                lambda t, want=tuple(size): bool(t)
                and (t["width"], t["height"], t["colorDepth"]) == want)
        return p


class RenderedOutput(Model):
    """The files that each captured image may be saved to."""

    node = "RenderedTexture"
    root = "Group"
    further = True
    parts = {"T": "RenderedTexture"}
    outputs = {"T.isActive": "SFBool"}
    stored = {"T.isActive": "SFBool"}
    covers = ("T.url", "T.replaceImage", "T.maxNumberFrames", "T.singleFrame", "T.isActive")
    ticks = 16
    feed_ticks = tuple(range(16))
    clocks = [(32, 0.0), (64, 1000.0)]
    rules = {
        "saved": Rule("18.4.7", "Each image captured is saved while url is not empty.", "reading"),
        "one-file": Rule("18.4.7", "With replaceImage TRUE there is one file, under the name that url gives.",
                         "reading"),
        "numbered": Rule("18.4.7", "With replaceImage FALSE each image has a file of its own: the number of the "
                         "image goes before the extension.", "reading"),
        "limit": Rule("18.4.7", "At most maxNumberFrames images are saved in one series.", "reading"),
        "single": Rule("18.4.7", "With singleFrame TRUE one image is saved.", "reading"),
        "active": Rule("18.4.7", "isActive goes TRUE with the first image saved and FALSE when no more follow.",
                       "reading"),
        "stopped": Rule("18.4.7", "A texture that is disabled, or whose url is emptied, saves nothing more.",
                        "reading"),
    }
    NAMES = {"shot.png": "shot{}.png", "out.d/shot": "out.d/shot{}", "a.b.jpg": "a.b{}.jpg"}

    def configure(self, rng: random.Random) -> None:
        self.urls = rng.sample(sorted(self.NAMES), rng.randint(1, 2))
        self.replace, self.single = rng.random() < 0.5, rng.random() < 0.25
        self.limit = rng.choice((2, 3, 5, 1000))
        self.interval = rng.choice((0, 2, 3))        # in frames
        if rng.random() < 0.6:
            tick = rng.randint(3, 14)
            self.sends.append(Send(tick, "T.enabled", "SFBool", False) if rng.random() < 0.5
                              else Send(tick, "T.url", "MFString", ()))

    def xml(self, name: str) -> str:
        urls = " ".join(f'"{url}"' for url in self.urls)
        return (f"<Group DEF='{name}'><Shape><Appearance><RenderedTexture DEF='{name}_T' url='{urls}' "
                f"replaceImage='{str(self.replace).lower()}' singleFrame='{str(self.single).lower()}' "
                f"maxNumberFrames='{self.limit}' updateInterval='{self.interval / self.clock.fps!r}'>"
                "<Shape><Box/></Shape></RenderedTexture></Appearance><Box/></Shape></Group>")

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        stop = sends[0].tick if sends else self.clock.ticks
        saved, active = 0, False
        most = 1 if self.single else self.limit
        for k in range(self.clock.ticks):
            save = k < stop and saved < most and (not self.interval or k % self.interval == 0)
            # The end of a series shows in the frame after its last image, when none follows.
            now = k < stop and (save or saved < most)
            rule = ("stopped" if k >= stop else "saved" if save or saved < most
                    else "single" if self.single else "limit")
            if save:
                saved += 1
            if now != active:
                p.emit(k, "T.isActive", exact(now), "active")
                active = now
            p.store(k, "T.isActive", exact(active), "active")
            checks = p.frames.setdefault(k, [])
            checks.append(FrameCheck("T", rule, "saved" if save else "not saved",
                                     lambda t, want=save: bool(t) and t["write"] == want, "renderedTextures"))
            if save:
                files = self.urls if self.replace else [self.NAMES[url].format(saved) for url in self.urls]
                checks.append(FrameCheck("T", "one-file" if self.replace else "numbered", f"saved to {files}",
                                         lambda t, want=files: bool(t) and t["urls"] == want, "renderedTextures"))
        return p


MODELS = [RenderedCapture, RenderedOutput]
