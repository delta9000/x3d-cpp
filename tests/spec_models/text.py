"""Text layout and redraw from ISO/IEC 19775-1 §§15.2.2.3, 15.4.1–2.

A second Text with the same strings and FontStyle supplies the natural line
dimensions for the browser's chosen font. The model uses repeated copies of
one glyph so every line shares the same cross-axis glyph metrics. It predicts
what authored length, maxExtent, spacing and justification do to these
measurements without choosing absolute glyph metrics.
"""

from __future__ import annotations

import random
from dataclasses import dataclass
from xml.sax.saxutils import quoteattr

from .framework import (
    ACT,
    MAY,
    MUST,
    FrameCheck,
    Model,
    Prediction,
    Relative,
    Rule,
    Send,
    act,
    encode,
    exact,
)


def justify_offset(value: str) -> float:
    return {"MIDDLE": 0.5, "END": 1.0}.get(value, 0.0)


@dataclass(frozen=True)
class Font:
    horizontal: bool
    left_to_right: bool
    top_to_bottom: bool
    size: float
    spacing: float
    justify: tuple[str, ...]
    language: str = ""

    @property
    def major(self) -> int:
        return 0 if self.horizontal else 1

    @property
    def direction(self) -> tuple[int, int]:
        return 1 if self.left_to_right else -1, -1 if self.top_to_bottom else 1

    @property
    def alignment(self) -> tuple[str, str]:
        major = (self.justify[0] or "BEGIN") if self.justify else "BEGIN"
        minor = (self.justify[1] or "FIRST") if len(self.justify) > 1 else "FIRST"
        return (major, minor) if self.horizontal else (minor, major)

    def xml(self, name: str) -> str:
        return (
            f'<FontStyle DEF="{name}" horizontal="{encode("SFBool", self.horizontal)}" '
            f'leftToRight="{encode("SFBool", self.left_to_right)}" '
            f'topToBottom="{encode("SFBool", self.top_to_bottom)}" '
            f'size="{self.size}" spacing="{self.spacing}" language="{self.language}" '
            f'justify={quoteattr(encode("MFString", self.justify))}/>'
        )


@dataclass(frozen=True)
class ExpectedLines:
    major: int
    count: int
    lengths: tuple[float, ...]
    max_extent: float

    def __call__(self, natural, seen):
        lengths = [(self.lengths[i] if i < len(self.lengths) else 0.0)
                   or (natural[i][self.major] if i < len(natural) else 0.0)
                   for i in range(self.count)]
        largest = max(lengths, default=0.0)
        factor = self.max_extent / largest if 0 < self.max_extent < largest else 1.0
        minor = 1 - self.major
        bounds = []
        for i, width in enumerate(lengths):
            line = [0.0, 0.0]
            line[self.major] = width * factor
            line[minor] = seen[i][minor] if i < len(seen) else 0.0
            bounds.append(tuple(line))
        return exact(bounds)


@dataclass(frozen=True)
class ExpectedBlock:
    font: Font

    def __call__(self, lines):
        size = [max((line[axis] for line in lines), default=0.0) for axis in (0, 1)]
        size[1 - self.font.major] += max(0, len(lines) - 1) * self.font.size * self.font.spacing
        return exact(tuple(size))


@dataclass(frozen=True)
class ExpectedOrigin:
    font: Font

    def __call__(self, size, origin):
        corner = []
        for axis, (length, sign, align) in enumerate(zip(size, self.font.direction, self.font.alignment)):
            if axis == 1 and self.font.horizontal and align == "FIRST":
                corner.append(origin[1])  # the baseline-to-upper-edge font metric is unspecified
                continue
            start = -sign * length * justify_offset(align)
            end = start + sign * length
            corner.append(min(start, end) if axis == 0 else max(start, end))
        return exact((*corner, 0.0))


DIMENSIONS = {"origin": "SFVec3f", "lineBounds": "MFVec2f", "textBounds": "SFVec2f"}


class Text(Model):
    node, root = "Text", "Group"
    parts = {"Text": "Text", "Reference": "Text", "Style": "FontStyle", "Alternate": "FontStyle"}
    outputs = {"Text." + field: kind for field, kind in DIMENSIONS.items()}
    stored = {"Reference.lineBounds": "MFVec2f"}
    covers = ("Text.string", "Text.fontStyle", "Text.length", "Text.maxExtent", "Text.solid", *outputs,
              "Style.horizontal", "Style.leftToRight", "Style.topToBottom", "Style.justify",
              "Style.size", "Style.spacing", "Style.language")
    ticks = 11
    feed_ticks = (0,)
    rules = {
        "measure": Rule("15.4.2", "Text reports one size per rendered string."),
        "redraw": Rule("15.4.2", "With default length and maxExtent, first drawing and redrawing "
                       "Text generate origin, lineBounds and textBounds."),
        "length": Rule("15.4.2", "A positive length sets a line's major dimension and zero "
                       "or omitted lengths keep the natural dimension."),
        "max-extent": Rule("15.4.2", "When the longest line exceeds maxExtent, all line "
                           "lengths along the major axis are reduced by the same factor"
                           " (finding TEXT-MAX-EXTENT-SCALE).", "reading"),
        "spacing": Rule("15.4.1", "Adjacent lines advance by size times spacing."),
        "direction": Rule("15.2.2.3", "The major axis is X for horizontal text and Y otherwise, "
                          "with advance signs selected by leftToRight and topToBottom."),
        "block": Rule("15.4.2", "textBounds measures the box enclosing all rendered lines."),
        "origin": Rule("15.4.2", "origin reports the upper-left corner of the text bounds in "
                       "the local text plane."),
        "justify": Rule("15.2.2.3", "Major alignment positions each line and minor alignment "
                        "positions the block using the appropriate direction and axis."),
        "language": Rule("15.2.2.4", "language gives the context of the text, and the layout of a string does "
                         "not follow from it."),
        "sides": Rule("15.4.2", "solid says whether the glyphs show one side or both; the default, "
                      "FALSE, shows both."),
    }

    def configure(self, rng: random.Random) -> None:
        def choose_font():
            justify = ("", "BEGIN", "MIDDLE", "END", "FIRST")
            choice = tuple(rng.choice(justify) for _ in range(rng.randrange(3)))
            return Font(rng.choice((True, False)), rng.choice((True, False)),
                        rng.choice((True, False)), rng.choice((0.5, 1.0, 2.0)),
                        rng.choice((0.0, 0.75, 1.0, 1.5, 2.0)), choice,
                        rng.choice(("", "en", "en-USA", "zho")))

        self.font, self.alternate = choose_font(), choose_font()
        glyph = rng.choice("HOM")
        self.strings = tuple(glyph * (i + 1) for i in range(rng.randint(2, 4)))
        replacement = (*self.strings, self.strings[-1] + glyph)
        self.lengths = ()
        if rng.random() < 0.5:
            self.lengths = tuple(rng.choice((0.75, 1.5, 2.0, 3.5)) for _ in self.strings)
            if rng.random() < 0.5:
                # Leave the last entry absent and use zero where there is room.
                self.lengths = self.lengths[:-1]
                if len(self.lengths) >= 2:
                    self.lengths = (*self.lengths[:-1], 0.0)
        self.solid = rng.choice((None, False, True))
        self.max_extent = rng.choice((0.0, 0.0, 0.0, 0.5, 1.25, 6.0))
        self.sends = [
            Send(2, "Text.set_string", "MFString", replacement),
            act(5, "send {name}_Text.set_fontStyle {name}_Alternate"),
            Send(7, "Text.set_maxExtent", "SFFloat", 0.0),
            Send(9, "Text.set_length", "MFFloat", ()),
        ]

    def xml(self, name: str) -> str:
        lines = quoteattr(encode("MFString", self.strings))
        lengths = quoteattr(encode("MFFloat", self.lengths))
        solid = "" if self.solid is None else f'solid="{encode("SFBool", self.solid)}" '
        return (
            f'<Group DEF="{name}">'
            f'<Shape><Text DEF="{name}_Text" string={lines} length={lengths} '
            f'{solid}maxExtent="{self.max_extent}">{self.font.xml(f"{name}_Style")}</Text></Shape>'
            f'<Shape><Text DEF="{name}_Reference" string={lines}>'
            f'<FontStyle USE="{name}_Style"/></Text></Shape>'
            f'<Switch whichChoice="-1"><Shape><Text>{self.alternate.xml(f"{name}_Alternate")}'
            f'</Text></Shape></Switch>'
            f'<ROUTE fromNode="{name}_Text" fromField="string_changed" '
            f'toNode="{name}_Reference" toField="set_string"/>'
            f'<ROUTE fromNode="{name}_Text" fromField="fontStyle_changed" '
            f'toNode="{name}_Reference" toField="set_fontStyle"/></Group>'
        )

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        texts = self.strings
        font = self.font
        lengths, max_extent = self.lengths, self.max_extent
        solid = bool(self.solid)
        for tick in range(self.clock.ticks):
            redraw = tick == 0
            for send in sends:
                if send.tick != tick:
                    continue
                if send.field == "Text.set_string":
                    texts = send.value
                    redraw = True
                if send.field == "Text.set_maxExtent":
                    max_extent = send.value
                    redraw = True
                if send.field == "Text.set_length":
                    lengths = send.value
                    redraw = True
                if send.type == ACT and "{name}_Text.set_fontStyle" in send.value:
                    font = self.alternate
                    redraw = True
            if tick in self.feed_ticks:
                p.frames[tick] = [FrameCheck("Text", "sides", f"solid {solid}", lambda item,
                                             solid=solid: item.get("solid") is solid)]
            if not redraw:
                continue
            self.measure(p, tick, font, len(texts), lengths, max_extent)
        return p

    def measure(self, p: Prediction, tick: int, font: Font, count: int,
                lengths: tuple, max_extent: float) -> None:
        constrained = max_extent > 0 or any(lengths)
        presence = MAY if constrained else MUST
        line_check = Relative((("Reference.lineBounds", "MFVec2f"), ("Text.lineBounds", "MFVec2f")),
                              ExpectedLines(font.major, count, lengths, max_extent))
        block_check = Relative((("Text.lineBounds", "MFVec2f"),), ExpectedBlock(font))
        origin_check = Relative((("Text.textBounds", "SFVec2f"), ("Text.origin", "SFVec3f")),
                                ExpectedOrigin(font))
        if not constrained:
            p.note("redraw")
        if any(lengths):
            p.note("length")
        if max_extent > 0:
            p.note("max-extent")
        p.emit(tick, "Text.lineBounds", line_check, "measure", presence)
        p.note("spacing")
        if font.language:
            p.note("language")
        p.note("direction")
        p.emit(tick, "Text.textBounds", block_check, "block", presence)
        p.note("justify")
        p.emit(tick, "Text.origin", origin_check, "origin", presence)


MODELS = [Text]
