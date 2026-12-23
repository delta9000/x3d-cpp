"""The C names, for calls through `Library.native`: every struct, callback type,
enumerator and constant of x3d_c.h, spelled as in the header.

    camera = abi.x3d_camera_data()
    native.x3d_session_camera(scene.handle, camera, ctypes.sizeof(camera))
"""
from ._layout import *  # noqa: F401,F403
