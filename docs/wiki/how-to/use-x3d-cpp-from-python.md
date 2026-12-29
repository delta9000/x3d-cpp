---
title: Use x3d-cpp from Python
summary: Install the x3d_c package, run a scene in a Python process, read what to draw, change fields, react to events, supply resources and save.
tags: [how-to, python, c-api, sdk]
updated: 2026-12-29
related:
  - ../reference/python-api.md
  - ../reference/subsystems/python-c-api.md
  - use-x3d-cpp-from-c.md
  - x3drc-python-client.md
---

# Use x3d-cpp from Python

Run a scene inside your Python process with the `x3d_c` package. You need Python 3.10 or
later. To control a scene that another process runs, use the [X3DRC client](x3drc-python-client.md) instead.

## Install it

A development build with the C library inside
([supported systems](get-the-tools.md)):

```sh
python3 -m venv .venv && . .venv/bin/activate
pip install --no-index --find-links https://delta9000.github.io/x3d-cpp/download/ x3d-c
```

For Windows, see [the PowerShell commands](get-the-tools.md#install-the-python-packages).

### Build the library yourself

For another system or a changed library, run these commands from the x3d-cpp checkout. They need
the compilers, CMake and Ninja of the
[C library build](build-and-install.md#install-the-c-library-and-the-tools):

```sh
cmake --preset install
cmake --build --preset install
cmake --install build-install --prefix "$PWD/install"

python3 -m venv .venv && . .venv/bin/activate
pip install ./adapters/c_api/python
export X3D_C_LIBRARY="$PWD/install/lib/libx3d_c.so"
```

On macOS the library is `libx3d_c.dylib`, and on Windows `bin\x3d_c.dll`. Instead of
setting `X3D_C_LIBRARY`, you can pass the path to `Library()`.

## Run a scene

Save the blocks of this page in one file, `box.py`, and run it with `python box.py`. Each
block continues the one before.

```python
from x3d_c import Library, X3DError

WORLD = """<X3D profile="Interactive" version="4.0"><Scene>
  <Viewpoint position="0 0 10"/>
  <Transform DEF="Mover"><Shape>
    <Appearance><Material DEF="Paint" diffuseColor="1 0 0"/></Appearance><Box/>
  </Shape></Transform>
</Scene></X3D>"""

library = Library()
scene = library.load_string(WORLD)
scene.tick(0)
```

`load_file("world.x3d")` loads a file with the images and Inline documents beside it. Your
program owns the clock: pass `tick()` the time in seconds. A `with` block closes a scene
for you; this page calls `close()` at the end.

## Read what to draw

Take one snapshot, then a delta after each tick. Both list placements by ID:

```python
for item in scene.snapshot().added:
    mesh = scene.item_mesh(item)
    paint = scene.item_material(item)
    print(mesh.vertex_count, "vertices, colour", paint.diffuse)
```

```text
36 vertices, colour (1.0, 0.0, 0.0)
```

`mesh.positions` and the other streams are flat arrays, ready for a GPU buffer or
`numpy.frombuffer`. Lights, camera, background and textures come from `scene.lights()`,
`scene.camera()`, `scene.environment()` and `scene.item_textures(item)`.

## Change fields and hear events

Name a node by its DEF name. A write takes effect at the next tick:

```python
scene.listen("Mover", "translation_changed", lambda value: print("moved to", value))
scene.set_field("Mover", "translation", (2, 0, 0))
scene.tick(1 / 60)
for item in scene.delta().updated_transform:
    print("placement", item, "is at x =", scene.item_transform(item)[12])
```

```text
moved to (2.0, 0.0, 0.0)
placement 0 is at x = 2.0
```

The listener accepts the ROUTE source `translation_changed` or the declared
field `translation`. Use `translation` for reads and writes. Keep literal
event names such as an interpolator's `value_changed` intact.

A failed call raises `X3DError`, whose `status` you can test:

```python
try:
    scene.get_field("Paint", "diffuseColour")
except X3DError as error:
    print(error)
```

```text
NOT_FOUND: Material has no field 'diffuseColour'
```

## Edit and save

Create nodes from X3D text and insert them:

```python
ball, = scene.create_nodes("<Shape><Sphere/></Shape>")
scene.insert(ball, "Mover", "children")
scene.tick(2 / 60)
print("new placements:", len(scene.delta().added))

with open("world.glb", "wb") as file:
    file.write(scene.write_glb())
scene.close()
```

```text
new placements: 1
```

To validate a document or write it as XML, ClassicVRML or JSON, read it without running it:

```python
with library.read_string(WORLD) as document:
    for problem in document.validate():
        print(problem.message)
    with open("world.json", "wb") as file:
        file.write(document.write("json"))
```

To reject an invalid export before its first tick, use `validate=True`.
A Full 4.0 `PositionInterpolator` with 1,001 keys can run even though the
profile permits at most 1,000. The validation pass catches this.

```python
from x3d_c import ValidationError

try:
    with library.load_string(WORLD, validate=True) as checked:
        for route in checked.rejected_routes():
            print(route.message)
except ValidationError as error:
    for problem in error.diagnostics:
        print(problem.message)
```

For longer position or rotation tracks consider `SplinePositionInterpolator`
or `SquadOrientationInterpolator`. Check the curve between keys as well as
at the keys. For example, to hold position B between two moves, the pairs
`(0,A), (1,B), (1,B), (2,B), (2,B), (3,C)` give each end of the hold an
equal neighbor. This keeps the inferred tangent flat across the stop.
See [interpolators](../reference/subsystems/system-interpolators.md).

## Supply resources yourself

A resolver gives the scene its Inline documents, images and other files, from a database, an
archive or a network client. It returns `bytes`, `None` for a missing file, or `PENDING`
while a download runs:

```python
FILES = {"memory://shop/chair.x3d": b"<X3D><Scene><Shape><Cone/></Shape></Scene></X3D>"}

def resolve(url, kind):
    return FILES.get(url)

room = """<X3D profile="Immersive" version="4.0"><Scene><Inline url='"chair.x3d"'/></Scene></X3D>"""
with library.load_string(room, base_dir="memory://shop", resolver=resolve) as scene:
    scene.tick(0)
    print("placements:", len(scene.snapshot().added))
```

```text
placements: 1
```

## Read a sensor on the same tick

When a Script moves a target, a TransformSensor can report the previous
pose even after the target has moved. For a host input queued before the tick,
use an eager input handler to publish the pose before the sensor runs.
This example enables scripts for the trusted scene below on builds with a
script engine.

```python
from x3d_c import abi

TRACK = """<X3D profile="Full" version="4.0"><Scene>
  <Transform DEF="Mover"><Transform DEF="Tag"/></Transform>
  <TransformSensor DEF="Sensor" size="10 10 10">
    <Transform USE="Tag" containerField="targetObject"/>
  </TransformSensor>
  <Script DEF="Driver" mustEvaluate="true">
    <field name="moveTo" accessType="inputOnly" type="SFFloat"/>
    <field name="pose" accessType="outputOnly" type="SFVec3f"/>
    <![CDATA[ecmascript: function moveTo(x) { pose = new SFVec3f(x, 0, 0); }]]>
  </Script>
  <ROUTE fromNode="Driver" fromField="pose" toNode="Mover" toField="set_translation"/>
</Scene></X3D>"""

if library.build_info.features & abi.X3D_FEATURE_SCRIPT_ENGINE:
    options = {"scripts": True, "interaction": abi.X3D_INTERACTION_SENSORS}
    with library.load_string(TRACK, session=options) as tracking:
        tracking.tick(0)
        tracking.post_event("Driver", "moveTo", 1.0)
        tracking.tick(0.05)
        assert tracking.get_field("Sensor", "position_changed")[0] == 1.0
```

Moving the assignment to `eventsProcessed()` postpones the sensor reading
until the next tick, even with `mustEvaluate="true"`. See the
[tick-by-tick results](../reference/subsystems/system-script.md#when-a-transformsensor-sees-a-script-output).

## Examples

The programs in
[`adapters/c_api/python/examples`](https://github.com/delta9000/x3d-cpp/tree/main/adapters/c_api/python/examples)
run with the package and library installed as above:

| Program | Shows |
|---|---|
| `move_box.py` | One field write and the delta it causes |
| `draw_feed.py [scene]` | A draw list kept in step with an animated scene |
| `interact.py` | A pointer that clicks a TouchSensor, and listeners |
| `convert.py input output` | Validation, model import, and XML, ClassicVRML, JSON and GLB output |

The [Python API](../reference/python-api.md) lists every class and method, and
[Python C API binding](../reference/subsystems/python-c-api.md) covers threads, lifetimes and
calls to C functions the package does not wrap.
