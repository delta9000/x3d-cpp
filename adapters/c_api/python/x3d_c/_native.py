"""Load the C library and declare every function the header exports."""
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
    try:
        lib = C.CDLL(os.fspath(path))
    except OSError as error:
        raise OSError(
            f"cannot load the x3d C library {os.fspath(path)!r} ({error}); set the "
            "X3D_C_LIBRARY environment variable to the full path of the installed library"
        ) from error
    lib.x3d_abi_version.argtypes = []
    lib.x3d_abi_version.restype = C.c_uint32
    actual = lib.x3d_abi_version()
    if actual != abi.X3D_C_API_VERSION:
        raise ImportError(f"{path} has C ABI {actual}, expected {abi.X3D_C_API_VERSION}")

    # Declarations come from x3d_c.h (generate.py). A library of an older
    # minor lacks the newer functions; calling one raises AttributeError.
    for symbol, (result, args) in abi.FUNCTIONS.items():
        try:
            function = getattr(lib, symbol)
        except AttributeError:
            continue
        function.argtypes = args
        function.restype = result
    return lib
