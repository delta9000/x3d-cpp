"""Python copies of the structs the library fills, and the option structs it reads."""
from collections.abc import Mapping
import ctypes as C
from dataclasses import make_dataclass
from difflib import get_close_matches
from operator import index
import threading

from . import _layout as abi

_UNSIGNED = {C.c_uint8, C.c_uint16, C.c_uint32, C.c_uint64, C.c_size_t}


def unsigned(value, ctype=C.c_size_t):
    value = index(value)
    if value < 0 or value > ctype(-1).value:
        raise OverflowError(f"{value} is outside 0 to {ctype(-1).value}")
    return value


def renamed(error, where):
    """The same kind of error with the argument it is about in front of its message."""
    kind = next(k for k in (TypeError, OverflowError, ValueError) if isinstance(error, k))
    return kind(f"{where}: {error}")


def cstring(value):
    if b"\0" in value:
        raise ValueError("embedded NUL in C string")
    return value


def text(view):
    return C.string_at(view.data, view.size).decode("utf-8", "replace") if view.size else ""


def texts(data, count):
    return tuple(text(data[i]) for i in range(count))


def copied(value):
    """A member as a Python value that needs no native memory."""
    if isinstance(value, abi.x3d_string):
        return text(value)
    if isinstance(value, C.Structure):
        return tuple(copied(getattr(value, name)) for name, *_ in value._fields_)
    if isinstance(value, C.Array):
        return tuple(value)
    return value.decode("utf-8", "replace") if isinstance(value, bytes) else value


def _python_type(kind):
    """The type of copied() for a member, to show in help()."""
    if kind is C.c_char_p or kind is abi.x3d_string:
        return str
    if issubclass(kind, (C.c_float, C.c_double)):
        return float
    return tuple if issubclass(kind, (C.Array, C.Structure, C._Pointer)) else int


def record(name, struct, doc, flags=(), replace=(), extra=()):
    """A frozen dataclass with the members of `struct`, `flags` as bools and those in
    `replace` (native name -> Python name, or None to leave it out) and `extra` given by the
    caller."""
    replace = dict(replace)
    members = [(replace.get(member, member), bool if member in flags else _python_type(kind))
               for member, kind in struct._fields_] + [(member, tuple) for member in extra]
    cls = make_dataclass(name, [(n, kind) for n, kind in members if n], frozen=True)
    cls.__doc__ = doc
    cls.__module__ = __package__  # where the package exports it, so instances pickle
    plain = [member for member, _ in struct._fields_ if member not in replace]

    def of(data, **given):
        values = {m: copied(getattr(data, m)) for m in plain}
        values.update((m, bool(values[m])) for m in flags)
        return cls(**values, **given)
    cls._of = staticmethod(of)
    return cls


class Guard:
    """Runs the Python callables behind native callbacks. ctypes cannot carry an
    exception through C, so the first one is kept, later callbacks fail at once,
    and the native call that ran them raises it when it returns."""

    def __init__(self):
        # Callbacks run on the thread inside the call: another thread that calls
        # at the same time gets the library's own X3D_ERR_BUSY.
        self._thread = threading.local()

    @property
    def active(self):
        return getattr(self._thread, "active", False)

    def take(self):
        error = getattr(self._thread, "error", None)
        self._thread.error = None
        return error

    def run(self, fn, failed, *args, exclusive=False):
        if getattr(self._thread, "error", None) is not None:
            return failed
        outer = self.active
        self._thread.active = outer or exclusive
        try:
            return fn(*args)
        except BaseException as error:
            self._thread.error = error
            return failed
        finally:
            self._thread.active = outer

    def native(self, kind, fn):
        """A `kind` callback over `fn`, which takes the C arguments and returns the C result."""
        # What each result type uses for "no": X3D_RESOURCE_STATUS_FAILED and its kin, a refused
        # shader, a host that does not start.
        failed = {C.c_uint32: 3, C.c_uint8: 0, C.c_int32: 1}.get(kind._restype_)
        return kind(lambda *args: self.run(fn, failed, *args))


def options(struct, members, guard, reserved=()):
    """Fill an option struct from a mapping of its member names. Callables become
    callbacks. The result must live as long as the library uses it."""
    out = struct()
    out.struct_size = C.sizeof(out)
    if members is not None and not isinstance(members, Mapping):
        raise TypeError(f"{struct.__name__}: expected a mapping of member names, not {type(members).__name__}")
    members = out._members = dict(members or {})  # keeps a Cancel or an x3d_script_host alive
    kinds = dict(struct._fields_)
    for name, value in members.items():
        if name not in kinds or name == "struct_size":
            close = get_close_matches(str(name), kinds, 1)
            raise TypeError(f"{struct.__name__} has no member {name!r}"
                            + (f": did you mean {close[0]!r}?" if close else ""))
        if name in reserved:
            raise TypeError(f"{name} is set by an argument of its own, not as an option")
        kind = kinds[name]
        if value is None:
            continue
        try:
            if isinstance(value, str) and kind is C.c_char_p:
                value = value.encode("utf-8")
            if isinstance(value, bytes):
                value = cstring(value)
            elif kind in _UNSIGNED:
                value = unsigned(value, kind)
            elif isinstance(value, C.Structure):
                value = C.pointer(value)
            elif issubclass(kind, C._CFuncPtr) and not isinstance(value, C._CFuncPtr):
                value = guard.native(kind, value)
            elif hasattr(value, "_as_parameter_"):
                value = value._as_parameter_
            setattr(out, name, value)
        except (TypeError, ValueError, OverflowError) as error:
            raise renamed(error, f"{struct.__name__}.{name}") from None
    return out
