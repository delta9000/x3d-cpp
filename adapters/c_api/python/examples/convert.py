"""Validate a scene or model and write it in another format, chosen by the output suffix.

    python convert.py world.x3d world.json
    python convert.py model.gltf model.x3d
    python convert.py world.x3d world.glb
"""
from pathlib import Path
import sys

from x3d_c import Library, X3DError

ENCODINGS = {".x3d": "xml", ".x3dv": "classic", ".json": "json", ".x3dj": "json"}
MODELS = {".gltf", ".glb", ".bvh", ".spz", ".ply"}


def convert(source: Path, target: Path) -> None:
    library = Library()
    if source.suffix in MODELS:
        # A model's textures would land beside the output; keep their urls only.
        document = library.import_file(source, no_textures=True)
    else:
        document = library.read_file(source)
    with document as doc:
        for problem in doc.warnings + doc.validate():
            print(f"{source.name}: {problem.message}")
        if target.suffix == ".glb":
            # GLB is the scene as it runs, so the document opens as a session.
            with doc.open() as scene:
                scene.tick(0)
                scene.snapshot()
                target.write_bytes(scene.write_glb())
        else:
            target.write_bytes(doc.write(ENCODINGS[target.suffix]))
    print(f"wrote {target.name}, {target.stat().st_size} bytes")


if __name__ == "__main__":
    if len(sys.argv) != 3 or Path(sys.argv[2]).suffix not in {*ENCODINGS, ".glb"}:
        sys.exit(__doc__)
    try:
        convert(Path(sys.argv[1]), Path(sys.argv[2]))
    except X3DError as error:
        sys.exit(f"cannot convert {sys.argv[1]}: {error}")
