"""What the MCP adapter tells an agent about watched fields: one line for each
field instead of every change, and what a click set off."""

from __future__ import annotations

from typing import Any

from .client import Client, RpcError, Subscription

ALL_CHANGES = 8      # a field that changed no more often is given change by change
LONG_LIST = 32       # elements a value may have before it is shortened
LONG_TEXT = 500
CLICK_SOURCES = 400  # fields a click watches at most, below the server's maxSelectedFields
CLICK_FIELDS = 24    # fields it reports


def shorten(value: Any) -> Any:
    """`value`, or its length and beginning when it is long."""
    if isinstance(value, list) and len(value) > LONG_LIST:
        return {"length": len(value), "start": [shorten(v) for v in value[:8]]}
    if isinstance(value, str) and len(value) > LONG_TEXT:
        return {"length": len(value), "start": value[:LONG_TEXT]}
    return value


def _numbers(value: Any) -> list | None:
    parts = value if isinstance(value, list) else [value]
    if 0 < len(parts) <= 4 and all(isinstance(p, (int, float)) and not isinstance(p, bool) for p in parts):
        return parts
    return None


def _range(values: list) -> dict:
    """The least and greatest of each component, for numbers and short vectors."""
    rows = [_numbers(v) for v in values]
    if not rows or any(r is None or len(r) != len(rows[0]) for r in rows):
        return {}
    low, high = [min(c) for c in zip(*rows)], [max(c) for c in zip(*rows)]
    one = not isinstance(values[0], list)
    return {"min": low[0] if one else low, "max": high[0] if one else high}


def summary(at: str, changes: list[dict], seconds: float) -> dict:
    """One field's changes: all of them when they are few, else first, last, least and greatest."""
    out: dict = {"at": at, "changes": len(changes)}
    if not changes:
        return out
    seen = [c for c in changes if "value" in c]
    for c in changes:
        if "error" in c:
            out["error"] = c["error"]
    if len(changes) <= ALL_CHANGES:
        out["values"] = [{"time": c["time"], "value": shorten(c["value"])} for c in seen]
    elif seen:
        first, last = seen[0], seen[-1]
        out["first"] = {"time": first["time"], "value": shorten(first["value"])}
        out["last"] = {"time": last["time"], "value": shorten(last["value"])}
        out.update(_range([c["value"] for c in seen]))
        if seconds > 0:
            out["perSecond"] = round(len(changes) / seconds, 1)
    return out


def _spellings(field: str) -> tuple[str, ...]:
    return field, field + "_changed", "set_" + field


def report(sub: Subscription, seconds: float, since: int = 0) -> list[dict]:
    """A summary for each field that `sub` watches, by the address it was asked for with.
    Changes before the tick `since` are left out."""
    fields: dict[tuple, list[dict]] = {}
    for change in sub.drain():
        if change["tick"] >= since:
            fields.setdefault((change["h"], change["field"]), []).append(change)
    out = []
    for start in sub.initial:
        name = start["at"].partition("#")[2]
        key = next((k for k in fields if k[0] == start["h"] and name in _spellings(k[1])), None)
        line = summary(start["at"], fields.get(key, []), seconds)
        if "value" in start:
            line["before"] = shorten(start["value"])
        elif "error" in start and not line["changes"]:
            line["error"] = start["error"]
        out.append(line)
    if sub.lost:
        gone = {entry.get("at"): entry["reason"] for entry in sub.lost}
        for line in out:
            if line["at"] in gone:
                line["ended"] = gone[line["at"]]
    if sub.overflows or sub.dropped:
        out.append({"note": "some changes came too fast and are missing here"})
    return out


class ClickEffects:
    """Watches the fields that the scene's ROUTEs start from, so that afterwards those a
    click reached can be told from the rest."""

    def __init__(self, client: Client):
        self.client = client
        self.routes: list[dict] = []
        self.sub: Subscription | None = None
        self.partial = False
        session = client.session or {}
        if session.get("role") not in ("editor", "admin") or "events.subscribe" not in session.get("granted", ()):
            return
        self.routes = client.routes()
        sources = list(dict.fromkeys(f"${r['from']['h']}#{r['from']['field']}" for r in self.routes))
        room = min(CLICK_SOURCES, session.get("limits", {}).get("maxSelectedFields", CLICK_SOURCES) // 2)
        self.partial = len(sources) > room
        sources = sources[:room]
        for _ in range(8):  # a source that cannot be watched is left out
            if not sources:
                return
            try:
                self.sub = client.subscribe(sources)
                return
            except RpcError as e:
                index = e.data.get("select")
                if not isinstance(index, int) or index >= len(sources):
                    return
                self.partial = True
                del sources[index]

    def report(self, click: dict, since: int, seconds: float) -> dict:
        """The changes downstream of the sensors that took the press."""
        if self.sub is None:
            return {}
        reached = {s["h"] for s in click.get("sensors", [])}
        grew = True
        while grew:
            more = {r["to"]["h"] for r in self.routes if r["from"]["h"] in reached} - reached
            reached |= more
            grew = bool(more)
        fields: dict[tuple, list[dict]] = {}
        for change in self.sub.drain():
            if change["tick"] >= since and change["h"] in reached:
                fields.setdefault((change["h"], change["field"]), []).append(change)
        names: dict[str, str] = {}
        out = []
        for (handle, field), changes in list(fields.items())[:CLICK_FIELDS]:
            if handle not in names:
                try:
                    names[handle] = self.client.describe(f"${handle}#{field}").get("path") or f"${handle}"
                except RpcError:
                    names[handle] = f"${handle}"
            out.append(summary(f"{names[handle]}#{field}", changes, seconds))
        result: dict = {"effects": out}
        if self.partial or len(fields) > CLICK_FIELDS:
            result["note"] = "the scene has more ROUTEs than are listed here; name fields in watch"
        return result

    def close(self) -> None:
        if self.sub is not None:
            self.sub.close()
            self.sub = None
