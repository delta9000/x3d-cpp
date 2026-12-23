#!/usr/bin/env python3
"""Scene relations: rewrite each suite scene in a way the standard says cannot
change its behaviour, run both, and compare everything a host observes.

  scene_relations.py check --runner BIN --x3d BIN [paths] [--relations a,b]
  scene_relations.py list

Relations and rules: docs/wiki/reference/scene-suite.md, section Relations.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import copy
import dataclasses
import json
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from collections.abc import Callable
from contextlib import ExitStack
from pathlib import Path
from queue import SimpleQueue

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from scripts import scene_suite as suite

# Seconds added to the clock by the `shift` relation: a power of two, so that
# the tick times keep 40 fractional bits.
SHIFT = 4096.0

# SFTime fields that hold a time of day. Every other SFTime field is a length
# of time and does not move with the clock.
ABSOLUTE = frozenset({
    "bindTime", "collideTime", "cycleCompleteTime", "cycleTime", "detonateTime", "enterTime", "exitTime", "firedTime",
    "loadTime", "pauseTime", "resumeTime", "startTime", "stopTime", "set_startTime",
    "set_triggerTime", "time", "timestamp", "touchTime", "triggerTime",
})
# The authored ones: a time-dependent node's schedule.
SCHEDULE = ("startTime", "stopTime", "pauseTime", "resumeTime")

# Statements and nodes that stay direct children of <Scene>.
ROOT_ONLY = frozenset({"ROUTE", "ProtoDeclare", "ExternProtoDeclare", "IMPORT", "EXPORT",
                       "LayerSet", "component", "unit", "meta"})


class NotApplicable(Exception):
    """The relation does not hold for this scene by construction."""


class Unbuilt(Exception):
    """The runner lacks a backend the scene needs."""


@dataclasses.dataclass
class Variant:
    text: str | None = None                  # the rewritten scene, as XML
    convert: str | None = None               # or: an encoding the x3d tool writes
    case: suite.Case | None = None           # a changed run (clock, inputs)
    restore: Callable[[dict], dict] = lambda result: result


@dataclasses.dataclass
class Relation:
    name: str
    clause: str
    text: str
    make: Callable[[suite.Case, str], Variant]


# ---------------------------------------------------------------- object model


def time_fields() -> dict[str, dict[str, str]]:
    """Node type -> its SFTime and MFTime fields, as the bindings have them."""
    src_dir = str(suite.REPO / "src")
    if src_dir not in sys.path:
        sys.path.insert(0, src_dir)
    from x3d_cpp_gen.conformance.errata import ERRATA, FIELD_ADDITIONS

    uom = suite.REPO / "src" / "x3d_cpp_gen" / "data" / "X3dUnifiedObjectModel-4.1.xml"
    root = ET.parse(uom).getroot()
    out: dict[str, dict[str, str]] = {}
    for tag in ("ConcreteNode", "AbstractNodeType", "AbstractObjectType"):
        for node_el in root.iter(tag):
            name = node_el.attrib.get("name", "")
            fields = {
                f.attrib["name"]: f.attrib["type"]
                for f in node_el.findall("./InterfaceDefinition/field")
                if f.attrib.get("type") in ("SFTime", "MFTime")
            }
            if fields:
                out[name] = fields
    for item in FIELD_ADDITIONS:
        if item.get("version") == "4.1" and item.get("type") in ("SFTime", "MFTime"):
            for n in item["nodes"]:
                out.setdefault(n, {})[item["field"]] = item["type"]
    for item in ERRATA:
        if item.get("version") == "4.1" and item.get("attr") == "type":
            for n in item["nodes"]:
                if n in out and out[n].get(item["field"]) == item["from"]:
                    if item["to"] in ("SFTime", "MFTime"):
                        out[n][item["field"]] = item["to"]
                    else:
                        out[n].pop(item["field"], None)
                        if not out[n]:
                            del out[n]
    return out


TIME_FIELDS = time_fields()


def parse(text: str) -> ET.Element:
    return ET.fromstring(text)


def serialize(root: ET.Element) -> str:
    return '<?xml version="1.0" encoding="UTF-8"?>\n' + ET.tostring(root, encoding="unicode")


# ---------------------------------------------------------------- relations


def encoding(fmt: str) -> Callable[[suite.Case, str], Variant]:
    return lambda case, text: Variant(convert=fmt)


def rename(case: suite.Case, text: str) -> Variant:
    """Every DEF name replaced, in an order that reverses how the names sort."""
    root = parse(text)
    names = sorted({el.get("DEF") for el in root.iter() if el.get("DEF")}
                   | {el.get("AS") for el in root.iter("IMPORT") if el.get("AS")}
                   | {el.get("importedDEF") for el in root.iter("IMPORT") if not el.get("AS")})
    if not names:
        raise NotApplicable("no DEF name")
    # A name the scene also spells elsewhere (a Script body, an Anchor url, a
    # proto field) keeps its spelling.
    elsewhere = []
    for el in root.iter():
        elsewhere.append(el.text or "")
        elsewhere += [v for k, v in el.attrib.items()
                      if k not in ("DEF", "USE", "fromNode", "toNode", "inlineDEF", "localDEF",
                                   "AS", "importedDEF")]
    spelled = "\n".join(elsewhere)
    movable = [n for n in names if not re.search(rf"(?<![\w-]){re.escape(n)}(?![\w-])", spelled)]
    if not movable:
        raise NotApplicable("every DEF name is also spelled in a string or a script")
    new = {old: f"q{len(movable) - i:03d}x{i:03d}" for i, old in enumerate(movable)}
    back = {v: k for k, v in new.items()}
    for el in root.iter():
        for key in ("DEF", "USE", "fromNode", "toNode", "inlineDEF", "localDEF"):
            if el.get(key) in new:
                if el.tag == "EXPORT" and key == "localDEF" and not el.get("AS"):
                    el.set("AS", el.get(key))        # the exported name stays
                el.set(key, new[el.get(key)])
        if el.tag == "IMPORT":
            local = el.get("AS") or el.get("importedDEF")
            if local in new:
                el.set("AS", new[local])

    def ref(name: str) -> str:
        node, dot, rest = name.partition(".")
        return new.get(node, node) + dot + rest

    doc = copy.deepcopy(case.doc)
    for inp in doc.get("inputs") or []:
        if "send" in inp:
            inp["send"] = ref(inp["send"])
            if isinstance(inp.get("value"), str):      # a node field takes DEF names
                inp["value"] = re.sub(r'"(?:[^"\\]|\\.)*"|[^\s,]+',
                                      lambda m: new.get(m.group(0), m.group(0)), inp["value"])

    spelling = re.compile("|".join(map(re.escape, back)))

    def restore(result: dict) -> dict:
        # The new names are spelled nowhere else, so every occurrence in the
        # trace (changed fields, deliveries, feed items) is one of them.
        return json.loads(spelling.sub(lambda m: json.dumps(back[m.group(0)])[1:-1],
                                       json.dumps(result)))

    return Variant(text=serialize(root), case=dataclasses.replace(case, doc=doc), restore=restore)


def wrap(case: suite.Case, text: str) -> Variant:
    """Each run of root nodes moved under a grouping node with default fields."""
    root = parse(text)
    scene = root.find("Scene")
    if scene is None:
        raise NotApplicable("no Scene element")
    # The trace calls a node without a DEF "<Type>#<index>", so the wrapper is
    # of a type the scene has no unnamed node of: no other name moves.
    unnamed = {el.tag for el in root.iter() if "DEF" not in el.attrib}
    kind = next((t for t in ("Transform", "Group") if t not in unnamed), None)
    if kind is None:
        raise NotApplicable("has unnamed Transform and Group nodes, whose trace names would move")
    group, wrapped = None, 0
    for child in list(scene):
        if child.tag in ROOT_ONLY or child.tag.startswith("Metadata"):
            group = None
            continue
        if group is None:
            group = ET.Element(kind)
            scene.insert(list(scene).index(child), group)
        scene.remove(child)
        group.append(child)
        wrapped += 1
    if not wrapped:
        raise NotApplicable("no root node to wrap")
    if "rootNodes" in text:
        raise NotApplicable("a Script works on the root nodes")
    own = re.compile(rf"{kind}#\d+\.")

    def restore(result: dict) -> dict:
        # The wrapper's own fields are new to the trace: its children list
        # changes where the scene's root list, which is no field, did.
        for tick in result["ticks"]:
            for key in ("events", "changes"):
                tick[key] = [c for c in tick.get(key, []) if not own.match(c[0])]
        return result

    return Variant(text=serialize(root), restore=restore)


# Elements that are statements or parts of one, not nodes.
STATEMENTS = frozenset({"X3D", "head", "meta", "component", "unit", "Scene", "ROUTE", "IMPORT",
                        "EXPORT", "ProtoDeclare", "ProtoInterface", "ProtoBody",
                        "ExternProtoDeclare", "ProtoInstance", "field", "fieldValue", "IS",
                        "connect"})


def attributes(case: suite.Case, text: str) -> Variant:
    """Every element's attributes written in the reverse order."""
    root = parse(text)
    for el in root.iter():
        items = list(el.attrib.items())
        el.attrib.clear()
        el.attrib.update(reversed(items))
    return Variant(text=serialize(root))


def routes(case: suite.Case, text: str) -> Variant:
    """The ROUTE statements of each scope in the reverse order."""
    root = parse(text)
    moved = 0
    for parent in root.iter():
        slots = [i for i, child in enumerate(parent) if child.tag == "ROUTE"]
        found = [parent[i] for i in slots]
        if len(found) < 2:
            continue
        for i, route in zip(slots, reversed(found)):
            parent[i] = route
        moved += 1
    if not moved:
        raise NotApplicable("no scope with two ROUTE statements")
    return Variant(text=serialize(root))


def metadata(case: suite.Case, text: str) -> Variant:
    """A MetadataString added, as the first child, to every node that has none."""
    root = parse(text)
    if any(el.tag == "MetadataString" and "DEF" not in el.attrib for el in root.iter()):
        raise NotApplicable("has an unnamed MetadataString, whose trace name would move")
    scene = root.find("Scene")
    nodes = [el for el in (scene.iter() if scene is not None else [])
             if el.tag not in STATEMENTS and "USE" not in el.attrib
             and not el.tag.startswith("Metadata")
             and not any(child.get("containerField", "metadata") == "metadata"
                         and child.tag.startswith("Metadata") for child in el)]
    if not nodes:
        raise NotApplicable("no node to annotate")
    for el in nodes:
        el.insert(0, ET.Element("MetadataString", {"containerField": "metadata",
                                                   "name": "note", "value": '"added"'}))
    return Variant(text=serialize(root))


def shift(case: suite.Case, text: str) -> Variant:
    """The clock and every authored time of day moved SHIFT seconds later."""
    root = parse(text)
    if root.find(".//Script") is not None:
        raise NotApplicable("has a Script, which can publish the clock in a field of any type")
    for el in root.iter("field"):
        if el.get("type") in ("SFTime", "MFTime"):
            raise NotApplicable("declares an SFTime field whose meaning the scene decides")
    types = {el.get("DEF"): el.tag for el in root.iter() if el.get("DEF")}
    for route in root.iter("ROUTE"):
        source = route.get("fromField", "").removesuffix("_changed")
        target = route.get("toField", "").removeprefix("set_")
        if (source in ABSOLUTE and source in TIME_FIELDS.get(types.get(route.get("fromNode")), {})
                and target not in ABSOLUTE):
            raise NotApplicable(f"routes the time of day {source} into {target}, a length of time")
    for el in root.iter():
        for name in SCHEDULE:
            if name in TIME_FIELDS.get(el.tag, {}) and "USE" not in el.attrib:
                el.set(name, repr(float(el.get(name, "0")) + SHIFT))
    doc = copy.deepcopy(case.doc)
    doc["run"]["t0"] = float(doc["run"].get("t0", 0)) + SHIFT

    def kind(name: str) -> str | None:
        node, _, fld = name.partition(".")
        fields = TIME_FIELDS.get(case.defs.get(node, ""), {})
        for spelling in (fld, fld.removeprefix("set_").removesuffix("_changed")):
            if spelling in ABSOLUTE and spelling in fields:
                return spelling
        return None

    for inp in doc.get("inputs") or []:
        if "send" in inp and kind(inp["send"]):
            inp["value"] = " ".join(repr(float(v) + SHIFT) for v in str(inp["value"]).split())

    def earlier(value: str) -> str:
        return " ".join(f"{float(v) - SHIFT:.9g}" if v not in ("-1",) else v
                        for v in value.replace(",", " ").split())

    def restore(result: dict) -> dict:
        # Time outputs start at -1 (§5.3.15), so a first send of the start
        # time is a change in both runs. One exception: the read binds the
        # default bindables and stamps bindTime with the clock before the
        # first tick, which is 0 in both runs (§23.3.1 case 1). The original
        # run's first-tick bindTime of 0 is then no change; the shifted run's
        # is, so that entry is dropped.
        start = float(case.doc["run"].get("t0", 0))
        for i, tick in enumerate(result["ticks"]):
            changes = []
            for name, value in tick["changes"]:
                if kind(name):
                    value = earlier(value)
                    if (i == 0 and name.endswith(".bindTime") and start == 0
                            and float(value) == 0):
                        continue
                changes.append([name, value])
            tick["changes"] = changes
            tick["events"] = [[name, earlier(value) if kind(name) else value]
                              for name, value in tick.get("events", [])]
        return result

    return Variant(text=serialize(root), case=dataclasses.replace(case, doc=doc), restore=restore)


RELATIONS = {r.name: r for r in (
    Relation("xml", "ISO/IEC 19776-1", "The scene written by the XML writer reads back as the "
             "same scene.", encoding("xml")),
    Relation("classic", "ISO/IEC 19776-2", "The scene written in the ClassicVRML encoding is "
             "the same scene.", encoding("vrml")),
    Relation("json", "ISO/IEC 19776-5", "The scene written in the JSON encoding is the same "
             "scene.", encoding("json")),
    Relation("rename", "4.4.3", "A DEF name only identifies a node: other names, sorting in "
             "another order, give the same behaviour.", rename),
    Relation("wrap", "10.4.1, 10.4.4", "A Group, or a Transform with default fields, changes "
             "nothing below it.", wrap),
    Relation("attributes", "XML 1.0, 3.1", "The order in which an element's "
             "attributes are written carries no meaning.", attributes),
    Relation("routes", "4.4.8.2", "The order in which ROUTE statements are written carries no "
             "meaning.", routes),
    Relation("metadata", "7.2.4", "A metadata node annotates its parent and changes nothing "
             "about it.", metadata),
    Relation("shift", "8.2.2", "Behaviour depends on time passed, not on the clock's origin: the "
             "clock and every authored time moved 4096 s later gives the same events 4096 s "
             "later.", shift),
)}

SUFFIX = {"xml": ".x3d", "vrml": ".x3dv", "json": ".json"}


# ---------------------------------------------------------------- running


def observe(case: suite.Case, runner: str | suite.BatchRunner, scene: Path | None = None) -> dict:
    return suite.run(case, runner, watch=None, scene=scene)


def observed(result: dict) -> dict:
    """What a host sees of a run: every delivery, field change, render delta and feed."""
    return {
        "routes": result["routes"],
        "ticks": [{"t": t["t"], "events": t.get("events", []), "changes": t["changes"],
                   "delta": t["delta"]}
                  for t in result["ticks"] if t.get("events") or t["changes"] or any(t["delta"])],
        "feeds": result["feeds"],
    }


def check(case: suite.Case, relation: Relation, runner: str | suite.BatchRunner, x3d: str,
          base: dict, scratch: Path) -> str | None:
    """None when the relation holds, else the first place the behaviour differs."""
    text = case.scene.read_text()
    variant = relation.make(case, text)
    suffix = SUFFIX.get(variant.convert or "", ".x3d")
    # A scene can occur more than once when command-line paths overlap.
    with suite.scratch_scene_path(scratch, f"{case.scene.stem}.{relation.name}", suffix) as tmp:
        if variant.convert:
            proc = subprocess.run([x3d, "convert", str(case.scene), "-o", str(tmp),
                                   "-f", variant.convert], capture_output=True, text=True,
                                  timeout=120, check=False)
            if proc.returncode != 0:
                return f"the writer failed: {(proc.stderr or proc.stdout).strip()[:300]}"
        else:
            tmp.write_text(variant.text)
        try:
            result = observe(variant.case or case, runner, tmp)
        except suite.SceneError as e:
            return str(e)[:400]
    return suite.differs(observed(base), observed(variant.restore(result)))


def check_scene(case: suite.Case, relations: list[Relation], runner: str | suite.BatchRunner, x3d: str,
                *, scratch: Path | None = None) -> dict[str, str | None]:
    """Per relation: None (holds), "n/a: reason", or the difference."""
    base = observe(case, runner)
    missing = [n for n in case.doc.get("requires", [])
               if not base[{"script": "scriptEngine", "physics": "physics"}[n]]]
    if missing:
        raise Unbuilt(f"the runner was built without {', '.join(missing)}")
    out: dict[str, str | None] = {}
    with ExitStack() as resources:
        if scratch is None:
            scratch = resources.enter_context(suite.scratch_scene_dirs([case]))[case.scene.parent]
        for relation in relations:
            try:
                out[relation.name] = check(case, relation, runner, x3d, base, scratch)
            except NotApplicable as e:
                out[relation.name] = f"n/a: {e}"
    return out


def cmd_check(args) -> int:
    cases, bad = suite.load_all(args.paths)
    relations = [RELATIONS[n] for n in (args.relations.split(",") if args.relations
                                        else RELATIONS)]
    held = {r.name: 0 for r in relations}
    skipped = {r.name: 0 for r in relations}
    failed: dict[str, list[tuple[str, str]]] = {r.name: [] for r in relations}
    errors = bad

    unbuilt = 0
    runners: SimpleQueue[suite.BatchRunner] = SimpleQueue()

    def one(case):
        runner = runners.get()
        try:
            return case, check_scene(case, relations, runner, args.x3d,
                                     scratch=scratch[case.scene.parent]), None
        except (suite.SceneError, Unbuilt) as e:
            return case, None, e
        finally:
            runners.put(runner)

    with ExitStack() as resources, concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        scratch = resources.enter_context(suite.scratch_scene_dirs(cases))
        for _ in range(min(args.jobs, len(cases))):
            runners.put(resources.enter_context(suite.BatchRunner(args.runner)))
        for case, found, error in pool.map(one, cases):
            if isinstance(error, Unbuilt):
                unbuilt += 1
                print(f"SKIP  {case.name}: {error}")
                continue
            if error:
                errors += 1
                print(f"ERROR {case.name}: {error}")
                continue
            for name, outcome in found.items():
                if outcome is None:
                    held[name] += 1
                elif outcome.startswith("n/a: "):
                    skipped[name] += 1
                    if args.verbose:
                        print(f"n/a   {name:10} {case.name}: {outcome[5:]}")
                else:
                    failed[name].append((case.name, outcome))
                    print(f"FAIL  {name:10} {case.name}: {outcome}")
    for r in relations:
        print(f"{r.name:10} holds in {held[r.name]} scenes, differs in {len(failed[r.name])}, "
              f"does not apply to {skipped[r.name]}")
    if unbuilt:
        print(f"{unbuilt} scenes skipped")
    return 1 if errors or any(failed.values()) else 0


def cmd_list(args) -> int:
    for r in RELATIONS.values():
        print(f"{r.name:10} §{r.clause}: {r.text}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    chk = sub.add_parser("check")
    chk.add_argument("paths", nargs="*")
    chk.add_argument("--runner", required=True)
    chk.add_argument("--x3d", required=True)
    chk.add_argument("--relations")
    chk.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 1))
    chk.add_argument("-v", "--verbose", action="store_true")
    chk.set_defaults(fn=cmd_check)
    lst = sub.add_parser("list")
    lst.set_defaults(fn=cmd_list)
    args = ap.parse_args()
    return args.fn(args)


if __name__ == "__main__":
    sys.exit(main())
