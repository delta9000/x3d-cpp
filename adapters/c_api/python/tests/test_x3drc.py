"""Drive two live C sessions over loopback, reading back through both APIs."""
from concurrent.futures import ThreadPoolExecutor
import ctypes as C
import json
import os
from pathlib import Path
import secrets
import socket
import sys
import tempfile
import time
import unittest

ADAPTERS = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ADAPTERS / "c_api/python"))
sys.path.insert(0, str(ADAPTERS / "x3drc/python"))
from x3d_c import Library
from x3d_c.abi import x3d_tick_timings
from x3drc.client import Client, RpcError

WORLD = """<X3D profile="Full" version="4.0"><Scene>
  <Transform DEF="Mover"><Shape><Box/></Shape></Transform></Scene></X3D>"""


class RemoteTests(unittest.TestCase):
    def clients(self, pa, pb, token):
        def connect(port):
            return Client.websocket(f"ws://127.0.0.1:{port}/x3drc", hello=False)

        with connect(pa) as bad:
            with self.assertRaises(RpcError) as error:
                bad.hello(token="invalid")
            self.assertEqual(error.exception.kind, "auth_failed")
        with connect(pa) as a, connect(pb) as b:
            for client, x in [(a, 3), (b, -7)]:
                client.hello(token=token)
                result = client.submit([{"op": "set", "at": "Mover#translation",
                                         "value": [x, 0, 0]}]).wait()
                self.assertEqual(result["state"], "processed")
                self.assertEqual(result["ops"], ["applied"])
            for client, x in [(a, 3), (b, -7)]:
                field, = client.read(["Mover#translation"])["fields"]
                self.assertEqual(field["value"], [x, 0, 0])

    def test_live_sessions(self):
        native = LIB.native
        listen = native.x3d_session_x3drc_listen
        disconnect = native.x3d_session_x3drc_disconnect
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "policy.json")
            token = secrets.token_urlsafe(24)
            path.touch(mode=0o600)
            path.write_text(json.dumps({"tokens": {token: "admin"}}))
            with LIB.load_string(WORLD) as a, LIB.load_string(WORLD) as b:
                pa, pb = C.c_uint16(), C.c_uint16()
                for scene, port in [(a, pa), (b, pb)]:
                    scene.tick(0)
                    self.assertEqual(listen(scene.handle, os.fsencode(path), C.byref(port)), 0)
                    self.assertGreater(port.value, 0)
                self.assertNotEqual(pa.value, pb.value)
                # A failed replacement leaves the first listener serving its world.
                for invalid in ["{}", "{", '{"tokens":{"":"admin"}}']:
                    path.write_text(invalid)
                    failed = C.c_uint16(1)
                    self.assertNotEqual(listen(a.handle, os.fsencode(path), C.byref(failed)), 0)
                    self.assertEqual(failed.value, 0)

                with ThreadPoolExecutor(1) as pool:
                    clients = pool.submit(self.clients, pa.value, pb.value, token)
                    start = time.monotonic()
                    elapsed = 0
                    measured = 0
                    while not clients.done():
                        elapsed = time.monotonic() - start
                        self.assertLess(elapsed, 20)
                        a.tick(elapsed)
                        timings = x3d_tick_timings()
                        self.assertEqual(native.x3d_session_tick_timed(b.handle, elapsed, timings, C.sizeof(timings)), 0)
                        measured += sum(getattr(timings, name) for name, _ in timings._fields_)
                        time.sleep(0.003)
                    clients.result()
                self.assertGreater(measured, 0)
                self.assertEqual(a.get_field("Mover", "translation")[0], 3)
                self.assertEqual(b.get_field("Mover", "translation")[0], -7)
                self.assertEqual(disconnect(a.handle), 0)
                self.assertEqual(disconnect(a.handle), 0)
                a.set_field("Mover", "translation", (5, 0, 0))
                a.tick(elapsed + 1)
                self.assertEqual(a.get_field("Mover", "translation")[0], 5)
                # Destroy b while still listening.
            for port in (pa, pb):
                with self.assertRaises(ConnectionRefusedError):
                    # Windows tries a closed port for two seconds.
                    socket.create_connection(("127.0.0.1", port.value), timeout=20).close()


if __name__ == "__main__":
    LIB = Library(sys.argv.pop(1))
    unittest.main()
