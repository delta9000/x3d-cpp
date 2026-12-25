"""PDUs that the DIS nodes send and read (ISO/IEC 19775-1 clause 28).

The runner connects the scene to an in-process network. The scenario delivers
PDUs as a remote host would, and every tick lists the PDUs the scene sent.
Angles, axes and dead reckoning are computed here from the clause and from the
formulas of IEEE 1278.1 it refers to.
"""

import math
from dataclasses import dataclass

from .framework import MAY, OPEN, FrameCheck, Model, Prediction, Rule, Send, act, exact, one_of
from .x3dmath import f32, quat, quat_matrix

ADDRESS = "239.1.2.3"
HOUR_UNITS = 2147483647 / 3600      # DIS timestamp units per second


# ------------------------------------------------------------------ geometry

def dis_axes(v):
    """X3D (x, y, z) in DIS axes (28.3.3)."""
    return (v[0], -v[2], v[1])


def x3d_axes(v):
    return (v[0], v[2], -v[1])


def matmul(a, b):
    return tuple(tuple(sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)) for i in range(3))


def apply(m, v):
    return tuple(sum(m[i][k] * v[k] for k in range(3)) for i in range(3))


def euler_matrix(psi, theta, phi):
    """Body to world: yaw psi about z, then pitch theta about y, then roll phi about x."""
    c, s = math.cos, math.sin
    return (
        (c(psi) * c(theta), c(psi) * s(theta) * s(phi) - s(psi) * c(phi),
         c(psi) * s(theta) * c(phi) + s(psi) * s(phi)),
        (s(psi) * c(theta), s(psi) * s(theta) * s(phi) + c(psi) * c(phi),
         s(psi) * s(theta) * c(phi) - c(psi) * s(phi)),
        (-s(theta), c(theta) * s(phi), c(theta) * c(phi)))


def rotation_rows(rotation):
    """The matrix of an X3D rotation, as rows."""
    m = quat_matrix(quat(rotation))
    return (tuple(m[0:3]), tuple(m[3:6]), tuple(m[6:9]))


def x3d_rotation(matrix):
    """An X3D rotation for a matrix in DIS axes."""
    trace = matrix[0][0] + matrix[1][1] + matrix[2][2]
    # The unit quaternion from its largest component is accurate at every angle.
    squares = (1 + trace, 1 + 2 * matrix[0][0] - trace, 1 + 2 * matrix[1][1] - trace,
               1 + 2 * matrix[2][2] - trace)
    largest = max(range(4), key=squares.__getitem__)
    r = 2 * math.sqrt(squares[largest])
    skew = (matrix[2][1] - matrix[1][2], matrix[0][2] - matrix[2][0], matrix[1][0] - matrix[0][1])
    if largest == 0:
        w, v = r / 4, [s / r for s in skew]
    else:
        i = largest - 1
        w = skew[i] / r
        v = [r / 4 if j == i else (matrix[i][j] + matrix[j][i]) / r for j in range(3)]
    length = math.hypot(*v)
    if length < 1e-12:
        return (0.0, 0.0, 1.0, 0.0)
    axis = x3d_axes([c / length for c in v])
    return (*axis, 2 * math.atan2(length, w))


@dataclass(frozen=True)
class Placement:
    """How an entity's own coordinates lie in the DIS world: columns of `axes`
    are X3D x, y and z there, and `origin` is the entity's (0, 0, 0)."""

    axes: tuple = ((1, 0, 0), (0, 0, -1), (0, 1, 0))       # 28.3.3: (x, -z, y)
    origin: tuple = (0.0, 0.0, 0.0)

    def heading(self, v):
        return apply(self.axes, v)

    def point(self, p):
        return tuple(o + c for o, c in zip(self.origin, self.heading(p)))

    def body(self, rotation):
        """The body to world matrix of an X3D rotation; the body has DIS axes too."""
        return matmul(self.axes, matmul(rotation_rows(rotation), tuple(zip(*FLAT.axes))))

    def local_heading(self, v):
        return apply(tuple(zip(*self.axes)), v)

    def local_point(self, p):
        return self.local_heading([c - o for c, o in zip(p, self.origin)])

    def local_rotation(self, matrix):
        return x3d_rotation(matmul(FLAT.axes, matmul(tuple(zip(*self.axes)), matrix)))


FLAT = Placement()


def dead_reckoned(state, t):
    """Location and body matrix `t` seconds after an Entity State (IEEE 1278.1, algorithms 1 to 9)."""
    algorithm = state["deadReckoning"]
    p, v = state["location"], state["linearVelocity"]
    r0 = euler_matrix(*state["orientation"])
    if not 2 <= algorithm <= 9 or t <= 0:
        return p, r0
    a = state["linearAcceleration"] if algorithm in (4, 5, 8, 9) else (0.0, 0.0, 0.0)
    w = state["angularVelocity"] if algorithm in (3, 4, 7, 8) else (0.0, 0.0, 0.0)
    rate = math.hypot(*w)

    def turn(s):
        if rate * s == 0:
            return ((1, 0, 0), (0, 1, 0), (0, 0, 1))
        return rotation_rows((*(c / rate for c in w), rate * s))

    if algorithm < 6:
        moved = tuple(v[i] * t + a[i] * t * t / 2 for i in range(3))
    else:
        # Body axes: integrate the velocity v + a s, turned with the body, by Simpson's rule.
        steps = 64
        total = [0.0, 0.0, 0.0]
        for i in range(steps + 1):
            s = t * i / steps
            speed = apply(turn(s), [v[j] + a[j] * s for j in range(3)])
            weight = 1 if i in (0, steps) else 4 if i % 2 else 2
            for j in range(3):
                total[j] += weight * speed[j] * t / steps / 3
        moved = apply(r0, total)
    return tuple(p[i] + moved[i] for i in range(3)), matmul(r0, turn(t))


# --------------------------------------------------------------- the network

def stamp(seconds):
    """A DIS header timestamp for a scene time."""
    return int((seconds % 3600) * HOUR_UNITS) * 2


def pdu(tick, port, kind, fields):
    words = [f"{k}={','.join(repr(c) for c in v) if isinstance(v, (tuple, list)) else v}"
             for k, v in fields.items()]
    return act(tick, f"pdu {ADDRESS} {port} {kind} {' '.join(words)}")


def sent(item, kind):
    return [p for p in item.get("sent", ()) if p["pdu"] == kind]


def pdu_check(rule, kind, field, want, atol=0.0, count=1, rtol=2e-6):
    """The one PDU of a kind a tick sends holds a value."""
    def check(item):
        found = sent(item, kind)
        if len(found) != count:
            return False
        for p in found:
            got = p[field]
            pairs = list(zip(got, want)) if isinstance(got, list) else [(got, want)]
            if isinstance(got, list) and len(got) != len(want):
                return False
            if not all(g == w if isinstance(w, str) else abs(g - w) <= atol + rtol * abs(w)
                       for g, w in pairs):
                return False
        return True
    return FrameCheck("", rule, f"one {kind} with {field} {want}", check, "pdus")


def count_check(rule, kind, count):
    return FrameCheck("", rule, f"{count} {kind}", lambda item: len(sent(item, kind)) == count, "pdus")


def vector(rng, size=20.0):
    return tuple(f32(rng.uniform(-size, size)) for _ in range(3))


def orientation(rng):
    """An X3D rotation, a third of them half turns or no turn."""
    axis = rng.choice(((1, 0, 0), (0, 1, 0), (0, 0, 1), (0, 1, 1), (1, 0, -1), (1, -1, 0), None))
    if axis is None:
        axis = vector(rng, 1.0)
    length = math.hypot(*axis)
    angle = rng.choice((0.0, math.pi, rng.uniform(-3, 3), rng.uniform(-3, 3)))
    return (*(f32(c / length) for c in axis), f32(angle))


class NetworkModel(Model):
    dis = True
    solo = True
    ticks = 40
    clocks = [(8, 0.0), (16, 0.0), (16, 100.0), (32, 1024.0), (8, 3598.0)]

    def configure(self, rng):
        self.port = rng.randrange(1024, 65536)
        self.ids = tuple(rng.randrange(1, 65536) for _ in range(3))
        self.step = 1.0 / self.clock.fps
        self.draw(rng)

    def common(self, mode, more=""):
        site, application, entity = self.ids
        return (f'networkMode="{mode}" address="{ADDRESS}" port="{self.port}" siteID="{site}" '
                f'applicationID="{application}" entityID="{entity}" {more}')


# ----------------------------------------------------------- the entity writer

TYPE = ("entityKind", "entityDomain", "entityCountry", "entityCategory", "entitySubcategory",
        "entitySpecific", "entityExtra")
MUNITION = ("munitionSiteID", "munitionApplicationID", "munitionEntityID")
TARGET = ("eventSiteID", "eventApplicationID", "eventEntityID")
BURST = {"warhead": "warhead", "fuse": "fuse", "munitionQuantity": "quantity", "firingRate": "rate"}


class EntityWriter(NetworkModel):
    """The PDUs of an EspduTransform that owns its entity."""

    node = "EspduTransform"
    outputs = {"isDetonated": "SFBool", "isCollided": "SFBool", "detonateTime": "SFTime",
               "collideTime": "SFTime", "firedTime": "SFTime"}
    covers = ("networkMode", "writeInterval", "siteID", "applicationID", "entityID", "forceID", *TYPE,
              "marking", "translation", "rotation", "linearVelocity", "linearAcceleration",
              "deadReckoning", "articulationParameterCount", "articulationParameterArray",
              "articulationParameterDesignatorArray", "articulationParameterChangeIndicatorArray",
              "articulationParameterIdPartAttachedToArray", "articulationParameterTypeArray",
              "fired1", "fired2", *MUNITION, *TARGET, *BURST, "eventNumber", "fireMissionIndex",
              "firingRange", "munitionStartPoint", "munitionEndPoint", "detonationLocation",
              "detonationRelativeLocation", "detonationResult", "collisionType", "enabled",
              *(f"set_articulationParameterValue{i}" for i in range(8)), *outputs)
    rules = {
        "interval": Rule("28.2.3", "A networkWriter sends its state every writeInterval seconds, "
                         "the first at once; 0 sends none.", "reading"),
        "identity": Rule("28.2.3", "Every PDU names the entity by siteID, applicationID and entityID."),
        "timestamp": Rule("28.2.3", "A PDU carries the scene time as seconds past the hour.", "reading"),
        "fields": Rule("28.3.3", "The state carries the entity's force, type, algorithm and marking."),
        "axes": Rule("28.3.3", "X3D (x, y, z) goes out as DIS (x, -z, y)."),
        "orientation": Rule("28.3.3", "The rotation goes out as the Euler angles of the same turn "
                            "in DIS axes."),
        "turn-rate": Rule("28.3.3", "The angular velocity is the turn since the state before, per "
                          "second, in body axes.", "reading"),
        "articulation": Rule("28.3.3", "articulationParameterCount records go out, with the parts, "
                             "types and values of the arrays."),
        "set-articulation": Rule("28.3.3", "set_articulationParameterValueN stores the value and adds "
                                 "one to its change indicator."),
        "fire": Rule("28.3.3", "fired1 or fired2 becoming TRUE sends a Fire PDU with the munition fields."),
        "munition-path": Rule("28.3.3", "The Fire PDU's velocity points from munitionStartPoint to "
                              "munitionEndPoint; no field gives its speed.", "reading"),
        "detonation": Rule("28.3.3", "A written detonationResult sends a Detonation PDU with the "
                           "munition fields.", "reading"),
        "collision": Rule("28.3.3", "A written collisionType sends a Collision PDU.", "reading"),
        "event-number": Rule("28.3.3", "eventNumber grows by one for each event."),
        "event-outputs": Rule("28.3.3", "A sent event sets its flag and its time.", "reading"),
        "stopped": Rule("28.2.3", "A node that is no longer a networkWriter sends no states."),
        "disabled": Rule("20.4.1", "A disabled network sensor sends nothing.", "reading"),
    }

    position = "axes", {"atol": 1e-6}       # the rule and tolerance of a DIS location

    def placement(self, values):
        return FLAT

    def draw(self, rng):
        self.interval = rng.choice((0, 1, 2, 3, 5))        # in ticks
        self.values = {name: rng.randrange(0, 200) for name in
                       (*TYPE, *MUNITION, *TARGET, *BURST, "fireMissionIndex")}
        self.values["forceID"] = rng.randrange(0, 4)
        self.values["deadReckoning"] = rng.randrange(1, 10)
        self.values["eventNumber"] = rng.choice((0, 0, 7))
        self.marking = "".join(rng.choice("ABCXYZ019") for _ in range(rng.choice((0, 4, 11, 14))))
        self.vectors = {name: vector(rng) for name in
                        ("translation", "linearVelocity", "linearAcceleration", "munitionStartPoint",
                         "munitionEndPoint", "detonationLocation", "detonationRelativeLocation")}
        self.range = f32(rng.uniform(0, 5000))
        self.rotation = orientation(rng)
        n = rng.choice((0, 1, 3, 9))
        self.parts_ = [[0, rng.randrange(5), rng.randrange(5), rng.randrange(4096),
                        f32(rng.uniform(-9, 9))] for _ in range(n)]
        for tick in rng.sample(range(1, 24), 4):
            self.sends.append(Send(tick, "set_translation", "SFVec3f", vector(rng)))
        for tick in rng.sample(range(1, 24), 3):
            self.sends.append(Send(tick, "set_rotation", "SFRotation", orientation(rng)))
        self.sends.append(Send(rng.randrange(1, 24), "set_linearVelocity", "SFVec3f", vector(rng)))
        ticks = rng.sample(range(2, 26), 6)
        self.sends += [Send(ticks[0], f"set_fired{rng.choice((1, 2))}", "SFBool", True),
                       Send(ticks[1], "set_detonationResult", "SFInt32", rng.randrange(1, 9)),
                       Send(ticks[2], "set_collisionType", "SFInt32", rng.randrange(0, 3))]
        if n:
            for tick in ticks[3:5]:
                self.sends.append(Send(tick, f"set_articulationParameterValue{rng.randrange(min(n, 8))}",
                                       "SFFloat", f32(rng.uniform(-9, 9))))
        self.stop = rng.randrange(28, 34)
        self.sends.append(rng.choice((Send(self.stop, "set_networkMode", "SFString", "standAlone"),
                                      Send(self.stop, "set_enabled", "SFBool", False))))

    def xml(self, name):
        fields = {**self.values, "writeInterval": repr(self.interval * self.step), "marking": self.marking,
                  "rotation": " ".join(map(repr, self.rotation)), "firingRange": repr(self.range),
                  "articulationParameterCount": len(self.parts_),
                  **{k: " ".join(map(repr, v)) for k, v in self.vectors.items()}}
        for i, field in enumerate(("DesignatorArray", "ChangeIndicatorArray", "IdPartAttachedToArray",
                                   "TypeArray", "Array")):
            fields["articulationParameter" + field] = " ".join(repr(p[i]) for p in self.parts_)
        text = " ".join(f'{k}="{v}"' for k, v in fields.items())
        return f'<EspduTransform DEF="{name}" {self.common("networkWriter", text)}/>'

    def predict(self, sends):
        p = Prediction()
        values = {**self.values, **self.vectors, "rotation": self.rotation, "collisionType": 0,
                  "detonationResult": 0, "fired1": False, "fired2": False}
        parts = [list(part) for part in self.parts_]
        number = values["eventNumber"]
        last_sent = None                # tick and matrix of the state before
        counted = "articulation"
        stopped = None
        for tick in range(self.clock.ticks):
            now = self.clock.time(tick)
            checks = p.frames.setdefault(tick, [])
            events = []
            for s in (s for s in sends if s.tick == tick):
                name = s.field.removeprefix("set_")
                if name in ("networkMode", "enabled"):
                    stopped = "stopped" if name == "networkMode" else "disabled"
                elif name.startswith("articulationParameterValue"):
                    part = parts[int(name[-1])]
                    part[1] += 1
                    part[4] = s.value
                    counted = "set-articulation"
                else:
                    values[name] = s.value
                    events.append(name)
            if stopped:
                # A last state may mark the entity as deactivated.
                checks.append(FrameCheck(
                    "", stopped, "no state of a live entity",
                    lambda item: all(q["appearance"] & 1 << 23 for q in sent(item, "EntityState"))
                    and not sent(item, "Fire"), "pdus"))
                continue
            due = self.interval > 0 and tick % self.interval == 0
            checks.append(count_check("interval", "EntityState", int(due)))
            frame = self.placement(values)
            located, tolerance = self.position
            matrix = frame.body(values["rotation"])
            if due:
                def state(rule, field, want, atol=0.0, **more):
                    checks.append(pdu_check(rule, "EntityState", field, want, atol, **more))
                state("identity", "entity", self.ids)
                state("timestamp", "timestamp", stamp(now), 4000)
                state("fields", "forceId", values["forceID"])
                state("fields", "type", [values[n] for n in TYPE])
                state("fields", "deadReckoning", values["deadReckoning"])
                state("fields", "marking", self.marking[:11])
                state(located, "location", frame.point(values["translation"]), **tolerance)
                state("axes", "linearVelocity", frame.heading(values["linearVelocity"]), 5e-6)
                state("axes", "linearAcceleration", frame.heading(values["linearAcceleration"]), 5e-6)
                checks.append(self.same_turn(matrix))
                if last_sent is not None:
                    checks.append(self.turn_rate(last_sent[1], matrix, (tick - last_sent[0]) * self.step))
                last_sent = tick, matrix
                state(counted, "articulation", [c for part in parts for c in part], 1e-6)
            for name, kind, rule in (("fired1", "Fire", "fire"), ("fired2", "Fire", "fire"),
                                     ("detonationResult", "Detonation", "detonation"),
                                     ("collisionType", "Collision", "collision")):
                if name not in events:
                    continue
                number += 1
                want = {"event": (*self.ids[:2], number)}
                target, munition = [values[n] for n in TARGET], [values[n] for n in MUNITION]
                if kind == "Collision":
                    want |= {"issuing": self.ids, "colliding": target, "type": values["collisionType"],
                             "velocity": frame.heading(values["linearVelocity"])}
                    p.emit(tick, "isCollided", exact(True), "event-outputs")
                    p.emit(tick, "collideTime", exact(now), "event-outputs")
                else:
                    want |= {"firing": self.ids, "target": target, "munition": munition}
                    want |= {q: values[n] for n, q in BURST.items()}
                if kind == "Fire":
                    want |= {"fireMissionIndex": values["fireMissionIndex"], "range": self.range,
                             "location": frame.point(values["munitionStartPoint"])}
                    p.emit(tick, "firedTime", exact(now), "event-outputs")
                    path = [b - a for a, b in zip(values["munitionStartPoint"], values["munitionEndPoint"])]
                    checks.append(self.heads(frame.heading(path)))
                if kind == "Detonation":
                    want |= {"result": values["detonationResult"],
                             "location": frame.point(values["detonationLocation"]),
                             "relativeLocation": dis_axes(values["detonationRelativeLocation"])}
                    p.emit(tick, "isDetonated", exact(True), "event-outputs")
                    p.emit(tick, "detonateTime", exact(now), "event-outputs")
                for field, value in want.items():
                    more = tolerance if field == "location" else {"atol": 5e-6}
                    checks.append(pdu_check("event-number" if field == "event" else rule,
                                            kind, field, value, **more))
            for kind, names in (("Fire", ("fired1", "fired2")), ("Detonation", ("detonationResult",)),
                                ("Collision", ("collisionType",))):
                if not any(n in events for n in names):
                    checks.append(count_check(kind.lower(), kind, 0))
        return p

    @staticmethod
    def heads(path):
        def check(item):
            found = sent(item, "Fire")
            if len(found) != 1 or not any(found[0]["velocity"]):
                return False
            speed, length = math.hypot(*found[0]["velocity"]), math.hypot(*path)
            return all(abs(v / speed - c / length) < 1e-5 for v, c in zip(found[0]["velocity"], path))
        return FrameCheck("", "munition-path", f"a Fire velocity along {path}", check, "pdus")

    @staticmethod
    def same_turn(matrix):
        def check(item):
            found = sent(item, "EntityState")
            return len(found) == 1 and all(
                abs(a - b) < 2e-5 for x, y in zip(euler_matrix(*found[0]["orientation"]), matrix)
                for a, b in zip(x, y))
        return FrameCheck("", "orientation", f"Euler angles of the turn {matrix}", check, "pdus")

    @staticmethod
    def turn_rate(before, after, seconds):
        def check(item):
            w = sent(item, "EntityState")[0]["angularVelocity"] if sent(item, "EntityState") else None
            if w is None:
                return False
            rate = math.hypot(*w)
            turned = before if rate == 0 else matmul(
                before, rotation_rows((*(c / rate for c in w), rate * seconds)))
            # The angle of a turn close to 180 degrees loses digits in single precision.
            return all(abs(a - b) < 1e-3 for x, y in zip(turned, after) for a, b in zip(x, y))
        return FrameCheck("", "turn-rate", "the turn since the last state", check, "pdus")


# ----------------------------------------------------------- the entity reader

STATE_FIELDS = {"forceID": "SFInt32", "deadReckoning": "SFInt32", "marking": "SFString",
                **dict.fromkeys(TYPE, "SFInt32")}
PARTS = {"articulationParameterCount": "SFInt32", "articulationParameterDesignatorArray": "MFInt32",
         "articulationParameterChangeIndicatorArray": "MFInt32",
         "articulationParameterIdPartAttachedToArray": "MFInt32",
         "articulationParameterTypeArray": "MFInt32", "articulationParameterArray": "MFFloat"}
EVENT_FIELDS = {**dict.fromkeys((*TARGET, *MUNITION, *BURST, "eventNumber", "fireMissionIndex",
                                 "detonationResult", "collisionType"), "SFInt32"),
                "firingRange": "SFFloat", "munitionStartPoint": "SFVec3f", "munitionEndPoint": "SFVec3f",
                "detonationLocation": "SFVec3f", "detonationRelativeLocation": "SFVec3f",
                "fired1": "SFBool", "isDetonated": "SFBool", "isCollided": "SFBool"}


class EntityReader(NetworkModel):
    """An EspduTransform that follows a remote entity."""

    node = "EspduTransform"
    outputs = {"isActive": "SFBool", "firedTime": "SFTime", "detonateTime": "SFTime",
               "collideTime": "SFTime", "isRtpHeaderHeard": "SFBool",
               **{f"articulationParameterValue{i}_changed": "SFFloat" for i in range(8)}}
    stored = {"isActive": "SFBool", "translation": "SFVec3f", "rotation": "SFRotation", "linearVelocity": "SFVec3f",
              "linearAcceleration": "SFVec3f", "timestamp": "SFTime",
              **STATE_FIELDS, **PARTS, **EVENT_FIELDS}
    covers = ("networkMode", "readInterval", "siteID", "applicationID", "entityID", "enabled",
              *outputs, *stored)
    clocks = [(8, 0.0), (16, 0.0), (16, 100.0), (32, 1024.0), (8, 3598.0), (2, 0.0), (2, 50.0)]
    rules = {
        "read-interval": Rule("28.2.3", "A networkReader checks for PDUs every readInterval seconds "
                              "from the first tick, so a PDU applies at the next check.", "reading"),
        "own-entity": Rule("28.2.3", "A reader takes the PDUs of its own siteID, applicationID and "
                           "entityID only, and the newest state."),
        "axes": Rule("28.3.3", "DIS (x, y, z) arrives as X3D (x, z, -y)."),
        "orientation": Rule("28.3.3", "The Euler angles arrive as the rotation of the same turn in X3D axes."),
        "dead-reckoning": Rule("28.3.3", "Between states the entity moves by the state's dead reckoning "
                               "algorithm, from the state's arrival.", "reading"),
        "articulation": Rule("28.3.3", "The records arrive in the arrays, and a changed value is sent "
                             "by articulationParameterValueN_changed."),
        "active": Rule("28.2.3", "isActive becomes TRUE when a PDU arrives."),
        "silent-entity": Rule("28.2.3", "An entity silent for more than 5 seconds becomes inactive; "
                              "another limit is allowed, taken as at most 15 seconds.", "reading"),
        "timestamp": Rule("28.2.3", "timestamp is the time the PDU arrived, or the time it carries.",
                          "reading"),
        "rtp": Rule("28.2.3", "isRtpHeaderHeard reports whether the newest PDU had an RTP header."),
        "fire": Rule("28.3.3", "A Fire PDU sets fired1, firedTime and the munition fields."),
        "munition-path": Rule("28.3.3", "munitionEndPoint lies from munitionStartPoint along the "
                              "munition's velocity, firingRange away.", "reading"),
        "detonation": Rule("28.3.3", "A Detonation PDU sets isDetonated, detonateTime and its fields."),
        "collision": Rule("28.3.3", "A Collision PDU sets isCollided, collideTime and the other entity."),
        "disabled": Rule("20.4.1", "A disabled network sensor reads nothing and is not active.", "reading"),
    }

    frame = FLAT
    position = "axes", 1e-5         # the rule and tolerance of a translation

    def far(self, rng, size=20.0):
        """A DIS location."""
        return vector(rng, size)

    def draw(self, rng):
        self.interval = rng.choice((0, 1, 1, 2, 4))
        self.pdus = []
        others = [tuple(v + (i == j) for j, v in enumerate(self.ids)) for i in range(3)]
        last = 38 if self.clock.fps > 2 else 6
        quiet = rng.randrange(6, 20)       # a long time without states
        for tick in sorted(rng.sample(range(1, last), min(last - 1, 9))):
            if tick > quiet and rng.random() < 0.7:
                continue
            state = {"entity": self.ids if rng.random() < 0.8 else rng.choice(others),
                     "forceId": rng.randrange(4), "type": [rng.randrange(256) for _ in range(7)],
                     "location": self.far(rng), "linearVelocity": vector(rng, 9), "linearAcceleration": vector(rng, 4),
                     "orientation": (f32(rng.uniform(-3, 3)), f32(rng.uniform(-1.4, 1.4)), f32(rng.uniform(-3, 3))),
                     "deadReckoning": rng.randrange(0, 11), "angularVelocity": vector(rng, 2),
                     "marking": "".join(rng.choice("ABC12") for _ in range(rng.choice((0, 5, 11)))),
                     "articulation": [c for _ in range(rng.choice((0, 1, 2, 3, 8, 9))) for c in
                                      (0, rng.randrange(9), rng.randrange(9), rng.randrange(4096),
                                       rng.choice((1.5, -2.25, 0.0)))],
                     "timestamp": stamp(self.clock.time(tick)), "rtp": int(rng.random() < 0.3)}
            if rng.random() < 0.3:         # half turns and no turn
                state["orientation"] = rng.choice(
                    ((f32(math.pi), 0.0, 0.0), (0.0, 0.0, f32(math.pi)), (0.0, 0.0, 0.0),
                     (f32(math.pi / 2), 0.0, f32(math.pi)), (f32(-math.pi / 2), 0.0, f32(math.pi))))
            if rng.random() < 0.15:
                state["angularVelocity"] = (0.0, 0.0, 0.0)
            self.pdus.append((tick, "EntityState", state))
        for kind in ("Fire", "Detonation", "Collision"):
            event = {"event": [rng.randrange(1, 999) for _ in range(3)], "timestamp": 0}
            munition = {"munition": [rng.randrange(999) for _ in range(3)],
                        "target": [rng.randrange(999) for _ in range(3)],
                        **{q: rng.randrange(99) for q in BURST.values()}}
            who = self.ids if rng.random() < 0.8 else rng.choice(others)
            if kind == "Fire":
                event |= munition | {"firing": who, "location": self.far(rng), "velocity": vector(rng),
                                     "range": f32(rng.uniform(0, 99)), "fireMissionIndex": rng.randrange(99)}
            elif kind == "Detonation":
                event |= munition | {"firing": who, "location": self.far(rng),
                                     "relativeLocation": vector(rng), "result": rng.randrange(1, 9)}
            else:
                event |= {"issuing": who, "colliding": [rng.randrange(999) for _ in range(3)],
                          "type": rng.randrange(1, 3)}
            tick = rng.randrange(1, last)
            event["timestamp"] = stamp(self.clock.time(tick))
            self.pdus.append((tick, kind, event))
        self.pdus.sort(key=lambda entry: entry[0])
        self.sends += [pdu(tick, self.port, kind, fields) for tick, kind, fields in self.pdus]
        self.disable = rng.randrange(26, 38) if rng.random() < 0.3 else None
        if self.disable:
            self.sends.append(Send(self.disable, "set_enabled", "SFBool", False))

    def xml(self, name):
        return (f'<EspduTransform DEF="{name}" '
                f'{self.common("networkReader", f"""readInterval="{self.interval * self.step!r}" """)}/>')

    def predict(self, sends):
        p = Prediction()
        pdus = [entry for entry, s in zip(self.pdus, self.pdu_sends()) if s in sends]
        disable = next((s.tick for s in sends if s.field == "set_enabled"), None)
        arrived, state, state_tick, heard = [], None, 0, None
        active, values, parts, rtp = False, {}, [], False
        for tick in range(self.clock.ticks):
            now = self.clock.time(tick)
            if disable is not None and tick >= disable:
                if active is None:
                    p.emit(tick, "isActive", exact(False), "silent-entity", MAY)
                elif active:
                    p.emit(tick, "isActive", exact(False), "disabled")
                active = False
                for field, (want, _) in values.items():
                    p.store(tick, field, want, "disabled")
                continue
            arrived += [(tick, kind, f) for at, kind, f in pdus if at == tick]
            fresh = None
            check = self.interval > 0 and tick % self.interval == 0
            if check:
                mine = [(at, kind, f) for at, kind, f in arrived
                        if self.ids == tuple(f.get("entity") or f.get("firing") or f["issuing"])]
                arrived = []
                states = [m for m in mine if m[1] == "EntityState"]
                fresh = states[-1] if states else None
                used = [m for m in mine if m[1] != "EntityState"] + states[-1:]
                if used:
                    heard = max(m[0] for m in used)
                    if active is None:
                        p.emit(tick, "isActive", exact(True), "active", MAY)
                    elif not active:
                        p.emit(tick, "isActive", exact(True), "active")
                    active = True
                    stamps = [self.clock.time(at) for at, _, _ in used]
                    values["timestamp"] = one_of(*stamps, now, atol=1e-5), "timestamp"
                    # Several PDUs in one check are one timestamp: the newest one's header counts.
                    headers = [bool(f.get("rtp")) for _, _, f in used]
                    if any(headers) or rtp:
                        p.emit(tick, "isRtpHeaderHeard", exact(headers[-1]), "rtp")
                    rtp = headers[-1]
                for at, kind, f in used:
                    if kind != "EntityState":
                        self.event(p, tick, at, kind, f, values)
            if fresh:
                state_tick, _, state = fresh
                values["linearVelocity"] = exact(self.frame.local_heading(state["linearVelocity"]), atol=1e-5), "axes"
                values["linearAcceleration"] = exact(self.frame.local_heading(state["linearAcceleration"]), atol=1e-5), "axes"
                for field, value in (("forceID", state["forceId"]), ("marking", state["marking"]),
                                     ("deadReckoning", state["deadReckoning"]), *zip(TYPE, state["type"])):
                    values[field] = exact(value), "own-entity"
                records = [state["articulation"][i:i + 5] for i in range(0, len(state["articulation"]), 5)]
                for i, field in enumerate(PARTS):
                    values[field] = (exact([r[i - 1] for r in records] if i else len(records)),
                                     "articulation")
                for i, record in enumerate(records):
                    if i < 8 and (i >= len(parts) or parts[i] != record[4]):
                        p.emit(tick, f"articulationParameterValue{i}_changed", exact(record[4]), "articulation")
                parts = [r[4] for r in records]
            silence = (tick - heard) * self.step if heard is not None else 0
            if active and silence > 5:
                active = None                      # the limit is open from here
            if active is None:
                p.emit(tick, "isActive", exact(False), "silent-entity",
                       OPEN if silence <= 15 else MAY)
                if silence > 15:
                    p.store(tick, "isActive", exact(False), "silent-entity")
                values.pop("translation", None)
                values.pop("rotation", None)
            elif state:
                place, matrix = dead_reckoned(state, (tick - state_tick) * self.step)
                moving = tick > state_tick and 2 <= state["deadReckoning"] <= 9
                located, atol = self.position
                values["translation"] = (exact(self.frame.local_point(place),
                                               atol=max(atol, 2e-3) if moving else atol),
                                         "dead-reckoning" if moving else located)
                values["rotation"] = (exact(self.frame.local_rotation(matrix)),
                                      "dead-reckoning" if moving else "orientation")
            waiting = any(self.ids == tuple(f.get("entity") or f.get("firing") or f["issuing"])
                          for _, _, f in arrived)
            for field, (want, rule) in values.items():
                p.store(tick, field, want,
                        "read-interval" if waiting and rule not in ("dead-reckoning", "orientation") else rule)
        return p

    def pdu_sends(self):
        return [s for s in sorted(self.sends, key=lambda s: s.tick) if s.field == "pdu"]

    def event(self, p, tick, at, kind, f, values):
        rule = kind.lower()
        other = f["colliding"] if kind == "Collision" else f["target"]
        put = dict(zip(TARGET, other)) | {"eventNumber": f["event"][2]}
        if kind != "Collision":
            put |= dict(zip(MUNITION, f["munition"])) | {n: f[q] for n, q in BURST.items()}
        time = one_of(self.clock.time(at), self.clock.time(tick), atol=1e-5)
        if kind == "Fire":
            put |= {"fireMissionIndex": f["fireMissionIndex"], "firingRange": f["range"],
                    "munitionStartPoint": self.frame.local_point(f["location"]), "fired1": True}
            along = f["range"] / math.hypot(*f["velocity"])
            end = self.frame.local_point([c + v * along for c, v in zip(f["location"], f["velocity"])])
            values["munitionEndPoint"] = exact(end, atol=max(self.position[1], 2e-5)), "munition-path"
            p.emit(tick, "firedTime", time, rule)
        elif kind == "Detonation":
            put |= {"detonationResult": f["result"], "detonationLocation": self.frame.local_point(f["location"]),
                    "detonationRelativeLocation": x3d_axes(f["relativeLocation"]), "isDetonated": True}
            p.emit(tick, "detonateTime", time, rule)
        else:
            put |= {"collisionType": f["type"], "isCollided": True}
            p.emit(tick, "collideTime", time, rule)
        for field, value in put.items():
            values[field] = exact(value, atol=self.position[1] if isinstance(value, tuple) else None), rule


# ------------------------------------------------------------- the radio nodes

INT = "SFInt32"
RADIOS = {
    "TransmitterPdu": ("Transmitter", {
        "transmitState": (INT, "transmitState"), "inputSource": (INT, "inputSource"),
        "antennaPatternType": (INT, "antennaPatternType"), "antennaPatternLength": (INT, "antennaPatternLength"),
        "frequency": (INT, "frequency"), "transmitFrequencyBandwidth": ("SFFloat", "transmitFrequencyBandwidth"),
        "power": ("SFFloat", "power"), "modulationTypeSpreadSpectrum": (INT, "modulationSpreadSpectrum"),
        "modulationTypeMajor": (INT, "modulationMajor"), "modulationTypeDetail": (INT, "modulationDetail"),
        "modulationTypeSystem": (INT, "modulationSystem"), "cryptoSystem": (INT, "cryptoSystem"),
        "cryptoKeyID": (INT, "cryptoKeyId"), "lengthOfModulationParameters": (INT, "lengthOfModulationParameters"),
        "antennaLocation": ("SFVec3f", "antennaLocation"),
        "relativeAntennaLocation": ("SFVec3f", "relativeAntennaLocation")}),
    "ReceiverPdu": ("Receiver", {
        "receiverState": (INT, "receiverState"), "receivedPower": ("SFFloat", "receivedPower"),
        "transmitterRadioID": (INT, "transmitterRadioId")}),
    "SignalPdu": ("Signal", {
        "encodingScheme": (INT, "encodingScheme"), "tdlType": (INT, "tdlType"), "sampleRate": (INT, "sampleRate"),
        "samples": (INT, "samples"), "dataLength": (INT, "dataLength"), "data": ("MFInt32", "data")}),
}
GROUPS = {      # node fields that share one PDU field, in its order
    "TransmitterPdu": ("radioType", ("radioEntityTypeKind", "radioEntityTypeDomain", "radioEntityTypeCountry",
                                     "radioEntityTypeCategory", "radioEntityTypeNomenclatureVersion",
                                     "radioEntityTypeNomenclature")),
    "ReceiverPdu": ("transmitter", ("transmitterSiteID", "transmitterApplicationID", "transmitterEntityID")),
}


class RadioPdu(NetworkModel):
    """A radio node as writer: its PDU holds its fields. As reader: its fields take the PDU's."""

    ticks = 24
    rules = {
        "writes": Rule("28.3.4", "A writer sends a PDU with the value of each of its fields every "
                       "writeInterval seconds.", "reading"),
        "identity": Rule("28.2.3", "The PDU names the entity and the radio."),
        "reads": Rule("28.3.4", "A reader's fields take the values of the PDU for its entity and radio."),
        "other-radio": Rule("28.2.3", "A PDU of another entity or radio changes nothing."),
        "active": Rule("28.2.3", "isActive becomes TRUE when a PDU arrives."),
        "antenna-axes": Rule("28.3.6", "antennaLocation is in the DIS coordinate system, so it is not "
                             "converted; relativeAntennaLocation is read the same way.", "reading"),
    }

    def draw(self, rng):
        self.kind, table = RADIOS[self.node]
        self.group = GROUPS.get(self.node, ("", ()))
        self.radio = rng.randrange(1, 999)
        self.writer = rng.random() < 0.5
        self.interval = rng.choice((1, 2, 5))
        self.values = self.random_values(rng, table)
        self.pdus = []
        if self.writer:
            field = rng.choice([f for f in table if table[f][0] == INT])
            self.sends.append(Send(rng.randrange(1, 20), "set_" + field, INT, rng.randrange(1, 99)))
            return
        for tick in sorted(rng.sample(range(1, 20), 3)):
            values = self.random_values(rng, table)
            miss = rng.choice((None, None, "radio", 0, 1, 2))
            who = tuple(v + (i == miss) for i, v in enumerate(self.ids))
            fields = {"entity": who, "radioId": self.radio + (miss == "radio"),
                      **{table[f][1]: values[f] for f in table}}
            if self.group[0]:
                fields[self.group[0]] = [values[f] for f in self.group[1]]
                if self.group[0] == "radioType":
                    fields["radioType"].append(0)
            self.pdus.append((tick, miss, values))
            self.sends.append(pdu(tick, self.port, self.kind, fields))

    def random_values(self, rng, table):
        draw = {INT: lambda: rng.randrange(0, 256), "SFFloat": lambda: f32(rng.uniform(-99, 99)),
                "SFVec3f": lambda: vector(rng),
                "MFInt32": lambda: [rng.randrange(256) for _ in range(rng.randrange(1, 7))]}
        return {f: draw[t]() for f, (t, _) in table.items()} | {f: rng.randrange(256) for f in self.group[1]}

    def xml(self, name):
        fields = {**self.values, "radioID": self.radio,
                  ("writeInterval" if self.writer else "readInterval"): self.interval * self.step}
        text = " ".join(f'{k}="{" ".join(map(repr, v)) if isinstance(v, (tuple, list)) else v}"'
                        for k, v in fields.items())
        return (f'<{self.node} DEF="{name}" '
                f'{self.common("networkWriter" if self.writer else "networkReader", text)}/>')

    def predict(self, sends):
        p = Prediction()
        table = RADIOS[self.node][1]
        values = dict(self.values)

        def rule_of(field, rule):
            return "antenna-axes" if field.lower().endswith("antennalocation") else rule

        active, waiting = False, []
        pdu_ticks = {s.tick for s in sends if s.field == "pdu"}
        for tick in range(self.clock.ticks):
            for s in sends:
                if s.tick == tick and s.field != "pdu":
                    values[s.field.removeprefix("set_")] = s.value
            due = tick % self.interval == 0
            if self.writer:
                checks = p.frames.setdefault(tick, [])
                checks.append(count_check("writes", self.kind, int(due)))
                if due:
                    checks += [pdu_check("identity", self.kind, "entity", self.ids),
                               pdu_check("identity", self.kind, "radioId", self.radio)]
                    checks += [pdu_check(rule_of(f, "writes"), self.kind, q, values[f], 1e-6)
                               for f, (_, q) in table.items()]
                    if self.group[0]:
                        want = [values[f] for f in self.group[1]] + [0] * (self.group[0] == "radioType")
                        checks.append(pdu_check("writes", self.kind, self.group[0], want))
                continue
            waiting += [e for e in self.pdus if e[0] == tick and tick in pdu_ticks]
            rule = "reads"
            if due:
                for _, miss, new in waiting:
                    if miss is None:
                        values = dict(new)
                        if not active:
                            p.emit(tick, "isActive", exact(True), "active")
                        active = True
                    else:
                        rule = "other-radio"
                waiting = []
            for field in values:
                p.store(tick, field, exact(values[field]), rule_of(field, rule))
        return p


def radio(node):
    _, table = RADIOS[node]
    stored = {f: t for f, (t, _) in table.items()} | dict.fromkeys(GROUPS.get(node, ("", ()))[1], INT)
    # Rules about the antenna apply to the transmitter only.
    rules = {k: r for k, r in RadioPdu.rules.items() if k != "antenna-axes" or node == "TransmitterPdu"}
    return type(node.replace("Pdu", "Radio"), (RadioPdu,), {
        "__doc__": RadioPdu.__doc__, "__module__": __name__, "node": node, "stored": stored,
        "outputs": {"isActive": "SFBool"}, "rules": rules,
        "covers": ("networkMode", "readInterval", "writeInterval", "siteID", "applicationID",
                   "entityID", "radioID", "isActive", *stored)})


# ---------------------------------------------------------- the entity manager

class EntityArrivals(NetworkModel):
    """A DISEntityManager whose entities join and leave a Group by ROUTE."""

    node = "DISEntityManager"
    root = "Group"
    parts = {"Manager": "DISEntityManager", "Mapping": "DISEntityTypeMapping"}
    # The runner writes a node list it sent before as an empty one; the Group shows the count.
    outputs = {"Manager.addedEntities": "MFNode", "Manager.removedEntities": "MFNode"}
    stored = {"children": "MFNode"}
    covers = ("Manager.children", "Manager.siteID", "Manager.applicationID", "Mapping.url", *outputs)
    clocks = [(8, 0.0), (16, 100.0), (2, 0.0), (2, 50.0)]
    rules = {
        "added": Rule("28.3.1", "addedEntities sends an EspduTransform for each entity heard for the "
                      "first time."),
        "removed": Rule("28.3.1", "removedEntities sends the node of an entity that a RemoveEntity PDU names."),
        "silent-entity": Rule("28.3.1", "An entity without a heartbeat is removed, after 5 seconds or "
                              "another limit, taken as at most 15 seconds.", "reading"),
        "site": Rule("28.3.1", "A siteID or applicationID of the manager limits what it hears; 0 "
                     "hears all.", "reading"),
        "members": Rule("28.3.1", "The Group holds one node for each live entity."),
        "model": Rule("28.3.2", "The entity shows the model of the mapping that matches the most type "
                      "fields in order, where 0 matches all, and none without a match."),
        "place": Rule("28.3.3", "The entity is drawn at the location of its newest state."),
    }

    @staticmethod
    def close(a, b):
        return abs(a - b) < 1e-3

    @staticmethod
    def slack(place, first):
        """How far from its place an entity first heard at another one may show."""
        return 0.0

    def far(self, rng):
        """A DIS location, and where the scene shows it."""
        place = vector(rng)
        return place, x3d_axes(place)

    def draw(self, rng):
        self.shown = {}
        self.site = rng.choice((0, 0, 1))
        self.application = rng.choice((0, 0, 1))
        kinds = [[rng.randrange(1, 3) for _ in range(7)] for _ in range(3)]
        depths = rng.sample(range(8), rng.randrange(1, 5))
        self.mappings = []
        for depth in depths:
            kind = rng.choice(kinds)
            mapping = tuple(kind[:depth] + [0] * (7 - depth))
            if mapping not in self.mappings:
                self.mappings.append(mapping)
        self.pdus, known = [], {}
        for tick in range(1, self.clock.ticks):
            if tick > 12 and self.clock.fps == 2 or rng.random() < 0.4:
                continue
            entity = (rng.randrange(1, 3), rng.randrange(1, 3), rng.randrange(1, 4))
            if rng.random() < 0.25 and known:
                gone = rng.choice([*known, entity])
                self.pdus.append((tick, "RemoveEntity", {"originating": (9, 9, 9), "receiving": gone}))
                known.pop(gone, None)
                continue
            known.setdefault(entity, rng.choice(kinds)[:rng.randrange(1, 8)])
            location, self.shown[location] = self.far(rng)
            self.pdus.append((tick, "EntityState", {
                "entity": entity, "type": (known[entity] + [3] * 7)[:7], "location": location,
                "deadReckoning": 1}))
        self.sends += [pdu(tick, self.port, kind, fields) for tick, kind, fields in self.pdus]
        self.feed_ticks = tuple(range(0, self.clock.ticks, 3))

    def xml(self, name):
        mappings = "".join(
            f'<DISEntityTypeMapping DEF="{name}_Mapping{i or ""}" url="&quot;{name}-{i}.x3d&quot;" ' + " ".join(
                f'{field}="{value}"' for field, value in
                zip(("kind", "domain", "country", "category", "subcategory", "specific", "extra"), mapping))
            + "/>" for i, mapping in enumerate(self.mappings))
        return (f'<Group DEF="{name}"/><DISEntityManager DEF="{name}_Manager" address="{ADDRESS}" '
                f'port="{self.port}" siteID="{self.site}" applicationID="{self.application}">{mappings}'
                f'</DISEntityManager>'
                f'<ROUTE fromNode="{name}_Manager" fromField="addedEntities" toNode="{name}" toField="addChildren"/>'
                f'<ROUTE fromNode="{name}_Manager" fromField="removedEntities" toNode="{name}" '
                'toField="removeChildren"/>')

    def files(self, name):
        return {f"{name}-{i}.x3d": '<X3D profile="Interchange" version="4.0"><Scene>'
                f'<Shape DEF="{name}_M{i}"><Box/></Shape></Scene></X3D>' for i in range(len(self.mappings))}

    def model_of(self, kind):
        """The index of the best mapping for an entity type, or None."""
        best = None
        for i, mapping in enumerate(self.mappings):
            depth = mapping.index(0) if 0 in mapping else 7
            if list(mapping[:depth]) == list(kind[:depth]) and (best is None or depth > best[0]):
                best = depth, i
        return best and best[1]

    def predict(self, sends):
        p = Prediction()
        live, open_from = {}, None        # entity -> [tick heard, model, (tick, location) of each state]
        ticks = {s.tick for s in sends}
        for tick in range(self.clock.ticks):
            rule = "members"
            for _, kind, fields in (e for e in self.pdus if e[0] == tick and tick in ticks):
                if kind == "RemoveEntity":
                    if live.pop(fields["receiving"], None):
                        p.emit(tick, "Manager.removedEntities", one_of(["EspduTransform"], []), "removed")
                    continue
                entity = fields["entity"]
                if (self.site or entity[0]) != entity[0] or (self.application or entity[1]) != entity[1]:
                    rule = "site"
                elif entity in live:
                    live[entity][0] = tick
                    live[entity][2].append((tick, fields["location"]))
                else:
                    live[entity] = [tick, self.model_of(fields["type"]), [(tick, fields["location"])]]
                    p.emit(tick, "Manager.addedEntities", one_of(["EspduTransform"], []), "added")
            silence = [(tick - heard) * self.step for heard, *_ in live.values()]
            if open_from is None and any(s > 5 for s in silence):
                open_from = tick          # from here on the limit decides who is left
            if open_from is not None:
                p.events.pop(tick, None)
                for field in self.outputs:
                    p.emit(tick, field, exact([]), "silent-entity", OPEN)
                if all(s > 15 for s in silence):
                    p.store(tick, "children", exact([]), "silent-entity")
                continue
            p.store(tick, "children", exact(["EspduTransform"] * len(live)), rule)
            if tick not in self.feed_ticks:
                continue
            checks = p.frames.setdefault(tick, [])
            for i in range(len(self.mappings)):
                shown = [states for _, model, states in live.values() if model == i]
                # The new node reads at its default readInterval, 0.1 s, so an older state may still show.
                places = [(place, states[0][1]) for states in shown for at, place in states
                          if (at, place) == states[-1] or any(
                              later > at and (tick - later) * self.step < 0.1 for later, _ in states)]
                for j in range(len(shown)):
                    # Which of the entities with one model comes first is the runner's choice.
                    checks.append(self.drawn(f"M{i}" + (f"@{j + 1}" if j else ""), places))
                checks.append(FrameCheck(f"M{i}" + (f"@{len(shown) + 1}" if shown else ""), "model",
                                         f"{len(shown)} entities with model {i}", lambda item: not item))
        return p

    def drawn(self, item, places):
        def check(seen):
            return "origin" in seen and any(
                all(self.close(a, b) or abs(a - b) < self.slack(place, first)
                    for a, b in zip(seen["origin"], self.shown[place])) for place, first in places)
        return FrameCheck(item, "place", f"drawn at DIS {[place for place, _ in places]}", check)


class ManagedEntity(NetworkModel):
    """The new node a DISEntityManager sends for an entity, as a Script receives it."""

    node = "DISEntityManager"
    root = "Group"
    parts = {"M": "DISEntityManager", "Read": "Script"}
    READ = {"translation": "SFVec3f", "rotation": "SFRotation", "linearVelocity": "SFVec3f",
            "linearAcceleration": "SFVec3f", **dict.fromkeys(("siteID", "applicationID", "entityID"), "SFInt32"),
            **STATE_FIELDS, **PARTS}
    script_fields = {"Read": {"seen_" + f: (t, "outputOnly") for f, t in READ.items()}}
    stored = {f"Read.seen_{f}": t for f, t in READ.items()}
    covers = ("M.addedEntities",)
    ticks = 6
    clocks = [(16, 0.0), (16, 100.0)]
    rules = {
        "identity": Rule("28.3.1", "The new node reads the entity whose state was heard."),
        "place": Rule("28.3.3", "It is where the first state puts the entity, in X3D axes.", "reading"),
        "state": Rule("28.3.1", "It holds the values of the entity's first state.", "reading"),
    }

    def draw(self, rng):
        self.tick = rng.randrange(1, 4)
        self.state = {
            "entity": self.ids, "forceId": rng.randrange(1, 4), "type": [rng.randrange(1, 256) for _ in range(7)],
            "location": vector(rng), "linearVelocity": vector(rng, 9), "linearAcceleration": vector(rng, 4),
            "orientation": (f32(rng.uniform(-3, 3)), f32(rng.uniform(-1.4, 1.4)), f32(rng.uniform(-3, 3))),
            "deadReckoning": rng.randrange(1, 10), "marking": "".join(rng.choice("ABC12") for _ in range(5)),
            "articulation": [c for i in range(rng.choice((1, 3))) for c in
                             (0, rng.randrange(1, 9), i + 1, rng.randrange(1, 4096), rng.choice((1.5, -2.25)))]}
        self.sends.append(pdu(self.tick, self.port, "EntityState", self.state))

    def xml(self, name):
        fields = "".join(f'<field name="seen_{f}" type="{t}" accessType="outputOnly"/>' for f, t in self.READ.items())
        code = " ".join(f"seen_{f} = e.{f};" for f in self.READ)
        return (f'<Group DEF="{name}"><DISEntityManager DEF="{name}_M" address="{ADDRESS}" port="{self.port}"/>'
                f'<Script DEF="{name}_Read"><field name="added" type="MFNode" accessType="inputOnly"/>{fields}'
                f"<![CDATA[ecmascript: function added(all) {{ if (!all.length) return; var e = all[0]; {code} }}"
                f']]></Script><ROUTE fromNode="{name}_M" fromField="addedEntities" toNode="{name}_Read" '
                'toField="added"/></Group>')

    def predict(self, sends):
        p = Prediction()
        if not sends:
            return p
        s = self.state
        want = {"translation": (exact(x3d_axes(s["location"]), atol=1e-5), "place"),
                "rotation": (exact(FLAT.local_rotation(euler_matrix(*s["orientation"]))), "place"),
                **{f: (exact(x3d_axes(s[f]), atol=1e-5), "state") for f in ("linearVelocity", "linearAcceleration")},
                **{f: (exact(v), "identity") for f, v in zip(("siteID", "applicationID", "entityID"), self.ids)},
                "forceID": (exact(s["forceId"]), "state"), "marking": (exact(s["marking"]), "state"),
                "deadReckoning": (exact(s["deadReckoning"]), "state"),
                **{f: (exact(v), "state") for f, v in zip(TYPE, s["type"])}}
        records = [s["articulation"][i:i + 5] for i in range(0, len(s["articulation"]), 5)]
        for i, field in enumerate(PARTS):
            want[field] = exact([rec[i - 1] for rec in records] if i else len(records)), "state"
        for field, (value, rule) in want.items():
            p.store(self.tick, f"Read.seen_{field}", value, rule)
        return p


class LateReader(NetworkModel):
    """A node that starts to read where another node has read all along."""

    node = "EspduTransform"
    parts = {"Early": "EspduTransform"}
    stored = {"marking": "SFString", "Early.marking": "SFString"}
    covers = ("networkMode", "marking")
    ticks = 12
    clocks = [(16, 0.0), (8, 100.0)]
    rules = {
        "early": Rule("28.2.3", "Every reader of an address and port takes the PDUs of its entity."),
        "before": Rule("28.2.3", "A node that is not a networkReader takes nothing from the network, then "
                       "or once it becomes one.", "reading"),
        "after": Rule("28.2.3", "A node that has become a networkReader takes the PDUs that arrive."),
    }

    def draw(self, rng):
        self.starts = rng.randrange(4, 7)
        self.arrivals = [(rng.randrange(1, self.starts), "FIRST"), (rng.randrange(self.starts + 2, 10), "SECOND")]
        for tick, marking in self.arrivals:
            self.sends.append(pdu(tick, self.port, "EntityState", {"entity": self.ids, "marking": marking}))
        self.sends.append(Send(self.starts, "set_networkMode", "SFString", "networkReader"))

    def xml(self, name):
        every = f'readInterval="{self.step!r}" marking="OWN"'
        return (f'<EspduTransform DEF="{name}_Early" {self.common("networkReader", every)}/>'
                f'<EspduTransform DEF="{name}" {self.common("standAlone", every)}/>')

    def predict(self, sends):
        p = Prediction()
        ticks = {s.tick for s in sends if s.field == "pdu"}
        reads = any(s.field == "set_networkMode" for s in sends)
        heard = {tick: marking for tick, marking in self.arrivals if tick in ticks}
        early = late = "OWN"
        for tick in range(self.clock.ticks):
            if tick in heard:
                early = heard[tick]
                if reads and tick > self.starts:
                    late = early
            p.store(tick, "Early.marking", exact(early), "early")
            p.store(tick, "marking", exact(late), "before" if late == "OWN" else "after")
        return p


TransmitterRadio, ReceiverRadio, SignalRadio = (radio(node) for node in RADIOS)

class MappedModelRefresh(NetworkModel):
    """When the model a DISEntityTypeMapping names for an entity is read."""

    node = "DISEntityTypeMapping"
    root = "Group"
    parts = {"Mapping": "DISEntityTypeMapping"}
    covers = ("Mapping.url", "Mapping.load", "Mapping.autoRefresh", "Mapping.autoRefreshTimeLimit")
    media = True
    clocks = [(8, 0.0), (16, 100.0)]
    rules = {
        "load": Rule("28.3.2", "The url of the mapping an entity matches is read when the entity "
                     "joins."),
        "refresh": Rule("9.3.2", "It is read again every autoRefresh seconds."),
        "limit": Rule("9.3.2", "autoRefreshTimeLimit seconds after the load the refreshes end.",
                      "reading"),
        "off": Rule("9.3.2", "With load FALSE it is not read."),
        "idle": Rule("9.3.2", "Between those times, and before the entity joins, nothing is read."),
    }

    def draw(self, rng):
        self.load = rng.random() < 0.8
        self.every = rng.choice((0, 3, 5))
        self.limit = rng.choice((None, 6.5, 11.5))
        self.joins = rng.randint(1, 5)
        self.sends.append(pdu(self.joins, self.port, "EntityState", {
            "entity": (1, 2, 3), "type": (1, 2, 3, 0, 0, 0, 0), "location": (1.0, 2.0, 3.0), "deadReckoning": 1}))

    def files(self, name):
        return {f"{name}-model.x3d": '<X3D profile="Interchange" version="4.0"><Scene>'
                '<Shape><Box/></Shape></Scene></X3D>'}

    def xml(self, name):
        limit = "" if self.limit is None else f' autoRefreshTimeLimit="{self.limit / self.clock.fps!r}"'
        return (f'<Group DEF="{name}"/><DISEntityManager DEF="{name}_Manager" address="{ADDRESS}" port="{self.port}">'
                f'<DISEntityTypeMapping DEF="{name}_Mapping" url="&quot;{name}-model.x3d&quot;" kind="1" '
                f'load="{str(self.load).lower()}" autoRefresh="{self.every / self.clock.fps!r}"{limit}/>'
                f'</DISEntityManager><ROUTE fromNode="{name}_Manager" fromField="addedEntities" toNode="{name}" '
                'toField="addChildren"/>')

    def predict(self, sends):
        p = Prediction()
        joined = min((s.tick for s in sends), default=None)
        for tick in range(self.clock.ticks):
            age = -1 if joined is None else tick - joined
            due = self.load and (age == 0 or age > 0 and self.every and age % self.every == 0)
            late = age > 0 and self.limit is not None and age > self.limit
            read = bool(due and not late)
            rule = ("idle" if age < 0 else "off" if not self.load else "limit" if due and late else
                    "idle" if not due else "refresh" if age else "load")
            p.frames[tick] = [FrameCheck("", rule, "the model is read" if read else "nothing is read",
                                         lambda item, read=read: bool(item["urls"]) is read, "fetched")]
        return p


MODELS = [MappedModelRefresh, EntityWriter, EntityReader, EntityArrivals, ManagedEntity, LateReader, TransmitterRadio, ReceiverRadio, SignalRadio]
