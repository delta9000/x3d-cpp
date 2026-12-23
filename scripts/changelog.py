#!/usr/bin/env python3
"""Move the entries of changelog.d/ into CHANGELOG.md's [Unreleased] section.

  changelog.py fold    before a release: insert the entries, delete the files
  changelog.py check   parse every file

An entry file holds `### Added`-style headings with their bullets below.
"""

import pathlib
import re
import sys

REPO = pathlib.Path(__file__).resolve().parent.parent
SECTIONS = ("Added", "Changed", "Deprecated", "Removed", "Fixed", "Security")


def parse(text):
    """Section name -> its text."""
    head, *rest = re.split(r"^### (.*)\n", text, flags=re.M)
    if head.strip() or not rest:
        raise ValueError("an entry starts with a heading such as `### Fixed`")
    entries = {}
    for name, body in zip(rest[::2], rest[1::2]):
        if name not in SECTIONS or name in entries:
            raise ValueError(f"`### {name}`: use each of {', '.join(SECTIONS)} at most once")
        if not body.strip().startswith("- "):
            raise ValueError(f"`### {name}` needs a bullet list")
        entries[name] = body.strip("\n")
    return entries


def fold(changelog, entries):
    """The changelog with each parsed entry at the top of its [Unreleased] section."""
    for sections in entries:
        for name, body in sections.items():
            start = changelog.index("## [Unreleased]\n") + len("## [Unreleased]\n")
            following = re.search(r"^## ", changelog[start:], re.M)
            end = start + following.start() if following else len(changelog)
            heading = re.search(rf"^### {name}\n\n?", changelog[start:end], re.M)
            if heading:
                at = start + heading.end()
                gap = "\n" if changelog[at:].startswith("#") else ""
                changelog = f"{changelog[:at]}{body}\n{gap}{changelog[at:]}"
            else:
                changelog = f"{changelog[:end].rstrip()}\n\n### {name}\n\n{body}\n\n{changelog[end:]}"
    return changelog.rstrip("\n") + "\n"


def main(argv):
    if argv not in (["fold"], ["check"]):
        sys.exit(__doc__)
    files = sorted((REPO / "changelog.d").glob("*.md"))
    entries = []
    for path in files:
        try:
            entries.append(parse(path.read_text(encoding="utf-8")))
        except ValueError as error:
            sys.exit(f"{path}: {error}")
    if argv == ["fold"]:
        changelog = REPO / "CHANGELOG.md"
        changelog.write_text(fold(changelog.read_text(encoding="utf-8"), entries), encoding="utf-8")
        for path in files:
            path.unlink()


if __name__ == "__main__":
    main(sys.argv[1:])
