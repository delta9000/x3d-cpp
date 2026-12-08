"""Networking spec models: Inline (9.4.2) with IMPORT and EXPORT (9.2.5, 9.2.6).

InlineLoad loads one of two small files beside the scene, each holding an
exported IntegerTrigger with its own integerKey. The main scene imports it and
routes through it: a BooleanFilter fires the imported trigger and its
triggerValue comes back to an IntegerTrigger of the main scene, so each event
that comes back says which file is loaded and what state its node holds. A
third IntegerTrigger of the main scene sets the imported node's integerKey, so
a reload shows whether the file was read afresh. Sends change load and url.
"""

from __future__ import annotations

import random

from .framework import NEVER, OPEN, Model, Prediction, Rule, Send, act, exact

FILES = ("a", "b")


class InlineLoad(Model):
    """An Inline whose exported node the main scene routes through."""

    node = "Inline"
    root = "Group"
    parts = {"I": "Inline", "F": "BooleanFilter", "R": "IntegerTrigger", "K": "IntegerTrigger"}
    outputs = {"R.integerKey": "SFInt32", "I.load": "SFBool"}
    stored = {"R.integerKey": "SFInt32", "I.load": "SFBool"}
    covers = ("I.load", "I.url")
    rules = {
        "pass": Rule("9.2.5", "Events route to and from an imported node as to any node "
                     "defined with DEF: the loaded file's trigger answers each TRUE, and each "
                     "integerKey set on it, with its integerKey (30.4.6)."),
        "alias": Rule("9.2.6", "A node exported under an AS name is imported by that name."),
        "keep": Rule("9.4.2", "Loaded content keeps its state: an integerKey the main scene "
                     "set on the imported node stays until the content is unloaded."),
        "fresh": Rule("9.4.2", "Content loaded again is read from its file: state set on the "
                      "content it replaces is gone."),
        "deferred": Rule("9.4.2", "With load FALSE no action is taken: nothing is loaded, so "
                         "no event reaches the file's nodes."),
        "unloaded": Rule("9.4.2", "A FALSE sent to load unloads the content, so no event "
                         "reaches its nodes."),
        "load-at-start": Rule("9.4.2", "An Inline with load TRUE loads its url immediately; "
                              "reading: the content is in place from the first tick.",
                              "reading"),
        "load-request": Rule("9.4.2", "A TRUE sent to load loads the url; reading: the "
                             "content is in place from the next tick.", "reading"),
        "url-reload": Rule("9.4.2", "A url set while the content is loaded unloads it and "
                           "loads the new url (the same url again included); reading: the new "
                           "content is in place from the next tick.", "reading"),
        "url-stored": Rule("9.4.2", "A url set while nothing is loaded loads nothing; reading: "
                           "a later TRUE to load loads the url set last.", "reading"),
        "load-again": Rule("9.4.2", "A TRUE sent to load while the content is loaded asks for "
                           "what is already there; reading: the content stays, with its "
                           "state.", "reading"),
        "change-tick": Rule("9.4.2", "Whether an event in the tick of a load or url change "
                            "reaches the old content, the new content or neither is not "
                            "defined.", "open"),
        "echo": Rule("4.4.2.2", "load is inputOutput: an event sent to it is stored and sent "
                     "as load_changed."),
        "stored": Rule("4.4.2.2", "load and the main scene's integerKey read back as the last "
                       "value set or received, or the scene's value."),
    }
    ticks = 24

    def configure(self, rng: random.Random) -> None:
        a = rng.randint(1, 40)
        self.keys = {"a": a, "b": rng.choice([v for v in range(1, 41) if v != a])}
        self.alias = rng.random() < 0.5           # EXPORT ... AS E
        self.load = rng.random() < 0.7
        self.url = rng.choice(FILES)
        for k in range(self.clock.ticks):
            pick = rng.random()
            if pick < 0.38:
                self.sends.append(Send(k, "F.set_boolean", "SFBool", True))
            elif pick < 0.5:
                self.sends.append(Send(k, "K.set_integerKey", "SFInt32", rng.randint(41, 99)))
            elif pick < 0.62:
                self.sends.append(Send(k, "I.load", "SFBool", rng.random() < 0.5))
            elif pick < 0.72:
                self.sends.append(act(k, f'send {{name}}_I.url "{{name}}-{rng.choice(FILES)}.x3d"'))
            else:
                continue
            if rng.random() < 0.1 and self.sends[-1].field in ("I.load", "send"):
                # Fire in the tick of a change now and then: open.
                self.sends.append(Send(k, "F.set_boolean", "SFBool", True))

    def files(self, name: str) -> dict[str, str]:
        export = '<EXPORT localDEF="T" AS="E"/>' if self.alias else '<EXPORT localDEF="T"/>'
        return {f"{name}-{f}.x3d": (
            '<?xml version="1.0" encoding="UTF-8"?>\n'
            '<X3D profile="Interchange" version="4.0"><Scene>'
            f'<IntegerTrigger DEF="T" integerKey="{self.keys[f]}"/>{export}</Scene></X3D>\n')
            for f in FILES}

    def xml(self, name: str) -> str:
        load = "true" if self.load else "false"
        imported = "E" if self.alias else "T"
        return (f'<Group DEF="{name}">'
                f'<Inline DEF="{name}_I" url=\'"{name}-{self.url}.x3d"\' load="{load}"/>'
                f'<IMPORT inlineDEF="{name}_I" importedDEF="{imported}" AS="{name}_IT"/>'
                f'<BooleanFilter DEF="{name}_F"/>'
                f'<IntegerTrigger DEF="{name}_R" integerKey="-1"/>'
                f'<IntegerTrigger DEF="{name}_K"/>'
                f'<ROUTE fromNode="{name}_F" fromField="inputTrue" '
                f'toNode="{name}_IT" toField="set_boolean"/>'
                f'<ROUTE fromNode="{name}_IT" fromField="triggerValue" '
                f'toNode="{name}_R" toField="set_integerKey"/>'
                f'<ROUTE fromNode="{name}_K" fromField="integerKey_changed" '
                f'toNode="{name}_IT" toField="set_integerKey"/>'
                '</Group>')

    @staticmethod
    def url_of(s: Send) -> str:
        return s.value.rsplit("-", 1)[1].split(".")[0]

    def predict(self, sends) -> Prediction:
        p = Prediction()
        load, url = self.load, self.url
        loaded = url if load else None      # the file whose content is in place
        key = self.keys[loaded] if loaded else None
        how = "load-at-start"               # the reading that put the content in place
        ever = load                         # anything loaded yet
        kept = False                        # key came from K, not from the file
        again = False                       # a TRUE to load came since K set the key
        dirtied = False                     # K set state on some earlier content
        fresh = False                       # this content replaced content K had set
        url_waiting = False                 # url set while nothing was loaded
        received = -1
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)

        def take(f: str, reading: str) -> None:
            nonlocal loaded, key, kept, again, fresh, how, ever, url_waiting
            loaded, key, kept, again, how, ever = f, self.keys[f], False, False, reading, True
            fresh, url_waiting = dirtied, False

        for k in range(self.clock.ticks):
            here = by_tick.get(k, [])
            changed = any(s.field in ("I.load", "send") for s in here)
            for s in here:
                if s.field == "K.set_integerKey" and loaded:
                    # Setting integerKey also sends triggerValue (30.4.6).
                    key, kept, dirtied = int(s.value), True, True
                    if self.alias:
                        p.note("alias")
                    p.emit(k, "R.integerKey", exact(key), "pass")
                    received = key
            if any(s.field == "F.set_boolean" for s in here):
                if changed:
                    p.emit(k, "R.integerKey", exact(0), "change-tick", OPEN)
                    received = None
                elif loaded:
                    if kept:
                        rule = "keep"
                        if again:
                            p.note("load-again")
                    else:
                        rule = "pass"
                        p.note(how)
                        if fresh:
                            p.note("fresh")
                    if self.alias:
                        p.note("alias")
                    p.emit(k, "R.integerKey", exact(key), rule)
                    received = key
                else:
                    p.emit(k, "R.integerKey", exact(0), "unloaded" if ever else "deferred",
                           NEVER)
            for s in here:
                if s.field == "I.load":
                    load = bool(s.value)
                    p.emit(k, "I.load", exact(load), "echo")
                    if load and loaded:
                        again = again or kept
                    elif load:
                        take(url, "url-stored" if url_waiting else "load-request")
                    else:
                        loaded, key, kept = None, None, False
                elif s.field == "send":
                    url = self.url_of(s)
                    if loaded:
                        take(url, "url-reload")
                    else:
                        url_waiting = True
            if received is not None:
                p.store(k, "R.integerKey", exact(received), "stored")
            p.store(k, "I.load", exact(load), "stored")
        return p





# ---------------------------------------------------------------- LoadSensor

WINDOW = 4      # ticks a load may take to be reported, the change's own included
OK = ("ok0", "ok1")
MISSING = "none"


class LoadSensorWatch(Model):
    """Two Inlines and three LoadSensors: one on each Inline and one on both."""

    node = "LoadSensor"
    root = "Group"
    parts = {"I0": "Inline", "I1": "Inline", "S0": "LoadSensor", "S1": "LoadSensor",
             "S2": "LoadSensor"}
    outputs = {f"S{j}.{f}": t for j in range(3)
               for f, t in (("isActive", "SFBool"), ("isLoaded", "SFBool"),
                            ("loadTime", "SFTime"), ("progress", "SFFloat"))}
    stored = {f"S{j}.{f}": t for j in range(3)
              for f, t in (("isLoaded", "SFBool"), ("loadTime", "SFTime"),
                           ("progress", "SFFloat"))}
    covers = ("S0.children", "S0.isActive", "S0.isLoaded", "S0.loadTime", "S0.progress")
    rules = {
        "already-loaded": Rule("9.4.3", "Children all loaded by the time the LoadSensor is "
                               "processed give isLoaded TRUE and progress 1 at the next "
                               "event cascade: the first tick."),
        "succeeded": Rule("9.4.3", "Once every child has loaded, isLoaded TRUE, progress 1 "
                          "and loadTime have been sent."),
        "failed": Rule("9.4.3", "Once one child has failed to load, isLoaded FALSE has been "
                       "sent, and no loadTime."),
        "waiting": Rule("9.4.3", "Events come only when all children have loaded or one has "
                        "failed: a child not loaded and not failed (load FALSE) holds back "
                        "the outcome."),
        "unwatched": Rule("9.4.3", "A LoadSensor reports only the url objects in its "
                          "children."),
        "load-time": Rule("9.4.3", "loadTime is sent when loading has completed; reading: its "
                          "value is the time of the cascade that reports it, so within the "
                          "window of the load.", "reading"),
        "reopen": Rule("9.4.3", "isActive reports each loading that begins: reading: a child "
                       "loaded again (load TRUE, a new url) starts the sensors watching it "
                       "afresh, and they report the new outcome.", "reading"),
        "start-failure": Rule("9.4.3", "Reading: a child that failed to load before the first "
                              "tick is reported as a failure within the first window.",
                              "reading"),
        "unload-quiet": Rule("9.4.3", "Reading: unloading content (load FALSE) is no loading, "
                             "so the sensors send nothing.", "reading"),
        "idle-url": Rule("9.4.2", "A url set on an Inline whose load is FALSE loads nothing, "
                         "so the sensors watching it send nothing."),
        "stale-failure": Rule("9.4.3", "Whether a child that failed in an earlier load still "
                              "counts as failed when the other child loads is not "
                              "defined.", "open"),
        "in-flight": Rule("9.4.3", "How long a load takes, and so the tick of each event "
                          "inside its window, is not defined.", "open"),
    }
    ticks = 32

    def configure(self, rng: random.Random) -> None:
        pick = lambda: rng.choice(OK + OK + (MISSING,))        # noqa: E731
        self.url = [pick(), pick()]
        self.load = [rng.random() < 0.7, rng.random() < 0.7]
        url, load = list(self.url), list(self.load)
        k = WINDOW + rng.randrange(3)
        while k < self.clock.ticks - WINDOW:
            c = rng.randrange(2)
            if rng.random() < 0.45:
                load[c] = not load[c]
                self.sends.append(Send(k, f"I{c}.load", "SFBool", load[c]))
            else:
                url[c] = rng.choice([u for u in OK + (MISSING,) if u != url[c]]
                                    + [url[c]] * (rng.random() < 0.2))
                self.sends.append(act(k, f'send {{name}}_I{c}.url "{{name}}-{url[c]}.x3d"'))
            k += WINDOW + 1 + rng.randrange(3)

    def files(self, name: str) -> dict[str, str]:
        return {f"{name}-{u}.x3d": ('<?xml version="1.0" encoding="UTF-8"?>\n'
                                    '<X3D profile="Interchange" version="4.0"><Scene>'
                                    '<Group/></Scene></X3D>\n') for u in OK}

    def xml(self, name: str) -> str:
        inl = "".join(f'<Inline DEF="{name}_I{c}" url=\'"{name}-{self.url[c]}.x3d"\' '
                      f'load="{"true" if self.load[c] else "false"}"/>' for c in range(2))
        use = [f'<Inline USE="{name}_I{c}"/>' for c in range(2)]
        return (f'<Group DEF="{name}">{inl}'
                f'<LoadSensor DEF="{name}_S0">{use[0]}</LoadSensor>'
                f'<LoadSensor DEF="{name}_S1">{use[1]}</LoadSensor>'
                f'<LoadSensor DEF="{name}_S2">{use[0]}{use[1]}</LoadSensor></Group>')

    @staticmethod
    def outcome(states: list[str]) -> str | None:
        """What a sensor watching children in these states reports: "ok", "fail",
        None (nothing yet), or "open"."""
        if "fail" in states:
            return "fail"
        if all(s == "ok" for s in states):
            return "ok"
        return None

    def predict(self, sends) -> Prediction:
        p = Prediction()
        state = ["idle", "idle"]        # per child: idle, ok or fail
        url, load = list(self.url), list(self.load)
        for c in range(2):
            if load[c]:
                state[c] = "fail" if url[c] == MISSING else "ok"
        watch = {0: (0,), 1: (1,), 2: (0, 1)}
        # Per sensor: the outcome to read back (ok, fail, open or None), the tick
        # its load began, and the rule that says so; and until which tick its
        # events are in flight, with the rule for that window.
        report: dict[int, tuple] = {}
        until = {j: 0 for j in watch}
        window_rule = {j: "in-flight" for j in watch}
        quiet = {j: ("settled", 0) for j in watch}      # rule for silence, until tick
        for j, kids in watch.items():
            out = self.outcome([state[c] for c in kids])
            if out == "ok":
                for f, v in (("isLoaded", True), ("progress", 1.0)):
                    p.emit(0, f"S{j}.{f}", exact(v), "already-loaded")
                p.note("load-time")
                p.emit(0, f"S{j}.loadTime", exact(self.clock.time(0)), "already-loaded")
                p.emit(0, f"S{j}.isActive", exact(False), "in-flight", OPEN)
                report[j] = ("ok", 0, "already-loaded")
            elif out == "fail":
                report[j] = ("fail", 0, "start-failure")
                until[j] = WINDOW
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        for k in range(self.clock.ticks):
            for s in by_tick.get(k, []):
                c = int(s.field[1]) if s.field.startswith("I") else int(s.value.split("_I")[1][0])
                before = state[c]
                if s.field == f"I{c}.load":
                    load[c] = bool(s.value)
                else:
                    url[c] = s.value.rsplit("-", 1)[1].split(".")[0]
                for j, kids in watch.items():
                    if c not in kids:
                        quiet[j] = ("unwatched", k + WINDOW)
                if not load[c]:
                    # Unloaded, or a url set while nothing is loaded: no loading.
                    state[c] = "idle"
                    for j, kids in watch.items():
                        if c in kids:
                            quiet[j] = ("unload-quiet" if before != "idle" else "idle-url",
                                        k + WINDOW)
                    continue
                if s.field == f"I{c}.load" and before != "idle":
                    continue                # TRUE to a loaded Inline: no new load
                state[c] = "fail" if url[c] == MISSING else "ok"
                for j, kids in watch.items():
                    if c not in kids:
                        continue
                    out = self.outcome([state[o] for o in kids])
                    if out == "ok" or (out == "fail" and state[c] == "fail"):
                        report[j], until[j], window_rule[j] = (out, k, "reopen"), k + WINDOW, \
                            "in-flight"
                    elif out == "fail":
                        report[j], until[j], window_rule[j] = ("open", k, "stale-failure"), \
                            k + WINDOW, "stale-failure"
                    else:
                        # The other child is not loaded: loading began (isActive
                        # may say so) but no outcome comes.
                        quiet[j] = ("waiting", k + WINDOW)
            for j in watch:
                fields = [f"S{j}.{f}" for f in ("isActive", "isLoaded", "loadTime", "progress")]
                if k == 0 and report.get(j, ("",))[0] == "ok":
                    pass                                    # emitted above
                elif k < until[j]:
                    for f in fields:
                        p.emit(k, f, exact(False), window_rule[j], OPEN)
                    continue
                elif k < quiet[j][1] and quiet[j][0] != "settled":
                    # A change this sensor must not report; other quiet ticks
                    # are checked as silent ticks.
                    rule = quiet[j][0]
                    for f in fields:
                        if f.endswith("isActive") and rule == "waiting":
                            p.emit(k, f, exact(False), "in-flight", OPEN)
                        else:
                            p.emit(k, f, exact(False), rule, NEVER)
                out, at, why = report.get(j, (None, 0, ""))
                if out is None or out == "open":
                    continue
                if out == "ok":
                    p.store(k, f"S{j}.isLoaded", exact(True), "succeeded")
                    p.store(k, f"S{j}.progress", exact(1.0), "succeeded")
                    lo, hi = self.clock.time(at), self.clock.time(at + WINDOW - 1)
                    want = exact((lo + hi) / 2, atol=(hi - lo) / 2 + 1e-9) if at else \
                        exact(self.clock.time(0))
                    p.store(k, f"S{j}.loadTime", want, "reopen" if why == "reopen"
                            else "load-time")
                else:
                    p.store(k, f"S{j}.isLoaded", exact(False),
                            "start-failure" if why == "start-failure" else "failed")
        return p


MODELS = [InlineLoad, LoadSensorWatch]
