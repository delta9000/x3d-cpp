# x3d_c

Load, run, edit and draw X3D scenes in a Python process, through the x3d-cpp C library.
The package uses only the standard library. The
[prebuilt wheels](https://delta9000.github.io/x3d-cpp/how-to/get-the-tools/) contain the C
library. Installed from the x3d-cpp checkout, the package has none: build it and pass its
path to `Library()`.

```python
from x3d_c import Library

with Library().load_file("world.x3d") as scene:
    scene.tick(0)
    for item in scene.snapshot().added:
        print(scene.item_transform(item), scene.item_mesh(item).vertex_count)
```

- [Use x3d-cpp from Python](https://delta9000.github.io/x3d-cpp/how-to/use-x3d-cpp-from-python/): install it and write a first program
- [Python API](https://delta9000.github.io/x3d-cpp/reference/python-api/): every class and method
- [Python C API binding](https://delta9000.github.io/x3d-cpp/reference/subsystems/python-c-api/): library loading, threads and lifetimes
- `examples/`: programs to run
