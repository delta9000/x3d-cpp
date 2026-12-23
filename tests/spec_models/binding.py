"""Bindable children nodes (ISO/IEC 19775-1 §7.2.2), read from the clause.

7.2.2 gives the binding stack rules and the isBound events. 23.3.1 adds
bindTime and states one stack for every X3DViewpointNode type; 24.2.1 states
one Background stack for both X3DBackgroundNode types. A case is a Group of
bindable nodes, each in a Group of its own that can remove it from the scene
graph, run in a scene of its own since a scene has one set of stacks.
"""

from __future__ import annotations

import itertools
import random
from dataclasses import replace

from .framework import (
    ACT,
    ANY,
    MAY,
    NEVER,
    OPEN,
    Model,
    Prediction,
    Rule,
    Send,
    act,
    exact,
)

# Node type -> the stack it binds on.
STACK = {
    "Viewpoint": "viewpoint",
    "OrthoViewpoint": "viewpoint",
    "GeoViewpoint": "viewpoint",
    "Background": "background",
    "TextureBackground": "background",
    "Fog": "fog",
    "NavigationInfo": "navigation",
}

BIND_RULES = {
    "read": Rule("7.2.2", "During read, the first encountered node of each stack is bound and "
                 "sends isBound TRUE."),
    "bind": Rule("7.2.2", "set_bind TRUE to a node not on the top of its stack moves it to the "
                 "top, and it sends isBound TRUE."),
    "push-down": Rule("7.2.2", "The node a set_bind TRUE replaces on the top sends isBound FALSE "
                      "in the same timestamp."),
    "bind-top": Rule("7.2.2", "set_bind TRUE to the node on the top of its stack has no effect."),
    "unbind": Rule("7.2.2", "set_bind FALSE to the node on the top removes it, and it sends "
                   "isBound FALSE."),
    "pop": Rule("7.2.2", "After the top node is removed, the next node in the stack becomes bound "
                "and sends isBound TRUE in the same timestamp."),
    "remove": Rule("7.2.2", "set_bind FALSE to a node in the stack below the top removes it, and "
                   "no isBound event is sent."),
    "ignore": Rule("7.2.2", "set_bind FALSE to a node not in the stack is ignored."),
    "separate": Rule("7.2.2", "Each type of bindable node has its own stack, so a set_bind changes "
                     "no other stack."),
    "bind-time": Rule("23.3.1", "A viewpoint that becomes bound, or is removed from the top, "
                      "sends bindTime with the timestamp of the set_bind event."),
    "bind-time-other": Rule(
        "23.3.1", "A Background, Fog or NavigationInfo sends bindTime as 23.3.1 states for "
        "viewpoints; its own clause does not describe the field"
        " (finding BIND-TIME-EVERY-TRANSITION).", "reading"),
    "bind-time-pushed": Rule(
        "23.3.1", "A node pushed down from the top ceases to be bound, so it is unbound and sends "
        "bindTime (finding BIND-TIME-EVERY-TRANSITION).", "reading"),
    "no-bind-time": Rule(
        "23.3.1", "A node removed from below the top was not bound, so it sends no bindTime"
        " (finding BIND-TIME-EVERY-TRANSITION).",
        "reading"),
    "same-time": Rule("4.4.8.3", "Two set_bind events with one timestamp apply in either order.",
                      "open"),
    "removed": Rule(
        "4.4.2.5", "A node removed from the scene graph while the host still references it stays "
        "live, so it is not deleted, and the clause does not say whether it stays in its stack.",
        "open"),
    "readd": Rule("7.2.2", "A node added back to the scene graph sends no isBound event; only "
                  "the read binds a first encountered node."),
}


def apply_bind(state: tuple, sub: str, stack: str, value: bool) -> tuple[tuple, list, str]:
    """The stacks after one set_bind, the isBound changes, and the rule that decides them.

    state is a sorted tuple of (stack id, nodes bottom to top). A change is
    (node, isBound value, isBound rule, bindTime rule).
    """
    stacks = dict(state)
    nodes = list(stacks.get(stack, ()))
    top = nodes[-1] if nodes else None
    changes: list = []
    if value:
        if top == sub:
            return state, [], "bind-top"
        if sub in nodes:
            nodes.remove(sub)
        nodes.append(sub)
        if top is not None:
            changes.append((top, False, "push-down", "bind-time-pushed"))
        changes.append((sub, True, "bind", "bind-time"))
        rule = "bind"
    elif sub not in nodes:
        return state, [], "ignore"
    elif top != sub:
        nodes.remove(sub)
        rule = "remove"
    else:
        nodes.pop()
        changes.append((sub, False, "unbind", "bind-time"))
        if nodes:
            changes.append((nodes[-1], True, "pop", "bind-time"))
        rule = "unbind"
    stacks[stack] = tuple(nodes)
    return tuple(sorted(stacks.items())), changes, rule


class BindingStack(Model):
    """Four bindable nodes of one family and one node of another stack, in a
    random document order, driven by set_bind and by removing and adding back
    their Groups' children."""

    solo = True
    root = "Group"
    rules = BIND_RULES
    shared: frozenset[str] = frozenset()    # family types whose one stack is a reading
    bindables: dict[str, str] = {}          # Sub -> node type
    linked = False      # viewpoints may name a NavigationInfo in navigationInfo

    def __init_subclass__(cls, **kwargs):
        super().__init_subclass__(**kwargs)
        if cls.bindables:
            cls.parts = {**cls.bindables, **{f"H{sub}": "Group" for sub in cls.bindables}}
            cls.outputs = {}
            for sub in cls.bindables:
                cls.outputs[f"{sub}.isBound"] = "SFBool"
                cls.outputs[f"{sub}.bindTime"] = "SFTime"
            cls.covers = tuple(f"{sub}.{f}" for sub in cls.bindables
                               for f in ("set_bind", "isBound", "bindTime"))
            if cls.linked:
                cls.covers += tuple(f"{sub}.navigationInfo" for sub, kind in cls.bindables.items()
                                    if STACK[kind] == "viewpoint")

    def configure(self, rng: random.Random) -> None:
        self.order = list(self.bindables)
        rng.shuffle(self.order)
        navs = [sub for sub, kind in self.bindables.items() if kind == "NavigationInfo"]
        self.links: dict[str, str] = {}
        if self.linked:
            for sub, kind in self.bindables.items():
                if STACK[kind] == "viewpoint" and rng.random() < 0.6:
                    self.links[sub] = rng.choice(navs)
        # A navigationInfo USE needs its node DEF'd earlier in the document.
        for vp, nav in self.links.items():
            if self.order.index(nav) > self.order.index(vp):
                self.order.remove(nav)
                self.order.insert(self.order.index(vp), nav)
        self.wraps = {sub: rng.choice(["", "", "", "Transform", "Group"]) for sub in self.order}
        for sub in self.order:
            if STACK[self.bindables[sub]] == "viewpoint" and rng.random() < 0.25:
                self.wraps[sub] = "ViewpointGroup"
        # The runner refuses an event to a node outside the scene graph, so
        # set_bind goes only to nodes in the scene when it is sent.
        outside: set[str] = set()
        for k in range(self.clock.ticks):
            pick = rng.random()
            inside = [sub for sub in self.order if sub not in outside]
            if pick < 0.4 and inside:
                self.sends.append(self.random_send(rng, k, inside))
            elif pick < 0.44 and inside:
                self.sends.append(self.random_send(rng, k, inside))
                self.sends.append(self.random_send(rng, k, inside))
            elif pick < 0.52:
                sub = rng.choice(self.order)
                verb = rng.choice(["removeChildren", "removeChildren", "addChildren"])
                (outside.add if verb == "removeChildren" else outside.discard)(sub)
                self.sends.append(act(k, f"send {{name}}_H{sub}.{verb} {{name}}_{sub}"))

    def random_send(self, rng: random.Random, k: int, inside: list[str]) -> Send:
        return Send(k, f"{rng.choice(inside)}.set_bind", "SFBool", rng.random() < 0.6)

    def xml(self, name: str) -> str:
        out = []
        for sub in self.order:
            kind = self.bindables[sub]
            if sub in self.links:
                use = f'<NavigationInfo USE="{name}_{self.links[sub]}" containerField="navigationInfo"/>'
                element = f'<{kind} DEF="{name}_{sub}">{use}</{kind}>'
            else:
                element = f'<{kind} DEF="{name}_{sub}"/>'
            wrap = self.wraps[sub]
            if wrap:
                attrs = ' translation="0 1 0"' if wrap == "Transform" else ""
                element = f"<{wrap}{attrs}>{element}</{wrap}>"
            out.append(f'<Group DEF="{name}_H{sub}">{element}</Group>')
        return f'<Group DEF="{name}">{"".join(out)}</Group>'

    def stack_of(self, sub: str) -> str:
        return STACK[self.bindables[sub]]

    def notes(self) -> tuple[str, ...]:
        """Readings every prediction of this case rests on."""
        kinds = set(self.bindables.values())
        return ("shared-stack",) if len(kinds & self.shared) > 1 else ()

    @staticmethod
    def target(s: Send) -> tuple[str, str]:
        """(Sub, input) of a send: set_bind, removeChildren or addChildren."""
        if s.type == ACT:
            words = str(s.value).split()
            return words[2].split("_", 1)[1], words[1].split(".")[1]
        sub, verb = s.field.split(".")
        return sub, verb

    def step(self, state: tuple, s: Send) -> list[tuple[tuple, tuple, tuple]]:
        """Each outcome of one input: (state, isBound changes, (node, rule) pairs).

        state is (stacks, nodes outside the scene graph). An input whose
        outcome the clause leaves open has several outcomes. A change that
        binds or unbinds a viewpoint sends set_bind to its navigationInfo node
        too, in the same timestamp and so in either order.
        """
        stacks, outside = state
        sub, verb = self.target(s)
        if verb == "removeChildren":
            if sub in outside:
                return [(state, (), ((sub, "readd"),))]
            gone = outside | {sub}
            leaving = [n for n in (sub, self.links.get(sub)) if n and not self.placed(n, gone)]
            if not leaving:
                return [((stacks, gone), (), ((sub, "still-placed"),))]
            leaving = [n for n in leaving if n in dict(stacks).get(self.stack_of(n), ())]
            if not leaving:
                return [((stacks, gone), (), ((sub, "readd"),))]
            # Each node that leaves either keeps its place in its stack or
            # leaves it as set_bind FALSE would.
            why = tuple((n, "removed") for n in leaving)
            outcomes = [((stacks, gone), (), why)]
            for n in reversed(leaving):
                for (cur, _), changes, rules in list(outcomes):
                    nxt, more, _ = apply_bind(cur, n, self.stack_of(n), False)
                    outcomes += [((last, gone), changes + caused, all_rules) for last, caused, all_rules
                                 in self.follow(nxt, more, rules)]
            return outcomes
        if verb == "addChildren":
            return [((stacks, outside - {sub}), (), ((sub, "readd"),))]
        cur, changes, rule = apply_bind(stacks, sub, self.stack_of(sub), s.value)
        return [((nxt, outside), more, rules)
                for nxt, more, rules in self.follow(cur, changes, ((sub, rule),))]

    def placed(self, sub: str, outside: frozenset) -> bool:
        """Whether a node is in the scene graph: under its own Group, or as the
        navigationInfo of a viewpoint that is."""
        return sub not in outside or any(
            nav == sub and vp not in outside for vp, nav in self.links.items())

    def follow(self, stacks: tuple, changes: list, rules: tuple) -> list[tuple]:
        """The navigationInfo set_bind events that viewpoint changes cause, in each order."""
        caused = []
        for vp, bound, rule, _ in changes:
            nav = self.links.get(vp)
            if nav is None:
                continue
            why = "vp-nav-bind" if bound else (
                "vp-nav-pushed" if rule == "push-down" else "vp-nav-unbind")
            caused.append((nav, bound, why))
        outcomes = []
        for order in (itertools.permutations(caused) if len(caused) > 1 else [caused]):
            cur, more, why_rules = stacks, list(changes), rules
            for nav, bound, why in order:
                cur, extra, rule = apply_bind(cur, nav, "navigation", bound)
                more += [(n, b, r, t, why) for n, b, r, t in extra]
                why_rules += ((nav, rule, why),)
            outcomes.append((cur, tuple(more), why_rules))
        return outcomes

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        first: dict[str, str] = {}
        for sub in self.order:
            first.setdefault(self.stack_of(sub), sub)
        notes = self.notes()
        start = tuple(sorted((stack, (sub,)) for stack, sub in first.items()))
        states = {(start, frozenset())}
        vp = first.get("viewpoint")
        if vp in self.links:
            # The first viewpoint's navigationInfo receives set_bind TRUE as
            # the read binds the viewpoint; the read also binds the first
            # NavigationInfo. The clause gives no order between the two.
            nav = self.links[vp]
            bound, _, _ = apply_bind(start, nav, "navigation", True)
            other = dict(start)
            other["navigation"] = tuple(x for x in (nav, first.get("navigation")) if x)
            if len(other["navigation"]) == 2 and other["navigation"][0] == other["navigation"][1]:
                other["navigation"] = (nav,)
            states = {(bound, frozenset()), (tuple(sorted(other.items())), frozenset())}
        tops = {sub for sub in first.values() if sub != first.get("navigation")}
        navtops = {dict(st[0]).get("navigation", ())[-1:] for st in states}
        if len(navtops) == 1 and next(iter(navtops)):
            tops.add(next(iter(navtops))[0])
        for sub in sorted(tops):
            p.initial[f"{sub}.isBound"] = (exact(True), "read")
        groups: dict[int, list[Send]] = {}
        for s in sends:
            groups.setdefault(s.tick, []).append(s)
        for k, group in sorted(groups.items()):
            t = self.clock.time(k)
            orders = list(itertools.permutations(group)) if len(group) > 1 else [group]
            outcomes = []       # (state, changes, ((node, rule[, cause]), ...))
            for state in sorted(states, key=lambda st: (st[0], sorted(st[1]))):
                for order in orders:
                    branches = [(state, (), ())]
                    for s in order:
                        branches = [(nxt, changes + more, rules + why)
                                    for cur, changes, rules in branches
                                    for nxt, more, why in self.step(cur, s)]
                    outcomes += branches
            touched = {c[0] for _, changes, _ in outcomes for c in changes}
            rules = {rules for _, _, rules in outcomes}
            variants = {changes for _, changes, _ in outcomes}
            inputs = {self.target(s)[0] for s in group}
            caused = {r[0] for rs in rules for r in rs if len(r) == 3}
            removal = all(r[1] == "removed" for rs in rules for r in rs if len(r) == 2)
            if len(group) == 1 and len(variants) > 1 and removal:
                # Either the node stays in its stack (no event) or it leaves
                # as set_bind FALSE would; an event that does come must match.
                values: dict[str, set] = {}
                for changes in variants:
                    for c in changes:
                        values.setdefault(c[0], set()).add(c[1])
                for sub, bound in sorted(values.items()):
                    if len(bound) == 1 and len(variants) == 2:
                        p.emit(k, f"{sub}.isBound", exact(next(iter(bound))), "removed", MAY)
                        p.emit(k, f"{sub}.bindTime", exact(t), "removed", MAY)
                    else:
                        p.emit(k, f"{sub}.isBound", ANY, "removed", OPEN)
                        p.emit(k, f"{sub}.bindTime", ANY, "removed", OPEN)
            elif len(group) > 1 or len(variants) > 1:
                for sub in sorted(touched | inputs | caused):
                    p.emit(k, f"{sub}.isBound", ANY, "same-time", OPEN)
                    p.emit(k, f"{sub}.bindTime", ANY, "same-time", OPEN)
            else:
                _, changes, rules = outcomes[0]
                for change in changes:
                    sub, bound, rule, time_rule = change[:4]
                    why = change[4:]
                    for r in notes + why:
                        p.note(r)
                    p.emit(k, f"{sub}.isBound", exact(bound), rule)
                    if time_rule == "bind-time" and STACK[self.bindables[sub]] != "viewpoint":
                        time_rule = "bind-time-other"
                    for r in notes + why:
                        p.note(r)
                    p.note(rule)
                    p.emit(k, f"{sub}.bindTime", exact(t), time_rule)
                quiet = set()
                for entry in rules:
                    sub, rule, why = (*entry, None)[:3]
                    if rule in ("bind-top", "ignore", "remove", "readd", "still-placed") and sub not in touched:
                        quiet.add(sub)
                        for r in notes + ((why,) if why else ()):
                            p.note(r)
                        p.emit(k, f"{sub}.isBound", ANY, rule, NEVER)
                        p.emit(k, f"{sub}.bindTime", ANY,
                               "no-bind-time" if rule == "remove" else rule, NEVER)
                # Nodes of stacks no input reached stay silent.
                reached = {self.stack_of(entry[0]) for entry in outcomes[0][2]}
                for other in self.order:
                    if self.stack_of(other) not in reached and other not in quiet:
                        p.emit(k, f"{other}.isBound", ANY, "separate", NEVER)
            states = {cur for cur, _, _ in outcomes}
        return p


class ViewpointBinding(BindingStack):
    node = "Viewpoint"
    linked = True
    bindables = {"B0": "Viewpoint", "B1": "Viewpoint", "B2": "OrthoViewpoint",
                 "B3": "GeoViewpoint", "N0": "NavigationInfo", "N1": "NavigationInfo",
                 "X0": "Fog"}
    rules = {
        **BIND_RULES,
    "still-placed": Rule("7.2.2", "A NavigationInfo removed from its parent while a viewpoint in the "
                         "scene graph still names it stays in the scene graph and in its stack."),
    "vp-nav-bind": Rule("23.3.1", "A viewpoint's navigationInfo node receives set_bind TRUE in "
                        "the timestamp the viewpoint is bound."),
    "vp-nav-unbind": Rule("23.3.1", "A viewpoint's navigationInfo node receives set_bind FALSE in "
                          "the timestamp the viewpoint is removed from the top."),
    "vp-nav-pushed": Rule(
        "23.3.1", "A viewpoint pushed down from the top is unbound, so its navigationInfo node "
        "receives set_bind FALSE (finding BIND-NAVINFO-PUSHED-DOWN).", "reading"),
    }


class BackgroundBinding(BindingStack):
    node = "Background"
    bindables = {"B0": "Background", "B1": "TextureBackground", "B2": "Background",
                 "B3": "Background", "X0": "Viewpoint"}
    shared = frozenset({"Background", "TextureBackground"})
    rules = {
        **BIND_RULES,
        "shared-stack": Rule("24.2.1", "Background and TextureBackground bind on one Background "
                             "stack, as 24.2.1 states, not one stack per type as 7.2.2 lists them"
                             " (finding BIND-BACKGROUND-SHARED-STACK).",
                             "reading"),
    }


class FogBinding(BindingStack):
    node = "Fog"
    bindables = {"B0": "Fog", "B1": "Fog", "B2": "Fog", "B3": "Fog", "X0": "Viewpoint"}


class NavigationInfoBinding(BindingStack):
    node = "NavigationInfo"
    bindables = {"B0": "NavigationInfo", "B1": "NavigationInfo", "B2": "NavigationInfo",
                 "B3": "NavigationInfo", "X0": "Viewpoint"}


class LayerBinding(BindingStack):
    """Two Layers of a LayerSet, each with two viewpoints and a Fog. 35.2.3 gives
    each layer binding stacks of its own."""

    node = "LayerSet"
    root = "LayerSet"
    bindables = {"A0": "Viewpoint", "A1": "OrthoViewpoint", "AF": "Fog",
                 "B0": "Viewpoint", "B1": "Viewpoint", "BF": "Fog"}
    rules = {
        **BIND_RULES,
        "layer-stacks": Rule("35.2.3", "Each layer has binding stacks of its own, so a set_bind "
                             "in one layer changes no stack of another."),
    }

    def configure(self, rng: random.Random) -> None:
        super().configure(rng)
        self.active = rng.choice([1, 2])
        self.render = rng.choice(["0 1 2", "1 2", "2 1"])

    @staticmethod
    def layer_of(sub: str) -> str:
        return sub[0]

    def stack_of(self, sub: str) -> str:
        return f"{self.layer_of(sub)}:{STACK[self.bindables[sub]]}"

    def xml(self, name: str) -> str:
        inner = super().xml(name)
        holders = inner[inner.index(">") + 1:inner.rindex("</Group>")]
        layers = {"A": [], "B": []}
        for sub, chunk in zip(self.order, holders.split(f'<Group DEF="{name}_H')[1:]):
            layers[self.layer_of(sub)].append(f'<Group DEF="{name}_H{chunk}')
        return (f'<LayerSet DEF="{name}" activeLayer="{self.active}" order="{self.render}">'
                f'<Layer DEF="{name}_LA">{"".join(layers["A"])}</Layer>'
                f'<Layer DEF="{name}_LB">{"".join(layers["B"])}</Layer></LayerSet>')

    def predict(self, sends: list[Send]) -> Prediction:
        p = super().predict(sends)
        reached: dict[int, set[str]] = {}
        for s in sends:
            reached.setdefault(s.tick, set()).add(self.layer_of(self.target(s)[0]))
        for k, outs in p.events.items():
            here = reached.get(k, set())
            p.events[k] = [replace(o, rule="layer-stacks")
                           if o.rule == "separate" and self.layer_of(o.field) not in here else o
                           for o in outs]
        return p


LayerBinding.parts = {**LayerBinding.parts, "LA": "Layer", "LB": "Layer"}

MODELS = [ViewpointBinding, BackgroundBinding, FogBinding, NavigationInfoBinding, LayerBinding]
