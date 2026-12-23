"""Copy between Python field values and the arrays used by x3d_value."""
import ctypes as C
from operator import index
from typing import NamedTuple

from ._layout import FieldType, x3d_image, x3d_string, x3d_value


class Image(NamedTuple):
    """An SFImage value: rows bottom to top, `components` (0 to 4) bytes per pixel."""
    width: int
    height: int
    components: int
    pixels: bytes


# Storage of one X3D element, shared by its SF and MF forms.
_ELEMENTS = {
    "BOOL": (C.c_uint8, 1), "INT32": (C.c_int32, 1),
    "FLOAT": (C.c_float, 1), "DOUBLE": (C.c_double, 1), "TIME": (C.c_double, 1),
    "STRING": (x3d_string, 1), "ENUM": (x3d_string, 1),
    "VEC2F": (C.c_float, 2), "VEC3F": (C.c_float, 3), "VEC4F": (C.c_float, 4),
    "VEC2D": (C.c_double, 2), "VEC3D": (C.c_double, 3), "VEC4D": (C.c_double, 4),
    "COLOR": (C.c_float, 3), "COLORRGBA": (C.c_float, 4),
    "ROTATION": (C.c_float, 4), "QUATERNION": (C.c_double, 4),
    "MATRIX3F": (C.c_float, 9), "MATRIX4F": (C.c_float, 16),
    "MATRIX3D": (C.c_double, 9), "MATRIX4D": (C.c_double, 16),
    "IMAGE": (x3d_image, 1),
}


def _format(tag):
    name = FieldType(tag).name
    if name[2:] not in _ELEMENTS:
        raise TypeError("the C API carries no node values: use children(), insert() and remove()"
                        if name.endswith("NODE") else f"the C API cannot carry {name}")
    storage, width = _ELEMENTS[name[2:]]
    return name.startswith("MF"), storage, width


def _sequence(value):
    if isinstance(value, (str, bytes)) or not hasattr(value, "__iter__"):
        raise TypeError(f"expected a sequence, not {type(value).__name__}")
    return tuple(value)


def encode(tag, value):
    multi, storage, width = _format(tag)
    elements = _sequence(value) if multi else (value,)
    flat = elements
    if width > 1:
        tuples = [_sequence(item) for item in elements]
        if any(len(item) != width for item in tuples):
            raise ValueError(f"expected {width} components per element")
        flat = [v for item in tuples for v in item]
    if storage is x3d_string:
        for s in flat:
            if not isinstance(s, str):
                raise TypeError(f"expected str, not {type(s).__name__}")
        strings = [s.encode("utf-8", "surrogateescape") for s in flat]
        flat = [x3d_string(C.cast(C.c_char_p(s), C.POINTER(C.c_char)), len(s)) for s in strings]
    elif storage is x3d_image:
        images = [Image(*item) for item in flat]
        for i in images:
            # The C call reads width * height * components bytes from `pixels`.
            if min(i.width, i.height, i.components) < 0 or \
                    len(i.pixels) != i.width * i.height * i.components:
                raise ValueError("expected width * height * components pixel bytes")
        buffers = [(C.c_uint8 * len(i.pixels)).from_buffer_copy(bytes(i.pixels)) for i in images]
        flat = [x3d_image(index(i.width), index(i.height), index(i.components),
                          C.cast(b, C.POINTER(C.c_uint8))) for i, b in zip(images, buffers)]
        # Keep the pixel buffers alive with the array until set_field has copied them.
        array = (storage * len(flat))(*flat)
        array._buffers = buffers
        return x3d_value(tag, len(elements), C.cast(array, C.c_void_p))
    elif storage is C.c_int32:
        flat = [index(i) for i in flat]
        if any(i < -2**31 or i >= 2**31 for i in flat):
            raise OverflowError("value outside the signed 32-bit range")
    elif storage is C.c_uint8:
        if any(v not in (False, True) for v in flat):
            raise ValueError("expected True or False")
        flat = [bool(v) for v in flat]
    array = (storage * len(flat))(*flat)
    # The cast retains the array and its strings until set_field has copied them.
    return x3d_value(tag, len(elements), C.cast(array, C.c_void_p))


def decode(value):
    multi, storage, width = _format(value.type)
    data = C.cast(value.data, C.POINTER(storage))
    flat = tuple(data[:value.count * width]) if value.count else ()
    if storage is x3d_string:
        flat = tuple(C.string_at(s.data, s.size).decode("utf-8", "surrogateescape") for s in flat)
    elif storage is x3d_image:
        flat = tuple(Image(i.width, i.height, i.components,
                           C.string_at(i.pixels, i.width * i.height * i.components)
                           if i.pixels else b"") for i in flat)
    elif storage is C.c_uint8:
        flat = tuple(map(bool, flat))
    if width > 1:
        flat = tuple(flat[i:i + width] for i in range(0, len(flat), width))
    return flat if multi else flat[0]
