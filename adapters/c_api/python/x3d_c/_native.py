"""Function signatures for the portion of the installed ABI used by Session."""
import ctypes as C
from ctypes.util import find_library
import os
import sys

from . import _layout as abi


def open_library(path):
    if path is None:
        path = os.environ.get("X3D_C_LIBRARY") or find_library("x3d_c")
    if not path:
        path = {"win32": "x3d_c.dll", "darwin": "libx3d_c.dylib"}.get(sys.platform, "libx3d_c.so")
    lib = C.CDLL(os.fspath(path))
    lib.x3d_abi_version.argtypes = []
    lib.x3d_abi_version.restype = C.c_uint32
    actual = lib.x3d_abi_version()
    if actual != abi.X3D_C_API_VERSION:
        raise ImportError(f"{path} has C ABI {actual}, expected {abi.X3D_C_API_VERSION}")

    ptr = C.c_void_p
    out = C.POINTER(ptr)
    status = C.c_int32
    name = C.c_char_p
    signatures = {
        "x3d_last_error": (name,),
        "x3d_doc_load_file": (status, name, out),
        "x3d_doc_load_memory_with_resources":
            (status, name, C.c_size_t, C.c_uint32, name, abi.ResourceHandler, ptr, out),
        "x3d_doc_free": (None, ptr),
        "x3d_session_create_with_options": (status, out, C.POINTER(abi.x3d_session_options), out),
        "x3d_session_destroy": (status, ptr),
        "x3d_session_tick": (status, ptr, C.c_double),
        "x3d_session_snapshot": (status, ptr, out),
        "x3d_session_delta": (status, ptr, out),
        "x3d_delta_view": (status, ptr, C.POINTER(abi.x3d_render_changes)),
        "x3d_delta_truncated": (status, ptr, C.POINTER(C.c_uint8)),
        "x3d_delta_free": (None, ptr),
        "x3d_session_find_def": (status, ptr, name, out),
        "x3d_session_find_field": (status, ptr, ptr, name, C.POINTER(abi.x3d_field_desc)),
        "x3d_session_get_field": (status, ptr, ptr, name, out),
        "x3d_field_value_view": (status, ptr, C.POINTER(abi.x3d_value)),
        "x3d_field_value_free": (None, ptr),
        "x3d_session_set_field": (status, ptr, ptr, name, C.POINTER(abi.x3d_value)),
    }
    for symbol, (result, *args) in signatures.items():
        function = getattr(lib, symbol)
        function.argtypes = args
        function.restype = result
    return lib
