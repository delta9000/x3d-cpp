"""The event model (ISO/IEC 19775-1 §4.4.8), read from the clause.

4.4.8.2 gives routes and states that a repeated route is ignored; 4.4.8.3 the
event cascade, its one timestamp and the limit of one event per field per
timestamp; 4.4.8.4 loops; 4.4.8.5 fan-in and fan-out. A case is a Group
holding a fixed set of event utility nodes (clause 30) and a random network of
ROUTEs between them. Inputs go to any input field; the model predicts every
event every node sends.

The model follows the cascade through every order the clause allows: any
pending event may be processed next. Where the orders disagree, the event is
open; where they agree, it is checked.
"""

from __future__ import annotations

import random
from dataclasses import dataclass

from .framework import ANY, MAY, NEVER, Model, Prediction, Rule, Send, encode, exact, one_of

PARTS = {
    "F0": "BooleanFilter", "F1": "BooleanFilter", "T0": "BooleanToggle", "T1": "BooleanToggle",
    "B0": "BooleanTrigger", "M0": "TimeTrigger", "I0": "IntegerTrigger", "I1": "IntegerTrigger",
}
# Node type -> output field -> type. inputOutput fields go by their plain name.
OUTS = {
    "BooleanFilter": {"inputTrue": "SFBool", "inputFalse": "SFBool", "inputNegate": "SFBool"},
    "BooleanToggle": {"toggle": "SFBool"},
    "BooleanTrigger": {"triggerTrue": "SFBool"},
    "TimeTrigger": {"triggerTime": "SFTime"},
    "IntegerTrigger": {"triggerValue": "SFInt32", "integerKey": "SFInt32"},
}
INS = {
    "BooleanFilter": {"set_boolean": "SFBool"},
    "BooleanToggle": {"set_boolean": "SFBool", "set_toggle": "SFBool"},
    "BooleanTrigger": {"set_triggerTime": "SFTime"},
    "TimeTrigger": {"set_boolean": "SFBool"},
    "IntegerTrigger": {"set_boolean": "SFBool", "set_integerKey": "SFInt32"},
}
# The stored state of a node, by part: toggle or integerKey.
STATE = {"T0": "toggle", "T1": "toggle", "I0": "integerKey", "I1": "integerKey"}
STATEFUL = tuple(STATE)
INOUT = {"toggle", "integerKey"}       # inputOutput fields, with two spellings each

RULES = {
    "route": Rule("4.4.8.2", "A routed output event reaches the destination field in the same "
                  "timestamp, with the same value."),
    "fan-out": Rule("4.4.8.5", "An output event goes along every route that leaves its field."),
    "fan-in": Rule("4.4.8.5", "Every event that reaches an input field in a timestamp is "
                   "processed, a later one as well as the first.", "reading"),
    "once": Rule("4.4.8.3", "A field sends at most one event per timestamp, with the value of one "
                 "of its causes in that timestamp."),
    "loop": Rule("4.4.8.4", "An event that a loop would generate again in the same timestamp is "
                 "not sent."),
    "redundant": Rule("4.4.8.2", "A route that repeats another route's path is ignored."),
    "redundant-alias": Rule(
        "4.4.8.2", "Routes that name one inputOutput field once by its plain name and once by "
        "its set_ or _changed name repeat one path, so the second is ignored.", "reading"),
    "order": Rule("4.4.8.5", "Simultaneous events of one cascade apply in either order.", "open"),
    "same-time": Rule("4.4.8.3", "Two inputs with one timestamp apply in either order.", "open"),
    "drop-state": Rule(
        "4.4.8.3", "Whether an input that arrives after its node's outputs have sent their events "
        "still changes the node's state is not stated.", "open"),
    # The nodes, from clause 30.
    "filter": Rule("30.4.1", "set_boolean sends inputTrue or inputFalse with its value, and "
                   "inputNegate with the opposite."),
    "toggle-flip": Rule("30.4.3", "A TRUE set_boolean negates toggle and sends toggle_changed."),
    "toggle-false": Rule("30.4.3", "A FALSE set_boolean to a BooleanToggle is ignored."),
    "toggle-reset": Rule("4.4.2.2", "set_toggle stores its value and sends toggle_changed with it."),
    "bool-trigger": Rule("30.4.4", "set_triggerTime sends triggerTrue TRUE."),
    "time-trigger": Rule("30.4.7", "set_boolean of either value sends triggerTime with the time "
                         "it is received."),
    "int-trigger": Rule("30.4.6", "A TRUE set_boolean sends triggerValue with integerKey."),
    "int-false": Rule("30.4.6", "A FALSE set_boolean to an IntegerTrigger is not honoured."),
    "rekey": Rule("30.4.6", "set_integerKey stores its value and sends integerKey_changed and "
                  "triggerValue with it."),
    "initial": Rule("4.4.2.2", "A field holds the value the file gives, or its default."),
}
# A stored value names the most telling rule behind its last change.
STORE_PRIORITY = ("redundant-alias", "redundant", "fan-in", "toggle-flip", "toggle-reset", "rekey")


def behave(kind: str, field: str, value, state, t: float):
    """(output events, new state or None, the node's rule, outputs the rule rules out)."""
    if kind == "BooleanFilter":
        hit, miss = ("inputTrue", "inputFalse") if value else ("inputFalse", "inputTrue")
        return [(hit, value), ("inputNegate", not value)], None, "filter", (miss,)
    if kind == "BooleanToggle":
        if field == "set_toggle":
            return [("toggle", value)], value, "toggle-reset", ()
        if not value:
            return [], None, "toggle-false", ("toggle",)
        return [("toggle", not state)], not state, "toggle-flip", ()
    if kind == "BooleanTrigger":
        return [("triggerTrue", True)], None, "bool-trigger", ()
    if kind == "TimeTrigger":
        return [("triggerTime", t)], None, "time-trigger", ()
    if field == "set_integerKey":
        return [("integerKey", value), ("triggerValue", value)], value, "rekey", ()
    if not value:
        return [], None, "int-false", ("triggerValue",)
    return [("triggerValue", state)], None, "int-trigger", ()


@dataclass(frozen=True)
class Route:
    src: str
    out: str        # output field, plain name for an inputOutput field
    dst: str
    inp: str        # input field, set_ name for an inputOutput field
    out_text: str   # as the ROUTE spells them
    inp_text: str

    @property
    def path(self) -> tuple[str, str, str, str]:
        return (self.src, self.out, self.dst, self.inp)


@dataclass(frozen=True)
class Delivery:
    dst: str
    inp: str
    value: object
    hop: frozenset       # the rules of the route it came along; empty for an input
    prov: frozenset      # the rules the event that sent it rests on
    chain: frozenset     # output fields on its causal path: one of its own node's marks a loop


@dataclass(frozen=True)
class Outcome:
    state: tuple
    fired: tuple         # (field, value, own rule, rules it rests on)
    capped: frozenset    # (field, "loop" | "once"): a later cause was dropped
    excluded: frozenset  # (field, rule): the node's rule rules the event out
    reached: frozenset   # parts that received an event
    branched: bool       # took a drop-state branch
    wrote: tuple         # (part, rules behind its last state change)


def _type_of(part: str, field: str, table) -> str:
    return table[PARTS[part]][field]


def _spell_out(field: str, rng: random.Random) -> str:
    return field if field not in INOUT or rng.random() < 0.5 else field + "_changed"


def _spell_in(field: str, rng: random.Random) -> str:
    plain = field.removeprefix("set_")
    return field if plain not in INOUT or rng.random() < 0.5 else plain


class EventCascade(Model):
    node = "ROUTE"
    root = "Group"
    parts = PARTS
    outputs = {f"{p}.{f}": t for p, kind in PARTS.items() for f, t in OUTS[kind].items()}
    stored = {f"{p}.{f}": OUTS[PARTS[p]][f] for p, f in STATE.items()}
    rules = RULES
    covers = ()
    ticks = 32

    def configure(self, rng: random.Random) -> None:
        self.init = {"T0": rng.random() < 0.5, "T1": rng.random() < 0.5,
                     "I0": rng.randint(-4, 4), "I1": rng.randint(-4, 4)}
        outs = [(p, f, t) for p, kind in PARTS.items() for f, t in OUTS[kind].items()]
        ins = [(p, f, t) for p, kind in PARTS.items() for f, t in INS[kind].items()]
        routes: list[Route] = []

        def add(src: str, out: str, dst: str, inp: str) -> None:
            routes.append(Route(src, out, dst, inp, _spell_out(out, rng), _spell_in(inp, rng)))

        for _ in range(rng.randint(2, 9)):
            pick = rng.random()
            if routes and pick < 0.12:
                # Repeat a path, perhaps spelled the other way.
                r = rng.choice(routes)
                add(r.src, r.out, r.dst, r.inp)
                continue
            if routes and pick < 0.4:
                # Route back from the destination of a route towards its source: a loop.
                r = rng.choice(routes)
                back = [(o, i) for o in outs if o[0] == r.dst for i in ins
                        if i[0] == r.src and i[2] == o[2]]
                if back:
                    (src, out, _), (dst, inp, _) = rng.choice(back)
                    add(src, out, dst, inp)
                    continue
            src, out, ftype = rng.choice(outs)
            dests = [(p, f) for p, f, t in ins if t == ftype]
            dst, inp = rng.choice(dests)
            add(src, out, dst, inp)
        self.routes = routes
        self.leaving = self._from()
        # Inputs favour the fields routes leave from, so that cascades happen.
        sources = sorted({r.src for r in routes})
        for k in range(self.clock.ticks):
            n = 0 if rng.random() < 0.45 else (1 if rng.random() < 0.88 else 2)
            fields: set[str] = set()
            for _ in range(n):
                part = rng.choice(sources) if rng.random() < 0.7 else rng.choice(sorted(PARTS))
                inp, ftype = rng.choice(sorted(INS[PARTS[part]].items()))
                name = f"{part}.{inp}"
                if name in fields:      # the runner merges two sends to one field
                    continue
                fields.add(name)
                self.sends.append(Send(k, name, ftype, self._value(rng, ftype, k)))

    def _value(self, rng: random.Random, ftype: str, k: int):
        if ftype == "SFBool":
            return rng.random() < 0.6
        if ftype == "SFInt32":
            return rng.randint(-6, 6)
        return rng.choice([0.0, -1.0, self.clock.time(k), float(rng.randint(-64, 4096)) / 8])

    def xml(self, name: str) -> str:
        nodes = []
        for part, kind in PARTS.items():
            attr = ""
            if part in STATE:
                attr = f' {STATE[part]}="{encode(OUTS[kind][STATE[part]], self.init[part])}"'
            nodes.append(f'<{kind} DEF="{name}_{part}"{attr}/>')
        routes = [f'<ROUTE fromNode="{name}_{r.src}" fromField="{r.out_text}" '
                  f'toNode="{name}_{r.dst}" toField="{r.inp_text}"/>' for r in self.routes]
        return f'<Group DEF="{name}">' + "".join(nodes + routes) + "</Group>"

    # ------------------------------------------------------------ cascade

    def _from(self) -> dict[str, list[tuple[Route, frozenset]]]:
        """Output field -> the distinct routes leaving it, each with the rules its
        delivery rests on: route, and fan-out or redundant where they apply."""
        by_path: dict[tuple, list[Route]] = {}
        for r in self.routes:
            by_path.setdefault(r.path, []).append(r)
        leaving: dict[str, list[tuple[Route, frozenset]]] = {}
        for path, same in by_path.items():
            rules = {"route"}
            if len(same) > 1:
                rules.add("redundant")
                if len({(r.out_text, r.inp_text) for r in same}) > 1:
                    rules.add("redundant-alias")
            leaving.setdefault(f"{path[0]}.{path[1]}", []).append((same[0], frozenset(rules)))
        for field, items in leaving.items():
            if len(items) > 1:
                leaving[field] = [(r, rules | {"fan-out"}) for r, rules in items]
        return leaving

    def cascade(self, state: tuple, inputs: list[Send], t: float) -> set[Outcome]:
        """Every outcome of one timestamp's cascade, over every order of processing.

        A node's output is a publication that waits in the cascade with the
        events: until it is processed, a later cause replaces its value; after,
        the field has sent its one event and a later cause is dropped. Sending
        at once is the order that processes the publication first.
        """
        leaving = self.leaving
        outcomes: set[Outcome] = set()
        seen: set = set()
        empty = frozenset()
        # Only the multiset of pending events matters to the search. Give each
        # distinct delivery or publication a stable order within this timestamp
        # without formatting the entire causal history at every branch.
        order = {}

        def rank(event):
            return order.setdefault(event, len(order))

        start = tuple(sorted((Delivery(*s.field.split("."), s.value, empty, empty, empty)
                              for s in inputs), key=rank))
        stack = [(state, start, (), (), empty, empty, empty, empty, False, ())]
        while stack:
            item = stack.pop()
            if item in seen:
                continue
            seen.add(item)
            st, pending, slots, sent, arrived, capped, excluded, reached, branched, wrote = item
            if not pending:
                outcomes.add(Outcome(st, sent, capped, excluded, reached, branched, wrote))
                continue
            for i, x in enumerate(pending):
                if i and x == pending[i - 1]:
                    continue
                rest = list(pending[:i] + pending[i + 1:])
                if isinstance(x, str):
                    # Publish: the field sends its one event along every route.
                    value, lead, rests, chain = dict(slots)[x]
                    for r, rules in leaving.get(x, []):
                        rest.append(Delivery(r.dst, r.inp, value, rules, rests | {lead},
                                             chain | {x}))
                    stack.append((st, tuple(sorted(rest, key=rank)),
                                  tuple(s for s in slots if s[0] != x),
                                  tuple(sorted(sent + ((x, value, lead, rests),))),
                                  arrived, capped, excluded, reached, branched, wrote))
                    continue
                d = x
                current = st[STATEFUL.index(d.dst)] if d.dst in STATE else None
                events, new, rule, ruled_out = behave(PARTS[d.dst], d.inp, d.value, current, t)
                here = set(d.hop) | {rule}
                if f"{d.dst}.{d.inp}" in arrived:
                    here.add("fan-in")
                lead = "fan-out" if "fan-out" in d.hop else ("route" if d.hop else rule)
                rests = frozenset((here | d.prov) - {lead})
                done = {event[0] for event in sent}
                waiting = dict(slots)
                new_capped = set(capped)
                took = False
                for out, value in events:
                    field = f"{d.dst}.{out}"
                    if field in done:
                        looped = any(c.startswith(d.dst + ".") for c in d.chain)
                        new_capped.add((field, "loop" if looped else "once"))
                        continue
                    took = True
                    if field in waiting:
                        _, _, before, chain = waiting[field]
                        waiting[field] = (value, lead, rests | before | {"once"}, chain | d.chain)
                    else:
                        waiting[field] = (value, lead, rests, d.chain)
                        rest.append(field)
                common = (tuple(sorted(rest, key=rank)),
                          tuple(sorted(waiting.items())), sent,
                          arrived | {f"{d.dst}.{d.inp}"}, frozenset(new_capped),
                          excluded | {(f"{d.dst}.{o}", rule) for o in ruled_out},
                          reached | {d.dst})
                if new is None:
                    stack.append((st, *common, branched, wrote))
                    continue
                changed = tuple(new if p == d.dst else v for p, v in zip(STATEFUL, st))
                written = tuple(sorted({w for w in wrote if w[0] != d.dst} |
                                       {(d.dst, frozenset(here))}))
                if events and not took:
                    # Every output was dropped: the state change may or may not happen.
                    stack.append((changed, *common, True, written))
                    stack.append((st, *common, True, wrote))
                else:
                    stack.append((changed, *common, branched, written))
        return outcomes

    # ------------------------------------------------------------ predict

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        for part, f in STATE.items():
            p.initial[f"{part}.{f}"] = (exact(self.init[part]), "initial")
        states = {tuple(self.init[part] for part in STATEFUL)}
        prior = "order"         # the open rule behind more than one possible state
        groups: dict[int, list[Send]] = {}
        for s in sends:
            groups.setdefault(s.tick, []).append(s)
        for k in sorted(groups):
            group = groups[k]
            t = self.clock.time(k)
            per_start = {st: self.cascade(st, group, t) for st in sorted(states, key=repr)}
            every = set().union(*per_start.values())
            if len(group) > 1:
                cause = "same-time"
            elif any(o.branched for o in every):
                cause = "drop-state"
            elif any(len(v) > 1 for v in per_start.values()):
                cause = "order"
            else:
                cause = prior
            self._events(p, k, every, cause)
            self._stored(p, k, every)
            states = {o.state for o in every}
            if len(states) > 1:
                prior = cause
        return p

    def _events(self, p: Prediction, k: int, every: set[Outcome], cause: str) -> None:
        for field in self.outputs:
            hits = [next(((v, lead, rests) for f, v, lead, rests in o.fired if f == field), None)
                    for o in every]
            fired = [h for h in hits if h is not None]
            caps = sorted({tag for o in every for f, tag in o.capped if f == field})
            if fired and len(fired) == len(hits):
                values = sorted({v for v, _, _ in fired}, key=repr)
                later = self._later(field, every)
                leads = sorted({lead for _, lead, _ in fired})
                rests = sorted(set().union(*(r for _, _, r in fired)) | set(leads[1:]))
                if later - set(values):
                    p.emit(k, field, one_of(*sorted(set(values) | later, key=repr)),
                           "drop-state", MAY)
                elif len(values) == 1:
                    for r in rests:
                        if r != leads[0]:
                            p.note(r)
                    p.emit(k, field, exact(values[0]), leads[0])
                else:
                    for r in sorted(set(rests) | set(leads)):
                        p.note(r)
                    p.emit(k, field, one_of(*values), "once")
                if caps:
                    p.emit(k, field, ANY, "loop" if "loop" in caps else "once", NEVER)
            elif fired:
                values = sorted({v for v, _, _ in fired}, key=repr)
                p.emit(k, field, one_of(*values), cause, MAY)
            else:
                ruled = sorted({r for o in every for f, r in o.excluded if f == field})
                if ruled:
                    p.emit(k, field, ANY, ruled[0], NEVER)

    @staticmethod
    def _later(field: str, every: set[Outcome]) -> set:
        """The values a node's own later cause left in an inputOutput field after
        the field sent its event. The runner shows the last value a field took
        in a tick, so such a value may stand in for the event's (drop-state)."""
        part, _, name = field.partition(".")
        if STATE.get(part) != name:
            return set()
        return {o.state[STATEFUL.index(part)] for o in every
                if any(f == field for f, _ in o.capped)}

    def _stored(self, p: Prediction, k: int, every: set[Outcome]) -> None:
        for part, f in STATE.items():
            behind = set().union(*(r for o in every for w, r in o.wrote if w == part))
            if not behind:
                continue
            values = {o.state[STATEFUL.index(part)] for o in every}
            if len(values) != 1:
                continue
            rule = next(r for r in STORE_PRIORITY if r in behind)
            p.store(k, f"{part}.{f}", exact(values.pop()), rule)


MODELS = [EventCascade]
