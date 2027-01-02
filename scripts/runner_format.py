"""The version of the format that x3d_scene_run and the scripts driving it share.

What it covers and when it changes: docs/wiki/reference/scene-suite.md, section
Runner format version. tools/scene_run_detail.hpp declares the same number.
"""

FORMAT = 1


def check(reply: dict) -> None:
    """Stop the run unless the runner's reply is in the format these scripts read.

    A reply that declares no format is in format 1, the one runners used before
    the number was added."""
    got = reply.get("format", 1)
    if type(got) is not int or got != FORMAT:
        raise SystemExit(f"error: the runner speaks runner format {got!r} and these scripts "
                         f"speak {FORMAT}; docs/wiki/reference/scene-suite.md lists the changes")
