"""Writer with a submission that is already finished when submit() returns.

A fast server can send a submission's terminal update.status before its
update.submit response; submit() then replays it, and the Writer's done
callback runs inside its own flush.
"""

from __future__ import annotations

import threading
import unittest

from x3drc.client import Submission, Writer


class InstantClient:
    """submit() returns a Submission that has already been processed."""

    closed = False

    def __init__(self):
        self.count = 0

    def submit(self, ops):
        self.count += 1
        sub = Submission(self, f"s-{self.count}")
        sub._update({"submission": sub.id, "state": "processed"})
        return sub


class WriterWithFinishedSubmissions(unittest.TestCase):
    def test_write_does_not_deadlock(self):
        w = Writer(InstantClient())
        t = threading.Thread(target=lambda: [w.write("A#translation", [i, 0, 0]) for i in range(5)], daemon=True)
        t.start()
        t.join(5)
        self.assertFalse(t.is_alive(), "Writer.write deadlocked on a finished submission")
        w.wait_idle()
        self.assertTrue(w.results)


if __name__ == "__main__":
    unittest.main()
