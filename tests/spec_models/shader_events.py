"""Which shader of an Appearance runs, and what its shader nodes report while they
are edited (ISO/IEC 19775-1 clauses 31.2, 31.3.2 and I.5).

A case is one Shape whose Appearance lists a ComposedShader, a ProgramShader and
a PackagedShader in a random order and in random languages. The inputs replace
the source of a part or a program, send activate, and write the author fields.
The program a host draws with is read from the render feed.
"""

from __future__ import annotations

import random

from .framework import ANY, MAY, NEVER, OPEN, FrameCheck, Model, Prediction, Rule, Send, encode, exact

VERTEX = "void main() { gl_Position = vec4(0.0); }"


def fragment(n: int) -> str:
    """The n-th fragment source, on one line for the scenario."""
    return f"/* {n} */ void main() {{ }}"


class ShaderEvents(Model):
    node = "ComposedShader"
    further = True
    root = "Shape"
    parts = {"A": "Appearance", "C": "ComposedShader", "P": "ProgramShader", "K": "PackagedShader",
             "F": "ShaderPart", "G": "ShaderProgram"}
    script_fields = {"C": {"tone": ("SFFloat", "inputOutput")},
                     "K": {"gain": ("SFFloat", "inputOutput")},
                     "G": {"level": ("SFFloat", "inputOutput")}}
    outputs = {**{f"{n}.{f}": "SFBool" for n in "CPK" for f in ("isSelected", "isValid")},
               "C.tone": "SFFloat", "K.gain": "SFFloat", "G.level": "SFFloat"}
    stored = {"K.gain": "SFFloat", **{f"{n}.isSelected": "SFBool" for n in "CPK"}}
    covers = (*(f"{n}.{f}" for n in "CPK" for f in ("activate", "isSelected", "isValid", "language")),
              "A.shaders", "C.parts", "C.field", "P.programs", "K.field", "F.sourceCode",
              "G.sourceCode", "G.field")
    rules = {
        "selected": Rule("31.2.2.3", "The first listed shader the browser can run is used, and "
                         "sends isSelected TRUE."),
        "passed-over": Rule("31.2.2.3", "A shader in a language the browser does not support sets "
                            "isSelected FALSE, and the next one is tried."),
        "dropped": Rule("31.3.2", "A shader that is no longer used sends isSelected FALSE."),
        "later": Rule("31.2.2.3", "Whether a shader listed after the one in use is looked at is not "
                      "stated.", "open"),
        "valid": Rule("31.3.2", "isValid tells whether the shader can be run as a program: one "
                      "without a fragment source cannot."),
        "relink": Rule("31.3.2", "activate TRUE links the ComposedShader again: the new program "
                       "replaces the old, and isValid reports it."),
        "again": Rule("31.3.2", "activate TRUE to a ProgramShader checks its programs again, and "
                      "isValid reports it.", "reading"),
        "no-relink": Rule("31.3.2", "A new source is not linked until an activate TRUE: the running "
                          "program stays and nothing is reported."),
        "not-asked": Rule("31.3.2", "activate FALSE asks for nothing."),
        "in-use": Rule("31.2.2.3", "The shape is drawn with the program of the selected shader."),
        "default": Rule("31.2.2.6", "With no shader to run the shape keeps its default rendering."),
        "program-edit": Rule("31.4.6", "Whether a ProgramShader takes a new source before an "
                             "activate TRUE is not stated.", "open"),
        "uniform": Rule("31.2.2.5", "An event to an author field gives the uniform of its name the "
                        "new value."),
        "ignored": Rule("31.2.2.3", "A shader that is not run stays part of the scene and answers "
                        "events to its fields."),
        "packaged": Rule("31.4.4", "The GLSL binding does not say how one file holds a whole "
                         "PackagedShader.", "open"),
    }
    ticks = 24
    feed_ticks = tuple(range(24))

    def configure(self, rng: random.Random) -> None:
        self.order = rng.sample("CPK", 3)
        self.languages = {"C": rng.choice(("GLSL", "GLSL", "GLSL", "HLSL")),
                          "P": rng.choice(("GLSL", "GLSL", "CG")),
                          "K": rng.choice(("HLSL", "CG", "GLSL"))}
        self.first = rng.choice((0, 1, 1, 1))        # 0: the ComposedShader's fragment part is empty
        self.levels = {f: rng.randint(-8, 8) / 4 for f in ("C.tone", "K.gain", "G.level")}
        sources = 1
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.25:
                sources += 1
                self.sends.append(Send(k, rng.choice(("F.sourceCode", "G.sourceCode")), "SFString",
                                       fragment(sources)))
            elif pick < 0.6:
                self.sends.append(Send(k, f"{rng.choice('CCCPK')}.activate", "SFBool", rng.random() < 0.75))
            elif pick < 0.8:
                self.sends.append(Send(k, rng.choice(tuple(self.levels)), "SFFloat", rng.randint(-8, 8) / 4))

    def xml(self, name: str) -> str:
        def source(text):
            return f"<![CDATA[{text}]]>" if text else ""

        def field(key):
            node, f = key.split(".")
            return (f'<field name="{f}" type="SFFloat" accessType="inputOutput" '
                    f'value="{self.levels[key]}"/>')

        shaders = {
            "C": f'<ComposedShader DEF="{name}_C" language="{self.languages["C"]}">{field("C.tone")}'
                 f'<ShaderPart type="VERTEX">{source(VERTEX)}</ShaderPart><ShaderPart DEF="{name}_F" '
                 f'type="FRAGMENT">{source(self.first and fragment(self.first))}</ShaderPart></ComposedShader>',
            "P": f'<ProgramShader DEF="{name}_P" language="{self.languages["P"]}">'
                 f'<ShaderProgram containerField="programs" type="VERTEX">{source(VERTEX)}</ShaderProgram>'
                 f'<ShaderProgram DEF="{name}_G" containerField="programs" type="FRAGMENT">'
                 f'{field("G.level")}{source(fragment(1))}</ShaderProgram></ProgramShader>',
            "K": f'<PackagedShader DEF="{name}_K" language="{self.languages["K"]}">{field("K.gain")}'
                 '</PackagedShader>'}
        return (f'<Shape DEF="{name}"><Appearance DEF="{name}_A"><Material/>'
                f'{"".join(shaders[n] for n in self.order)}</Appearance><Box/></Shape>')

    def predict(self, sends) -> Prediction:
        p = Prediction()
        part, linked = self.first, self.first       # the ComposedShader's source, and the one in use
        program, sure = 1, True                     # the ProgramShader's source, and whether it is in use
        fields = dict(self.levels)
        glsl = {n for n in "CPK" if self.languages[n] == "GLSL"}
        inputs = {s.tick: s for s in sends}
        chosen, valid = None, {}
        for k in range(self.clock.ticks):
            s = inputs.get(k)
            asked, node = False, ""
            if s is not None:
                node, field = s.field.split(".")
                if field == "activate":
                    asked = s.value
                    if asked and node == "C":
                        linked = part
                    elif asked and node == "P":
                        sure = True
                elif field == "sourceCode":
                    n = int(s.value.split()[1])
                    if node == "F":
                        part = n
                    else:
                        program, sure = n, False
                else:
                    fields[s.field] = s.value
                    p.emit(k, s.field, exact(s.value), "ignored" if node == "K" else "uniform")
                    if node == "K":
                        p.store(k, s.field, exact(s.value), "ignored")
            runs = {"C": "C" in glsl and linked, "P": "P" in glsl, "K": False}
            now = next((n for n in self.order if runs[n]), None)
            tried = self.order[:self.order.index(now) + 1] if now else self.order
            for n in "CPK":
                self.selection(p, k, n, now, chosen, tried, glsl)
                self.validity(p, k, n, tried, glsl, bool(runs[n]), valid, asked and node == n,
                              s is not None and not asked and node == n and s.field.endswith("activate"),
                              s is not None and s.field == "F.sourceCode" and n == "C")
            chosen = now
            p.frames[k] = self.program(now, linked, program, sure, fields)
        return p

    def selection(self, p, k, n, now, chosen, tried, glsl) -> None:
        name = f"{n}.isSelected"
        if n == now and n != chosen:
            p.emit(k, name, exact(True), "selected")
        elif n == chosen and n != now:
            p.emit(k, name, exact(False), "dropped")
        elif n in glsl and n == "K":
            p.emit(k, name, ANY, "packaged", OPEN)
        elif k == 0 and n not in glsl:
            if n in tried:
                p.emit(k, name, exact(False), "passed-over")
            else:
                p.emit(k, name, exact(False), "later", MAY)
        else:
            p.emit(k, name, ANY, "selected", NEVER)
        p.store(k, name, exact(n == now), "selected" if n == now else "passed-over")

    @staticmethod
    def validity(p, k, n, tried, glsl, runs, valid, asked, declined, edited) -> None:
        name = f"{n}.isValid"
        if n == "K":
            p.emit(k, name, ANY, "packaged" if n in glsl else "passed-over", OPEN if n in glsl else NEVER)
        elif n not in glsl:
            p.emit(k, name, ANY, "passed-over", NEVER)
        elif n not in tried:
            p.emit(k, name, ANY, "later", OPEN)
        elif valid.get(n) is not runs:
            p.emit(k, name, exact(runs), "relink" if n in valid else "valid")
        elif asked:
            p.emit(k, name, exact(runs), "relink" if n == "C" else "again")
        else:
            p.emit(k, name, ANY, "not-asked" if declined else "no-relink" if edited else "valid", NEVER)
        if n in tried and n in glsl:
            valid[n] = runs

    @staticmethod
    def program(now, linked, program, sure, fields) -> list[FrameCheck]:
        if now is None:
            return [FrameCheck("", "default", "no program", lambda item: "program" not in item)]
        want = linked if now == "C" else program
        rule = "in-use" if now == "C" or sure else "program-edit"

        def source(item):
            text = item.get("program", {}).get("stages", {}).get("FRAGMENT", "")
            return None if rule == "program-edit" else text == fragment(want)

        key = "C.tone" if now == "C" else "G.level"
        level = fields[key]

        def uniform(item):
            entry = item.get("program", {}).get("fields", {}).get(key[2:], {})
            return entry.get("value") == level

        return [FrameCheck("", rule, f"fragment source {want}", source),
                FrameCheck("", "uniform", f"{key[2:]} {encode('SFFloat', level)}", uniform)]


MODELS = [ShaderEvents]
