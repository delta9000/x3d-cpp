"""Embed x3d-cpp with its C ABI. A Library loads thread-bound Session objects."""
from __future__ import annotations

import ctypes as C
from dataclasses import dataclass
import os
import threading
import warnings
from typing import Callable

from . import _fields
from . import _layout as abi
from ._layout import ResourceKind, ResourceStatus, X3D_C_API_VERSION
from ._native import open_library

PENDING = ResourceStatus.PENDING
Resolver = Callable[[str, ResourceKind], bytes | ResourceStatus | None]


class X3DError(RuntimeError):
    """A nonzero C ABI status and its thread-local error message."""

    def __init__(self, status, message):
        self.status = status
        super().__init__(message)


@dataclass(frozen=True)
class RenderChanges:
    added: tuple[int, ...]
    removed: tuple[int, ...]
    updated_transform: tuple[int, ...]
    updated_geometry: tuple[int, ...]
    updated_skin_pose: tuple[int, ...]
    updated_material: tuple[int, ...]
    camera_changed: bool
    background_changed: bool
    fog_changed: bool
    lights_changed: bool
    truncated: bool


def _cstring(value):
    if b"\0" in value:
        raise ValueError("embedded NUL in C string")
    return value


class _Resolver:
    def __init__(self, resolve):
        self.resolve = resolve
        self.buffer = None
        self.error = None
        self.active = False

    def fetch(self, user, url, kind, data, size):
        self.active = True
        try:
            if self.error is not None:
                return ResourceStatus.FAILED
            result = self.resolve(url.decode("utf-8"), ResourceKind(kind))
            if result is PENDING:
                return PENDING
            if result is None:
                return ResourceStatus.FAILED
            if not isinstance(result, bytes):
                raise TypeError("resolver must return bytes, None, or PENDING")
            # C copies these bytes after this callback returns, before its next request.
            self.buffer = C.c_char_p(result)
            data[0] = C.cast(self.buffer, C.c_void_p)
            size[0] = len(result)
            return ResourceStatus.READY
        except BaseException as exc:
            self.error = exc
            return ResourceStatus.FAILED
        finally:
            self.active = False


class Library:
    def __init__(self, path: str | os.PathLike | None = None):
        self._lib = open_library(path)

    def load_file(self, path: str | os.PathLike, *, resolver: Resolver | None = None) -> Session:
        """Load from disk. The optional resolver serves subsequent session requests."""
        session = Session(self._lib, resolver)
        doc = C.c_void_p()
        status = self._lib.x3d_doc_load_file(_cstring(os.fsencode(path)), C.byref(doc))
        return session._finish_load(doc, status)

    def load_string(self, source: str | bytes, *, base_dir: str | os.PathLike | None = None,
                    resolver: Resolver | None = None) -> Session:
        """Auto-detect the encoding. Use the resolver during both load and ticks."""
        if isinstance(source, str):
            source = source.encode("utf-8")
        if not isinstance(source, bytes):
            raise TypeError("source must be str or bytes")
        base = None if base_dir is None else _cstring(os.fsencode(base_dir))
        session = Session(self._lib, resolver)
        doc = C.c_void_p()
        status = self._lib.x3d_doc_load_memory_with_resources(
            source, len(source), 0, base, session._callback, None, C.byref(doc))
        return session._finish_load(doc, status)


class Session:
    """Use a session returned by Library in a with block on its creating thread."""

    def __init__(self, lib, resolver):
        self._lib = lib
        self._owner = threading.current_thread()
        self._session = C.c_void_p()
        self._resolver = _Resolver(resolver)
        self._callback = (abi.ResourceHandler(self._resolver.fetch) if resolver is not None
                          else abi.ResourceHandler())

    def _finish_load(self, doc, status):
        try:
            self._check(status)
            options = abi.x3d_session_options()
            options.struct_size = C.sizeof(options)
            options.resource_handler = self._callback
            self._check(self._lib.x3d_session_create_with_options(
                C.byref(doc), C.byref(options), C.byref(self._session)))
            return self
        except BaseException:
            self.close()
            raise
        finally:
            # create consumes and clears doc after argument checks.
            self._lib.x3d_doc_free(doc)

    def _check(self, status):
        self._resolver.buffer = None
        if self._resolver.error is not None:
            exc, self._resolver.error = self._resolver.error, None
            raise exc
        if status:
            raise X3DError(status, self._lib.x3d_last_error().decode("utf-8", "replace"))

    @property
    def _handle(self):
        if threading.current_thread() is not self._owner:
            raise RuntimeError("session belongs to another thread")
        if self._resolver.active:
            raise RuntimeError("session call from its resolver")
        if not self._session:
            raise RuntimeError("session is closed")
        return self._session

    def __enter__(self):
        self._handle
        return self

    def __exit__(self, *exc):
        self.close()

    def __copy__(self):
        raise TypeError("a session owns a native handle and cannot be copied")

    def __deepcopy__(self, memo):
        return self.__copy__()

    def __del__(self):
        if getattr(self, "_session", None):
            if threading.current_thread() is self._owner:
                self.close()
            else:
                warnings.warn("unclosed x3d_c session discarded outside its owner thread",
                              ResourceWarning)

    def close(self):
        if self._session:
            status = self._lib.x3d_session_destroy(self._handle)
            if not status:
                self._session = C.c_void_p()
                self._callback = None
                self._resolver.resolve = None
            self._check(status)

    def tick(self, now_seconds: float):
        self._check(self._lib.x3d_session_tick(self._handle, now_seconds))

    def snapshot(self) -> RenderChanges:
        return self._changes(self._lib.x3d_session_snapshot)

    def delta(self) -> RenderChanges:
        return self._changes(self._lib.x3d_session_delta)

    def _changes(self, extract):
        delta = C.c_void_p()
        try:
            self._check(extract(self._handle, C.byref(delta)))
            view = abi.x3d_render_changes()
            self._check(self._lib.x3d_delta_view(delta, C.byref(view)))
            truncated = C.c_uint8()
            self._check(self._lib.x3d_delta_truncated(delta, C.byref(truncated)))
            changes = {}
            for name, kind in view._fields_:
                value = getattr(view, name)
                if kind is abi.x3d_item_ids:
                    changes[name] = tuple(value.data[:value.count]) if value.count else ()
                else:
                    changes[name] = bool(value)
            return RenderChanges(**changes, truncated=bool(truncated.value))
        finally:
            self._lib.x3d_delta_free(delta)

    def _node(self, def_name):
        node = C.c_void_p()
        self._check(self._lib.x3d_session_find_def(
            self._handle, _cstring(def_name.encode("utf-8")), C.byref(node)))
        return node

    def get_field(self, def_name: str, field: str):
        node = self._node(def_name)
        name = _cstring(field.encode("utf-8"))
        owned = C.c_void_p()
        try:
            self._check(self._lib.x3d_session_get_field(self._handle, node, name, C.byref(owned)))
            view = abi.x3d_value()
            self._check(self._lib.x3d_field_value_view(owned, C.byref(view)))
            return _fields.decode(view)
        finally:
            self._lib.x3d_field_value_free(owned)

    def set_field(self, def_name: str, field: str, value):
        node = self._node(def_name)
        name = _cstring(field.encode("utf-8"))
        desc = abi.x3d_field_desc()
        self._check(self._lib.x3d_session_find_field(self._handle, node, name, C.byref(desc)))
        encoded = _fields.encode(desc.type, value)
        self._check(self._lib.x3d_session_set_field(self._handle, node, name, C.byref(encoded)))
