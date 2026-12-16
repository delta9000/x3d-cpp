"""Embed x3d-cpp with its C ABI. A Library loads sessions and tilesets."""
from __future__ import annotations

from array import array
import ctypes as C
from dataclasses import dataclass, field, fields, make_dataclass
from operator import index
import os
import warnings
from typing import Callable, Sequence

from . import _fields
from . import _layout as abi
from ._fields import Image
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


@dataclass(frozen=True)
class Mesh:
    """A copy of one placement's mesh. Arrays are flat; None marks an absent stream."""
    positions: array            # 'f', 3 per vertex
    normals: array | None       # 'f', 3 per vertex
    indices: array              # 'I'
    texcoords: array | None     # 'f', 2 per vertex (set 0)
    colors: array | None        # 'f', RGBA per vertex
    tangents: array | None      # 'f', 4 per vertex
    fog_depths: array | None    # 'f', 1 per vertex
    vertex_count: int
    topology: int               # 1 triangles, 2 lines, 3 points
    ccw: bool
    solid: bool
    glyph_mesh: bool
    color_alpha: bool
    texcoord_set_count: int
    vertex_attribute_count: int


def _material_value(value):
    return tuple(value) if isinstance(value, C.Array) else value


# Every x3d_material_data member, as copied Python values (arrays become tuples).
Material = make_dataclass(
    "Material", [(name, object) for name, _ in abi.x3d_material_data._fields_], frozen=True)
Material.__doc__ = "A copy of one placement's x3d_material_data; see the C API render feed."


@dataclass(frozen=True)
class ViewEye:
    position: tuple[float, float, float]
    up: tuple[float, float, float] = (0, 1, 0)


@dataclass(frozen=True)
class PickHit:
    item_id: int | None
    distance: float
    point: tuple[float, float, float]
    normal: tuple[float, float, float]


@dataclass(frozen=True)
class TileLimits:
    """Zero keeps the corresponding SDK budget."""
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
    eye: tuple[float, float, float] = (0, 0, 0)
    vertical_fov: float = 0.7853981633974483
    height_pixels: float = 1080
    world_to_clip: Sequence[float] | None = None
    zero_to_one: bool = False


def _unsigned(value, ctype=C.c_size_t):
    value = index(value)
    if value < 0 or value > ctype(-1).value:
        raise OverflowError("value outside unsigned range")
    return value


def _vector(values, count, component=C.c_double):
    if len(values) != count:
        raise ValueError(f"expected {count} components")
    return (component * count)(*values)


def _text(view):
    return C.string_at(view.data, view.size).decode("utf-8")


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

    @property
    def native(self) -> C.CDLL:
        """The loaded library with every x3d_c.h function declared for ctypes."""
        return self._lib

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
            source, len(source), 0, base, session._callbacks[0], None, C.byref(doc))
        return session._finish_load(doc, status)

    def load_tileset(self, source: str | bytes, document_uri: str, *, resolver: Resolver,
                     inline_resolver: Resolver | None = None, limits: TileLimits = TileLimits(),
                     origin: OriginFrame = OriginFrame()) -> Tileset:
        """Resolve tile bytes with resolver and model urls with inline_resolver (or resolver without one).

        glTF and GLB models, embedded ones included, are imported by the adapter."""
        if isinstance(source, str):
            source = source.encode("utf-8")
        if not isinstance(source, bytes):
            raise TypeError("source must be str or bytes")
        tiles = Tileset(self._lib, self._lib.x3d_tileset_destroy, resolver, inline_resolver)
        options = abi.x3d_tileset_options()
        options.struct_size = C.sizeof(options)
        options.asset_handler, options.inline_handler = tiles._callbacks
        options.origin = _vector(origin.origin, 3)
        if origin.basis is not None:
            options.basis = _vector(origin.basis, 9)
        for member in fields(TileLimits):
            setattr(options, member.name, _unsigned(getattr(limits, member.name)))
        tiles._check(self._lib.x3d_tileset_create(
            source, len(source), _cstring(document_uri.encode("utf-8")), C.byref(options),
            C.byref(tiles._ptr)))
        return tiles


class _Handle:
    def __init__(self, lib, release, *resolvers):
        self._lib = lib
        self._release = release
        self._ptr = C.c_void_p()
        self._resolvers = tuple(_Resolver(fn) for fn in resolvers)
        self._callbacks = tuple(abi.ResourceHandler(r.fetch) if r.resolve is not None
                                else abi.ResourceHandler() for r in self._resolvers)

    def _check(self, status):
        error = None
        for resolver in self._resolvers:
            resolver.buffer = None
            if error is None:
                error = resolver.error
            resolver.error = None
        if error is not None:
            raise error
        if status:
            raise X3DError(status, self._lib.x3d_last_error().decode("utf-8", "replace"))

    @property
    def _handle(self):
        kind = type(self).__name__
        if any(r.active for r in self._resolvers):
            raise RuntimeError(f"{kind} call from its resolver")
        if not self._ptr:
            raise RuntimeError(f"{kind} is closed")
        return self._ptr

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
        if self._ptr:
            status = self._release(self._handle)
            if not status:
                self._ptr = C.c_void_p()
                self._callbacks = ()
            self._check(status)
            self._resolvers = ()


class Session(_Handle):
    """Use a session returned by Library in a with block. Any thread may use it, one at a time."""

    def __init__(self, lib, resolver):
        super().__init__(lib, lib.x3d_session_destroy, resolver)

    def _finish_load(self, doc, status):
        try:
            self._check(status)
            options = abi.x3d_session_options()
            options.struct_size = C.sizeof(options)
            options.resource_handler = self._callbacks[0]
            self._check(self._lib.x3d_session_create_with_options(
                C.byref(doc), C.byref(options), C.byref(self._ptr)))
            return self
        except BaseException:
            self.close()
            raise
        finally:
            # create consumes and clears doc after argument checks.
            self._lib.x3d_doc_free(doc)

    @property
    def handle(self) -> C.c_void_p:
        """The x3d_session pointer for calls through Library.native."""
        return self._handle

    def tick(self, now_seconds: float):
        self._check(self._lib.x3d_session_tick(self._handle, now_seconds))

    def set_view_volumes(self, matrices: Sequence[Sequence[float]],
                         eyes: Sequence[ViewEye] | None = None, *,
                         zero_to_one: bool = False,
                         pixels: Sequence[tuple[int, int]] | None = None):
        """Replace up to 16 column-major world-to-clip matrices before ticking."""
        count = len(matrices)
        if count > 16:
            raise ValueError("at most 16 view volumes")
        data = (C.c_float * (16 * count))()
        for i, matrix in enumerate(matrices):
            data[i*16:(i+1)*16] = _vector(matrix, 16, C.c_float)
        native = sizes = None
        if eyes is not None:
            if len(eyes) != count:
                raise ValueError("expected one eye per view volume")
            native = (abi.x3d_view_eye * count)()
            for src, dst in zip(eyes, native):
                dst.position = _vector(src.position, 3, C.c_float)
                dst.up = _vector(src.up, 3, C.c_float)
        if pixels is not None:
            if len(pixels) != count:
                raise ValueError("expected one pixel size per view volume")
            sizes = (C.c_int32 * (2 * count))()
            for i, (w, h) in enumerate(pixels):
                if not (0 < w < 2**31 and 0 < h < 2**31):
                    raise ValueError("invalid pixel dimensions")
                sizes[2*i:2*i+2] = w, h
        self._check(self._lib.x3d_session_set_view_volumes_ex(
            self._handle, data, native, sizes, count, int(zero_to_one)))

    def snapshot(self, view: int | None = None) -> RenderChanges:
        if view is not None:
            return self._changes(self._lib.x3d_session_snapshot_view, _unsigned(view, C.c_uint32))
        return self._changes(self._lib.x3d_session_snapshot)

    def delta(self, view: int | None = None) -> RenderChanges:
        if view is not None:
            return self._changes(self._lib.x3d_session_delta_view, _unsigned(view, C.c_uint32))
        return self._changes(self._lib.x3d_session_delta)

    def item_transform(self, item: int) -> tuple[float, ...]:
        """Column-major world matrix from the latest snapshot or delta."""
        matrix = (C.c_float * 16)()
        self._check(self._lib.x3d_session_item_transform(
            self._handle, _unsigned(item, C.c_uint32), matrix))
        return tuple(matrix)

    def item_mesh(self, item: int) -> Mesh:
        """Copy the placement's mesh from the latest snapshot or delta."""
        mesh = C.c_void_p()
        try:
            self._check(self._lib.x3d_session_item_mesh(
                self._handle, _unsigned(item, C.c_uint32), C.byref(mesh)))
            data = abi.x3d_mesh_data()
            self._check(self._lib.x3d_mesh_view(mesh, C.byref(data)))
            n = data.vertex_count

            def floats(pointer, width):
                return array("f", pointer[:n * width]) if pointer and n else None

            return Mesh(
                positions=floats(data.positions, 3) or array("f"),
                normals=floats(data.normals, 3),
                indices=array("I", data.indices[:data.index_count]) if data.index_count
                else array("I"),
                texcoords=floats(data.texcoords, 2), colors=floats(data.colors, 4),
                tangents=floats(data.tangents, 4), fog_depths=floats(data.fog_depths, 1),
                vertex_count=n, topology=data.topology, ccw=bool(data.ccw),
                solid=bool(data.solid), glyph_mesh=bool(data.glyph_mesh),
                color_alpha=bool(data.color_alpha),
                texcoord_set_count=data.texcoord_set_count,
                vertex_attribute_count=data.vertex_attribute_count)
        finally:
            self._lib.x3d_mesh_free(mesh)

    def item_material(self, item: int) -> Material:
        """Copy the placement's front material from the latest snapshot or delta."""
        material = C.c_void_p()
        try:
            self._check(self._lib.x3d_session_item_material(
                self._handle, _unsigned(item, C.c_uint32), C.byref(material)))
            data = abi.x3d_material_data()
            self._check(self._lib.x3d_material_view(material, C.byref(data)))
            return Material(**{name: _material_value(getattr(data, name))
                               for name, _ in data._fields_})
        finally:
            self._lib.x3d_material_free(material)

    def pick(self, origin, direction, view: int | None = None) -> PickHit | None:
        """Nearest hit on a world ray. An indexed ray tests the navigation layer."""
        ray = abi.x3d_ray(_vector(origin, 3, C.c_float), _vector(direction, 3, C.c_float))
        if view is None:
            return self._nearest(self._lib.x3d_session_pick, C.byref(ray))
        return self._nearest(self._lib.x3d_session_pick_view,
                             _unsigned(view, C.c_uint32), C.byref(ray))

    def pick_pixel(self, view: int, x: float, y: float) -> PickHit | None:
        """Nearest hit through a lower-left pixel of a registered view."""
        return self._nearest(self._lib.x3d_session_pick_pixel, _unsigned(view, C.c_uint32), x, y)

    def _nearest(self, query, *args):
        hit = abi.x3d_pick_hit()
        count = C.c_size_t()
        self._check(query(self._handle, *args, C.byref(hit), 1, C.byref(count)))
        if not count.value:
            return None
        item = None if hit.item_id == 0xffffffff else hit.item_id
        return PickHit(item, hit.distance, tuple(hit.point), tuple(hit.normal))

    def _changes(self, extract, *args):
        delta = C.c_void_p()
        try:
            self._check(extract(self._handle, *args, C.byref(delta)))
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
        return self._read(self._node(def_name), field)

    def _read(self, node, field):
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

    def item_metadata(self, item: int) -> tuple[Metadata, ...]:
        """Metadata along a live item's path, from the outermost group to the shape."""
        return self._metadata(_unsigned(item, C.c_uint32), self._lib.x3d_session_item_metadata_count,
                              self._lib.x3d_session_item_metadata_get)

    def _metadata(self, parent, count, get):
        n = C.c_size_t()
        self._check(count(self._handle, parent, C.byref(n)))
        nodes = []
        for i in range(n.value):
            node = C.c_void_p()
            self._check(get(self._handle, parent, i, C.byref(node)))
            nodes.append(Metadata(self, node))
        return tuple(nodes)


class Metadata:
    """A metadata node borrowed from a live session."""

    def __init__(self, session, node):
        self._session = session
        self._node = node

    @property
    def name(self) -> str:
        return self._session._read(self._node, "name")

    @property
    def reference(self) -> str:
        return self._session._read(self._node, "reference")

    @property
    def value(self) -> tuple:
        """The typed elements of a leaf node."""
        return self._session._read(self._node, "value")

    @property
    def children(self) -> tuple[Metadata, ...]:
        lib = self._session._lib
        return self._session._metadata(self._node, lib.x3d_session_metadata_count,
                                       lib.x3d_session_metadata_get)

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
    def tick(self, views: Sequence[TileView], maximum_error_pixels: float = 16) -> TileSelection:
        if len(views) > 16:
            raise ValueError("expected at most 16 views")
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
    """Owns the selected scenes independently of subsequent ticks."""

    @property
    def pending(self) -> bool:
        pending = C.c_uint8()
        self._check(self._lib.x3d_tile_selection_pending(self._handle, C.byref(pending)))
        return bool(pending.value)

    @property
    def errors(self) -> tuple[str, ...]:
        count = C.c_size_t()
        self._check(self._lib.x3d_tile_selection_error_count(self._handle, C.byref(count)))
        errors = []
        for i in range(count.value):
            message = abi.x3d_string()
            self._check(self._lib.x3d_tile_selection_error(self._handle, i, C.byref(message)))
            errors.append(_text(message))
        return tuple(errors)

    @property
    def contents(self) -> tuple[TileContent, ...]:
        count = C.c_size_t()
        self._check(self._lib.x3d_tile_selection_count(self._handle, C.byref(count)))
        contents = []
        for i in range(count.value):
            info = abi.x3d_tile_content()
            self._check(self._lib.x3d_tile_selection_get(self._handle, i, C.byref(info)))
            contents.append(TileContent(_text(info.tileset_uri), _text(info.uri),
                                        info.group if info.has_group else None,
                                        info.placement_count, self, i))
        return tuple(contents)


@dataclass(frozen=True)
class TileContent:
    tileset_uri: str
    uri: str
    group: int | None
    placement_count: int
    _selection: TileSelection = field(repr=False)
    _index: int = field(repr=False)

    @property
    def placements(self) -> tuple[tuple[float, ...], ...]:
        selection = self._selection
        matrix = (C.c_double * 16)()
        result = []
        for i in range(self.placement_count):
            selection._check(selection._lib.x3d_tile_selection_placement(
                selection._handle, self._index, i, matrix))
            result.append(tuple(matrix))
        return tuple(result)

    def open_scene(self, *, resolver: Resolver | None = None) -> Session:
        """Create an independent session for this model in its local coordinates."""
        selection = self._selection
        session = Session(selection._lib, resolver)
        doc = C.c_void_p()
        status = selection._lib.x3d_tile_selection_document(
            selection._handle, self._index, C.byref(doc))
        return session._finish_load(doc, status)
