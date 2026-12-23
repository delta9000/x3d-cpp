"""Point at a sensor, click it and hear the events."""
from x3d_c import Library, abi

DOOR = """<X3D profile="Immersive" version="4.0"><Scene>
  <Group>
    <TouchSensor DEF="Handle" description="Open the door"/>
    <Transform DEF="Door"><Shape><Box size="2 4 0.2"/></Shape></Transform>
  </Group>
</Scene></X3D>"""

session = {"interaction": abi.X3D_INTERACTION_SENSORS}
with Library().load_string(DOOR, session=session) as scene:
    def opened(time):
        print(f"touched at {time} s")
        # A write from a listener is delivered by the next tick.
        scene.set_field("Door", "rotation", (0, 1, 0, 1.57))

    scene.listen("Handle", "touchTime", opened)
    scene.listen("Handle", "isOver", lambda over: print("pointer over the door:", over))

    eye, forward = (0, 0, 10), (0, 0, -1)
    scene.tick(0)
    for time, button in ((1, False), (2, True), (3, False), (4, False)):
        scene.set_pointer(eye, forward, button=button)
        scene.tick(time)
    print("door rotation:", [round(v, 2) for v in scene.get_field("Door", "rotation")])
