#!/usr/bin/env python3
"""Delete the CI cache entries on main that a newer entry replaces.

Every main run saves its caches under a new key (`ccache-<job>-<commit>`,
`fuzz-corpus-<run>`), and jobs restore the newest key with their prefix. The
store holds 10 GB, so without this a few merges evict the caches that only the
scheduled runs save.
"""

import json
import os
import re
import subprocess
import sys

KEY = re.compile(r"((?:ccache-.+|fuzz-corpus)-)(?:[0-9a-f]{40}|\d+)")


def superseded(caches):
    """The entries, given newest first, whose prefix an earlier entry has."""
    seen, old = set(), []
    for cache in caches:
        match = KEY.fullmatch(cache["key"])
        if match and match[1] in seen:
            old.append(cache)
        elif match:
            seen.add(match[1])
    return old


def gh(*args):
    return subprocess.run(["gh", "api", *args], capture_output=True, text=True)


def main():
    base = f"repos/{os.environ['GITHUB_REPOSITORY']}/actions/caches"
    caches = []
    for page in range(1, 11):
        reply = gh(f"{base}?ref={os.environ['GITHUB_REF']}&sort=created_at&direction=desc&per_page=100&page={page}")
        if reply.returncode:
            sys.exit(reply.stderr)
        found = json.loads(reply.stdout)["actions_caches"]
        caches += found
        if len(found) < 100:
            break
    old = superseded(caches)
    for cache in old:
        # Another run may have deleted it already.
        reply = gh("-X", "DELETE", f"{base}/{cache['id']}")
        print(f"deleted {cache['key']}" if reply.returncode == 0 else f"kept {cache['key']}: {reply.stderr.strip()}")
    gone = {cache["id"] for cache in old}
    for cache in caches:
        if cache["id"] not in gone:
            print(f"{cache['size_in_bytes'] / 1e6:8.0f} MB  {cache['key']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
