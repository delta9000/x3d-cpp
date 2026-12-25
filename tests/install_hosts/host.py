"""The Python host: `x3d_c`, installed by pip, on the library X3D_C_LIBRARY names."""
from pathlib import Path
import sys

from x3d_c import Library, ResourceKind, Status, X3DError

world = Path(sys.argv[1])


def serve(url, kind):
    return (world / url.rsplit("/", 1)[-1]).read_bytes() if kind == ResourceKind.INLINE else None


library = Library()
info = library.build_info
print(f"abi {info.abi_major}.{info.abi_minor}")
with library.load_string((world / "world.x3d").read_bytes(), resolver=serve, session={"scripts": 1}) as scene:
    scene.tick(0)
    scene.tick(1)
    scene.snapshot()
    for item in scene.item_order():
        x, y, z = scene.item_transform(item)[12:15]
        print(f"{scene.item_mesh(item).vertex_count} vertices at {x:.2f} {y:.2f} {z:.2f}")
try:
    library.load_string("<X3D")
except X3DError as error:
    if error.status == Status.PARSE and error.message:
        print("broken world refused")
