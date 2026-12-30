"""Run X3D scenes in this process through the x3d-cpp C API.

    from x3d_c import Library

    with Library().load_file("world.x3d") as scene:
        scene.tick(0)
        for item in scene.snapshot().added:
            print(scene.item_transform(item), scene.item_mesh(item).vertex_count)

A Library loads a file or text into a Session, which runs, or a Document, which does not.
Failed native calls raise X3DError. `x3d_c.abi` holds the C structs and constants.
"""
from __future__ import annotations

from array import array
import ctypes as C
from dataclasses import dataclass, field, fields
import itertools
import json
import os
import threading
import warnings
from typing import Any, Callable, Mapping, Sequence

from . import _fields, abi
from ._fields import Image
from ._layout import FieldType, PickSource, ResourceKind, ResourceStatus, Status, X3D_C_API_VERSION
from ._native import open_library
from ._records import Guard, copied, cstring as _cstring, options as _options, record
from ._records import renamed, text as _text, texts, unsigned as _unsigned

__all__ = [
    "Library", "Document", "Session", "Node", "Metadata", "Listener", "Cancel",
    "Tileset", "TileSelection", "TileContent", "TileLimits", "TileView", "OriginFrame",
    "RenderChanges", "Mesh", "Material", "Texture", "ItemInfo", "Bounds", "Light", "Camera",
    "Layer", "Environment", "SceneEdit", "View", "ViewEye", "PickHit", "PickStep",
    "PointerTarget", "Navigation",
    "Viewpoint", "Field", "FieldType", "Image", "Diagnostic", "ResourceDiagnostic", "Meta", "BuildInfo",
    "X3DError", "ValidationError", "Status", "ResourceKind", "ResourceStatus", "PENDING", "X3D_C_API_VERSION", "abi",
]

PENDING = ResourceStatus.PENDING
Resolver = Callable[[str, ResourceKind], bytes | ResourceStatus | None]
Options = Mapping[str, Any]
SIZE_MAX = C.c_size_t(-1).value
ENCODINGS = {"xml": abi.X3D_ENCODING_XML, "classic": abi.X3D_ENCODING_CLASSIC,
             "json": abi.X3D_ENCODING_JSON}


def _encoding(name):
    if name not in ENCODINGS:
        raise ValueError(f"unknown encoding {name!r}: expected 'xml', 'classic' or 'json'")
    return ENCODINGS[name]


_NAV_KEYS = {"forward": abi.X3D_NAV_KEY_FORWARD, "back": abi.X3D_NAV_KEY_BACK,
             "left": abi.X3D_NAV_KEY_LEFT, "right": abi.X3D_NAV_KEY_RIGHT}
_EDIT_KINDS = {"insert": abi.X3D_SCENE_EDIT_INSERT, "move": abi.X3D_SCENE_EDIT_MOVE,
               "remove": abi.X3D_SCENE_EDIT_REMOVE, "remove_all": abi.X3D_SCENE_EDIT_REMOVE_ALL,
               "add_route": abi.X3D_SCENE_EDIT_ADD_ROUTE,
               "remove_route": abi.X3D_SCENE_EDIT_REMOVE_ROUTE}


class X3DError(RuntimeError):
    """A native call failed. `status` is its Status, `message` the library's own text.
    `line` is where the text did not parse, from 1, otherwise None. `edit` is the index of the
    refused edit of Session.edit(), otherwise None."""

    def __init__(self, status: int, message: str, line: int | None = None):
        self.line = line
        self.edit: int | None = None
        super().__init__(status, message)
        try:
            self.status = Status(status)
        except ValueError:  # from a newer library
            self.status = status
        self.message = message

    def __str__(self):
        return f"{getattr(self.status, 'name', self.status)}: {self.message}"


def _check_status(lib, status):
    if status:
        message = lib.x3d_last_error().decode("utf-8", "replace")
        # Source lines were added in 7.29. Earlier libraries still report
        # the original status and message for all of their calls.
        line = None
        if status == Status.PARSE and hasattr(lib, "x3d_last_error_line"):
            line = lib.x3d_last_error_line() or None
        raise X3DError(status, message, line)


@dataclass(frozen=True)
class RenderChanges:
    """What a snapshot or delta changed, as tuples of placement IDs and flags. Apply `removed`
    before `added`: IDs are reused. `truncated` marks a walk that stopped at a budget, and
    `replacement` is the X3D_REPLACEMENT_* reason a delta replaced every placement, else 0."""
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
    replacement: int


@dataclass(frozen=True)
class Mesh:
    """A copy of one placement's mesh, in its local coordinates.

    The streams are flat array('f') values: 3 floats per vertex in `positions` and `normals`,
    2 in `texcoords` (set 0, or glyph coordinates of a `glyph_mesh`), 4 in `colors` (RGBA) and
    `tangents`, 1 in `fog_depths`. An absent stream is None. `texcoord_sets` has the
    `texcoord_set_count` sets that Texture.texcoord_set numbers. `indices` is an array('I'). `topology` is
    X3D_TOPOLOGY_TRIANGLES, X3D_TOPOLOGY_LINES or X3D_TOPOLOGY_POINTS; `ccw` and `solid` give the
    winding and back-face culling."""
    positions: array
    normals: array | None
    indices: array
    texcoords: array | None
    colors: array | None
    tangents: array | None
    fog_depths: array | None
    vertex_count: int
    topology: int
    ccw: bool
    solid: bool
    glyph_mesh: bool
    color_alpha: bool
    texcoord_set_count: int
    vertex_attribute_count: int
    texcoord_sets: tuple[array, ...] = ()


# Each has the members of the C struct of its name, documented in x3d_c.h: arrays as
# tuples, text as str, flags as bools.
Material = record("Material", abi.x3d_material_data, "A placement's material. `model` says which of the members apply.")
Texture = record(
    "Texture", abi.x3d_texture_data,
    "A texture and its sampler. `rgba` is bytes, or None without pixels; `stages` holds the MultiTexture "
    "stages, cube faces or 3D slices.",
    ("repeat_s", "repeat_t", "repeat_r", "generate_mipmaps", "has_tex_coord_gen"),
    {"urls": "urls", "url_count": None, "rgba": "rgba", "stage_count": "stages",
     "tex_coord_gen_parameter": "tex_coord_gen_parameter", "tex_coord_gen_parameter_count": None})
Bounds = record("Bounds", abi.x3d_bounds, "A box; `empty` when it holds nothing.", ("empty",))
ItemInfo = record("ItemInfo", abi.x3d_item_info, "Where and how a placement is drawn.",
                  ("cast_shadow", "beyond_visibility_limit"),
                  {"bounds": "bounds", "clip_plane_count": None, "clip_planes": "clip_planes"})
Camera = record("Camera", abi.x3d_camera_data, "A bound viewpoint's camera; `view` is column-major.",
                ("ortho", "far_limited"))
Light = record("Light", abi.x3d_light_data, "A light in world coordinates.",
               ("shadows",), {"global": "is_global"})
Layer = record("Layer", abi.x3d_layer_data, "One layer to draw.", ("pickable", "active", "headlight"))
Environment = record(
    "Environment", abi.x3d_environment_data,
    "The bound Background, Fog and headlight. `faces` holds the front, back, left, right, top and "
    "bottom panorama Textures, None for a face not authored.",
    ("has_background", "headlight"),
    {"sky_color": "sky_color", "sky_color_count": None, "sky_angle": "sky_angle",
     "sky_angle_count": None, "ground_color": "ground_color", "ground_color_count": None,
     "ground_angle": "ground_angle", "ground_angle_count": None}, ("faces",))
Navigation = record("Navigation", abi.x3d_navigation_data, "The navigation state of the last tick.")
Viewpoint = record("Viewpoint", abi.x3d_viewpoint_data, "An entry of the viewpoint list.",
                   ("bound",), {"node": "node", "def": "def_name"})
PointerTarget = record("PointerTarget", abi.x3d_pointer_target, "What is under the pointer.",
                       ("hit", "sensor", "anchor"))
Diagnostic = record("Diagnostic", abi.x3d_diagnostic,
                    "`category` is X3D_DIAGNOSTIC_CATEGORY_*, `severity` X3D_DIAGNOSTIC_SEVERITY_*. "
                    "`line` is in the document's own file, from 1, or 0 when unknown.")
ResourceDiagnostic = record("ResourceDiagnostic", abi.x3d_resource_diagnostic,
                            "A file that did not load. `reason` is X3D_RESOURCE_REASON_*, `url` the candidate, or "
                            "empty for a list of several, and `detail` the text to show.")
Meta = record("Meta", abi.x3d_meta_data, "One <meta> statement.")
BuildInfo = record("BuildInfo", abi.x3d_build_info,
                   "The loaded library. `features` holds X3D_FEATURE_* bits.")


class ValidationError(ValueError):
    """A document failed validation before session creation. `diagnostics` includes warnings."""

    def __init__(self, diagnostics: tuple[Diagnostic, ...]):
        super().__init__(diagnostics)
        self.diagnostics = diagnostics

    def __str__(self):
        return "\n".join(d.message for d in self.diagnostics)


@dataclass(frozen=True)
class Field:
    """A field of a node. `type` is None for one the C API cannot carry, and `access` is an
    X3D_ACCESS_* value."""
    name: str
    type: FieldType | None
    access: int


@dataclass(frozen=True)
class ViewEye:
    """The eye of a View, in world coordinates."""
    position: tuple[float, float, float]
    up: tuple[float, float, float] = (0, 1, 0)


@dataclass(frozen=True)
class View:
    """One view the host draws, for Session.set_views(). `world_to_clip` is column-major, and
    `pixels` is the width and height. `zero_to_one` says that clip depth runs from 0 to w and
    not from -w to w. Without an eye, a perspective matrix gives its own centre."""
    world_to_clip: Sequence[float]
    eye: ViewEye | None = None
    pixels: tuple[int, int] | None = None
    zero_to_one: bool = False


@dataclass(frozen=True)
class SceneEdit:
    """One edit of Session.edit(). `kind` is "insert", "move", "remove", "remove_all",
    "add_route" or "remove_route".

    An insert or move puts `node` in `field` of `into`, before the sibling `before` or at the
    end; without `into`, beside `before` or among the root nodes. A move or remove of a node
    with several places names the one to leave in `leave`: a parent (None for the root nodes), a
    field and an index, where None stands for any field or index. A ROUTE goes from `field` of
    `node` to `to_field` of `to`."""
    kind: str
    node: str | Node
    field: str | None = None
    into: str | Node | None = None
    before: str | Node | None = None
    leave: tuple[str | Node | None, str | None, int | None] | None = None
    to: str | Node | None = None
    to_field: str | None = None


@dataclass(frozen=True)
class PickStep:
    """One node on the way from a scene root to a hit or a placement. `field` and `index` are its place in the
    step before it; an empty `field` means the scene's root nodes. After a step that
    `enters_inline`, the next one is a root of the scene the Inline loaded. `node` is None
    inside a StaticGroup."""
    node: Node | None
    def_name: str
    field: str
    index: int
    enters_inline: bool
    proto_name: str


@dataclass(frozen=True)
class PickHit:
    """A pick result in world coordinates. `item_id` is None for a placement that no snapshot
    or delta has listed yet. `shape` is the last node of `path`; it is None inside a
    StaticGroup, and `geometry` also for particles."""
    item_id: int | None
    distance: float
    point: tuple[float, float, float]
    normal: tuple[float, float, float]
    shape: Node | None = None
    geometry: Node | None = None
    path: tuple[PickStep, ...] = ()


@dataclass(frozen=True)
class TileLimits:
    """Budgets of a Tileset. Zero keeps the default."""
    json_bytes: int = 0
    content_bytes: int = 0
    resident_bytes: int = 0
    tiles: int = 0
    depth: int = 0
    children: int = 0
    instances: int = 0
    points: int = 0
    requests_per_tick: int = 0
    in_flight_requests: int = 0
    subtree_bits: int = 0
    metadata_values: int = 0


@dataclass(frozen=True)
class OriginFrame:
    """A geocentric origin and optional east, up and south vectors, in that order."""
    origin: tuple[float, float, float] = (0, 0, 0)
    basis: Sequence[float] | None = None


@dataclass(frozen=True)
class TileView:
    """An eye for Tileset.tick(), in X3D world coordinates. A column-major
    `world_to_clip` culls what the view cannot see and replaces `vertical_fov`, in radians."""
    eye: tuple[float, float, float] = (0, 0, 0)
    vertical_fov: float = 0.7853981633974483
    height_pixels: float = 1080
    world_to_clip: Sequence[float] | None = None
    zero_to_one: bool = False


def _view(value):
    """A registered view's index, or X3D_VIEW_NONE for the tracked viewer."""
    return abi.X3D_VIEW_NONE if value is None else _unsigned(value, C.c_uint32)


def _vector(values, count, component=C.c_double):
    if len(values) != count:
        raise ValueError(f"expected {count} components, not {len(values)}")
    return (component * count)(*values)


def _floats(pointer, count, width=1):
    if not pointer or not count:
        return None
    return array("f", C.string_at(pointer, count * width * 4))


def _tuples(pointer, count, width):
    flat = tuple(pointer[:count * width]) if count else ()
    return flat if width == 1 else tuple(flat[i:i + width] for i in range(0, len(flat), width))


def _resource_handler(lib, guard, resolve):
    """The native handler for a resolver; a null one without."""
    if resolve is None:
        return abi.x3d_resource_handler()

    def fetch(url, kind, reply):
        result = resolve(url.decode("utf-8", "surrogateescape"), ResourceKind(kind))
        if result is PENDING:
            return PENDING
        if result is None:
            return ResourceStatus.FAILED
        if not isinstance(result, bytes):
            raise TypeError(f"a resolver returns bytes, None or PENDING, not {type(result).__name__}")
        status = lib.x3d_resource_reply_data(reply, *_bytes(result))
        # The library reports bytes past a limit from the call that asked for them.
        return ResourceStatus.FAILED if status else ResourceStatus.READY

    return abi.x3d_resource_handler(lambda user, url, kind, reply: guard.run(
        fetch, ResourceStatus.FAILED, url, kind, reply, exclusive=True))


def _bytes(source):
    """`source` as the uint8_t pointer and size the C calls take."""
    if isinstance(source, str):
        source = source.encode("utf-8")
    if not isinstance(source, bytes):
        raise TypeError(f"expected str or bytes, not {type(source).__name__}")
    # The cast pointer holds the c_char_p, which holds the bytes.
    return C.cast(C.c_char_p(source), C.POINTER(C.c_uint8)), len(source)


def _name(value):
    """A str argument as the C string the calls take."""
    if not isinstance(value, str):
        raise TypeError(f"expected str, not {type(value).__name__}")
    return _cstring(value.encode("utf-8"))


class Library:
    """The loaded C library. Without a path, the X3D_C_LIBRARY environment variable names it,
    else it is the one inside a prebuilt package, else the system loader finds it. Raises
    OSError when it cannot be loaded and ImportError when it has another ABI version."""

    def __init__(self, path: str | os.PathLike | None = None):
        self._lib = open_library(path)

    @property
    def native(self) -> C.CDLL:
        """The loaded library with every x3d_c.h function declared for ctypes."""
        return self._lib

    @property
    def build_info(self) -> BuildInfo:
        """The library's version, ABI, script engine, physics backend and feature bits."""
        info = abi.x3d_build_info()
        self._ok(self._lib.x3d_get_build_info(C.byref(info), C.sizeof(info)))
        return BuildInfo._of(info)

    def _ok(self, status):
        _check_status(self._lib, status)

    def create_cancel(self) -> Cancel:
        """A flag for the `cancel` option, which any thread may set to stop the work."""
        return Cancel(self)

    def load_file(self, path: str | os.PathLike, *, resolver: Resolver | None = None,
                  load: Options | None = None, session: Options | None = None,
                  validate: bool = False) -> Session:
        """Run a file. The document and the Inline and EXTERNPROTO files it names load from disk;
        the resolver serves what the session requests later. `load` and `session` set
        x3d_load_options and x3d_session_options members by name. With `validate=True`,
        raise ValidationError before starting a document with validation errors."""
        with self.read_file(path, load=load) as doc:
            return doc.open(resolver=resolver, session=session, validate=validate)

    def load_string(self, source: str | bytes, *, base_dir: str | os.PathLike | None = None,
                    resolver: Resolver | None = None, load: Options | None = None,
                    session: Options | None = None, validate: bool = False) -> Session:
        """Run XML, Classic VRML or JSON text or bytes. The resolver serves the load and the ticks.
        Relative urls resolve from `base_dir`, by default the current directory.
        With `validate=True`, validation errors raise ValidationError before the session starts."""
        with self.read_string(source, base_dir=base_dir, resolver=resolver, load=load) as doc:
            return doc.open(session=session, validate=validate)

    def read_file(self, path: str | os.PathLike, *, load: Options | None = None) -> Document:
        """Parse a file, and the Inline and EXTERNPROTO files it names, without running it.
        `load` sets x3d_load_options members by name."""
        doc = Document(self._lib)
        options = _options(abi.x3d_load_options, load, doc._guard, ("resource_handler", "resource_user"))
        doc._keep = options
        doc._create(self._lib.x3d_doc_load_file, _cstring(os.fsencode(path)), C.byref(options))
        return doc

    def read_string(self, source: str | bytes, *, base_dir: str | os.PathLike | None = None,
                    resolver: Resolver | None = None, load: Options | None = None) -> Document:
        """Parse text or bytes without running it. The resolver supplies its Inline and
        EXTERNPROTO documents."""
        data, size = _bytes(source)
        doc = Document(self._lib, resolver)
        options = _options(abi.x3d_load_options, load, doc._guard,
                           ("resource_handler", "resource_user", "base_dir"))
        if base_dir is not None:
            options.base_dir = _cstring(os.fsencode(base_dir))
        options.resource_handler = doc._handlers[0]
        doc._keep = options
        doc._create(self._lib.x3d_doc_load_memory, data, size, C.byref(options))
        return doc

    def import_file(self, path: str | os.PathLike, **options) -> Document:
        """A glTF, BVH or splat file as a document. Keywords set x3d_import_options members;
        textures are written below its output directory unless no_textures is set."""
        doc = Document(self._lib)
        native = _options(abi.x3d_import_options, options, doc._guard)
        doc._import(self._lib.x3d_doc_import_file, _cstring(os.fsencode(path)), C.byref(native))
        return doc

    def import_gltf(self, data: bytes, base_url: str = "", *, name: str | None = None,
                    resolver: Resolver | None = None, **options) -> Document:
        """glTF or GLB bytes as a document. The resolver supplies external buffers. Writes no files."""
        doc = Document(self._lib, resolver)
        native = _options(abi.x3d_import_options, options, doc._guard)
        doc._import(self._lib.x3d_doc_import_gltf, *_bytes(data), _optional(name), _optional(base_url),
                    doc._handlers[0], None, C.byref(native))
        return doc

    def import_splats(self, data: bytes, *, name: str | None = None) -> Document:
        """An .spz or .ply Gaussian splat capture as a document."""
        doc = Document(self._lib)
        doc._import(self._lib.x3d_doc_import_splats, *_bytes(data), _optional(name))
        return doc

    def load_tileset(self, source: str | bytes, document_uri: str, *, resolver: Resolver,
                     inline_resolver: Resolver | None = None, limits: TileLimits = TileLimits(),
                     origin: OriginFrame = OriginFrame()) -> Tileset:
        """Open a 3D Tiles tileset from its JSON. `resolver` supplies tiles and `inline_resolver`
        the models they name, by default the same one. The library imports the glTF models."""
        data, size = _bytes(source)
        tiles = Tileset(self._lib, self._lib.x3d_tileset_destroy, resolver, inline_resolver)
        options = abi.x3d_tileset_options()
        options.struct_size = C.sizeof(options)
        options.asset_handler, options.inline_handler = tiles._handlers
        options.origin = _vector(origin.origin, 3)
        if origin.basis is not None:
            options.basis = _vector(origin.basis, 9)
        for member in fields(TileLimits):
            setattr(options, member.name, _unsigned(getattr(limits, member.name)))
        tiles._check(self._lib.x3d_tileset_create(
            data, size, _name(document_uri), C.byref(options),
            C.byref(tiles._ptr)))
        return tiles


def _optional(value):
    return None if value is None else _name(value)


class Cancel:
    """Stops work from any thread. Make one with Library.create_cancel() and pass it as the
    `cancel` member of load, session or GLB options."""

    def __init__(self, library: Library):
        self._free = library._lib.x3d_cancel_free
        self._lib = library._lib
        self._as_parameter_ = C.c_void_p()
        library._ok(self._lib.x3d_cancel_create(C.byref(self._as_parameter_)))

    def request(self):
        """Stop the work it governs, which raises X3DError with Status.CANCELLED."""
        self._lib.x3d_cancel_request(self._as_parameter_)

    def reset(self):
        """Let the work it governs run again."""
        self._lib.x3d_cancel_reset(self._as_parameter_)

    def __del__(self):
        if getattr(self, "_as_parameter_", None):
            self._free(self._as_parameter_)


class _Calls:
    """The C functions as one handle calls them. A native call runs without the GIL and takes
    its session a moment later, so close() on another thread could free the pointer in between.
    The calls that hold it are counted here, and take() refuses while there is one."""

    def __init__(self, lib, pointer):
        self._library = lib
        self._pointer = pointer
        self._lock = threading.Lock()
        self._users = 0

    def __getattr__(self, name):
        function = getattr(self._library, name)

        def call(*args):
            if not any(arg is self._pointer for arg in args):
                return function(*args)
            with self._lock:
                if not self._pointer:
                    raise RuntimeError("the handle is closed")
                self._users += 1
            try:
                return function(*args)
            except C.ArgumentError as error:  # its message counts arguments, the handle first
                raise TypeError(f"{name}: {error}") from None
            finally:
                with self._lock:
                    self._users -= 1

        setattr(self, name, call)
        return call

    def take(self) -> C.c_void_p:
        """Move the pointer out, null if it is gone. The handle is closed until put back."""
        with self._lock:
            if self._users:
                raise X3DError(abi.X3D_ERR_BUSY, "another call is using the handle")
            pointer = C.c_void_p(self._pointer.value)
            self._pointer.value = None
            return pointer

    def put(self, pointer):
        with self._lock:
            self._pointer.value = pointer.value


class _Handle:
    def __init__(self, lib, release, *resolvers):
        lib = getattr(lib, "_library", lib)
        self._release = release
        self._ptr = C.c_void_p()
        self._lib = _Calls(lib, self._ptr)
        self._guard = Guard()
        self._guards = (self._guard,)
        self._handlers = tuple(_resource_handler(lib, self._guard, fn) for fn in resolvers)
        self._keep = ()

    def _check(self, status):
        errors = [guard.take() for guard in self._guards]
        for error in errors:
            if error is not None:
                raise error
        _check_status(self._lib, status)

    @property
    def _handle(self):
        kind = type(self).__name__
        if any(guard.active for guard in self._guards):
            raise RuntimeError(f"{kind} call from its resolver")
        if not self._ptr:
            raise RuntimeError(f"{kind} is closed")
        return self._ptr

    @property
    def handle(self) -> C.c_void_p:
        """The native pointer, for calls through Library.native."""
        return self._handle

    def __enter__(self):
        self._handle
        return self

    def __exit__(self, *exc):
        self.close()

    def __copy__(self):
        raise TypeError("an owned native handle cannot be copied")

    def __deepcopy__(self, memo):
        return self.__copy__()

    def __del__(self):
        # Any thread may release a native handle (ADR-0125), so a finalizer
        # on the collecting thread can.
        if getattr(self, "_ptr", None):
            try:
                self.close()
            except X3DError as error:
                warnings.warn(f"unclosed {type(self).__name__} could not be released: {error}",
                              ResourceWarning)

    def close(self):
        """Release it. Closing again does nothing; X3DError with Status.BUSY means that another
        thread's call is still running."""
        if self._ptr:
            self._handle  # Not from its resolver.
        pointer = self._lib.take()
        if pointer:
            status = self._release(pointer)
            if status:
                self._lib.put(pointer)
            else:
                self._closed()
            self._check(status)

    def _closed(self):
        self._handlers = self._keep = ()

    def _count(self, function, *args):
        n = C.c_size_t()
        self._check(function(self._handle, *args, C.byref(n)))
        return n.value

    def _struct(self, struct, function, *args):
        out = struct()
        self._check(function(self._handle, *args, C.byref(out), C.sizeof(out)))
        return out

    def _buffer(self, function, *args, after=()):
        """The bytes of an x3d_buffer the library allocates, which `after` follows in the call."""
        out = abi.x3d_buffer()
        try:
            self._check(function(self._handle, *args, C.byref(out), *after))
            return C.string_at(out.data, out.size) if out.size else b""
        finally:
            self._lib.x3d_buffer_free(C.byref(out))

    def _diagnostics(self, pointer):
        """Copy and free an x3d_diagnostics list."""
        lib = self._lib
        try:
            if not pointer:
                return ()
            n = C.c_size_t()
            self._check(lib.x3d_diagnostics_count(pointer, C.byref(n)))
            found = []
            for i in range(n.value):
                item = abi.x3d_diagnostic()
                self._check(lib.x3d_diagnostics_at(pointer, i, C.byref(item), C.sizeof(item)))
                found.append(Diagnostic._of(item))
            return tuple(found)
        finally:
            lib.x3d_diagnostics_free(pointer)


class Document(_Handle):
    """A parsed scene that is not running: validate, write or edit it, then open() it. The
    x3d_doc_* editing calls take its `handle`. `warnings` lists what a model import could not
    map. Use it in a with block or close() it."""

    warnings: tuple[Diagnostic, ...] = ()

    def __init__(self, lib, resolver=None):
        super().__init__(lib, lib.x3d_doc_free, resolver)

    def _create(self, function, *args):
        try:
            self._check(function(*args, C.byref(self._ptr)))
        except BaseException:
            self.close()
            raise

    def _import(self, function, *args):
        warnings = C.c_void_p()
        try:
            self._create(lambda *a: function(*a, C.byref(warnings)), *args)
        finally:
            self.warnings = self._diagnostics(warnings)

    def open(self, *, resolver: Resolver | None = None, session: Options | None = None,
             validate: bool = False) -> Session:
        """Run the document, which becomes closed. Without a resolver of its own the session uses
        the one the document was read with. `session` sets x3d_session_options members by name.
        Options the library refuses leave the document open. With `validate=True`, validation
        errors raise ValidationError and also leave the document open. Warnings allow startup."""
        self._handle  # Open, and not from its resolver.
        if validate:
            diagnostics = self.validate()
            if any(d.severity == abi.X3D_DIAGNOSTIC_SEVERITY_ERROR for d in diagnostics):
                raise ValidationError(diagnostics)
        scene = Session(self._lib, resolver)
        # A document's own handler may still be asked for deferred EXTERNPROTOs.
        scene._guards += (self._guard,)
        options = _options(abi.x3d_session_options, session, scene._guard,
                           ("resource_handler", "resource_user"))
        options.resource_handler = scene._handlers[0] if resolver is not None else self._handlers[0]
        scene._keep = (options, self._handlers, self._keep)
        doc = self._lib.take()
        try:
            scene._check(self._lib.x3d_session_create(
                C.byref(doc), C.byref(options), C.byref(scene._ptr)))
        except BaseException:
            scene.close()
            raise
        finally:
            self._lib.put(doc)  # Null once the session has it.
        return scene

    def validate(self) -> tuple[Diagnostic, ...]:
        """What the document breaks in the standard's rules; empty for a valid one."""
        found = C.c_void_p()
        self._check(self._lib.x3d_doc_validate(self._handle, C.byref(found)))
        return self._diagnostics(found)

    def write(self, encoding: str = "xml") -> bytes:
        """The document as "xml", "classic" or "json"."""
        return self._buffer(self._lib.x3d_doc_write, _encoding(encoding))

    @property
    def meta(self) -> tuple[Meta, ...]:
        """The head's meta statements in document order."""
        lib = self._lib
        return tuple(Meta._of(self._struct(abi.x3d_meta_data, lib.x3d_doc_meta_at, i))
                     for i in range(self._count(lib.x3d_doc_meta_count)))


class Node:
    """A node of a session, valid while the session is open."""

    def __init__(self, session, node):
        self._session = session
        self._node = node

    def __eq__(self, other):
        return (isinstance(other, Node) and self._session is other._session
                and self._node.value == other._node.value)

    def __hash__(self):
        return hash(self._node.value)

    def __repr__(self):
        return f"<{type(self).__name__} {self._node.value:#x}>"

    @property
    def handle(self) -> C.c_void_p:
        """The x3d_node pointer, for calls through Library.native."""
        self._session._handle
        return self._node

    @property
    def type(self) -> str:
        """Its X3D node type, such as "Transform"."""
        scene = self._session
        name = abi.x3d_string()
        scene._check(scene._lib.x3d_session_node_type(scene._handle, self._node, C.byref(name)))
        return _text(name)

    @property
    def path(self) -> str:
        """Its path text, which Session.find_path and X3DRC addresses take."""
        return self._session._buffer(self._session._lib.x3d_session_node_path,
                                     self._node).decode("utf-8")

    @property
    def fields(self) -> tuple[Field, ...]:
        """Every field it has, author fields included."""
        scene, lib = self._session, self._session._lib
        found = []
        for i in range(scene._count(lib.x3d_session_field_count, self._node)):
            desc = scene._struct(abi.x3d_field_desc, lib.x3d_session_field_at, self._node, i)
            found.append(Field(copied(desc.name), FieldType(desc.type) if desc.type else None,
                               desc.access))
        return tuple(found)


class Listener:
    """A callback on one field, from Session.listen()."""

    def __init__(self, session, token, native_id):
        self._session = session
        self._token = token
        self._id = native_id

    def remove(self):
        """End the callback. Repeated removal or removal after session close does nothing."""
        scene = self._session
        if self._token in scene._listeners:
            scene._check(scene._lib.x3d_session_remove_field_listener(scene._handle, self._id))
            del scene._listeners[self._token]


class Session(_Handle):
    """A running scene, from Library.load_file(), Library.load_string() or Document.open().

    Use it in a with block or close() it. Any thread may use it, one at a time. Where a method
    takes a node, pass a Node or a DEF name. An `item` is a placement ID of the last snapshot
    or delta, and a `view` an index into the views of set_views(), or None for the viewer."""

    def __init__(self, lib, resolver):
        super().__init__(lib, lib.x3d_session_destroy, resolver)
        self._listeners = {}
        self._tokens = itertools.count(1)
        self._inline_reports = C.c_size_t()
        # One callback for every listener: ctypes must not free one that is running.
        self._listener = self._guard.native(abi.x3d_field_listener, self._heard)

    def _closed(self):
        # Only after native destruction succeeds. A busy session still owns its listeners.
        self._listeners.clear()
        super()._closed()

    def tick(self, now_seconds: float):
        """Advance to this absolute time and deliver the queued writes, events and input."""
        self._check(self._lib.x3d_session_tick(self._handle, now_seconds))

    def set_surface(self, width: int, height: int, pixels_per_point: float = 0):
        """The size in pixels of the surface the host draws on, 800 by 600 before the first call.
        set_window_pointer(), Layout pixel units and screen-sized text measure against it. 0 keeps
        the default density of 96/72 pixels to a point."""
        self._check(self._lib.x3d_session_set_surface(
            self._handle, _unsigned(width, C.c_uint32), _unsigned(height, C.c_uint32), pixels_per_point))

    def set_views(self, views: Sequence[View]):
        """Replace the registered views, at most 16, before ticking. An empty sequence clears them."""
        native = (abi.x3d_view * len(views))()
        for src, dst in zip(views, native):
            dst.struct_size = C.sizeof(dst)
            dst.clip_depth = int(src.zero_to_one)
            dst.world_to_clip = _vector(src.world_to_clip, 16, C.c_float)
            if src.eye is not None:
                dst.has_eye = 1
                dst.eye.position = _vector(src.eye.position, 3, C.c_float)
                dst.eye.up = _vector(src.eye.up, 3, C.c_float)
            if src.pixels is not None:
                dst.width, dst.height = (_unsigned(n, C.c_uint32) for n in src.pixels)
        self._check(self._lib.x3d_session_set_views(self._handle, native, len(native)))

    def snapshot(self, view: int | None = None) -> RenderChanges:
        """Every placement to draw, as `added`. Later deltas count from here."""
        return self._changes(self._lib.x3d_session_snapshot, view)

    def delta(self, view: int | None = None) -> RenderChanges:
        """What changed since the last snapshot or delta."""
        return self._changes(self._lib.x3d_session_delta, view)

    def item_order(self) -> tuple[int, ...]:
        """The live items in scene order, the order to draw them in."""
        args = (self._lib.x3d_session_item_order,)
        count = self._count(*args, None, 0)
        ids = (C.c_uint32 * count)()
        return tuple(ids[:min(self._count(*args, ids, count), count)])

    def item_transform(self, item: int) -> tuple[float, ...]:
        """The placement's column-major world matrix."""
        matrix = (C.c_float * 16)()
        self._check(self._lib.x3d_session_item_transform(
            self._handle, _unsigned(item, C.c_uint32), matrix))
        return tuple(matrix)

    def item_mesh(self, item: int, *, deformed: bool = False) -> Mesh:
        """Copy the placement's mesh. `deformed` gives an H-Anim skin in its current pose instead
        of its rest pose."""
        get = self._lib.x3d_session_item_deformed_mesh if deformed else self._lib.x3d_session_item_mesh
        mesh = C.c_void_p()
        try:
            self._check(get(
                self._handle, _unsigned(item, C.c_uint32), C.byref(mesh)))
            data = abi.x3d_mesh_data()
            self._check(self._lib.x3d_mesh_view(mesh, C.byref(data), C.sizeof(data)))
            n = data.vertex_count
            sets = []
            for i in range(data.texcoord_set_count):
                stream = C.c_void_p()
                self._check(self._lib.x3d_mesh_texcoord_set_at(mesh, i, C.byref(stream)))
                sets.append(_floats(stream, n, 2) or array("f"))

            return Mesh(
                positions=_floats(data.positions, n, 3) or array("f"),
                normals=_floats(data.normals, n, 3),
                indices=array("I", C.string_at(data.indices, data.index_count * 4))
                if data.index_count else array("I"),
                texcoords=_floats(data.texcoords, n, 2), colors=_floats(data.colors, n, 4),
                tangents=_floats(data.tangents, n, 4), fog_depths=_floats(data.fog_depths, n),
                vertex_count=n, topology=data.topology, ccw=bool(data.ccw),
                solid=bool(data.solid), glyph_mesh=bool(data.glyph_mesh),
                color_alpha=bool(data.color_alpha),
                texcoord_set_count=data.texcoord_set_count,
                vertex_attribute_count=data.vertex_attribute_count, texcoord_sets=tuple(sets))
        finally:
            self._lib.x3d_mesh_free(mesh)

    def item_material(self, item: int) -> Material:
        """Copy the placement's material, the front one where faces differ."""
        return self._material(item, lambda front: self._material_data(front))

    def item_back_material(self, item: int) -> Material | None:
        """Copy the placement's Appearance.backMaterial, or None without one."""
        return self._material(item, lambda front: self._material_data(self._back(front)))

    def item_textures(self, item: int, *, back: bool = False) -> tuple[Texture, ...]:
        """Copy the textures of the placement's front or back material."""
        lib = self._lib

        def read(front):
            material = self._back(front) if back else front
            if not material:
                return ()
            return tuple(
                self._texture(lib.x3d_material_texture_at, lib.x3d_material_texture_stage_at, material, i)
                for i in range(self._material_data(material).texture_count))
        return self._material(item, read)

    def _material(self, item, read):
        material = C.c_void_p()
        try:
            self._check(self._lib.x3d_session_item_material(
                self._handle, _unsigned(item, C.c_uint32), C.byref(material)))
            return read(material)
        finally:
            self._lib.x3d_material_free(material)

    def _back(self, front):
        """The back material, borrowed from `front`; null without one."""
        if not self._material_data(front).has_back_material:
            return C.c_void_p()
        back = C.c_void_p()
        self._check(self._lib.x3d_material_back(front, C.byref(back)))
        return back

    def _material_data(self, material):
        if not material:
            return None
        data = abi.x3d_material_data()
        self._check(self._lib.x3d_material_view(material, C.byref(data), C.sizeof(data)))
        return Material._of(data)

    def _texture(self, at, stage_at, *address):
        data = abi.x3d_texture_data()
        self._check(at(*address, C.byref(data), C.sizeof(data)))
        stages = ()
        if stage_at is not None:
            stages = tuple(self._texture(stage_at, None, *address, i) for i in range(data.stage_count))
        size = data.width * data.height * max(data.depth, 1) * 4
        return Texture._of(
            data, urls=texts(data.urls, data.url_count),
            rgba=C.string_at(data.rgba, size) if data.rgba else None, stages=stages,
            tex_coord_gen_parameter=_tuples(data.tex_coord_gen_parameter,
                                            data.tex_coord_gen_parameter_count, 1))

    def item_info(self, item: int) -> ItemInfo:
        """The placement's kind, layer, clipping, fog, render target and shared mesh identity."""
        data = self._struct(abi.x3d_item_info, self._lib.x3d_session_item_info,
                            _unsigned(item, C.c_uint32))
        return ItemInfo._of(data, bounds=Bounds._of(data.bounds),
                            clip_planes=_tuples(data.clip_planes, data.clip_plane_count, 4))

    def item_path(self, item: int) -> tuple[PickStep, ...]:
        """The nodes the placement comes from, as in PickHit.path: from a root node to its Shape.
        Raises X3DError with Status.DETACHED when one has left the scene or moved since the last
        extraction."""
        count, steps = C.c_size_t(), C.c_void_p()
        self._check(self._lib.x3d_session_item_path(
            self._handle, _unsigned(item, C.c_uint32), C.byref(steps), C.byref(count)))
        return self._steps(C.cast(steps, C.POINTER(abi.x3d_pick_step)), count.value)

    def item_lights(self, item: int) -> tuple[int, ...]:
        """Indices into lights() of those that light the placement."""
        args = self._lib.x3d_session_item_lights, _unsigned(item, C.c_uint32)
        count = self._count(*args, None, 0)
        indices = (C.c_uint32 * count)()
        return tuple(indices[:min(self._count(*args, indices, count), count)])

    def lights(self) -> tuple[Light, ...]:
        """The lights of the last extraction."""
        lib, lights = self._lib, C.c_void_p()
        try:
            self._check(lib.x3d_session_lights(self._handle, C.byref(lights)))
            count = C.c_size_t()
            self._check(lib.x3d_lights_count(lights, C.byref(count)))
            found = []
            for i in range(count.value):
                data = abi.x3d_light_data()
                self._check(lib.x3d_lights_at(lights, i, C.byref(data), C.sizeof(data)))
                found.append(Light._of(data, is_global=bool(getattr(data, "global"))))
            return tuple(found)
        finally:
            lib.x3d_lights_free(lights)

    def camera(self, layer: int | None = None) -> Camera:
        """The navigation layer's camera in the last extraction, or that of layers()[layer]."""
        if layer is None:
            return Camera._of(self._struct(abi.x3d_camera_data, self._lib.x3d_session_camera))
        return Camera._of(self._struct(abi.x3d_camera_data, self._lib.x3d_session_layer_camera,
                                       _unsigned(layer)))

    def layers(self) -> tuple[Layer, ...]:
        """The layers to draw, back to front."""
        lib = self._lib
        return tuple(Layer._of(self._struct(abi.x3d_layer_data, lib.x3d_session_layer_at, i))
                     for i in range(self._count(lib.x3d_session_layer_count)))

    def environment(self, layer: int | None = None) -> Environment:
        """The navigation layer's Background, Fog and headlight, or those of layers()[layer]."""
        lib, env = self._lib, C.c_void_p()
        try:
            self._check(lib.x3d_session_environment(self._handle, C.byref(env)) if layer is None else
                        lib.x3d_session_layer_environment(self._handle, _unsigned(layer), C.byref(env)))
            data = abi.x3d_environment_data()
            self._check(lib.x3d_environment_view(env, C.byref(data), C.sizeof(data)))
            faces = []
            for i in range(6):
                try:
                    faces.append(self._texture(lib.x3d_environment_face, None, env, i))
                except X3DError as error:
                    if error.status != abi.X3D_ERR_NOT_FOUND:
                        raise
                    faces.append(None)
            return Environment._of(
                data, faces=tuple(faces),
                sky_color=_tuples(data.sky_color, data.sky_color_count, 3),
                sky_angle=_tuples(data.sky_angle, data.sky_angle_count, 1),
                ground_color=_tuples(data.ground_color, data.ground_color_count, 3),
                ground_angle=_tuples(data.ground_angle, data.ground_angle_count, 1))
        finally:
            lib.x3d_environment_free(env)

    def bounds(self) -> Bounds:
        """The world box of every placement in the last extraction."""
        box = abi.x3d_bounds()
        self._check(self._lib.x3d_session_bounds(self._handle, C.byref(box)))
        return Bounds._of(box)

    def write_glb(self, *, image_resolver: Resolver | None = None, **options) -> bytes:
        """The placements of the last snapshot or delta, their lights, camera and animation as
        binary glTF, without meshes before the first one. The resolver supplies image bytes for
        texture urls, which stay urls without it. Keywords set x3d_glb_options members."""
        native = _options(abi.x3d_glb_options, options, self._guard, ("image_handler", "image_user"))
        native.image_handler = _resource_handler(self._lib, self._guard, image_resolver)
        return self._buffer(self._lib.x3d_session_write_glb, C.byref(native))

    def render_audio(self, frames: int, channels: int = 2, sample_rate: float = 48000) -> array:
        """The next `frames` of the mix, interleaved. Needs the enable_audio session option."""
        if not 0 < frames <= 16384 or not 0 < channels <= 32:
            raise ValueError(f"expected 1 to 16384 frames and 1 to 32 channels, not {frames} and {channels}")
        out = (C.c_float * (frames * channels))()
        self._check(self._lib.x3d_session_render_audio(self._handle, out, frames, channels, sample_rate))
        return array("f", bytes(out))

    # Input for the next tick. The calls need the `interaction` session option.

    def set_pointer(self, origin, direction, *, screen=(0.5, 0.5), button: bool = False,
                    present: bool = True, modifiers: int = 0):
        """Point along a world ray. `screen` is the cursor in the view, 0 to 1 from the lower left."""
        pointer = abi.x3d_pointer(
            screen_x=screen[0], screen_y=screen[1], ray_origin=_vector(origin, 3, C.c_float),
            ray_direction=_vector(direction, 3, C.c_float), present=bool(present), button=bool(button),
            modifiers=_unsigned(modifiers, C.c_uint32))
        pointer.struct_size = C.sizeof(pointer)
        self._check(self._lib.x3d_session_set_pointer(self._handle, C.byref(pointer)))

    def set_window_pointer(self, x: float, y: float, *, button: bool = False, present: bool = True,
                           modifiers: int = 0):
        """Point at a pixel of the set_surface() size, counted from the top left as windows do.
        The library works out the ray with the session's own cameras. A click is a call with
        `button`, a tick, a call without it and a tick."""
        pointer = abi.x3d_window_pointer(x=x, y=y, present=bool(present), button=bool(button),
                                         modifiers=_unsigned(modifiers, C.c_uint32))
        pointer.struct_size = C.sizeof(pointer)
        self._check(self._lib.x3d_session_set_window_pointer(self._handle, C.byref(pointer)))

    def pointer_target(self) -> PointerTarget:
        """What is under the pointer, for cursor feedback."""
        return PointerTarget._of(self._struct(abi.x3d_pointer_target, self._lib.x3d_session_pointer_target))

    def nav_key(self, direction: str, down: bool):
        """Press or release the key that walks "forward" or "back", or turns "left" or "right".
        It is held until released, and moves the viewer at each tick."""
        if direction not in _NAV_KEYS:
            raise ValueError(f"unknown direction {direction!r}: expected one of {', '.join(map(repr, _NAV_KEYS))}")
        self._check(self._lib.x3d_session_set_nav_key(self._handle, _NAV_KEYS[direction], bool(down)))

    def key(self, character: str, down: bool):
        """Press or release a character key for the scene's KeySensors. nav_key() walks."""
        self._check(self._lib.x3d_session_key_character(
            self._handle, _name(character), bool(down)))

    def action_key(self, code: int, down: bool):
        """Press or release a KeySensor action key, 1 to 20."""
        self._check(self._lib.x3d_session_action_key(self._handle, code, bool(down)))

    def modifier_key(self, which: int, down: bool):
        """Press or release shift (1), control (2) or alt (3)."""
        self._check(self._lib.x3d_session_modifier_key(self._handle, which, bool(down)))

    def set_viewer_pose(self, camera_to_world: Sequence[float] | None):
        """Place the viewer with a rigid column-major matrix; None returns to the viewpoint."""
        matrix = None if camera_to_world is None else _vector(camera_to_world, 16, C.c_float)
        self._check(self._lib.x3d_session_set_viewer_pose(self._handle, matrix))

    def navigation(self) -> Navigation:
        """The navigation mode, speed and avatar size, and the bound viewpoint's index."""
        return Navigation._of(self._struct(abi.x3d_navigation_data, self._lib.x3d_session_navigation))

    def viewpoints(self) -> tuple[Viewpoint, ...]:
        """The scene's viewpoints in document order."""
        lib = self._lib
        found = []
        for i in range(self._count(lib.x3d_session_viewpoint_count)):
            data = self._struct(abi.x3d_viewpoint_data, lib.x3d_session_viewpoint_at, i)
            found.append(Viewpoint._of(data, node=Node(self, C.c_void_p(data.node)),
                                       def_name=_text(getattr(data, "def"))))
        return tuple(found)

    def bind_viewpoint(self, index: int):
        """Select an entry of viewpoints() on the next tick."""
        self._check(self._lib.x3d_session_bind_viewpoint(self._handle, _unsigned(index)))

    def script_log(self) -> str:
        """What Scripts printed, and the errors they raised, since the last call."""
        return self._buffer(self._lib.x3d_session_script_log).decode("utf-8", "replace")

    def x3drc_listen(self, policy: str | os.PathLike | Mapping[str, Any]) -> int:
        """Let X3DRC clients control the session at ws://127.0.0.1:<port>/x3drc, and return the
        port. `policy` is the path of a policy file, or the policy itself as a mapping. Each tick
        answers the clients. Listening again closes the listener before."""
        if isinstance(policy, Mapping):
            listen, argument = self._lib.x3d_session_x3drc_listen_text, _name(json.dumps(dict(policy)))
        else:
            listen, argument = self._lib.x3d_session_x3drc_listen, _name(os.fspath(policy))
        port = C.c_uint16()
        self._check(listen(self._handle, argument, C.byref(port)))
        return port.value

    def x3drc_disconnect(self):
        """Close the X3DRC listener and its clients, if any. close() does so too."""
        self._check(self._lib.x3d_session_x3drc_disconnect(self._handle))

    def inline_diagnostics(self) -> tuple[ResourceDiagnostic, ...]:
        """The Inline and Inline-loaded files that did not load, or loaded with warnings, since the
        last call. The first call has those of the load."""
        lib, found = self._lib, C.c_void_p()
        try:
            self._check(lib.x3d_session_inline_diagnostics(
                self._handle, C.byref(self._inline_reports), C.byref(found)))
            count = C.c_size_t()
            self._check(lib.x3d_resource_diagnostics_count(found, C.byref(count)))
            reports = []
            for i in range(count.value):
                data = abi.x3d_resource_diagnostic()
                self._check(lib.x3d_resource_diagnostics_at(found, i, C.byref(data), C.sizeof(data)))
                reports.append(ResourceDiagnostic._of(data))
            return tuple(reports)
        finally:
            lib.x3d_resource_diagnostics_free(found)

    def rejected_routes(self) -> tuple[Diagnostic, ...]:
        """The authored ROUTEs the session could not bind."""
        found = C.c_void_p()
        self._check(self._lib.x3d_session_route_report(self._handle, None, C.byref(found)))
        return self._diagnostics(found)

    def pick(self, origin, direction, view: int | None = None) -> PickHit | None:
        """The nearest hit on a world ray, or None. With a view, its eye chooses the LOD levels
        and turns the Billboards."""
        query = abi.x3d_pick_query(source=PickSource.RAY)
        query.ray = abi.x3d_ray(_vector(origin, 3, C.c_float), _vector(direction, 3, C.c_float))
        return self._nearest(view, query)

    def pick_pixel(self, view: int, x: float, y: float) -> PickHit | None:
        """The nearest hit through a pixel of a registered view, or None. Pixels count from the
        lower left of its `pixels` size."""
        return self._nearest(view, abi.x3d_pick_query(source=PickSource.PIXEL, x=x, y=y))

    def _nearest(self, view, query):
        query.struct_size = C.sizeof(query)
        hit = abi.x3d_pick_hit()
        count = C.c_size_t()
        self._check(self._lib.x3d_session_pick(
            self._handle, _view(view), C.byref(query), C.byref(hit), C.sizeof(hit), 1,
            C.byref(count)))
        if not count.value:
            return None
        item = None if hit.item_id == 0xffffffff else hit.item_id
        return PickHit(item, hit.distance, tuple(hit.point), tuple(hit.normal),
                       self._found(hit.shape), self._found(hit.geometry),
                       self._steps(hit.path, hit.path_count))

    def _steps(self, steps, count):
        return tuple(PickStep(self._found(step.node), _text(getattr(step, "def")),
                              _text(step.field), step.index, bool(step.enters_inline),
                              _text(step.proto_name)) for step in steps[:count])

    def _found(self, node):
        return Node(self, C.c_void_p(node)) if node else None

    def _changes(self, extract, view):
        delta = C.c_void_p()
        try:
            self._check(extract(self._handle, _view(view), C.byref(delta)))
            data = abi.x3d_render_changes()
            self._check(self._lib.x3d_delta_view(delta, C.byref(data), C.sizeof(data)))
            changes = {}
            for name, kind in data._fields_:
                value = getattr(data, name)
                if kind is abi.x3d_item_ids:
                    changes[name] = tuple(value.data[:value.count]) if value.count else ()
                else:
                    changes[name] = value if name == "replacement" else bool(value)
            return RenderChanges(**changes)
        finally:
            self._lib.x3d_delta_free(delta)

    def node(self, def_name: str) -> Node:
        """The node a DEF name binds."""
        return Node(self, self._node(def_name))

    def find_path(self, path: str) -> Node:
        """The node a path text names, such as "Inline::Name" or "/roots/0/children/1"."""
        node = C.c_void_p()
        self._check(self._lib.x3d_session_find_path(
            self._handle, _name(path), C.byref(node)))
        return Node(self, node)

    def _node(self, node):
        if not isinstance(node, (Node, str)):
            raise TypeError(f"expected a Node or a DEF name, not {type(node).__name__}")
        if isinstance(node, Node):
            if node._session is not self:
                raise ValueError("the node belongs to another session")
            return node._node
        found = C.c_void_p()
        self._check(self._lib.x3d_session_find_def(
            self._handle, _name(node), C.byref(found)))
        return found

    def get_field(self, node: str | Node, field: str) -> Any:
        """The field's current value: a number, bool or str, a tuple of components for a vector,
        colour, rotation or matrix, an Image, or a tuple of those for an MF field."""
        return self._read(self._node(node), field)

    def _read(self, node, field):
        name = _name(field)
        owned = C.c_void_p()
        try:
            self._check(self._lib.x3d_session_get_field(self._handle, node, name, C.byref(owned)))
            view = abi.x3d_value()
            self._check(self._lib.x3d_field_value_view(owned, C.byref(view)))
            return _fields.decode(view)
        finally:
            self._lib.x3d_field_value_free(owned)

    def set_field(self, node: str | Node, field: str, value):
        """Queue a write to an inputOutput field for the next tick. Takes the values get_field()
        returns, and any sequence for a tuple."""
        self._send(self._lib.x3d_session_set_field, node, field, value)

    def post_event(self, node: str | Node, field: str, value):
        """Queue an event to an inputOutput or inputOnly field for the next tick."""
        self._send(self._lib.x3d_session_post_event, node, field, value)

    def _send(self, send, node, field, value):
        node = self._node(node)
        name = _name(field)
        desc = self._struct(abi.x3d_field_desc, self._lib.x3d_session_find_field, node, name)
        try:
            encoded = _fields.encode(desc.type, value)
        except (TypeError, ValueError, OverflowError) as error:
            kind = FieldType(desc.type).name if desc.type else "no C type"
            raise renamed(error, f"{field} ({kind})") from None
        self._check(send(self._handle, node, name, C.byref(encoded)))

    def listen(self, node: str | Node, field: str, callback: Callable[[Any], None]) -> Listener:
        """Call `callback(value)` for each event of the field, inside the tick that delivers it.
        An exception from it is raised by that tick, after the tick completes. An inputOutput
        field can also be named by its ROUTE source alias, such as translation_changed."""
        if not callable(callback):
            raise TypeError(f"expected a callable, not {type(callback).__name__}")
        token, native = next(self._tokens), C.c_uint64()
        self._listeners[token] = callback
        try:
            self._check(self._lib.x3d_session_add_field_listener(
                self._handle, self._node(node), _name(field), self._listener,
                token, C.byref(native)))
        except BaseException:
            del self._listeners[token]
            raise
        return Listener(self, token, native.value)

    def _heard(self, token, node, field, value):
        callback = self._listeners.get(token)
        if callback is not None:
            callback(_fields.decode(value[0]))

    # Edits to the running scene. No parent names the root nodes. insert() without a
    # field takes the child's containerField. The render feed follows at the next tick.

    @staticmethod
    def _names_field(parent, field):
        if parent is not None and field is None:
            raise TypeError("name the parent's field, such as 'children'")

    def _slot(self, parent, field):
        return (None if parent is None else self._node(parent)), _optional(field)

    def children(self, parent: str | Node | None = None, field: str | None = None) -> tuple[Node, ...]:
        """The nodes in the `field` of a parent, or the scene's root nodes."""
        self._names_field(parent, field)
        slot = self._slot(parent, field)
        nodes = (C.c_void_p * self._count(self._lib.x3d_session_child_count, *slot))()
        self._count(self._lib.x3d_session_children, *slot, nodes, len(nodes))
        return tuple(Node(self, C.c_void_p(node)) for node in nodes if node)

    def create_nodes(self, source: str, capacity: int = 256) -> tuple[Node, ...]:
        """Parse X3D text into at most `capacity` new root nodes outside the scene, to insert()."""
        nodes = (C.c_void_p * _unsigned(capacity))()
        n = self._count(self._lib.x3d_session_create_nodes, _name(source),
                        nodes, capacity)
        return tuple(Node(self, C.c_void_p(nodes[i])) for i in range(n))

    def create_diagnostics(self) -> tuple[Diagnostic, ...]:
        """What the last create_nodes() text lost: dropped content and ROUTEs that do not bind."""
        found = C.c_void_p()
        self._check(self._lib.x3d_session_create_diagnostics(self._handle, C.byref(found)))
        return self._diagnostics(found)

    def hints(self) -> tuple[Diagnostic, ...]:
        """Valid content that has no effect, such as an empty first view or an animation nothing starts.

        Call after the first tick(). It walks the whole scene.
        """
        found = C.c_void_p()
        self._check(self._lib.x3d_session_hints(self._handle, C.byref(found)))
        return self._diagnostics(found)

    def insert(self, child: str | Node, parent: str | Node | None = None, field: str | None = None,
               index: int | None = None):
        """Place a created node, or another use of one in the scene; at the end without an index."""
        self._check(self._lib.x3d_session_insert(
            self._handle, *self._slot(parent, field), SIZE_MAX if index is None else _unsigned(index),
            self._node(child)))

    def remove(self, parent: str | Node | None, field: str | None, index: int):
        """Take out the node at `index` of the `field` of a parent, or of the root nodes."""
        self._names_field(parent, field)
        self._check(self._lib.x3d_session_remove(self._handle, *self._slot(parent, field), _unsigned(index)))

    def add_route(self, source: str | Node, output: str, target: str | Node, input: str):
        """Route the `output` field of one node to the `input` field of another."""
        self._route(self._lib.x3d_session_add_route, source, output, target, input)

    def remove_route(self, source: str | Node, output: str, target: str | Node, input: str):
        """Take out a ROUTE of the scene or of add_route()."""
        self._route(self._lib.x3d_session_remove_route, source, output, target, input)

    def edit(self, edits: Sequence[SceneEdit]):
        """Make several edits as one change of the scene, or none of them. A node that moves
        never leaves the scene. An X3DError has the index of the refused edit in `edit`."""
        native = (abi.x3d_scene_edit * len(edits))()
        optional = lambda node: None if node is None else self._node(node)
        for src, dst in zip(edits, native):
            if not isinstance(src, SceneEdit):
                raise TypeError(f"expected a SceneEdit, not {type(src).__name__}")
            if src.kind not in _EDIT_KINDS:
                raise ValueError(f"unknown edit kind {src.kind!r}: expected one of {', '.join(_EDIT_KINDS)}")
            dst.struct_size = C.sizeof(dst)
            dst.kind = _EDIT_KINDS[src.kind]
            dst.node = self._node(src.node)
            dst.field = _optional(src.field)
            dst.into, dst.before, dst.to = optional(src.into), optional(src.before), optional(src.to)
            dst.to_field = _optional(src.to_field)
            if src.leave is not None:
                parent, field, index = src.leave
                dst.has_from = 1
                dst.from_parent = optional(parent)
                dst.from_field = _optional(field)
                dst.from_index = SIZE_MAX if index is None else _unsigned(index)
        failed = C.c_size_t()
        try:
            self._check(self._lib.x3d_session_edit(self._handle, native, len(edits), C.byref(failed)))
        except X3DError as e:
            if failed.value < len(edits):
                e.edit = failed.value
            raise

    def write(self, node: str | Node | None = None, encoding: str = "xml", *, max_bytes: int = 0,
              omitted: list[Diagnostic] | None = None) -> bytes:
        """The running scene, or one node with what is below it, as "xml", "classic" or "json" text
        that loads as the same scene. `omitted` receives a warning for each ROUTE the text cannot say."""
        found = C.c_void_p()
        text = self._buffer(self._lib.x3d_session_write, None if node is None else self._node(node),
                            _encoding(encoding), _unsigned(max_bytes), after=(C.byref(found),))
        left = self._diagnostics(found)
        if omitted is not None:
            omitted.extend(left)
        return text

    def _route(self, edit, source, output, target, input):
        self._check(edit(self._handle, self._node(source), _name(output),
                         self._node(target), _name(input)))

    def item_metadata(self, item: int) -> tuple[Metadata, ...]:
        """Metadata along a live item's path, from the outermost group to the shape."""
        return self._metadata(_unsigned(item, C.c_uint32), self._lib.x3d_session_item_metadata_count,
                              self._lib.x3d_session_item_metadata_at)

    def _metadata(self, parent, count, get):
        n = C.c_size_t()
        self._check(count(self._handle, parent, C.byref(n)))
        nodes = []
        for i in range(n.value):
            node = C.c_void_p()
            self._check(get(self._handle, parent, i, C.byref(node)))
            nodes.append(Metadata(self, node))
        return tuple(nodes)


class Metadata(Node):
    """A metadata node of a session. A set's members are its `children`, or `metadata[name]`."""

    @property
    def name(self) -> str:
        """Its name field."""
        return self._session._read(self._node, "name")

    @property
    def reference(self) -> str:
        """Its reference field: the standard or class that defines it."""
        return self._session._read(self._node, "reference")

    @property
    def value(self) -> tuple:
        """The typed elements of a leaf node."""
        return self._session._read(self._node, "value")

    @property
    def children(self) -> tuple[Metadata, ...]:
        """The members of a MetadataSet, or the metadata of another node."""
        lib = self._session._lib
        return self._session._metadata(self._node, lib.x3d_session_metadata_count,
                                       lib.x3d_session_metadata_at)

    def __getitem__(self, name: str) -> Metadata:
        for child in self.children:
            if child.name == name:
                return child
        raise KeyError(name)

    def feature_properties(self, feature_id: int) -> Metadata:
        """Look up one resolved feature ID in this property table."""
        scene = self._session
        row = C.c_void_p()
        scene._check(scene._lib.x3d_session_feature_properties(
            scene._handle, self._node, _unsigned(feature_id), C.byref(row)))
        return Metadata(scene, row)


class Tileset(_Handle):
    """An open 3D Tiles tileset, from Library.load_tileset(). Use it in a with block."""

    def tick(self, views: Sequence[TileView], maximum_error_pixels: float = 16) -> TileSelection:
        """Select the tiles that show at most this error to every view, requesting what is
        missing. No views release the resident tiles. Close the selection after use."""
        if len(views) > 16:
            raise ValueError(f"expected at most 16 views, not {len(views)}")
        inputs = (abi.x3d_tile_view * len(views))()
        for v, native in zip(views, inputs):
            native.struct_size = C.sizeof(native)
            native.eye = _vector(v.eye, 3)
            native.vertical_fov = v.vertical_fov
            native.clip_depth = int(v.zero_to_one)
            native.height_pixels = v.height_pixels
            if v.world_to_clip is not None:
                native.world_to_clip = _vector(v.world_to_clip, 16, C.c_float)
        selection = TileSelection(self._lib, self._lib.x3d_tile_selection_free)
        try:
            self._check(self._lib.x3d_tileset_tick(
                self._handle, inputs, len(inputs), maximum_error_pixels, C.byref(selection._ptr)))
            return selection
        except BaseException:
            # The native tick can succeed even if a Python resolver raised.
            selection.close()
            raise


class TileSelection(_Handle):
    """The tiles one tick selected. It outlives later ticks and the tileset."""

    @property
    def pending(self) -> bool:
        """Whether requests are outstanding, so that another tick may refine the selection."""
        pending = C.c_uint8()
        self._check(self._lib.x3d_tile_selection_pending(self._handle, C.byref(pending)))
        return bool(pending.value)

    @property
    def errors(self) -> tuple[str, ...]:
        """Why content of the visible tiles could not load."""
        count = C.c_size_t()
        self._check(self._lib.x3d_tile_selection_error_count(self._handle, C.byref(count)))
        errors = []
        for i in range(count.value):
            message = abi.x3d_string()
            self._check(self._lib.x3d_tile_selection_error_at(self._handle, i, C.byref(message)))
            errors.append(_text(message))
        return tuple(errors)

    @property
    def contents(self) -> tuple[TileContent, ...]:
        """The models to draw."""
        count = C.c_size_t()
        self._check(self._lib.x3d_tile_selection_count(self._handle, C.byref(count)))
        contents = []
        for i in range(count.value):
            info = abi.x3d_tile_content()
            self._check(self._lib.x3d_tile_selection_at(self._handle, i, C.byref(info),
                                                             C.sizeof(info)))
            contents.append(TileContent(_text(info.tileset_uri), _text(info.uri),
                                        info.group if info.has_group else None,
                                        info.placement_count, self, i))
        return tuple(contents)


@dataclass(frozen=True)
class TileContent:
    """One selected model: where it came from, its tile content group (or None) and the number
    of places to draw it. Readable while its selection is open."""
    tileset_uri: str
    uri: str
    group: int | None
    placement_count: int
    _selection: TileSelection = field(repr=False)
    _index: int = field(repr=False)

    @property
    def placements(self) -> tuple[tuple[float, ...], ...]:
        """The column-major matrix, in double precision, of each place to draw the model."""
        selection = self._selection
        matrix = (C.c_double * 16)()
        result = []
        for i in range(self.placement_count):
            selection._check(selection._lib.x3d_tile_selection_placement_at(
                selection._handle, self._index, i, matrix))
            result.append(tuple(matrix))
        return tuple(result)

    def open_scene(self, *, resolver: Resolver | None = None,
                   session: Options | None = None) -> Session:
        """Run this model in a session of its own, in its local coordinates."""
        with self.document() as doc:
            return doc.open(resolver=resolver, session=session)

    def document(self) -> Document:
        """An independent copy of this model as a document."""
        selection = self._selection
        doc = Document(selection._lib)
        doc._create(selection._lib.x3d_tile_selection_document, selection._handle, self._index)
        return doc
