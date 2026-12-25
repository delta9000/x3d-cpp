"""Executable readings of external prototypes, units and Anchor fragments."""

from .framework import ANY, NEVER, Model, Prediction, Rule, Send, act, encode, exact


def x3d(body, head=""):
    return f'<X3D profile="Full" version="4.0">{head}<Scene>{body}</Scene></X3D>\n'


class ExternalPrototype(Model):
    node = "ExternProtoDeclare"
    root = "Group"
    parts = {"F": "BooleanFilter", "R": "IntegerTrigger"}
    outputs = {"R.integerKey": "SFInt32"}
    rules = {
        "first-definition": Rule("4.4.5.3", "A URL without a fragment uses the first PROTO."),
        "named-definition": Rule("4.4.5.3", "A fragment selects a PROTO by its name."),
        "url-preference": Rule("4.4.5.3", "The first available implementation URL wins."),
        "url-fallback": Rule("4.4.5.3", "Search continues after an unavailable URL."),
        "field-default": Rule("4.4.5.2", "After loading, the implementation supplies "
                              "the defaults for fields omitted from the instance."),
        "instance-field": Rule("4.4.5.2", "An explicitly initialized field uses the "
                               "instance's value."),
        "load-timing": Rule("4.4.5.2", "The local prototype has loaded before the "
                             "trigger on the fourth tick.", "reading"),
    }
    ticks = 5

    def configure(self, rng):
        self.keys = rng.sample(range(1, 98), 3)
        self.named = rng.choice((True, False))
        self.missing_first = rng.choice((True, False))
        self.initial = rng.choice((None, 100))
        self.sends.append(Send(3, "F.set_boolean", "SFBool", True))

    def files(self, name):
        def definition(label, key):
            return (
                f'<ProtoDeclare name="{label}"><ProtoInterface>'
                f'<field name="key" type="SFInt32" accessType="inputOutput" value="{key}"/>'
                '<field name="fire" type="SFBool" accessType="inputOnly"/>'
                '<field name="value" type="SFInt32" accessType="outputOnly"/>'
                '</ProtoInterface><ProtoBody><IntegerTrigger><IS>'
                '<connect nodeField="integerKey" protoField="key"/>'
                '<connect nodeField="set_boolean" protoField="fire"/>'
                '<connect nodeField="triggerValue" protoField="value"/>'
                '</IS></IntegerTrigger></ProtoBody></ProtoDeclare>'
            )

        return {
            f"{name}-library.x3d": x3d(definition("First", self.keys[0])
                                       + definition("Second", self.keys[1])),
            f"{name}-other.x3d": x3d(definition("Second", self.keys[2])),
        }

    def xml(self, name):
        fragment = "#Second" if self.named else ""
        missing = f'"{name}-missing.x3d" ' if self.missing_first else ""
        field = f'<fieldValue name="key" value="{self.initial}"/>' if self.initial else ""
        return (
            f'<Group DEF="{name}">'
            f'<ExternProtoDeclare name="{name}_External" '
            f'url=\'{missing}"{name}-library.x3d{fragment}" "{name}-other.x3d{fragment}"\'>'
            '<field name="key" type="SFInt32" accessType="inputOutput"/>'
            '<field name="fire" type="SFBool" accessType="inputOnly"/>'
            '<field name="value" type="SFInt32" accessType="outputOnly"/>'
            '</ExternProtoDeclare>'
            f'<ProtoInstance DEF="{name}_I" name="{name}_External">{field}</ProtoInstance>'
            f'<BooleanFilter DEF="{name}_F"/><IntegerTrigger DEF="{name}_R"/>'
            f'<ROUTE fromNode="{name}_F" fromField="inputTrue" toNode="{name}_I" toField="fire"/>'
            f'<ROUTE fromNode="{name}_I" fromField="value" toNode="{name}_R" toField="set_integerKey"/>'
            '</Group>'
        )

    def predict(self, sends):
        prediction = Prediction()
        for send in sends:
            if self.initial is None:
                select = "named-definition" if self.named else "first-definition"
                prediction.note("field-default")
                prediction.note("url-preference")
                prediction.note("load-timing")
                if self.missing_first:
                    prediction.note("url-fallback")
                prediction.emit(send.tick, "R.integerKey", exact(self.keys[self.named]), select)
            else:
                prediction.note("load-timing")
                prediction.emit(send.tick, "R.integerKey", exact(self.initial), "instance-field")
        return prediction


class InlineLengthUnit(Model):
    node = "Inline"
    root = "Group"
    parts = {"F": "BooleanFilter"}
    outputs = {"F.inputNegate": "SFBool"}
    rules = {
        "inline-length": Rule("7.2.5.5", "An Inline's UNIT converts local lengths "
                             "to the base lengths of the referencing world."),
        "default-length": Rule("4.3.6", "With no UNIT override, the length unit is the metre."),
    }
    solo = True
    ticks = 5

    def configure(self, rng):
        self.x = rng.choice((-3, -2, 2, 3))
        self.scale = rng.choice((None, 0.25, 0.5, 2.0))
        target = self.x * (self.scale or 1)
        self.sends.extend((act(2, f"pointer {target} 0 10 0 0 -1"),
                           act(3, "pointer 0 0 10 0 0 -1")))

    def files(self, name):
        head = (f'<head><unit category="length" name="custom" '
                f'conversionFactor="{self.scale}"/></head>') if self.scale is not None else ""
        return {f"{name}-length.x3d": x3d(
            f'<Transform translation="{self.x} 0 0"><TouchSensor DEF="Touch"/>'
            '<Shape><Box size="0.25 0.25 0.25"/></Shape></Transform><EXPORT localDEF="Touch"/>',
            head)}

    def xml(self, name):
        return (
            f'<Group DEF="{name}"><Inline DEF="{name}_I" url=\'"{name}-length.x3d"\'/>'
            f'<IMPORT inlineDEF="{name}_I" importedDEF="Touch" AS="{name}_Touch"/>'
            f'<BooleanFilter DEF="{name}_F"/>'
            f'<ROUTE fromNode="{name}_Touch" fromField="isOver" toNode="{name}_F" '
            'toField="set_boolean"/></Group>'
        )

    def predict(self, sends):
        prediction = Prediction()
        rule = "default-length" if self.scale is None else "inline-length"
        over = False
        for send in sends:
            pointing_at_shape = float(send.value.split()[1]) != 0
            if pointing_at_shape != over:
                over = pointing_at_shape
                prediction.emit(send.tick, "F.inputNegate", exact(not over), rule)
        return prediction


class AnchorFragment(Model):
    node = "Anchor"
    root = "Group"
    parts = {"A": "Viewpoint", "V": "Viewpoint", "Link": "Anchor"}
    covers = ("Link.url",)
    stored = {"V.isBound": "SFBool"}
    solo = True
    ticks = 6
    rules = {
        "fragment-bind": Rule("9.4.1", "Clicking an Anchor's geometry binds its "
                              "fragment-only Viewpoint target.", "reading"),
        "empty-url": Rule("9.4.1", "Activating an Anchor with an empty URL does nothing."),
        "proto-hidden": Rule("4.4.7", "A Viewpoint inside a prototype instance does not "
                             "shadow the same name in the Anchor's enclosing scene."),
    }

    def configure(self, rng):
        self.x = rng.choice((-2, -1, 1, 2))
        self.empty = rng.choice((True, False))
        self.shadow = rng.choice((True, False))
        self.sends.extend((act(1, f"pointer {self.x} 0 10 0 0 -1"),
                           act(2, "button 1"), act(3, "button 0")))

    def xml(self, name):
        shadow = (
            f'<ProtoDeclare name="{name}_Shadow"><ProtoInterface/><ProtoBody>'
            f'<Group><Viewpoint DEF="{name}_V" position="5 0 10"/></Group>'
            f'</ProtoBody></ProtoDeclare><ProtoInstance name="{name}_Shadow"/>'
        ) if self.shadow else ""
        url = ""
        if not self.empty:
            url = f' url=\'"#{name}_V"\''
        return (
            f'<Group DEF="{name}"><Viewpoint DEF="{name}_A"/>'
            f'<Viewpoint DEF="{name}_V"/>{shadow}'
            f'<Anchor DEF="{name}_Link"{url}><Transform translation="{self.x} 0 0">'
            '<Shape><Box/></Shape></Transform></Anchor></Group>'
        )

    def predict(self, sends):
        prediction = Prediction()
        clicked = any(s.value == "button 1" for s in sends) and any(
            s.value == "button 0" for s in sends) and any(s.field == "pointer" for s in sends)
        rule = "empty-url" if self.empty else "proto-hidden" if self.shadow else "fragment-bind"
        prediction.store(5, "V.isBound", exact(clicked and not self.empty), rule)
        return prediction


class AnchorLink(Model):
    """Clicks on an Anchor whose url leads out of the world, as the browser receives them."""

    node = "Anchor"
    root = "Group"
    further = True
    parts = {"Link": "Anchor"}
    FIELDS = {"parameter": "MFString", "load": "SFBool", "autoRefresh": "SFTime",
              "autoRefreshTimeLimit": "SFTime"}
    outputs = {"Link.activated": "MFString", "Link.activated.parameter": "MFString"}
    requests = tuple(outputs)
    covers = ("Link.url", "Link.parameter", "Link.load", "Link.autoRefresh", "Link.autoRefreshTimeLimit")
    rules = {
        "click": Rule("9.4.1", "Activating the Anchor's geometry asks the browser for its url."),
        "parameter": Rule("9.4.1", "The strings of parameter go with the request for the browser to "
                          "interpret."),
        "no-effect": Rule("9.4.1", "autoRefresh and load have no effect: a click works with load "
                          "FALSE, and nothing is asked for without one."),
    }
    solo = True
    ticks = 24
    PARAMETERS = ((), ("target=_blank",), ("target=name_of_frame", "caption=A B"))

    def configure(self, rng):
        self.start = {"parameter": rng.choice(self.PARAMETERS), "load": rng.random() < 0.5,
                      "autoRefresh": rng.choice((0.0, 0.25)), "autoRefreshTimeLimit": rng.choice((1.0, 3600.0))}
        self.entries = tuple(rng.sample(("other.x3d", "page.html", "https://example.org/a.x3d#V"),
                                        rng.randint(1, 3)))
        for k in range(1, self.clock.ticks, 3):
            if rng.random() < 0.6:
                self.sends.extend((act(k, "pointer 0 0 10 0 0 -1"), act(k, "button 1"), act(k + 1, "button 0")))
            elif rng.random() < 0.7:
                field = rng.choice(("parameter", "load"))
                self.sends.append(Send(k, f"Link.{field}", self.FIELDS[field],
                                       list(rng.choice(self.PARAMETERS)) if field == "parameter"
                                       else rng.random() < 0.5))

    def xml(self, name):
        attrs = "".join(f" {f}='{encode(self.FIELDS[f], v)}'" for f, v in self.start.items())
        return (f'<Group DEF="{name}"><Viewpoint/><Anchor DEF="{name}_Link" '
                f"url='{encode('MFString', self.entries)}'{attrs}><Shape><Box/></Shape></Anchor></Group>")

    def predict(self, sends):
        prediction = Prediction()
        parameter, pressed, aimed = list(self.start["parameter"]), False, False
        for k in range(self.clock.ticks):
            clicked = False
            for s in (s for s in sends if s.tick == k):
                if s.field == "Link.parameter":
                    parameter = list(s.value)
                aimed = aimed or s.field == "pointer"
                if s.value == "button 1":
                    pressed = aimed
                elif s.value == "button 0":
                    clicked, pressed = pressed, False
            if clicked:
                prediction.emit(k, "Link.activated", exact(list(self.entries)), "click")
                if parameter:
                    prediction.emit(k, "Link.activated.parameter", exact(parameter), "parameter")
            else:
                prediction.emit(k, "Link.activated", ANY, "no-effect", NEVER)
        return prediction


MODELS = [ExternalPrototype, InlineLengthUnit, AnchorFragment, AnchorLink]
