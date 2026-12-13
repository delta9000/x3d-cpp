"""Function signatures for the portion of the installed ABI used by the binding."""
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
        "x3d_tileset_create":
            (status, name, C.c_size_t, name, C.POINTER(abi.x3d_tileset_options), out),
        "x3d_tileset_destroy": (status, ptr),
        "x3d_tileset_tick":
            (status, ptr, C.POINTER(abi.x3d_tile_view), C.c_size_t, C.c_double, out),
        "x3d_tile_selection_free": (None, ptr),
        "x3d_tile_selection_pending": (status, ptr, C.POINTER(C.c_uint8)),
        "x3d_tile_selection_error_count": (status, ptr, C.POINTER(C.c_size_t)),
        "x3d_tile_selection_error": (status, ptr, C.c_size_t, C.POINTER(abi.x3d_string)),
        "x3d_tile_selection_count": (status, ptr, C.POINTER(C.c_size_t)),
        "x3d_tile_selection_get": (status, ptr, C.c_size_t, C.POINTER(abi.x3d_tile_content)),
        "x3d_tile_selection_placement":
            (status, ptr, C.c_size_t, C.c_size_t, C.POINTER(C.c_double)),
        "x3d_tile_selection_document": (status, ptr, C.c_size_t, out),
        "x3d_session_create_with_options": (status, out, C.POINTER(abi.x3d_session_options), out),
        "x3d_session_destroy": (status, ptr),
        "x3d_session_tick": (status, ptr, C.c_double),
        "x3d_session_set_view_volumes": (status, ptr, C.POINTER(C.c_float), C.c_uint32),
        "x3d_session_set_view_volumes_ex":
            (status, ptr, C.POINTER(C.c_float), C.POINTER(abi.x3d_view_eye),
             C.POINTER(C.c_int32), C.c_uint32, C.c_uint32),
        "x3d_session_set_view_volumes_with_eyes":
            (status, ptr, C.POINTER(C.c_float), C.POINTER(abi.x3d_view_eye), C.c_uint32),
        "x3d_session_snapshot": (status, ptr, out),
        "x3d_session_delta": (status, ptr, out),
        "x3d_session_snapshot_view": (status, ptr, C.c_uint32, out),
        "x3d_session_delta_view": (status, ptr, C.c_uint32, out),
        "x3d_session_item_transform": (status, ptr, C.c_uint32, C.POINTER(C.c_float)),
        "x3d_session_pick": (status, ptr, C.POINTER(abi.x3d_ray), C.POINTER(abi.x3d_pick_hit),
                             C.c_size_t, C.POINTER(C.c_size_t)),
        "x3d_session_pick_pixel": (status, ptr, C.c_uint32, C.c_float, C.c_float,
                                   C.POINTER(abi.x3d_pick_hit), C.c_size_t, C.POINTER(C.c_size_t)),
        "x3d_session_pick_view": (status, ptr, C.c_uint32, C.POINTER(abi.x3d_ray),
                                  C.POINTER(abi.x3d_pick_hit), C.c_size_t, C.POINTER(C.c_size_t)),
        "x3d_delta_view": (status, ptr, C.POINTER(abi.x3d_render_changes)),
        "x3d_delta_truncated": (status, ptr, C.POINTER(C.c_uint8)),
        "x3d_delta_free": (None, ptr),
        "x3d_session_find_def": (status, ptr, name, out),
        "x3d_session_item_metadata_count": (status, ptr, C.c_uint32, C.POINTER(C.c_size_t)),
        "x3d_session_item_metadata_get": (status, ptr, C.c_uint32, C.c_size_t, out),
        "x3d_session_metadata_count": (status, ptr, ptr, C.POINTER(C.c_size_t)),
        "x3d_session_metadata_get": (status, ptr, ptr, C.c_size_t, out),
        "x3d_session_feature_properties": (status, ptr, ptr, C.c_size_t, out),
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
