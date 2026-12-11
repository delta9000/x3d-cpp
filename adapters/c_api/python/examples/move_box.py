"""Move a box one frame and inspect what changed in the render feed."""
from x3d_c import Library

world = """<X3D profile="Interchange" version="4.0"><Scene>
  <Transform DEF="Mover"><Shape><Box/></Shape></Transform>
</Scene></X3D>"""

with Library().load_string(world) as scene:
    # Start the host's placement list from the full snapshot.
    print("Initial box IDs", scene.snapshot().added)

    # Writes enter the event cascade at the next host-supplied time.
    scene.set_field("Mover", "translation", (2, 0, 0))
    scene.tick(1 / 60)

    # Update just the placements whose transforms changed.
    print("Moved box IDs", scene.delta().updated_transform)
    print("Translation", scene.get_field("Mover", "translation"))
