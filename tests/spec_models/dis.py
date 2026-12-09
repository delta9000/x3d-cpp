"""DIS node modes and local geometry from ISO/IEC 19775-1 clause 28."""

from .framework import MAY, Model, Prediction, Rule, Send, act, exact


FLAGS = {
    "standAlone": "isStandAlone",
    "networkReader": "isNetworkReader",
    "networkWriter": "isNetworkWriter",
}


class PduMode(Model):
    """Observe the role of a DIS node with both network intervals set to zero."""

    ticks = 8
    outputs = {**dict.fromkeys(FLAGS.values(), "SFBool"), "timestamp": "SFTime"}
    stored = {**dict.fromkeys(FLAGS.values(), "SFBool"), "isActive": "SFBool"}
    covers = ("networkMode", *FLAGS.values(), "isActive", "timestamp")
    rules = {
        "initial-mode": Rule("28.2.3", "By the end of initialization only the flag for "
                             "the initial mode is true.", "reading"),
        "changed-flag": Rule("28.2.3", "A mode change publishes each flag that changes."),
        "unchanged-flag": Rule("28.2.3", "A mode change may publish an unchanged flag.",
                               "reading"),
        "mode-state": Rule("28.2.3", "Exactly the flag for the current mode is true."),
        "inactive": Rule("28.2.3", "Without an incoming message the node is inactive."),
    }

    def configure(self, rng):
        order = rng.sample(tuple(FLAGS), len(FLAGS))
        self.mode = order[0]
        self.sends.extend(Send(tick, "set_networkMode", "SFString", mode)
                          for tick, mode in zip((2, 4, 6), (*order[1:], order[0])))

    def xml(self, name):
        return (f'<{self.node} DEF="{name}" networkMode="{self.mode}" address="127.0.0.1" '
                'port="0" readInterval="0" writeInterval="0"/>')

    def predict(self, sends):
        prediction = Prediction()
        pending = {send.tick: send.value for send in sends}
        mode = self.mode
        for tick in range(self.clock.ticks):
            previous = mode
            mode = pending.get(tick, mode)
            for name, field in FLAGS.items():
                want = exact(name == mode)
                if tick == 0:
                    prediction.emit(tick, field, want, "initial-mode", MAY)
                if mode != previous:
                    if name in (mode, previous):
                        prediction.emit(tick, field, want, "changed-flag")
                    else:
                        prediction.emit(tick, field, want, "unchanged-flag", MAY)
                prediction.store(tick, field, want, "initial-mode" if tick == 0 else "mode-state")
            prediction.store(tick, "isActive", exact(False), "inactive")
        return prediction


class EspduMode(PduMode):
    node = "EspduTransform"


class ReceiverMode(PduMode):
    node = "ReceiverPdu"


class SignalMode(PduMode):
    node = "SignalPdu"


class TransmitterMode(PduMode):
    node = "TransmitterPdu"


class EspduPose(Model):
    """A local box moves with its EspduTransform."""

    node = "EspduTransform"
    parts = {"Touch": "TouchSensor"}
    stored = {"Touch.isOver": "SFBool"}
    covers = ("translation",)
    rules = {
        "authored-pose": Rule("28.3.3", "An EspduTransform positions its geometry in X3D "
                              "coordinates using its authored translation."),
        "local-pose": Rule("28.3.3", "A local translation update moves the geometry of a "
                            "standalone EspduTransform."),
    }
    solo = True
    ticks = 6

    def configure(self, rng):
        self.x = rng.choice((-4, -3, 3, 4))
        self.sends.extend((act(1, f"pointer {self.x} 0 10 0 0 -1"),
                           Send(2, "set_translation", "SFVec3f", (-self.x, 0, 0)),
                           act(3, f"pointer {self.x} 0 10 0 0 -1"),
                           act(4, f"pointer {-self.x} 0 10 0 0 -1")))

    def xml(self, name):
        return (f'<EspduTransform DEF="{name}" translation="{self.x} 0 0">'
                f'<TouchSensor DEF="{name}_Touch"/><Shape><Box/></Shape></EspduTransform>')

    def predict(self, sends):
        prediction = Prediction()
        x = self.x
        for send in sends:
            if send.field == "set_translation":
                x = send.value[0]
            else:
                ray_x = float(send.value.split()[1])
                rule = "local-pose" if send.tick >= 3 else "authored-pose"
                prediction.store(send.tick, "Touch.isOver", exact(ray_x == x), rule)
        return prediction


MODELS = [EspduMode, ReceiverMode, SignalMode, TransmitterMode, EspduPose]
