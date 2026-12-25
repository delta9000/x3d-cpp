"""Where DIS nodes send and listen, and where they are drawn (ISO/IEC 19775-1 clause 28).

ChannelWriter and ChannelReader run each PDU node beside an in-process network.
Events change the node's address, port, relay and RTP fields and switch it off
and on, while remote hosts send on several addresses and ports. EntityPlacement
draws a box in a standalone EspduTransform under edits of its Transform fields.
RadioPlacement reads the placements the host is given for the three radio
nodes, which have no geometry of their own.
"""

from __future__ import annotations

from .dis_geocentric import Anchored, on_globe
from .dis_network import NetworkModel, sent, vector
from .framework import FrameCheck, Model, Prediction, Rule, Send, act, encode, exact
from .grouping_tree import (IDENTITY, TRANSFORM, TYPES, GroupingTree, move, mul, transform_matrix, turn)
from .x3dmath import f32

ADDRESSES = ("239.1.2.3", "239.1.2.4", "localhost")
RELAYS = ("", "relay-a.example", "relay-b.example")
# The PDU of each node, and a field of node and PDU that tells one PDU from another.
KINDS = {"EspduTransform": ("EntityState", "forceID", "forceId", 4),
         "ReceiverPdu": ("Receiver", "receiverState", "receiverState", 99),
         "SignalPdu": ("Signal", "encodingScheme", "encodingScheme", 99),
         "TransmitterPdu": ("Transmitter", "transmitState", "transmitState", 99)}
ENDPOINT = {"address": "SFString", "port": "SFInt32", "multicastRelayHost": "SFString",
            "multicastRelayPort": "SFInt32", "rtpHeaderExpected": "SFBool"}


class Channel(NetworkModel):
    """A node whose endpoint changes every few ticks."""

    further = True
    ticks = 24
    clocks = [(8, 0.0), (16, 100.0), (32, 1024.0)]

    def draw(self, rng):
        self.kind, self.field, self.wire, self.states = KINDS[self.node]
        self.ports = (self.port, self.port % 65535 + 1)
        self.start = {name: self.pick(rng, name) for name in ENDPOINT} | {"enabled": rng.random() < 0.8}
        self.edits = sorted(rng.sample(range(2, self.ticks, 2), 7))
        for tick in self.edits:
            name = rng.choice((*ENDPOINT, "enabled", "enabled"))
            value = self.pick(rng, name)
            self.sends.append(Send(tick, "set_" + name, ENDPOINT.get(name, "SFBool"), value))
        self.more(rng)

    def more(self, rng):
        pass

    def pick(self, rng, name):
        if name == "address":
            return rng.choice(ADDRESSES)
        if name == "port":
            return rng.choice(self.ports)
        if name == "multicastRelayHost":
            return rng.choice(RELAYS)
        if name == "multicastRelayPort":
            return rng.choice((0, 3010, 65535))
        return rng.random() < 0.5

    def element(self, name, mode, more):
        site, application, entity = self.ids
        fields = {k: encode(ENDPOINT.get(k, "SFBool"), v) for k, v in self.start.items()}
        fields |= {"networkMode": mode, "siteID": site, "applicationID": application, "entityID": entity,
                   "readInterval": self.step, "writeInterval": self.step} | more
        return f'<{self.node} DEF="{name}" ' + " ".join(f'{k}="{v}"' for k, v in fields.items()) + "/>"

    @staticmethod
    def edit(state, sends, tick):
        """Apply the writes of a tick; the name of the last one."""
        last = None
        for s in sends:
            if s.tick == tick and s.type != "act":
                last = s.field.removeprefix("set_")
                state[last] = s.value
        return last


class ChannelWriter(Channel):
    rules = {
        "endpoint": Rule("28.2.3", "A PDU goes out to the address and port the node has now."),
        "relay": Rule("28.2.3", "The network is given multicastRelayHost and multicastRelayPort to fall "
                      "back on."),
        "rtp": Rule("28.2.3", "With rtpHeaderExpected TRUE a PDU goes out with an RTP header."),
        "disabled": Rule("20.4.1", "A disabled network sensor sends no state; enabled again it does.",
                         "reading"),
    }

    def xml(self, name):
        return self.element(name, "networkWriter", {})

    def predict(self, sends):
        p = Prediction()
        state = dict(self.start)
        for tick in range(self.clock.ticks):
            self.edit(state, sends, tick)
            for rule, wants in (("endpoint", {"address": state["address"], "port": state["port"]}),
                                ("relay", {"relayHost": state["multicastRelayHost"],
                                           "relayPort": state["multicastRelayPort"]}),
                                ("rtp", {"rtp": state["rtpHeaderExpected"]})):
                if state["enabled"]:
                    p.frames.setdefault(tick, []).append(self.goes(rule, wants))
            if not state["enabled"]:
                p.frames.setdefault(tick, []).append(FrameCheck(
                    "", "disabled", "no state", lambda item: not self.live(item), "pdus"))
        return p

    def live(self, item):
        """The states sent, without the last one of an entity that is taken off a channel."""
        return [q for q in sent(item, self.kind) if not q.get("appearance", 0) & 1 << 23]

    def goes(self, rule, wants):
        def check(item):
            found = self.live(item)
            return len(found) == 1 and all(found[0][k] == v for k, v in wants.items())
        return FrameCheck("", rule, f"one {self.kind} with {wants}", check, "pdus")


class ChannelReader(Channel):
    rules = {
        "hears": Rule("28.2.3", "A reader takes the PDUs sent to the address and port it has now."),
        "deaf": Rule("28.2.3", "A PDU sent to another address or port changes nothing."),
        "rtp-heard": Rule("28.2.3", "isRtpHeaderHeard tells whether the newest PDU came with an RTP "
                          "header, whatever rtpHeaderExpected says.", "reading"),
        "active": Rule("28.2.3", "isActive becomes TRUE when a PDU arrives."),
        "disabled": Rule("20.4.1", "A disabled network sensor hears nothing and is not active; a PDU that "
                         "arrived meanwhile is not read later.", "reading"),
    }
    outputs = {"isActive": "SFBool"}

    def more(self, rng):
        self.pdus = {}
        now = dict(self.start)
        for tick in range(1, self.ticks):
            self.edit(now, self.sends, tick)
            if tick % 2 == 0 or rng.random() < 0.3:     # never in the tick of an edit
                continue
            near = rng.random() < 0.6
            address = now["address"] if near else rng.choice(ADDRESSES)
            port = now["port"] if near else rng.choice(self.ports)
            self.pdus[tick] = address, port, rng.randrange(1, self.states), rng.random() < 0.5
        for tick, (address, port, value, rtp) in self.pdus.items():
            who = ",".join(map(str, self.ids))
            radio = "" if self.node == "EspduTransform" else " radioId=7"
            self.sends.append(act(tick, f"pdu {address} {port} {self.kind} entity={who}{radio} "
                                        f"{self.wire}={value} rtp={int(rtp)}"))

    def xml(self, name):
        return self.element(name, "networkReader", {} if self.node == "EspduTransform" else {"radioID": 7})

    def predict(self, sends):
        p = Prediction()
        state = dict(self.start)
        value, heard, active = 0, None, False
        arrivals = {s.tick for s in sends if s.type == "act"}
        for tick in range(self.clock.ticks):
            self.edit(state, sends, tick)
            rule = "hears"
            if not state["enabled"]:
                if active:
                    p.emit(tick, "isActive", exact(False), "disabled")
                active = False
            if tick in arrivals:
                address, port, new, rtp = self.pdus[tick]
                if not state["enabled"]:
                    rule = "disabled"
                elif (address, port) != (state["address"], state["port"]):
                    rule = "deaf"
                else:
                    if not active:
                        p.emit(tick, "isActive", exact(True), "active")
                    value, heard, active = new, rtp, True
            p.store(tick, self.field, exact(value), rule)
            if heard is not None:
                p.store(tick, "isRtpHeaderHeard", exact(heard), "rtp-heard")
        return p


def channel(base, node):
    reader = base is ChannelReader
    stored = {KINDS[node][1]: "SFInt32", "isRtpHeaderHeard": "SFBool"} if reader else {}
    fields = ("address", "port", "enabled")
    fields += ("isRtpHeaderHeard", "isActive") if reader else (
        "multicastRelayHost", "multicastRelayPort", "rtpHeaderExpected")
    name = ("Entity" if node == "EspduTransform" else node.removesuffix("Pdu")) + base.__name__
    return type(name, (base,), {"node": node, "stored": stored, "covers": fields, "__module__": __name__,
                                "__doc__": f"The channel of a{'n' if node[0] == 'E' else ''} {node}."})


# ------------------------------------------------------------------ placement

def column_major(m):
    return [m[4 * r + c] for c in range(4) for r in range(4)]


def drawn_at(matrix, slack=0.0):
    """The world matrix the runner prints is `matrix`."""
    want = column_major(matrix)
    size = max(map(abs, want))

    def check(item):
        got = item.get("world")
        return bool(got) and all(abs(a - b) <= slack + 2e-5 * max(1.0, size) for a, b in zip(got, want))
    return check


class EntityPlacement(Model):
    """A box in an EspduTransform that no network moves."""

    node = "EspduTransform"
    further = True
    covers = tuple(TRANSFORM)
    rules = {"transform": Rule("28.3.3", "translation, rotation, scale, scaleOrientation and center place the "
                               "children as those of a Transform do: T C R SR S -SR -C.")}
    ticks = 10
    feed_ticks = tuple(range(10))
    clocks = [(8, 0.0), (16, 100.0)]

    @staticmethod
    def value(rng, field):
        if field == "scale":        # a zero scale is the Transform models' case
            return tuple(rng.choice((-1.5, 0.5, 1.0, 2.0)) for _ in range(3))
        return GroupingTree.value(None, rng, field)

    def configure(self, rng):
        self.start = {f: self.value(rng, f) for f in TRANSFORM}
        for tick in range(1, self.clock.ticks):
            field = rng.choice(tuple(TRANSFORM))
            self.sends.append(Send(tick, "set_" + field, TYPES[field], self.value(rng, field)))

    def xml(self, name):
        fields = " ".join(f'{k}="{encode(TYPES[k], v)}"' for k, v in self.start.items())
        return f'<EspduTransform DEF="{name}" {fields}><Shape DEF="{name}_X"><Box/></Shape></EspduTransform>'

    def predict(self, sends):
        p = Prediction()
        now = dict(self.start)
        for tick in range(self.clock.ticks):
            now.update((s.field.removeprefix("set_"), s.value) for s in sends if s.tick == tick)
            matrix = transform_matrix(now)
            p.frames[tick] = [FrameCheck("X", "transform", f"drawn with {column_major(matrix)}", drawn_at(matrix))]
        return p


class RadioPlacement(Anchored, Model):
    """A radio node in a Transform, on the globe or not."""

    further = True
    covers = ("whichGeometry", "geoCoords", "geoSystem")
    rules = {
        "hidden": Rule("28.3.4", "whichGeometry -1 draws nothing."),
        "mode": Rule("28.3.4", "whichGeometry 0 asks for a text trace and 1 for the default geometry; a "
                     "higher mode is given to the host as it is, or as 1."),
        "local": Rule("28.3.4", "Without geoCoords the node lies in the coordinate system of its parent."),
        "globe": Rule("28.2.3", "The geometry lies relative to geoCoords: x east, y up, z south, in "
                      "geocentric coordinates.", "reading"),
    }
    ticks = 10
    feed_ticks = tuple(range(10))
    clocks = [(8, 0.0), (16, 100.0)]

    def configure(self, rng):
        self.anchor(rng)
        self.global_ = rng.random() < 0.6
        self.place = vector(rng), (0.0, 1.0, 0.0, f32(rng.uniform(-3, 3)))
        self.mode = rng.choice((-1, 0, 1, 2, 5))
        for tick in range(1, self.clock.ticks):
            if self.global_ and rng.random() < 0.4:
                self.sends.append(Send(tick, "R.set_geoCoords", "SFVec3d", self.near(rng)))
            else:
                self.sends.append(Send(tick, "R.set_whichGeometry", "SFInt32", rng.choice((-1, 0, 1, 1, 2))))

    def xml(self, name):
        # An enclosing Transform would turn the globe.
        translation, rotation = ((0, 0, 0), (0, 0, 1, 0)) if self.global_ else self.place
        node = f'<{self.node} DEF="{name}_R" whichGeometry="{self.mode}"{self.geo() if self.global_ else ""}/>'
        return (f'<Transform DEF="{name}" translation="{encode("SFVec3f", translation)}" '
                f'rotation="{encode("SFRotation", rotation)}">{node}</Transform>')

    def predict(self, sends):
        p = Prediction()
        mode, coords = self.mode, self.coords
        for tick in range(self.clock.ticks):
            for s in sends:
                if s.tick == tick:
                    if s.field.endswith("whichGeometry"):
                        mode = s.value
                    else:
                        coords = s.value
            if mode < 0:
                p.frames[tick] = [FrameCheck("R", "hidden", "no placement", lambda item: not item, "disPduVisuals")]
                continue
            if self.global_:
                frame = on_globe(self.system, coords)
                axes, (x, y, z) = frame.axes, frame.origin
                matrix = (*axes[0], x, *axes[1], y, *axes[2], z, 0.0, 0.0, 0.0, 1.0)
                # Single precision at the Earth's radius steps by half a metre.
                turned = drawn_at((*axes[0], 0.0, *axes[1], 0.0, *axes[2], 0.0, 0.0, 0.0, 0.0, 1.0))

                def check(item, at=(x, y, z), turned=turned):
                    got = item.get("world")
                    return bool(got) and all(abs(a - b) < 1.0 for a, b in zip(got[12:15], at)) and \
                        turned({"world": [*got[:12], 0.0, 0.0, 0.0, 1.0]})
            else:
                matrix = mul(mul(IDENTITY, move(self.place[0])), turn(self.place[1]))
                check = drawn_at(matrix)
            allowed = {mode, 1} if mode > 1 else {mode}
            p.frames[tick] = [
                FrameCheck("R", "globe" if self.global_ else "local", f"placed at {column_major(matrix)}", check,
                           "disPduVisuals"),
                FrameCheck("R", "mode", f"whichGeometry in {sorted(allowed)}",
                           lambda item, allowed=allowed: item.get("whichGeometry") in allowed, "disPduVisuals")]
        return p


def placement(node):
    return type(node.replace("Pdu", "Placement"), (RadioPlacement,), {
        "node": node, "root": "Transform", "parts": {"R": node}, "__module__": __name__,
        "covers": tuple(f"R.{f}" for f in RadioPlacement.covers), "__doc__": RadioPlacement.__doc__})


MODELS = [channel(base, node) for base in (ChannelWriter, ChannelReader) for node in KINDS]
MODELS += [EntityPlacement] + [placement(node) for node in KINDS if node != "EspduTransform"]
globals().update({model.__name__: model for model in MODELS})      # so that a worker process finds them
