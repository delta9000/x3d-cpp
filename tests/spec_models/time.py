"""Time component (ISO/IEC 19775-1 clause 8), read from the clause.

8.2.4 defines when a time-dependent node is active and which input events it
ignores; 8.4.1 defines the TimeSensor outputs. The model keeps every time on
the binary grid the tick times lie on, so a cycle boundary is hit exactly or
missed exactly, as it is in the runtime's double arithmetic.

Not modelled: pausing (8.2.4.4), and a cycleInterval changed while active
(8.4.1 says only that the fraction continues "smoothly"). A case that enters
one of those, or any state the clause does not determine, is left open from
that tick on.
"""

from __future__ import annotations

import math
import random

from .framework import (
    ANY,
    MAY,
    MUST,
    OPEN,
    Model,
    Prediction,
    Rule,
    Send,
    encode,
    exact,
    one_of,
)


def fraction_at(t: float, start: float, interval: float) -> float:
    """8.4.1: the fractional part of the cycles elapsed, with 1 at a cycle's end."""
    temp = (t - start) / interval
    f = temp - math.floor(temp)
    return 1.0 if f == 0.0 and t > start else f


class TimeSensor(Model):
    node = "TimeSensor"
    outputs = {"isActive": "SFBool", "cycleTime": "SFTime", "time": "SFTime",
               "fraction_changed": "SFFloat", "elapsedTime": "SFTime",
               "cycleCount": "SFInt32", "cycleComplete": "SFBool", "cycleCompleteTime": "SFTime"}
    stored = {"isActive": "SFBool", "startTime": "SFTime", "stopTime": "SFTime",
              "loop": "SFBool", "enabled": "SFBool", "cycleInterval": "SFTime", "reverse": "SFBool"}
    covers = ("startTime", "stopTime", "loop", "enabled", "cycleInterval", "reverse", "isActive",
              "cycleTime", "time", "fraction_changed", "elapsedTime",
              "cycleCount", "cycleComplete", "cycleCompleteTime")
    rules = {
        "activate": Rule(
            "8.2.4.3", "An enabled sensor becomes active at the first tick at or after startTime "
            "and sends isActive TRUE."),
        "dead-at-load": Rule(
            "8.2.4.3", "A sensor that would have become inactive before the scene was read "
            "sends no events."),
        "time": Rule("8.4.1", "While active the time output is the time of the tick."),
        "fraction": Rule(
            "8.4.1", "fraction_changed is the fractional part of (now - startTime) / "
            "cycleInterval, and 1 at the end of a cycle."),
        "reverse": Rule(
            "8.4.1", "With reverse TRUE fraction_changed is 1 less the fraction, at the end of a "
            "cycle too (4.1 draft)."),
        "cycle-time": Rule(
            "8.4.1", "cycleTime is sent when the sensor starts and when a new cycle begins; its "
            "value is the time the current cycle began."),
        "count-start": Rule(
            "8.4.1", "cycleCount 0 is sent when a series of cycles begins (4.1 draft)."),
        "cycle-complete": Rule(
            "8.4.1", "At the end of every cycle, and at no other time, the sensor sends "
            "cycleComplete TRUE, cycleCompleteTime with that time and cycleCount with the number "
            "of cycles completed (4.1 draft)."),
        "count-from": Rule(
            "8.4.1", "A sensor activated in a later cycle counts from startTime or from its "
            "activation; the 4.1 draft does not say which.", "reading"),
        "cycle-end": Rule(
            "8.2.4.3", "With loop FALSE at the end of a cycle the sensor becomes inactive: the "
            "final time is startTime + N * cycleInterval, the final fraction 1, then isActive "
            "FALSE."),
        "stop": Rule(
            "8.4.1", "An active sensor stops at the first tick at or after a stopTime greater "
            "than startTime; the final time is stopTime and the fraction is evaluated there."),
        "stop-now": Rule(
            "8.2.4.3", "A set_stopTime between startTime and now stops an active sensor at once "
            "with final events for the current time, and stopTime takes the value sent."),
        "ignore-start": Rule(
            "8.2.4.3", "A set_startTime to an active sensor is ignored: the field keeps its value."),
        "ignore-stop": Rule(
            "8.2.4.3", "A set_stopTime at or before startTime to an active sensor is ignored."),
        "loop": Rule(
            "8.2.4.3", "loop is read at the end of each cycle, so a set_loop before then decides "
            "whether the sensor continues."),
        "disable": Rule(
            "8.4.1", "set_enabled FALSE to a running sensor sends its outputs for the current "
            "time, then isActive FALSE."),
        "active-state": Rule("8.2.4.3", "isActive holds TRUE exactly while the sensor is active."),
        "store": Rule(
            "8.4.1", "An input event on a field is stored whether or not the sensor is enabled."),
        "enable": Rule(
            "8.4.1", "A sensor enabled at run time is active when the conditions for being "
            "active hold at that tick, as for one read from a file.", "reading"),
        "elapsed": Rule(
            "8.2.4.2", "elapsedTime counts from when the sensor was activated; the clause does "
            "not say whether that is startTime or the tick that first reached it.", "reading"),
        "boundary-tick": Rule(
            "8.4.1", "A tick exactly on a cycle boundary ends one cycle (fraction 1) and begins "
            "the next; cycleTime may be sent at that tick or the one after.", "open"),
        "undetermined": Rule(
            "8.2.4", "Pausing, a cycleInterval changed while active, a start already over when "
            "it is set, and simultaneous inputs are not modelled.", "open"),
    }

    # ---- configuration

    def configure(self, rng: random.Random) -> None:
        clock = self.clock
        dt = 1.0 / clock.fps
        t0 = clock.t0
        span = clock.ticks * dt

        def on_grid(lo: float, hi: float) -> float:
            """A time in [lo, hi] on the 1/64 s grid."""
            return math.floor(rng.uniform(lo, hi) * 64) / 64

        self.interval = max(rng.choice([0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 0.125, 0.375]), 2 * dt)
        self.loop = rng.random() < 0.5
        self.enabled = rng.random() < 0.9
        kind = rng.choice(["default", "past", "now", "soon", "soon"])
        self.start = {"default": 0.0, "past": t0 - on_grid(0, 3), "now": t0,
                      "soon": t0 + on_grid(0, span * 0.5)}[kind]
        stop_kind = rng.choice(["default", "default", "before", "after"])
        self.stop = {"default": 0.0, "before": self.start - on_grid(0, 2),
                     "after": self.start + 2 * dt + on_grid(0, span * 0.6)}[stop_kind]
        self.explicit = {name: rng.random() < 0.5 for name in ("loop", "enabled", "interval")}

        self.reverse = rng.random() < 0.3

        state = {"start": self.start, "stop": self.stop}
        for k in range(clock.ticks):
            if rng.random() > 0.12:
                continue
            now = clock.time(k)
            what = rng.choice(["start", "start", "stop", "stop", "loop", "enabled", "interval",
                               "reverse"])
            if what == "start":
                value = rng.choice([now, now, now + on_grid(dt, span * 0.3), now - on_grid(0, 0.25)])
                state["start"] = value
                self.sends.append(Send(k, "set_startTime", "SFTime", value))
            elif what == "stop":
                value = rng.choice([now, now + 2 * dt + on_grid(0, span * 0.3),
                                    state["start"] - on_grid(0, 1), now - on_grid(0, 0.5)])
                self.sends.append(Send(k, "set_stopTime", "SFTime", value))
            elif what == "reverse":
                self.sends.append(Send(k, "set_reverse", "SFBool", rng.random() < 0.5))
            elif what == "loop":
                self.sends.append(Send(k, "set_loop", "SFBool", rng.random() < 0.5))
            elif what == "enabled":
                self.sends.append(Send(k, "set_enabled", "SFBool", rng.random() < 0.5))
            else:
                self.sends.append(Send(k, "set_cycleInterval", "SFTime",
                                       max(rng.choice([0.25, 0.5, 1.0, 0.75]), 2 * dt)))

    def xml(self, name: str) -> str:
        attrs = [f'DEF="{name}"']
        if self.start != 0.0:
            attrs.append(f'startTime="{encode("SFTime", self.start)}"')
        if self.stop != 0.0:
            attrs.append(f'stopTime="{encode("SFTime", self.stop)}"')
        if self.loop or self.explicit["loop"]:
            attrs.append(f'loop="{encode("SFBool", self.loop)}"')
        if not self.enabled or self.explicit["enabled"]:
            attrs.append(f'enabled="{encode("SFBool", self.enabled)}"')
        if self.interval != 1.0 or self.explicit["interval"]:
            attrs.append(f'cycleInterval="{encode("SFTime", self.interval)}"')
        if self.reverse:
            attrs.append('reverse="true"')
        return f"<TimeSensor {' '.join(attrs)}/>"

    # ---- 8.2.4 and 8.4.1

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        clock = self.clock
        start, stop, loop = self.start, self.stop, self.loop
        enabled, interval, reverse = self.enabled, self.interval, self.reverse
        active = False
        over_for: float | None = None     # the startTime whose run is over
        activated_at = 0.0                # the tick that made it active
        cycle = 0                         # index of the cycle in progress
        first_cycle = 0                   # index of the cycle it became active in
        prev = 0.0                        # the previous tick's time
        late_cycle_time: float | None = None
        loop_set = False                  # a set_loop arrived during this run
        known = True
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        p.initial["isActive"] = (exact(False), "active-state")

        def elapsed(t: float):
            return one_of(t - start, t - activated_at)

        def send_fraction(k: int, t: float, rule: str) -> None:
            fraction = fraction_at(t, start, interval)
            if reverse:
                p.note("reverse")
                fraction = 1 - fraction
            p.emit(k, "fraction_changed", exact(fraction), rule)

        def complete(k: int, end: float, presence: str = MUST) -> None:
            """A cycle ends at `end`: the 4.1 outputs of its completion."""
            # An SFInt32 holds no more than its largest value, however old the start.
            done = min(round((end - start) / interval), 2**31 - 1)
            count = exact(done)
            if first_cycle:
                p.note("count-from")
                count = one_of(done, round((end - start) / interval) - first_cycle)
            p.emit(k, "cycleCount", count, "cycle-complete", presence)
            p.emit(k, "cycleComplete", exact(True), "cycle-complete", presence)
            p.emit(k, "cycleCompleteTime", exact(end), "cycle-complete", presence)

        def ended(now: float) -> bool:
            return (stop > start and now >= stop) or (not loop and now >= start + interval)

        def on_end(now: float) -> bool:
            """The run ends exactly now: neither before the tick nor after it."""
            return now == stop or (not loop and now == start + interval)

        def activate(k: int, now: float, rule: str) -> None:
            nonlocal active, activated_at, cycle, late_cycle_time, loop_set, first_cycle
            active, activated_at, loop_set = True, now, False
            cycle = math.floor((now - start) / interval)
            began = start + cycle * interval
            p.emit(k, "isActive", exact(True), rule)
            first_cycle = cycle
            if cycle:
                for name in ("cycleCount", "cycleComplete", "cycleCompleteTime"):
                    p.emit(k, name, ANY, "boundary-tick", OPEN)
            else:
                p.emit(k, "cycleCount", exact(0), "count-start")
            if began == now and cycle >= 1:     # exactly at the end of a cycle
                p.emit(k, "cycleTime", one_of(began, began - interval), "boundary-tick")
            else:
                p.emit(k, "cycleTime", exact(began), "cycle-time")
            late_cycle_time = None
            p.emit(k, "time", exact(now), "time")
            send_fraction(k, now, "fraction")
            p.emit(k, "elapsedTime", elapsed(now), "elapsed")

        def open_from(k: int) -> None:
            """The clause stops deciding here: drop this tick's predictions too."""
            nonlocal known
            known = False
            p.events.pop(k, None)
            p.stored.pop(k, None)
            for name in self.outputs:
                p.emit(k, name, ANY, "undetermined", OPEN)

        for k in range(clock.ticks):
            now = clock.time(k)
            group = by_tick.get(k, [])
            if not known or len(group) > 1:
                open_from(k)
                continue
            changed_state = False        # isActive already changed in this timestamp

            # 8.2.3: what time alone causes at this timestamp comes before the
            # tick's discrete input event.
            if active:
                boundary = start + (math.floor((prev - start) / interval) + 1) * interval
                ends: list[tuple[float, str]] = []
                if stop > start and stop <= now:
                    ends.append((stop, "stop"))
                by_loop = loop_set and boundary <= now   # a set_loop decided this boundary
                if boundary <= now and not loop:
                    ends.append((boundary, "cycle-end"))
                if late_cycle_time is not None:
                    p.emit(k, "cycleTime", exact(late_cycle_time), "boundary-tick", MAY)
                    late_cycle_time = None
                if ends:
                    t, rule = min(ends, key=lambda e: e[0])
                    if boundary < t:         # a new cycle began before the end
                        p.emit(k, "cycleTime", exact(boundary), "cycle-time", MAY)
                    if boundary <= t:
                        complete(k, boundary, MUST if rule == "cycle-end" else MAY)
                    if by_loop:
                        p.note("loop")
                    p.emit(k, "time", exact(t), rule)
                    send_fraction(k, t, rule)
                    p.emit(k, "elapsedTime", elapsed(t), "elapsed", MAY)
                    p.emit(k, "isActive", exact(False), rule)
                    active, over_for, changed_state = False, start, True
                else:
                    index = math.floor((now - start) / interval)
                    if index > cycle:
                        began = start + index * interval
                        complete(k, began)
                        if began == now:
                            p.emit(k, "cycleTime", exact(began), "boundary-tick", MAY)
                            late_cycle_time = began
                        else:
                            p.emit(k, "cycleTime", exact(began), "cycle-time")
                        cycle = index
                    if by_loop:
                        p.note("loop")
                    p.emit(k, "time", exact(now), "time")
                    send_fraction(k, now, "fraction")
                    p.emit(k, "elapsedTime", elapsed(now), "elapsed")
            elif enabled and now >= start and over_for != start:
                if not ended(now):
                    activate(k, now, "activate")
                    changed_state = True
                elif k == 0 and not on_end(now):
                    over_for = start
                    p.emit(k, "isActive", ANY, "dead-at-load", "never")
                else:
                    open_from(k)             # a whole run fell between two ticks
                    continue

            if group:
                s = group[0]
                name, value = s.field[4:], s.value
                if name == "enabled":
                    p.store(k, "enabled", exact(value), "store")
                    if not value and active:
                        # Its outputs for the current time are the ones above.
                        if changed_state:
                            open_from(k)
                            continue
                        p.emit(k, "isActive", exact(False), "disable")
                        active, over_for = False, None
                    elif value and not enabled and now >= start:
                        # Decided afresh from the fields as they are now, like a read.
                        if changed_state:
                            open_from(k)
                            continue
                        if not ended(now):
                            activate(k, now, "enable")
                        elif on_end(now):
                            open_from(k)
                            continue
                        else:
                            over_for = start
                            p.emit(k, "isActive", ANY, "enable", "never")
                    enabled = value
                elif name == "reverse":
                    reverse = value
                    p.store(k, "reverse", exact(value), "store")
                elif name == "loop":
                    loop, loop_set = value, True
                    p.store(k, "loop", exact(value), "store")
                    if not active and value and enabled and now >= start:
                        open_from(k)         # whether a finished sensor restarts is not stated
                        continue
                elif name == "startTime":
                    if active:
                        p.store(k, "startTime", exact(start), "ignore-start")
                    else:
                        start, over_for = value, None
                        p.store(k, "startTime", exact(value), "store")
                        if enabled and now >= start:
                            if changed_state or ended(now):
                                open_from(k)     # a start that is already over when it arrives
                                continue
                            activate(k, now, "activate")
                elif name == "stopTime":
                    if active and value <= start:
                        p.store(k, "stopTime", exact(stop), "ignore-stop")
                    elif active:
                        stop = value
                        p.store(k, "stopTime", exact(value), "store")
                        if value <= now:
                            if changed_state:
                                open_from(k)
                                continue
                            p.emit(k, "isActive", exact(False), "stop-now")
                            active, over_for = False, start
                    else:
                        stop = value
                        p.store(k, "stopTime", exact(value), "store")
                        if enabled and now >= start:
                            open_from(k)     # may revive a sensor that is not running
                            continue
                elif name == "cycleInterval":
                    interval = value
                    p.store(k, "cycleInterval", exact(value), "store")
                    if active or (enabled and now >= start):
                        open_from(k)
                        continue
            p.store(k, "isActive", exact(active), "active-state")
            prev = now
        return p


MODELS = [TimeSensor]
