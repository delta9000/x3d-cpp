#ifndef X3D_C_H
#define X3D_C_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#  if defined(X3D_C_STATIC)
#    define X3D_C_API
#  elif defined(X3D_C_BUILDING_LIBRARY)
#    define X3D_C_API __declspec(dllexport)
#  else
#    define X3D_C_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define X3D_C_API __attribute__((visibility("default")))
#else
#  define X3D_C_API
#endif

/* An enumeration type is 32 bits wide. C++ and C23 say so with a base type; an
 * older C compiler picks a 32-bit type unless told otherwise (-fshort-enums),
 * which x3d_enum_size_check rejects. */
#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L)
#  define X3D_ENUM_BASE(type) : type
#else
#  define X3D_ENUM_BASE(type)
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* The ABI major: a library loads only into hosts built against the same
 * major (it is the shared library's SOVERSION). The minor counts the additive
 * changes within a major (new functions, enumerators and appended members) and
 * restarts at 0 with each major. */
#define X3D_C_API_VERSION 7u
#define X3D_C_API_MINOR 37u

/* Structs grow within a major only by appended members (ADR-0131):
 *  - One the library fills goes with its size, as in
 *    x3d_session_item_info(session, id, &info, sizeof info). The library
 *    writes the members that fit and zeroes the rest of the size, so a member
 *    the library does not know reads 0. On failure the whole size is zeroed.
 *  - One the host fills starts with struct_size, which the host sets to its
 *    sizeof. A member left zero, or past struct_size, keeps its default. The
 *    library sets struct_size in the ones it hands to a callback to fill: the
 *    callback writes only members that fit.
 *  - One passed to a callback to read may grow at its end.
 *  - The rest never change: x3d_string, x3d_buffer, x3d_value, x3d_image,
 *    x3d_item_ids, x3d_bounds, x3d_view_eye, x3d_ray, x3d_pick_step,
 *    x3d_packed_attribute, x3d_browser_option and x3d_text_quad.
 * A call x3d_foo_at reads entry `index` of a counted list, and x3d_foo_view
 * reads the contents of an owned object.
 *
 * The constants of an enumeration share a prefix that no other enumeration's
 * constants have: X3D_ITEM_KIND_MESH, X3D_ITEM_ROLE_VISUAL. Each has a
 * type of its own, so C++ rejects an assignment or argument of another one and
 * C compilers can warn about it. The bit sets x3d_feature, x3d_interaction and
 * x3d_modifiers and the 16-bit x3d_component_type are integers. A newer library
 * may give a value the header does not name.
 *
 * Text is UTF-8, file paths included, also on Windows.
 *
 * Float matrices are column-major. Only a matrix inside an x3d_value keeps
 * X3D's field order (row by row).
 *
 * Names a call returns for a node's type or a field last until the session or
 * document is freed. DEF names, descriptions and other text of the running
 * scene last until the next tick, edit or x3d_session_write. */

/* What holds for every call unless its own comment says otherwise. The wiki
 * page reference/c-api/calling-rules.md has the same rules as tables.
 *
 * Ownership. A call that writes an x3d_foo * or an x3d_buffer to `out` gives
 * the caller an object to release with x3d_foo_free or x3d_buffer_free, also
 * after the session is destroyed. It overwrites the slot without releasing what
 * was there. The pointers a view of it holds last until that release. const
 * x3d_node * and x3d_doc_node * handles belong to their session or document and
 * are never freed. Release functions accept NULL and leave x3d_last_error alone.
 *
 * Threads (ADR-0125). A session, a tileset, a movie or a document is used by one
 * thread at a time, and any thread may be that one; the host synchronizes
 * hand-overs. A call on a session or tileset that meets another thread's call
 * returns ERR_BUSY, and so does x3d_movie_frame_at. A document has no such check. Owned results do not change, so
 * several threads may read one at once.
 *
 * Callbacks run on the thread inside the call that triggers them and must
 * return normally. There are three kinds:
 *  - Field listeners, resource, Anchor and browser handlers may use the session,
 *    except to tick, extract, export, write the scene, render audio, measure
 *    visible bounds, edit its structure, invalidate Text, check shaders again,
 *    set a movie, the viewer pose or the room frame, reopen DIS, start or stop
 *    X3DRC, or destroy it: those return ERR_BUSY.
 *  - The shader, glyph, text, texture, external geometry and Script host
 *    callbacks and x3d_glb_options.image_handler may call only
 *    x3d_session_failure. Every other call on the session returns ERR_BUSY.
 *  - The audio input and DIS handlers may not call their session, and the url
 *    handlers of a document may not call that document.
 *
 * Errors. A failed call sets x3d_last_error, clears its result pointer or
 * struct, and changes nothing else, except where a session fails (see
 * X3D_ERR_SESSION_FAILED). Every call can also return:
 *  - ERR_ARGUMENT for a required pointer that is NULL, a struct_size under 4, or
 *    a node of another session or document,
 *  - ERR_NOT_FOUND for an _at index past the end or an item id that is not live,
 *  - ERR_DETACHED for a node that has left the session's scene,
 *  - ERR_BUSY and ERR_SESSION_FAILED on a session, ERR_MEMORY and ERR_INTERNAL. */

typedef enum x3d_status X3D_ENUM_BASE(int32_t) {
  X3D_OK = 0,
  X3D_ERR_ARGUMENT = 1,      /* a missing, malformed or out of range argument */
  X3D_ERR_PARSE = 2,         /* the input could not be parsed */
  X3D_ERR_LIMIT = 3,         /* a size, count or work limit was reached */
  X3D_ERR_NOT_FOUND = 4,     /* no such name, index or id */
  X3D_ERR_TYPE = 5,          /* the wrong node type or field type */
  X3D_ERR_NOT_WRITABLE = 6,  /* the field's access does not allow the write */
  X3D_ERR_NOT_READABLE = 7,  /* the field has no value to read or listen to */
  X3D_ERR_UNSUPPORTED = 8,   /* not in this library, not enabled for this session, or not
                              * possible for this kind of node or field */
  X3D_ERR_DETACHED = 9,      /* the node is not in the session's scene */
  X3D_ERR_BUSY = 10,         /* another call is in progress on the session or tileset */
  /* 11 is unused: it was X3D_ERR_THREAD before any thread could call. */
  X3D_ERR_MEMORY = 12,       /* an allocation failed */
  X3D_ERR_INTERNAL = 13,     /* an unexpected failure inside the library */
  /* An earlier tick, extraction, audio render or edit failed part way. Only
   * x3d_session_failure, x3d_session_x3drc_disconnect and x3d_session_destroy
   * still work. */
  X3D_ERR_SESSION_FAILED = 14,
  X3D_ERR_IO = 15,           /* the file could not be opened or read */
  X3D_PENDING = 16,          /* resource bytes are still on their way: load again later */
  X3D_ERR_CANCELLED = 17     /* the x3d_cancel was requested or the timeout passed */
} x3d_status;
typedef char x3d_enum_size_check[sizeof(x3d_status) == 4 ? 1 : -1];

typedef struct x3d_doc x3d_doc;
typedef struct x3d_diagnostics x3d_diagnostics;
typedef struct x3d_outline x3d_outline;
typedef struct x3d_session x3d_session;
typedef struct x3d_node x3d_node;
typedef struct x3d_field_value x3d_field_value;
typedef struct x3d_mesh x3d_mesh;
typedef struct x3d_delta x3d_delta;
typedef struct x3d_movie x3d_movie;
typedef struct x3d_tileset x3d_tileset;
typedef struct x3d_tile_selection x3d_tile_selection;

/* The library's X3D_C_API_VERSION. This call and x3d_abi_minor cannot fail. */
X3D_C_API uint32_t x3d_abi_version(void);
/* The library's X3D_C_API_MINOR. A host that calls a function added in minor
 * N checks x3d_abi_minor() >= N before calling it. */
X3D_C_API uint32_t x3d_abi_minor(void);

/* Optional parts compiled into this library. */
typedef uint64_t x3d_feature;
enum {
  X3D_FEATURE_SCRIPT_ENGINE = 1,   /* a linked Script engine */
  X3D_FEATURE_SCRIPT_HOST = 2,     /* x3d_session_options.script_host */
  X3D_FEATURE_PHYSICS = 4,         /* a rigid-body backend */
  X3D_FEATURE_EXTENSIONS = 8,      /* x3d_load_options.extensions */
  X3D_FEATURE_DRACO = 16,          /* KHR_draco_mesh_compression in glTF import */
  X3D_FEATURE_X3DRC = 32,          /* loopback control of a live session */
  X3D_FEATURE_MOVIES = 64,         /* x3d_movie_open (added in minor 11) */
  X3D_FEATURE_DIS = 128            /* x3d_session_options.dis_handler (added in minor 17) */
};
typedef struct x3d_build_info {
  uint32_t abi_major;          /* X3D_C_API_VERSION of the library. */
  uint32_t abi_minor;          /* X3D_C_API_MINOR of the library. */
  const char *sdk_version;     /* The SDK release, such as "0.1.0". Static storage. */
  const char *script_engine;   /* The linked Script engine, "quickjs" or "duktape"; NULL without
                                * one (Scripts then run only on an x3d_script_host). */
  const char *physics_backend; /* "jolt", or NULL without one. */
  x3d_feature features;        /* X3D_FEATURE_* bits. */
} x3d_build_info;
/* Works before any other call. The strings are static. */
X3D_C_API x3d_status x3d_get_build_info(x3d_build_info *out, size_t out_size);
/* Why the last status-returning call on this thread failed, up to 1,023 bytes;
 * empty after success, never NULL. Valid until the next status-returning call
 * on this thread completes, so copy it first. */
X3D_C_API const char *x3d_last_error(void);
/* The line where that call stopped reading its input, from 1, when the status is
 * X3D_ERR_PARSE and the reader knows it, else 0. The message names it too. The
 * line counts in the text given to the call, unpacked. */
X3D_C_API uint32_t x3d_last_error_line(void);

typedef enum x3d_encoding X3D_ENUM_BASE(uint32_t) {
  X3D_ENCODING_AUTO = 0,
  X3D_ENCODING_XML = 1,
  X3D_ENCODING_CLASSIC = 2,
  X3D_ENCODING_JSON = 3,
  X3D_ENCODING_VRML97 = 4       /* Only for x3d_doc_write_with, minor 16. */
} x3d_encoding;

typedef struct x3d_string {
  const char *data;
  size_t size;  /* Bytes, excluding any terminator. */
} x3d_string;

typedef struct x3d_buffer {
  uint8_t *data; /* Owned. A NUL follows the last byte. */
  size_t size;   /* Bytes excluding the terminator. */
} x3d_buffer;

typedef enum x3d_resource_kind X3D_ENUM_BASE(uint32_t) {
  X3D_RESOURCE_KIND_INLINE = 1, X3D_RESOURCE_KIND_EXTERNPROTO = 2,
  X3D_RESOURCE_KIND_TEXTURE = 3, X3D_RESOURCE_KIND_MOVIE = 4,
  X3D_RESOURCE_KIND_AUDIO = 5, X3D_RESOURCE_KIND_SHADER = 6,
  X3D_RESOURCE_KIND_FONT = 7, X3D_RESOURCE_KIND_EXTERNAL_GEOMETRY = 8,
  X3D_RESOURCE_KIND_SCRIPT = 9, X3D_RESOURCE_KIND_METADATA = 10
} x3d_resource_kind;
typedef enum x3d_resource_status X3D_ENUM_BASE(uint32_t) {
  X3D_RESOURCE_STATUS_READY = 1, X3D_RESOURCE_STATUS_PENDING = 2,
  X3D_RESOURCE_STATUS_FAILED = 3
} x3d_resource_status;
/* Where a resource handler puts its answer. Valid until the handler returns. */
typedef struct x3d_resource_reply x3d_resource_reply;
/* The resource's bytes, copied before the call returns; NULL with size 0 for an
 * empty one. A second call replaces the first. ERR_LIMIT when they exceed the
 * request's byte limit, which fails the request. Only inside the handler. */
X3D_C_API x3d_status x3d_resource_reply_data(x3d_resource_reply *reply, const uint8_t *data,
                                             size_t size);
/* The URL the bytes came from when it is not the requested one, such as the end
 * of a redirect chain. The relative urls of a fetched X3D, glTF or 3D Tiles
 * document resolve against it. Copied. */
X3D_C_API x3d_status x3d_resource_reply_url(x3d_resource_reply *reply, const char *final_url);
/* Whether the request belongs to an autoRefresh (§9.3.2): 0 for an ordinary
 * load, else a number that is larger for a later refresh and the same each
 * time one refresh is asked again. A handler that caches by url fetches the
 * url again when the number is above the one its cached answer was fetched
 * for, and answers PENDING until the new bytes arrive. The documents an Inline
 * loads while it is refreshed carry its number. Only inside the handler. Added
 * in minor 10. */
X3D_C_API x3d_status x3d_resource_reply_refresh(const x3d_resource_reply *reply, uint64_t *out);
/* Bytes for a URL the runtime needs: an Inline or EXTERNPROTO document, or
 * another resource. `url` is fragment-free and resolved against the
 * requesting document's base, with its `..` segments applied and
 * percent escapes left as written. To confine a scene, decode the url and
 * compare it with the root you allow; a search for ".." is not enough. A URL
 * with an embedded NUL fails without calling the handler. Return READY after
 * x3d_resource_reply_data (without it the resource is empty), FAILED to try
 * the next candidate, or PENDING while the host is still fetching: a pending
 * Inline stays unloaded and the runtime asks again on a later tick, a pending
 * Script entry is asked again on a later tick, and a pending EXTERNPROTO in the
 * loaded document makes the load return X3D_PENDING. Answer the same url quickly
 * from a cache once its bytes arrive. Any other answer counts as FAILED.
 * Called on the thread inside the call that needs the bytes. Keep `user` valid
 * for as long as the load, session or tileset given the handler. */
typedef x3d_resource_status (*x3d_resource_handler)(void *user, const char *url,
                                                    x3d_resource_kind kind,
                                                    x3d_resource_reply *reply);

/* A cancel flag a host may set from any thread to stop a load, a session
 * create, a tick or an extraction it governs. x3d_cancel_request and
 * x3d_cancel_reset may come from any thread at any time and ignore NULL. Free it
 * after every load and session that names it has finished. */
typedef struct x3d_cancel x3d_cancel;
X3D_C_API x3d_status x3d_cancel_create(x3d_cancel **out);
X3D_C_API void x3d_cancel_request(x3d_cancel *cancel);
/* Clear a request so the operations it governs run again. */
X3D_C_API void x3d_cancel_reset(x3d_cancel *cancel);
X3D_C_API void x3d_cancel_free(x3d_cancel *cancel);

/* Load settings. A zero limit keeps its default. A stop by
 * cancel or timeout returns X3D_ERR_CANCELLED, a limit X3D_ERR_LIMIT. Work
 * counts cover every nested Inline and EXTERNPROTO document and PROTO
 * expansion. A session made from the document applies the same limits to each
 * document it loads while it runs, where an Inline or EXTERNPROTO past a limit
 * stays unloaded, and to the text of x3d_session_create_nodes. */
typedef struct x3d_load_options {
  uint32_t struct_size;
  x3d_encoding encoding;       /* Memory loads only. */
  const char *base_dir;        /* Memory loads only; NULL or empty: the current directory. */
  /* Memory loads only. Fetches every Inline and EXTERNPROTO document; NULL:
   * the local file system. A pending Inline loads once a session made from the
   * document gets its bytes; give the session the same handler. A pending
   * EXTERNPROTO returns X3D_PENDING with no document (x3d_last_error lists the
   * urls): call again once their bytes arrive. */
  x3d_resource_handler resource_handler;
  void *resource_user;
  const x3d_cancel *cancel;    /* NULL: none. */
  double timeout_seconds;      /* > 0: stop once this much time has passed. */
  uint64_t max_input_bytes;    /* Over every document read, gzip expanded. 0: 256 MiB. */
  uint64_t max_document_depth; /* Documents inside documents. 0: 64. Nodes nested
                                * over 1,000 deep in one document are ERR_PARSE. */
  uint64_t max_nodes;          /* Built-in nodes created, PROTO clones included. 0: 10,000,000. */
  uint64_t max_proto_instances; /* 0: 1,000,000. */
  uint64_t max_inline_loads;   /* 0: 10,000. */
  uint64_t max_field_elements; /* MF tokens or string characters in one field value.
                                * 0: 67,108,864. */
  /* Memory loads only. Accept pending EXTERNPROTO instances placed in the
   * document or its Inline scenes. A session retries them through the load
   * handler. Keep resource_handler and resource_user valid until the document
   * is freed or its session is destroyed. Zero retains the X3D_PENDING path. */
  uint8_t defer_extern_protos;
  /* Nonzero expands the SDK's extension EXTERNPROTOs
   * (urn:x3d-cpp-gen:ext:ExternalGeometry and the CAVE sensor URNs) as native
   * nodes, in this document, its Inline documents and the Inlines its session
   * loads. With a resource handler, their documents come through it; without
   * one, from the local file system under the base directory. A library built
   * without X3D_CPP_BUILD_EXT returns X3D_ERR_UNSUPPORTED. */
  uint8_t extensions;
  /* Bytes of field arrays and strings that PROTO instances copy, summed over
   * every instance. 0: 512 MiB. Raise it for large geometry in a PROTO that is
   * instanced many times. Added in minor 2. */
  uint64_t max_cloned_field_bytes;
} x3d_load_options;
/* NULL options keep every default. encoding, base_dir and the resource handler
 * do not apply: the file's own directory is the base and its Inline and
 * EXTERNPROTO urls load from the local file system, inside that directory.
 * ERR_IO for a file that cannot be read, ERR_PARSE for one that is not X3D, and
 * ERR_LIMIT, ERR_CANCELLED and ERR_UNSUPPORTED as x3d_load_options gives. The
 * caller frees *out or hands it to x3d_session_create. */
X3D_C_API x3d_status x3d_doc_load_file(const char *path, const x3d_load_options *options,
                                       x3d_doc **out);
/* Exact byte count, copied; no bytes is ERR_ARGUMENT. NULL options detect the
 * encoding and use the current directory as the base. Errors as
 * x3d_doc_load_file without ERR_IO, and X3D_PENDING while an EXTERNPROTO's bytes
 * are on their way. */
X3D_C_API x3d_status x3d_doc_load_memory(const uint8_t *data, size_t size,
                                         const x3d_load_options *options, x3d_doc **out);
/* Also ends every x3d_doc_node of the document. */
X3D_C_API void x3d_doc_free(x3d_doc *doc);
/* The document as text; free *out with x3d_buffer_free. AUTO is an input
 * encoding, and ERR_ARGUMENT here. */
X3D_C_API x3d_status x3d_doc_write(const x3d_doc *doc, x3d_encoding encoding,
                                  x3d_buffer *out);
/* What to write in place of `url`, or NULL to keep it. The library copies the
 * text before it asks again. It asks for each entry of every url list, in node
 * fields, PROTO defaults, PROTO instances and EXTERNPROTO statements, as the
 * document has it: relative, a #Viewpoint, or a Script's own ecmascript: text.
 * An interface field is one when it is named like a url field or reaches one
 * through IS. Fields of unknown nodes and urls that a Script's code names are
 * written as they are. The handler may not use the document. */
typedef const char *(*x3d_url_handler)(void *user, const char *url);
typedef struct x3d_write_options {
  uint32_t struct_size;
  x3d_encoding encoding;       /* As x3d_doc_write takes, or VRML97. */
  uint32_t significant_digits; /* 1 to 17 for floating-point fields; 0: as many as they need. */
  x3d_url_handler url_handler; /* NULL: urls are written as they are. */
  void *url_user;
} x3d_write_options;
/* One url list: `count` entries, at least one, the first that loads being the
 * one used. Valid during the call. May not use the document. */
typedef void (*x3d_url_list_handler)(void *user, const x3d_string *urls, size_t count);
/* Calls `handler` for each url list the document loads something from now or
 * later, such as an Inline's whose load is FALSE. They are the lists that
 * x3d_url_handler gets the entries of, without the empty ones and the ones an
 * Anchor opens. What is behind the urls is not read. Added in minor 22. */
X3D_C_API x3d_status x3d_doc_resource_urls(const x3d_doc *doc, x3d_url_list_handler handler,
                                           void *user);
/* x3d_doc_write with options, which must name the encoding. VRML97 has no place
 * for much of X3D: `omitted`, unless NULL, receives an
 * X3D_DIAGNOSTIC_CATEGORY_OMITTED warning for each thing left out. Added in
 * minor 16. */
X3D_C_API x3d_status x3d_doc_write_with(const x3d_doc *doc, const x3d_write_options *options,
                                        x3d_buffer *out, x3d_diagnostics **omitted);
/* Frees the bytes and clears *buffer. */
X3D_C_API void x3d_buffer_free(x3d_buffer *buffer);

typedef enum x3d_diagnostic_category X3D_ENUM_BASE(uint32_t) {
  X3D_DIAGNOSTIC_CATEGORY_RANGE = 1,
  X3D_DIAGNOSTIC_CATEGORY_PROTO = 2,
  X3D_DIAGNOSTIC_CATEGORY_INLINE = 3,
  X3D_DIAGNOSTIC_CATEGORY_READER = 4,
  X3D_DIAGNOSTIC_CATEGORY_VERSION = 5,
  X3D_DIAGNOSTIC_CATEGORY_ROUTE = 6,
  X3D_DIAGNOSTIC_CATEGORY_PROFILE = 7,       /* a component above the declared profile; as a warning, a size above its limits */
  X3D_DIAGNOSTIC_CATEGORY_DUPLICATE_META = 8,
  X3D_DIAGNOSTIC_CATEGORY_UNUSED_PROTO = 9,
  X3D_DIAGNOSTIC_CATEGORY_COORD_INDEX = 10,  /* indexed geometry with points but no coordIndex */
  X3D_DIAGNOSTIC_CATEGORY_HANIM = 11,
  X3D_DIAGNOSTIC_CATEGORY_DEF_NAME = 12,
  X3D_DIAGNOSTIC_CATEGORY_SCRIPT = 13,       /* a Script program the linked engine does not compile */
  X3D_DIAGNOSTIC_CATEGORY_IMPORT = 14,       /* model content an import could not map */
  X3D_DIAGNOSTIC_CATEGORY_ROOM = 15,         /* rejected room input or RoomGroup placement */
  X3D_DIAGNOSTIC_CATEGORY_OMITTED = 16,      /* what a written document left out */
  X3D_DIAGNOSTIC_CATEGORY_HINT = 17          /* valid content without effect, from x3d_session_hints */
} x3d_diagnostic_category;

typedef enum x3d_diagnostic_severity X3D_ENUM_BASE(uint32_t) {
  X3D_DIAGNOSTIC_SEVERITY_WARNING = 1, X3D_DIAGNOSTIC_SEVERITY_ERROR = 2,
  X3D_DIAGNOSTIC_SEVERITY_HINT = 3           /* Added in minor 35. */
} x3d_diagnostic_severity;

typedef struct x3d_diagnostic {
  x3d_diagnostic_category category;
  x3d_diagnostic_severity severity;
  const char *message;  /* Borrowed until the diagnostics are freed. */
  /* From 1, in the document's own file or, for x3d_session_create_diagnostics,
   * in the created text. The message names it too. 0: unknown, or the problem
   * is in the file of an Inline or EXTERNPROTO. */
  uint32_t line;
} x3d_diagnostic;

/* Every diagnostic of the document, without loading what it refers to. OK means
 * that the list is available: look at the severities for the verdict. */
X3D_C_API x3d_status x3d_doc_validate(const x3d_doc *doc, x3d_diagnostics **out);
X3D_C_API x3d_status x3d_diagnostics_count(const x3d_diagnostics *diagnostics, size_t *out);
X3D_C_API x3d_status x3d_diagnostics_at(const x3d_diagnostics *diagnostics, size_t index,
                                        x3d_diagnostic *out, size_t out_size);
X3D_C_API void x3d_diagnostics_free(x3d_diagnostics *diagnostics);

/* ---- Document metadata ---- */

/* One <meta> statement of the document's head. Absent attributes are empty.
 * Borrowed until the document is edited, consumed or freed. */
typedef struct x3d_meta_data {
  x3d_string name, content;
  x3d_string dir, http_equiv, lang, scheme;
} x3d_meta_data;
/* The head's meta statements in document order; names may repeat. */
X3D_C_API x3d_status x3d_doc_meta_count(const x3d_doc *doc, size_t *out);
X3D_C_API x3d_status x3d_doc_meta_at(const x3d_doc *doc, size_t index, x3d_meta_data *out,
                                     size_t out_size);

/* ---- Profile and version fit ---- */

/* The first profile, from Core, Interchange, CADInterchange, Interactive,
 * Immersive, MedicalInterchange and Full, whose components cover the scene.
 * Static storage. ERR_NOT_FOUND when none does. */
X3D_C_API x3d_status x3d_doc_fitting_profile(const x3d_doc *doc, const char **out);
/* The lowest X3D version whose nodes and fields cover the authored content
 * (3.0 at least). */
X3D_C_API x3d_status x3d_doc_required_version(const x3d_doc *doc, uint32_t *major,
                                             uint32_t *minor);
typedef struct x3d_component_shortfall {
  const char *component;
  int32_t level;            /* The level the scene uses. */
  const char *node_types;   /* Up to three node types in it, comma separated, then "...". */
} x3d_component_shortfall;
typedef struct x3d_shortfalls x3d_shortfalls;
/* The components the scene uses above `profile` (a profile name; NULL: the
 * declared one) plus the document's component statements, for its declared
 * version, in component name order. ERR_ARGUMENT for an unknown profile name. */
X3D_C_API x3d_status x3d_doc_profile_shortfalls(const x3d_doc *doc, const char *profile,
                                               x3d_shortfalls **out);
X3D_C_API x3d_status x3d_shortfalls_count(const x3d_shortfalls *shortfalls, size_t *out);
/* Strings are borrowed until the list is freed. */
X3D_C_API x3d_status x3d_shortfalls_at(const x3d_shortfalls *shortfalls, size_t index,
                                       x3d_component_shortfall *out, size_t out_size);
X3D_C_API void x3d_shortfalls_free(x3d_shortfalls *shortfalls);

/* ---- Model import ---- */

typedef enum x3d_import_autoplay X3D_ENUM_BASE(uint32_t) {
  X3D_AUTOPLAY_FIRST = 0, X3D_AUTOPLAY_ALL = 1, X3D_AUTOPLAY_NONE = 2
} x3d_import_autoplay;
typedef struct x3d_import_options {
  uint32_t struct_size;
  const char *backend;          /* "gltf", "bvh" or "splats"; NULL or empty: by the file. */
  const char *output_path;      /* Where the document will be written: texture urls are
                                   relative to its directory. NULL: the current directory. */
  const char *assets_root;      /* Textures go to <assets_root>/assets/; NULL: the output directory. */
  const char *texture_root;     /* External textures are read only inside it; NULL: the model's directory. */
  uint8_t no_textures;          /* Nonzero: no ImageTexture nodes and no files written. */
  uint8_t hanim;                /* Nonzero: map skin joints to HAnim 2.0 names. */
  x3d_import_autoplay autoplay; /* Which animations start (default FIRST). */
  int32_t samples_per_interval; /* Linear steps per curve key interval (default 8). */
  double bvh_metres_per_unit;   /* BVH length unit (default 0.01). */
  uint8_t live_morphs;          /* Nonzero: morph targets become HAnimDisplacer nodes whose weight
                                   events can set; 0 bakes them. Added in minor 37. */
} x3d_import_options;
/* A glTF (.gltf, .glb) or BVH model or a Gaussian splat capture (.spz, .ply)
 * as a document. File import writes the
 * model's texture images below the output directory. `warnings` (optional)
 * receives X3D_DIAGNOSTIC_CATEGORY_IMPORT warnings for content X3D or this
 * build cannot hold, values that were clamped or dropped, and textures that
 * could not be read or written. ERR_IO when the file cannot be read, ERR_PARSE when no backend reads it.
 * The caller frees both results. */
X3D_C_API x3d_status x3d_doc_import_file(const char *path, const x3d_import_options *options,
                                        x3d_doc **out, x3d_diagnostics **warnings);
/* glTF bytes the host fetched, for use in place: nothing is written.
 * Relative uris resolve against base_url. External buffers and metadata
 * schemas come through `handler` as X3D_RESOURCE_KIND_INLINE (PENDING returns
 * X3D_PENDING); images become ImageTexture urls (embedded images as data:
 * urls) that the session resolves like any other texture. `name` labels the
 * model (may be NULL). Only hanim, autoplay, samples_per_interval and live_morphs apply. With
 * a NULL handler, a model with external buffers is ERR_PARSE. A session made
 * from an imported document has the default load limits. */
X3D_C_API x3d_status x3d_doc_import_gltf(const uint8_t *data, size_t size, const char *name,
                                        const char *base_url, x3d_resource_handler handler,
                                        void *user, const x3d_import_options *options,
                                        x3d_doc **out, x3d_diagnostics **warnings);
/* A Gaussian splat capture (.spz, or a 3D Gaussian Splatting or SuperSplat
 * compressed .ply) the host fetched. `name` labels it (may be NULL). ERR_PARSE
 * for bytes that are neither. Added in minor 3. */
X3D_C_API x3d_status x3d_doc_import_splats(const uint8_t *data, size_t size, const char *name,
                                           x3d_doc **out, x3d_diagnostics **warnings);

typedef struct x3d_view_eye {
  float position[3], up[3]; /* In world coordinates. */
} x3d_view_eye;
typedef enum x3d_clip_depth X3D_ENUM_BASE(uint32_t) {
  X3D_CLIP_GL = 0,           /* Clip depth -w to w. */
  X3D_CLIP_ZERO_TO_ONE = 1   /* Clip depth 0 to w. */
} x3d_clip_depth;
/* One view a host draws: an eye, a wall or a viewport. */
typedef struct x3d_view {
  uint32_t struct_size;
  x3d_clip_depth clip_depth; /* Either range may be reversed or infinite. */
  float world_to_clip[16];
  /* Nonzero: `eye` is the viewer. Zero: the projection centre of a perspective
   * matrix is. A parallel projection has no centre, so give its eye. */
  uint8_t has_eye;
  x3d_view_eye eye;
  uint32_t width, height;    /* Pixels; 0 x 0 when unknown. */
} x3d_view;
/* The view index of the tracked viewer (the bound viewpoint and navigation). */
#define X3D_VIEW_NONE 0xFFFFFFFFu
/* Register the host's views before a tick: at most 16, of one struct_size,
 * copied. Snapshots, deltas and picks name one by its index, visibility
 * sensors test them all, and layouts use their sizes. Count 0 clears them and
 * returns to the bound viewpoint's frustum. A view with a non-finite matrix is
 * ignored and keeps its index. ERR_ARGUMENT for more than 16 views, a non-finite
 * eye, a zero up or a size with one zero side changes nothing. */
X3D_C_API x3d_status x3d_session_set_views(x3d_session *session, const x3d_view *views,
                                           uint32_t count);
/* Advance the scene to a host time in seconds: deliver queued input, run
 * sensors, the event cascade, Scripts and physics. The time must be finite and
 * not before the last tick's (the same time is allowed), else ERR_ARGUMENT.
 * ERR_CANCELLED changes nothing and keeps queued events. Listeners and handlers
 * run inside it. Any other failure ends the session: later calls return
 * ERR_SESSION_FAILED. */
X3D_C_API x3d_status x3d_session_tick(x3d_session *session, double now_seconds);
/* Milliseconds a tick spent in each phase, on the steady clock. */
typedef struct x3d_tick_timings {
  double systems_and_cascade_ms;  /* Systems' updates and the event cascade. */
  double post_cascade_ms;         /* Post-cascade hooks. */
  double transforms_ms;           /* World transform propagation. */
  double bounds_ms;               /* Bounding box updates. */
} x3d_tick_timings;
/* x3d_session_tick, with the same errors, that also measures its phases. */
X3D_C_API x3d_status x3d_session_tick_timed(x3d_session *session, double now_seconds,
                                           x3d_tick_timings *out, size_t out_size);
/* Serve this session at ws://127.0.0.1:<port>/x3drc using an X3DRC policy
 * file with at least one token. Each ordinary or timed tick services clients
 * and advances the same world once. On success replaces any prior listener.
 * On failure leaves it intact and writes zero to port: ERR_ARGUMENT for a policy
 * that cannot be read or is not valid, ERR_IO when the port cannot be opened. */
X3D_C_API x3d_status x3d_session_x3drc_listen(x3d_session *session, const char *policy_file,
                                             uint16_t *port);
/* The same with the text of the policy, so that a host that makes a token for
 * this run need not write it to a file. Added in minor 26. */
X3D_C_API x3d_status x3d_session_x3drc_listen_text(x3d_session *session, const char *policy_text,
                                                  uint16_t *port);
/* Close the listener and clients, if any. Destroy also does this. These calls
 * require an idle session and return X3D_ERR_UNSUPPORTED without
 * X3D_FEATURE_X3DRC. Disconnect also succeeds on a failed session; a remote
 * submission that faults fails the session like a failed local tick, and
 * x3d_session_failure names the submission and tick. */
X3D_C_API x3d_status x3d_session_x3drc_disconnect(x3d_session *session);
/* Closes what the DIS nodes have open. The next tick asks dis_handler about
 * each address again, and writers announce their entities again. Added in
 * minor 17. */
X3D_C_API x3d_status x3d_session_dis_reopen(x3d_session *session);
/* Pull the mix of every Sound, SpatialSound and AudioDestination into
 * caller-owned storage for frames * channels interleaved floats. The sum is
 * not limited and can pass 1. Frames: 1 to 16384. Channels: 1 to 32.
 * Sample rate: finite, positive and at most 384000 Hz. Requires enable_audio
 * (otherwise X3D_ERR_UNSUPPORTED). No destination yields silence. Each pull
 * advances DSP state using the current scene state, without ticking the scene.
 * A device thread may pull, but not during another call on the session. */
X3D_C_API x3d_status x3d_session_render_audio(x3d_session *session, float *out,
                                              uint32_t frames, uint32_t channels,
                                              float sample_rate);
/* Ends the session's node handles, listeners and borrowed strings; objects the
 * caller owns stay valid. Works from any thread and on a failed session, and a
 * NULL session is a no-op. From one of the session's callbacks, or during another
 * thread's call, it is ERR_BUSY and the session lives on. Scripts run their
 * shutdown() here and can still reach the session's handlers; a session call from
 * one of those is ERR_BUSY too. */
X3D_C_API x3d_status x3d_session_destroy(x3d_session *session);
/* Why the session failed: the status and x3d_last_error text of the tick,
 * extraction or audio render that failed first, which later calls answer with
 * X3D_ERR_SESSION_FAILED. *status is X3D_OK and *message empty while the
 * session has not failed. Callable on a failed session and in any callback; free
 * *message with x3d_buffer_free, also when it is empty. */
X3D_C_API x3d_status x3d_session_failure(const x3d_session *session, x3d_status *status,
                                        x3d_buffer *message);
/* A borrowed handle to a DEF binding, valid until the session is destroyed.
 * ERR_NOT_FOUND for an unknown name and for StaticGroup descendants, which are
 * hidden from session lookup, and for a node that has left the scene.
 * A handle found before the node left is ERR_DETACHED when it is used. */
X3D_C_API x3d_status x3d_session_find_def(const x3d_session *session, const char *def_name,
                                         const x3d_node **out);
/* A node's path text: `[inline '::']* name` for a DEF or IMPORT AS name (the
 * smallest in the root scene, else in a loaded Inline scene, whose DEF names
 * are the contexts), else `/roots/n(/field/n)*`, its first position from the
 * root nodes. Names write ':' '$' '/' '%' '#' '[' ']' as %XX. X3DRC addresses
 * use the same text. ERR_NOT_FOUND when no root reaches the node. The caller
 * frees *out. */
X3D_C_API x3d_status x3d_session_node_path(const x3d_session *session, const x3d_node *node,
                                          x3d_buffer *out);
/* The node a path text names, as a borrowed handle valid until the session is
 * destroyed. ERR_ARGUMENT for malformed text, ERR_NOT_FOUND when nothing (or a
 * StaticGroup descendant) is there. */
X3D_C_API x3d_status x3d_session_find_path(const x3d_session *session, const char *path,
                                          const x3d_node **out);

typedef enum x3d_field_type X3D_ENUM_BASE(uint32_t) {
  X3D_SFBOOL = 1, X3D_MFBOOL = 2,
  X3D_SFINT32 = 3, X3D_MFINT32 = 4,
  X3D_SFFLOAT = 5, X3D_MFFLOAT = 6,
  X3D_SFDOUBLE = 7, X3D_MFDOUBLE = 8,
  X3D_SFTIME = 9, X3D_MFTIME = 10,
  X3D_SFSTRING = 11, X3D_MFSTRING = 12,
  X3D_SFVEC2F = 13, X3D_MFVEC2F = 14,
  X3D_SFVEC3F = 15, X3D_MFVEC3F = 16,
  X3D_SFVEC4F = 17, X3D_MFVEC4F = 18,
  X3D_SFVEC2D = 19, X3D_MFVEC2D = 20,
  X3D_SFVEC3D = 21, X3D_MFVEC3D = 22,
  X3D_SFVEC4D = 23, X3D_MFVEC4D = 24,
  X3D_SFCOLOR = 25, X3D_MFCOLOR = 26,
  X3D_SFCOLORRGBA = 27, X3D_MFCOLORRGBA = 28,
  X3D_SFROTATION = 29, X3D_MFROTATION = 30,
  X3D_SFQUATERNION = 31, X3D_MFQUATERNION = 32,
  X3D_SFMATRIX3F = 33, X3D_MFMATRIX3F = 34,
  X3D_SFMATRIX4F = 35, X3D_MFMATRIX4F = 36,
  X3D_SFMATRIX3D = 37, X3D_MFMATRIX3D = 38,
  X3D_SFMATRIX4D = 39, X3D_MFMATRIX4D = 40,
  X3D_SFENUM = 41, X3D_MFENUM = 42,
  /* Node fields are reported by x3d_field_desc and x3d_shader_field_data and
   * walked with x3d_session_child_at; node values do not cross the field calls. */
  X3D_SFNODE = 43, X3D_MFNODE = 44,
  /* Image values are x3d_image elements. */
  X3D_SFIMAGE = 45, X3D_MFIMAGE = 46
} x3d_field_type;

/* One SFImage: width * height pixels of `components` bytes each (1 intensity,
 * 2 intensity and alpha, 3 RGB, 4 RGBA), rows from the bottom up, as X3D
 * stores it. width or height 0 is an empty image. */
typedef struct x3d_image {
  int32_t width, height, components;
  const uint8_t *pixels;  /* width * height * components bytes */
} x3d_image;

/* Data is an array of uint8_t (bool 0/1), int32_t, float, double, x3d_string
 * or x3d_image aligned for the selected element type. Tuples are flattened in X3D field order.
 * count is the number of X3D elements, 1 for SF and possibly 0 for MF.
 * A NULL data pointer is valid for an empty array. */
typedef struct x3d_value {
  x3d_field_type type;
  size_t count;
  const void *data;
} x3d_value;

/* A copy of a field's current value, by its X3D name; free it with
 * x3d_field_value_free. ERR_NOT_FOUND for an unknown field, ERR_NOT_READABLE for
 * an inputOnly one, ERR_UNSUPPORTED for a node field (x3d_session_child_at). */
X3D_C_API x3d_status x3d_session_get_field(const x3d_session *session, const x3d_node *node,
                                          const char *field, x3d_field_value **out);
/* The view and every string it references remain valid until value is freed. */
X3D_C_API x3d_status x3d_field_value_view(const x3d_field_value *value, x3d_value *out);
X3D_C_API void x3d_field_value_free(x3d_field_value *value);
/* Both calls copy the input and queue delivery for the next tick. set_field
 * accepts inputOutput storage. post_event also accepts inputOnly endpoints.
 * ERR_NOT_FOUND for an unknown field, ERR_NOT_WRITABLE for its access, ERR_TYPE
 * for another type tag, ERR_UNSUPPORTED for a node field, and ERR_ARGUMENT for a
 * value that is malformed: data NULL or misaligned, an SF count other than 1, a
 * bool above 1 or an unknown enum token. */
X3D_C_API x3d_status x3d_session_set_field(x3d_session *session, const x3d_node *node,
                                          const char *field, const x3d_value *value);
X3D_C_API x3d_status x3d_session_post_event(x3d_session *session, const x3d_node *node,
                                           const char *field, const x3d_value *value);

/* The count of authored ROUTEs the session bound and those it rejected
 * (unknown field, wrong direction, type mismatch), as
 * X3D_DIAGNOSTIC_CATEGORY_ROUTE errors, up to the last tick: a ROUTE to an IMPORTed node binds when its Inline loads. A ROUTE that
 * names an unknown node counts in neither; x3d_doc_validate reports it. Either
 * output may be NULL, but not both. */
X3D_C_API x3d_status x3d_session_route_report(const x3d_session *session, size_t *bound,
                                             x3d_diagnostics **rejected);

/* Runs synchronously on the ticking thread. field and value are valid
 * throughout the callback, including across nested calls into this API. A value
 * set from it is delivered at the following tick. */
typedef void (*x3d_field_listener)(void *user, const x3d_node *node,
                                    const char *field, const x3d_value *value);
typedef uint64_t x3d_listener_id;
/* Call back for every write to an inputOutput or outputOnly field, in
 * registration order, until removed or the session is destroyed. For inputOutput
 * a listener also accepts the ROUTE source alias (translation_changed). An exact
 * field name wins. The callback receives the declared name (translation). Keep `user`
 * valid until then. ERR_NOT_FOUND for an unknown field, ERR_NOT_READABLE for one
 * of another access, ERR_UNSUPPORTED for a node field. Both calls work inside a
 * callback: a removal takes effect at once, a new listener with the next write.
 * Removing an id twice is ERR_NOT_FOUND. */
X3D_C_API x3d_status x3d_session_add_field_listener(x3d_session *session, const x3d_node *node,
                                                   const char *field, x3d_field_listener callback,
                                                   void *user, x3d_listener_id *out);
X3D_C_API x3d_status x3d_session_remove_field_listener(x3d_session *session, x3d_listener_id id);

typedef struct x3d_item_ids {
  const uint32_t *data;
  size_t count;
} x3d_item_ids;

/* Why a delta replaced the whole live set. Added in minor 1. */
typedef enum x3d_replacement_reason X3D_ENUM_BASE(uint32_t) {
  X3D_REPLACEMENT_NONE = 0,                /* the delta lists only what changed */
  X3D_REPLACEMENT_VIEW_CHANGE = 1,         /* another view was asked for */
  X3D_REPLACEMENT_MISSED_TICK = 2,         /* a tick with changes was never read */
  X3D_REPLACEMENT_NODE_EDIT = 3,           /* a node field, visible or layer order write, or edits of several child lists */
  X3D_REPLACEMENT_STRUCTURE_EDIT = 4,      /* an arriving or leaving subtree failed a scoped check */
  X3D_REPLACEMENT_DESCRIPTOR_SOURCE = 5,   /* a source of a clip plane, LocalFog or other item state */
  X3D_REPLACEMENT_ZERO_SCALE = 6,          /* a scale became zero or stopped being zero */
  X3D_REPLACEMENT_SELECTION_WITH_EDIT = 7, /* a Switch or LOD choice changed with the structure */
  X3D_REPLACEMENT_VIEW_SCOPED_FRAME = 8,   /* a clip plane or LocalFog frame followed the viewer */
  X3D_REPLACEMENT_LAYOUT_CLIP = 9,         /* a LayoutLayer's rectangle changed */
  X3D_REPLACEMENT_VISIBILITY_HINT = 10     /* a placement's visibility limit changed */
} x3d_replacement_reason;

typedef struct x3d_render_changes {
  x3d_item_ids added, removed;
  x3d_item_ids updated_transform, updated_geometry, updated_skin_pose, updated_material;
  uint8_t camera_changed, background_changed, fog_changed, lights_changed;
  /* 1 when the walk stopped at a budget (graph walk visits or mesh vertices),
   * so the changes describe part of the scene. They still apply. */
  uint8_t truncated;
  x3d_replacement_reason replacement; /* Added in minor 1. */
} x3d_render_changes;

/* A full snapshot starts a new ID baseline. The first delta also starts one.
 * Apply removals before additions within a delta. `view` is a registered view
 * index, whose eye picks the LOD levels and turns the Billboards of the
 * navigation layer, or X3D_VIEW_NONE for the tracked viewer. A session has one
 * feed: a delta for another view than the last replaces the live set. A view
 * without an eye is ERR_ARGUMENT. After ERR_CANCELLED no item is live, and
 * x3d_session_delta returns it until a snapshot succeeds. Free *out with
 * x3d_delta_free; item ids stay live until the next extraction. */
X3D_C_API x3d_status x3d_session_snapshot(x3d_session *session, uint32_t view, x3d_delta **out);
X3D_C_API x3d_status x3d_session_delta(x3d_session *session, uint32_t view, x3d_delta **out);
/* Arrays remain valid until the delta is freed. */
X3D_C_API x3d_status x3d_delta_view(const x3d_delta *delta, x3d_render_changes *out,
                                    size_t out_size);
X3D_C_API void x3d_delta_free(x3d_delta *delta);

/* Binary glTF 2.0 of the last extraction's placements, with its lights,
 * cameras, background, fog and TimeSensor-driven animations. Before the first
 * extraction the file is valid and has no meshes. */
typedef struct x3d_glb_options {
  uint32_t struct_size;
  /* Image bytes for texture urls, asked with X3D_RESOURCE_KIND_TEXTURE and the url
   * resolved against its base. PNG and JPEG are embedded; anything else (or
   * FAILED, PENDING, NULL handler) leaves the url as a reference. Session calls
   * from it return X3D_ERR_BUSY. */
  x3d_resource_handler image_handler;
  void *image_user;
  const x3d_cancel *cancel;     /* NULL: none. */
  double timeout_seconds;       /* > 0: stop once this much time has passed. */
  uint64_t max_bytes;           /* 0: no cap; a larger file returns X3D_ERR_LIMIT. */
  const char *generator;        /* asset.generator; NULL: "x3d-cpp". */
} x3d_glb_options;
/* NULL options keep the defaults. *out holds the GLB bytes (it may contain NUL);
 * free it with x3d_buffer_free. ERR_CANCELLED and ERR_LIMIT as the options give;
 * a failure leaves the session usable. */
X3D_C_API x3d_status x3d_session_write_glb(const x3d_session *session, const x3d_glb_options *options,
                                          x3d_buffer *out);

typedef enum x3d_topology X3D_ENUM_BASE(uint32_t) {
  X3D_TOPOLOGY_TRIANGLES = 1, X3D_TOPOLOGY_LINES = 2, X3D_TOPOLOGY_POINTS = 3
} x3d_topology;

typedef struct x3d_mesh_data {
  const float *positions;    /* 3 floats per vertex. */
  const float *normals;      /* 3 floats per vertex, or NULL. */
  /* 3, 2 or 1 per triangle, line segment or point. A segment that starts at the
   * last index of the one before it continues its polyline and line pattern. */
  const uint32_t *indices;
  size_t vertex_count, index_count;
  x3d_topology topology;
  uint8_t ccw, solid;
  /* Texture coordinate set 0, or glyph-atlas coordinates when glyph_mesh is 1.
   * 2 floats per vertex, or NULL. Use x3d_mesh_texcoord_set_at to read appearance
   * coordinate sets, including set 0 on a glyph mesh. */
  const float *texcoords;
  size_t texcoord_set_count;
  /* 4 floats (RGBA) per vertex, or NULL. Per-vertex colour replaces the
   * material's diffuse or base colour; its alpha replaces 1 - transparency
   * only where color_alpha is 1. */
  const float *colors;
  /* 4 floats per vertex (xyz, bitangent sign in w), or NULL. */
  const float *tangents;
  /* 1 for Text glyph quads. With a glyph_handler, texcoords locate glyphs in
   * the host atlas glyph_atlas names; without one the quads follow
   * the SDK's monospace metrics and their texcoords are zero. */
  uint8_t glyph_mesh;
  /* 1 when `colors` carries alpha of its own (a ColorRGBA node, particles);
   * 0 for a Color node, whose fourth float is a filler 1. */
  uint8_t color_alpha;
  /* §31.4.2 vertex attribute streams: read with x3d_mesh_vertex_attribute_at. */
  size_t vertex_attribute_count;
  /* §24.4.3 FogCoordinate: 1 float per vertex in [0, 1] (0 unfogged, 1 the
   * fog colour) replacing the depth from the viewer distance, or NULL. */
  const float *fog_depths;
  /* 1 for a glyph mesh whose textured glyphs all come from one host atlas:
   * glyph_atlas is its x3d_glyph_metrics.atlas and glyph_atlas_revision the
   * revision the texcoords were built against (x3d_session_invalidate_glyphs
   * raises it). */
  uint8_t has_glyph_atlas;
  uint64_t glyph_atlas, glyph_atlas_revision;
} x3d_mesh_data;

/* The count is for live placements in the last extracted feed. Get IDs from
 * the snapshot or by applying deltas. IDs can have gaps and can be reused.
 * Every x3d_session_item_* call takes a live ID, else ERR_NOT_FOUND, and reads
 * the last extraction. */
X3D_C_API x3d_status x3d_session_item_count(const x3d_session *session, size_t *out);
/* The live ids in the order a fresh snapshot lists their placements. Ids follow
 * it after a snapshot, but not once a delta has added placements. Draw in this
 * order: it decides which of two coplanar surfaces shows and how blended
 * surfaces at one distance stack. Read it again after a delta with `added` or
 * `replacement`; one that only removes keeps the order of the rest. Sized as
 * x3d_session_item_lights. Added in minor 7. */
X3D_C_API x3d_status x3d_session_item_order(const x3d_session *session, uint32_t *ids,
                                            size_t capacity, size_t *count);
/* The placement's local-to-world matrix. */
X3D_C_API x3d_status x3d_session_item_transform(const x3d_session *session, uint32_t id,
                                               float world[16]); /* Column-major. */
/* The placement's mesh in its local frame, to read with x3d_mesh_view and release
 * with x3d_mesh_free. It has no vertices for particles, and is the box of a
 * volume: see x3d_item_info.kind. */
X3D_C_API x3d_status x3d_session_item_mesh(const x3d_session *session, uint32_t id, x3d_mesh **out);

/* Experimental. Borrows (a,b,orientation,0) per triangle until the next session
 * change. Zero count for no applicable map. For a positive count with null
 * data, read the same coefficients in ranges using caller-owned storage. */
X3D_C_API x3d_status x3d_session_item_normal_frames(const x3d_session *session, uint32_t id,
                                                    const float **out, size_t *count);
/* Optional immutable identity of the effective normal frame stream (minor 32).
 * Zero means no stream. Equal nonzero keys within one loaded library identify
 * identical coefficients in triangle order, even when no data is borrowed.
 * Do not persist the key across processes or library reloads. */
X3D_C_API x3d_status x3d_session_item_normal_frame_key(const x3d_session *session, uint32_t id,
                                                       uint64_t *key);
/* Writes exactly count triangles beginning at first to 4*count floats.
 * ERR_ARGUMENT for a range outside the stream or missing destination. */
X3D_C_API x3d_status x3d_session_item_normal_frame_range(const x3d_session *session, uint32_t id,
                                                         size_t first, size_t count, float *out);
/* The placement's mesh after skin deformation (HAnim). For an unskinned
 * placement this is the same data as x3d_session_item_mesh. */
X3D_C_API x3d_status x3d_session_item_deformed_mesh(const x3d_session *session, uint32_t id,
                                                   x3d_mesh **out);
/* GPU skinning for an HAnim skin placement (ADR-0055): the input fixed by
 * the mesh and binding (x3d_session_item_skin) and the input each pose
 * changes (x3d_session_item_skin_pose), which together give what
 * x3d_session_item_deformed_mesh returns. For vertex i with source
 * s = corner_sources[i] != X3D_SKIN_KEEP and q = bind_positions[s] +
 * pre_offsets[s]:
 *   position = (s has influences ? sum w * palette[j] * q : q) + post_offsets[s]
 *   normal   = s has influences ? unit(sum w * normal_palette[j] * corner_normals[i])
 *                               : corner_normals[i]
 * over the influences of s whose joint is below joint_count. The unit of a
 * zero or non-finite sum is corner_normals[i]. A vertex with X3D_SKIN_KEEP,
 * and every normal when corner_normals is NULL, keeps the mesh value from
 * x3d_session_item_mesh. Missing offsets are zero. Tangents take palette[j]
 * in place of normal_palette[j]. Both calls return X3D_ERR_ARGUMENT for a
 * placement without a skin. Arrays remain valid until the object is freed. */
typedef struct x3d_skin x3d_skin;
#define X3D_SKIN_KEEP 0xFFFFFFFFu
typedef struct x3d_skin_data {
  size_t vertex_count;               /* The mesh's vertex count. */
  const uint32_t *corner_sources;    /* 1 per vertex: binding source or X3D_SKIN_KEEP. */
  const float *corner_normals;       /* 3 floats per vertex, or NULL. */
  size_t source_count;
  const float *bind_positions;       /* 3 floats per source, humanoid-local. */
  const uint32_t *influence_offsets; /* source_count + 1 offsets into the influences. */
  size_t influence_count;
  const uint32_t *influence_joints;  /* Palette index per influence. */
  const float *influence_weights;    /* Add to 1 for each source. */
  size_t joint_count;                /* Palette entries. The last is an identity that holds a source
                                        at rest when its authored weights add to less than 1. */
  uint8_t has_displacers;            /* Nonzero: poses carry offsets. */
} x3d_skin_data;
X3D_C_API x3d_status x3d_session_item_skin(const x3d_session *session, uint32_t id,
                                          x3d_skin **out);
X3D_C_API x3d_status x3d_skin_view(const x3d_skin *skin, x3d_skin_data *out, size_t out_size);
X3D_C_API void x3d_skin_free(x3d_skin *skin);
typedef struct x3d_skin_pose x3d_skin_pose;
typedef struct x3d_skin_pose_data {
  size_t joint_count;
  const float *palette;          /* 16 floats per joint, column-major: D_j = C_j B_j^-1. */
  const float *normal_palette;   /* 16 floats per joint, column-major: (D_j^-1)^T. */
  size_t source_count;
  const float *pre_offsets;      /* 3 floats per source (humanoid displacers), or NULL. */
  const float *post_offsets;     /* 3 floats per source (joint displacers), or NULL. */
  const float *posed_positions;  /* 3 floats per source, deformed: for bounds and shadow fits. */
} x3d_skin_pose_data;
/* The placement's current pose, evaluated at the call. A pose changes when
 * the placement is listed in a delta's updated_skin_pose. */
X3D_C_API x3d_status x3d_session_item_skin_pose(const x3d_session *session, uint32_t id,
                                               x3d_skin_pose **out);
X3D_C_API x3d_status x3d_skin_pose_view(const x3d_skin_pose *pose, x3d_skin_pose_data *out,
                                        size_t out_size);
X3D_C_API void x3d_skin_pose_free(x3d_skin_pose *pose);
/* Arrays remain valid until the mesh is freed, even across ticks and destroy. */
X3D_C_API x3d_status x3d_mesh_view(const x3d_mesh *mesh, x3d_mesh_data *out, size_t out_size);
/* 2 floats per vertex for set index < texcoord_set_count, else ERR_NOT_FOUND. */
X3D_C_API x3d_status x3d_mesh_texcoord_set_at(const x3d_mesh *mesh, size_t set, const float **out);
/* Authored (s, t, r), 3 floats per vertex, for a set index (0 is the primary
 * stream, also when texcoord_set_count is 0). A 4D coordinate is divided by its
 * fourth component q (x3d_mesh_texcoord_weights_at).
 * X3D_ERR_NOT_FOUND for an invalid set or a set without authored 3D points. */
X3D_C_API x3d_status x3d_mesh_texcoord_set3_at(const x3d_mesh *mesh, size_t set,
                                               const float **out);
/* 1 float per vertex: the q that the 2D and 3D coordinates of a set are divided
 * by, for a TextureCoordinate4D whose q varies within a face. Dividing at the
 * vertices is not enough there: interpolate coordinate * q and q with
 * perspective, then divide. X3D_ERR_NOT_FOUND for an invalid set and for one that
 * needs no such step, which is almost every mesh. Added in minor 30. */
X3D_C_API x3d_status x3d_mesh_texcoord_weights_at(const x3d_mesh *mesh, size_t set,
                                                  const float **out);
/* §31.4.2 one FloatVertexAttribute or Matrix3/4VertexAttribute stream:
 * `components` floats per vertex (a matrix column by column), vertex-major. */
typedef struct x3d_vertex_attribute_data {
  const char *name;            /* The attribute name a shader binds. */
  uint32_t components;         /* 1-4, 9 or 16. */
  const float *values;         /* vertex_count * components floats. */
} x3d_vertex_attribute_data;
/* Stream `index` < vertex_attribute_count, valid until the mesh is freed. */
X3D_C_API x3d_status x3d_mesh_vertex_attribute_at(const x3d_mesh *mesh, size_t index,
                                                  x3d_vertex_attribute_data *out, size_t out_size);
X3D_C_API void x3d_mesh_free(x3d_mesh *mesh);

typedef struct x3d_material x3d_material;

typedef enum x3d_material_model X3D_ENUM_BASE(uint32_t) {
  X3D_MATERIAL_PHONG = 1, X3D_MATERIAL_PHYSICAL = 2, X3D_MATERIAL_UNLIT = 3
} x3d_material_model;

/* Appearance.alphaMode. With AUTO, the X3D default, the host picks: X3D 3
 * rendering blends when transparency is above 0 and draws opaque otherwise.
 * OPAQUE ignores alpha and MASK discards below alpha_cutoff, whatever the
 * transparency. */
typedef enum x3d_alpha_mode X3D_ENUM_BASE(uint32_t) {
  X3D_ALPHA_OPAQUE = 1, X3D_ALPHA_MASK = 2, X3D_ALPHA_BLEND = 3, X3D_ALPHA_AUTO = 4
} x3d_alpha_mode;

/* Fields outside the selected model keep their X3D defaults. */
typedef struct x3d_material_data {
  x3d_material_model model;
  float diffuse[3];           /* Phong Material.diffuseColor. */
  float specular[3];          /* Phong. */
  float ambient_intensity;    /* Phong. */
  float shininess;            /* Phong. */
  float base_color[3];        /* Physical baseColor. */
  float metallic, roughness;  /* Physical. */
  float occlusion_strength;   /* Phong and Physical. */
  float emissive[3];          /* All models; Unlit's colour. */
  float normal_scale;
  float transparency;         /* Alpha is 1 - transparency. */
  x3d_alpha_mode alpha_mode;
  float alpha_cutoff;
  uint8_t double_sided;
  uint8_t has_back_material;  /* Read it with x3d_material_back. */
  size_t texture_count;
  /* §12.4.6 LineProperties (linewidth_scale 0: the host's default width). */
  uint8_t line_applied;
  int32_t line_type;
  float linewidth_scale;
  /* §12.4.8 PointProperties: size = scale * (A + B*d + C*d^2), clamped to
   * [point_size_min, point_size_max]. */
  float point_attenuation[3];
  float point_size_scale, point_size_min, point_size_max;
  /* §12.4.3 FillProperties. */
  uint8_t filled, hatched;
  float hatch_color[3];
  int32_t hatch_style;
  /* §12.2.3: an authored back material shares the front's one-sided class,
   * texture node references and mappings. A host may draw both faces with
   * the front when this is 0. */
  uint8_t back_material_constraint_met;
  uint8_t point_sprite;       /* 1 for a PointSet with PointProperties and Appearance.texture. */
  /* §33.2.4 default for sampling a 3D texture when the mesh has no authored 3D
   * coordinates: 1 selects geometry-box coordinates, 0 (s, t, 0) from the
   * selected 2D set. Apply texture3d_matrix after either. */
  uint8_t volume_box_default;
} x3d_material_data;

typedef enum x3d_texture_slot X3D_ENUM_BASE(uint32_t) {
  X3D_TEXTURE_SLOT_BASE_COLOR = 1, X3D_TEXTURE_SLOT_NORMAL = 2,
  X3D_TEXTURE_SLOT_EMISSIVE = 3, X3D_TEXTURE_SLOT_OCCLUSION = 4,
  X3D_TEXTURE_SLOT_METALLIC_ROUGHNESS = 5, X3D_TEXTURE_SLOT_SPECULAR = 6,
  X3D_TEXTURE_SLOT_DIFFUSE = 7, X3D_TEXTURE_SLOT_SHININESS = 8,
  X3D_TEXTURE_SLOT_AMBIENT = 9
} x3d_texture_slot;

typedef enum x3d_texture_source X3D_ENUM_BASE(uint32_t) {
  X3D_TEXTURE_SOURCE_URL = 1,     /* ImageTexture: resolve urls against base_url. */
  X3D_TEXTURE_SOURCE_PIXELS = 2,  /* PixelTexture: RGBA8 pixels below. */
  X3D_TEXTURE_SOURCE_MOVIE = 3,   /* MovieTexture: urls, and `movie`. */
  /* MultiTexture outside a material (a Background face, a projector):
   * x3d_material_texture_stage_at. A material's MultiTexture arrives as one
   * texture per stage instead, each with its own source, multi_mode and
   * texcoord_set. */
  X3D_TEXTURE_SOURCE_MULTI = 4,
  /* ComposedCubeMapTexture faces are stages 0-5 (front, back, left, right, top,
   * bottom); ImageCubeMapTexture has urls. A cube map is fixed to the world
   * axes. It is sampled along the texture's generator vector (eye-space modes
   * turned to world space), else x3d_mesh_texcoord_set3_at, else the reflection
   * vector in world space, then texture3d_matrix. */
  X3D_TEXTURE_SOURCE_CUBE = 5,
  /* Rendered by the host (x3d_session_generated_cube_maps); face size in
   * width/height; sampled as CUBE. */
  X3D_TEXTURE_SOURCE_GENERATED_CUBE = 6,
  X3D_TEXTURE_SOURCE_3D = 7,      /* X3DTexture3DNode: urls, or slices as stages. */
  X3D_TEXTURE_SOURCE_RENDERED = 8 /* RenderedTexture: drawn by the host; size in width/height. */
} x3d_texture_source;

typedef enum x3d_boundary_mode X3D_ENUM_BASE(uint32_t) {
  X3D_BOUNDARY_REPEAT = 1, X3D_BOUNDARY_CLAMP = 2, X3D_BOUNDARY_CLAMP_TO_EDGE = 3,
  X3D_BOUNDARY_CLAMP_TO_BOUNDARY = 4, X3D_BOUNDARY_MIRRORED_REPEAT = 5
} x3d_boundary_mode;
typedef enum x3d_mag_filter X3D_ENUM_BASE(uint32_t) {
  X3D_MAG_DEFAULT = 1, X3D_MAG_AVG_PIXEL = 2, X3D_MAG_NEAREST_PIXEL = 3,
  X3D_MAG_FASTEST = 4, X3D_MAG_NICEST = 5
} x3d_mag_filter;
typedef enum x3d_min_filter X3D_ENUM_BASE(uint32_t) {
  X3D_MIN_DEFAULT = 1, X3D_MIN_AVG_PIXEL = 2, X3D_MIN_AVG_PIXEL_AVG_MIPMAP = 3,
  X3D_MIN_AVG_PIXEL_NEAREST_MIPMAP = 4, X3D_MIN_NEAREST_PIXEL = 5,
  X3D_MIN_NEAREST_PIXEL_AVG_MIPMAP = 6, X3D_MIN_NEAREST_PIXEL_NEAREST_MIPMAP = 7,
  X3D_MIN_FASTEST = 8, X3D_MIN_NICEST = 9
} x3d_min_filter;
typedef enum x3d_tex_coord_gen_mode X3D_ENUM_BASE(uint32_t) {
  X3D_TEXGEN_SPHERE = 1, X3D_TEXGEN_CAMERASPACENORMAL = 2, X3D_TEXGEN_CAMERASPACEPOSITION = 3,
  X3D_TEXGEN_CAMERASPACEREFLECTIONVECTOR = 4, X3D_TEXGEN_SPHERE_LOCAL = 5, X3D_TEXGEN_COORD = 6,
  X3D_TEXGEN_COORD_EYE = 7, X3D_TEXGEN_NOISE = 8, X3D_TEXGEN_NOISE_EYE = 9,
  X3D_TEXGEN_SPHERE_REFLECT = 10, X3D_TEXGEN_SPHERE_REFLECT_LOCAL = 11
} x3d_tex_coord_gen_mode;

typedef enum x3d_texture_compression X3D_ENUM_BASE(uint32_t) {
  X3D_TEXTURE_COMPRESSION_DEFAULT = 1, X3D_TEXTURE_COMPRESSION_FASTEST = 2,
  X3D_TEXTURE_COMPRESSION_HIGH = 3, X3D_TEXTURE_COMPRESSION_LOW = 4,
  X3D_TEXTURE_COMPRESSION_MEDIUM = 5, X3D_TEXTURE_COMPRESSION_NICEST = 6
} x3d_texture_compression;

typedef struct x3d_texture_data {
  x3d_texture_slot slot;
  x3d_texture_source source;
  const x3d_string *urls;     /* Ordered fallbacks. */
  size_t url_count;
  const char *base_url;       /* Directory the urls are relative to, often without a slash
                               * at its end. Add one before joining it as a URL. */
  uint32_t texcoord_set;      /* Mesh texture coordinate set to sample: below the item mesh's
                               * texcoord_set_count, or 0 when it has none. */
  uint8_t repeat_s, repeat_t;
  /* RGBA8 rows from the bottom, when the SDK holds pixels (PixelTexture, or
   * an image a texture resolver decoded); NULL otherwise. */
  const uint8_t *rgba;
  uint32_t width, height;
  uint32_t depth;             /* Layers in rgba: 1, 6 for a decoded cube map, or 3D slices. */
  /* GENERATED_CUBE: the cube's x3d_generated_cube_map_data.target. RENDERED: the
   * render-target key, equal to x3d_item_info.render_target of the placements
   * drawn into it. 0 otherwise. */
  uint64_t target;
  /* MULTI stages, cube faces, or 3D slices. Sample a composed 3D volume
   * with the parent texture's sampler. A ComposedTexture3D whose slices are
   * all decoded also carries the composed volume in rgba (slices resampled
   * nearest to the first slice's size). */
  size_t stage_count;
  const char *multi_mode;     /* MultiTexture mode of this stage; "" for a texture that is
                               * not a MultiTexture stage. */
  /* Sampling (§18.4.9 TextureProperties; repeatS/T/R without one). */
  uint8_t repeat_r;
  x3d_boundary_mode boundary_mode[3]; /* s, t, r */
  float border_color[4];
  x3d_mag_filter mag_filter;
  x3d_min_filter min_filter;
  uint8_t generate_mipmaps;
  float anisotropic_degree;   /* 1 is isotropic. */
  /* §18.4.8 TextureCoordinateGenerator: the host generates this texture's
   * coordinates instead of reading the mesh set. */
  uint8_t has_tex_coord_gen;
  x3d_tex_coord_gen_mode tex_coord_gen_mode;
  const float *tex_coord_gen_parameter;
  size_t tex_coord_gen_parameter_count;
  /* Column-major 3x3 on (s, t, 1) for generated coordinates and point-sprite
   * footprint coordinates. Identity without a corresponding transform. */
  float generated_transform[9];
  /* §33.4.4 TextureTransform3D / TextureTransformMatrix3D: column-major 4x4 on
   * (s, t, r, 1) of a 3D or cube-map texture; identity without one. */
  float texture3d_matrix[16];
  /* §9.3.2 autoRefresh: reloads of the source node's url so far (0 = never).
   * A host that decodes a MovieTexture, or caches an image by url, loads the
   * url again when this changes. */
  uint64_t refresh_generation;
  /* §18.4.9 TextureProperties hints, not acted on by the SDK. */
  int32_t border_width;          /* 0 or 1 texels. */
  float texture_priority;        /* 0 (lowest) to 1. */
  x3d_texture_compression texture_compression;
  /* §18.4.3 MultiTexture blending of this stage; "" and white, 1 for a
   * texture that is not a MultiTexture stage. */
  const char *multi_source;
  const char *multi_function;
  float multi_color[3];
  float multi_alpha;
  /* Channels in the source image (§18.2.1): 1 intensity, 2 intensity + alpha,
   * 3 RGB, 4 RGBA; rgba is RGBA8 either way. 0 when there are no pixels or the
   * decoder did not say. Volume rendering depends on it (§41.2.2.2.2: normal
   * and gradient textures need three components). */
  uint32_t components;
  /* Added in minor 10: the number x3d_resource_reply_refresh gives for this
   * texture's url, for a host that fetches `urls` itself. */
  uint64_t refresh;
  /* MOVIE: the x3d_session_movie_data.key of its MovieTexture. 0 otherwise.
   * Added in minor 11. */
  uint64_t movie;
} x3d_texture_data;

/* An owned copy of the placement's material and texture descriptors. */
X3D_C_API x3d_status x3d_session_item_material(const x3d_session *session, uint32_t id,
                                              x3d_material **out);
/* Views, also of its textures and their stages, remain valid until the material
 * is freed. */
X3D_C_API x3d_status x3d_material_view(const x3d_material *material, x3d_material_data *out,
                                       size_t out_size);
X3D_C_API x3d_status x3d_material_texture_at(const x3d_material *material, size_t index,
                                             x3d_texture_data *out, size_t out_size);
/* Stage `stage` of texture `index` (see x3d_texture_data.stage_count). */
X3D_C_API x3d_status x3d_material_texture_stage_at(const x3d_material *material, size_t index,
                                                   size_t stage, x3d_texture_data *out,
                                                   size_t out_size);
/* Appearance.backMaterial. ERR_NOT_FOUND without one. The result borrows
 * from `material` and needs no free. */
X3D_C_API x3d_status x3d_material_back(const x3d_material *material, const x3d_material **out);
/* The node of texture `index`, or of its stage `stage` (SIZE_MAX: the texture
 * itself), as a handle in `session`, the session the material came from.
 * ERR_NOT_FOUND for a texture without a node (a default face) or one no longer
 * in the session's scene. */
X3D_C_API x3d_status x3d_material_texture_node(const x3d_material *material,
                                              const x3d_session *session, size_t index,
                                              size_t stage, const x3d_node **out);
/* ---- Movies (§18.4.2 MovieTexture) ------------------------------------------
 * Each frame, x3d_session_movie_at says which movies the scene has and what
 * time each shows. The host loads a movie's first url that opens, gives it to
 * the session with x3d_session_set_movie, and draws x3d_movie_frame_at. */

/* A MovieTexture in the session's scene, whether or not anything draws it. */
typedef struct x3d_session_movie_data {
  const x3d_node *node;
  uint64_t key;               /* Equals x3d_texture_data.movie of the textures that show it. */
  const x3d_string *urls;     /* Ordered fallbacks; none while `load` is FALSE. */
  size_t url_count;
  const char *base_url;       /* Directory or URL the urls are relative to. */
  /* §9.3.2 autoRefresh: load the urls again when this changes. The movie in
   * use stays until then. */
  uint64_t refresh_generation;
  uint64_t refresh;           /* As x3d_texture_data.refresh. */
  double time;                /* Seconds into the movie to show; infinity: its last picture. */
} x3d_session_movie_data;
/* Added in minor 11, as is the rest of this section but the movie report. The
 * list and its strings are valid until the next tick or edit. */
X3D_C_API x3d_status x3d_session_movie_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_movie_at(const x3d_session *session, size_t index,
                                          x3d_session_movie_data *out, size_t out_size);

typedef struct x3d_movie_data {
  uint32_t width, height;
  uint32_t sound_channels;    /* 0 without a sound track. */
  double frame_rate;          /* Pictures a second. */
  double duration;            /* Seconds. */
  float sound_rate;           /* Samples a second. */
} x3d_movie_data;
/* An RGBA8 picture, rows from the bottom. */
typedef struct x3d_movie_frame {
  const uint8_t *rgba;
  uint32_t width, height;
  double time;                /* When it starts, in seconds: equal for an unchanged picture. */
} x3d_movie_frame;
/* Opens an MPEG-1 movie: a program stream (.mpg) or a video stream (.m1v), with
 * an MP2 sound track if it has one. Copies what it needs of `bytes`. ERR_PARSE
 * for anything else, ERR_UNSUPPORTED without X3D_FEATURE_MOVIES.
 *
 * A movie belongs to no session. Any thread may use it, one at a time (another
 * gets ERR_BUSY), so a host can open and decode away from the thread that
 * ticks. x3d_movie_view and x3d_session_set_movie may run at any time. */
X3D_C_API x3d_status x3d_movie_open(const uint8_t *bytes, size_t size, x3d_movie **out);
X3D_C_API void x3d_movie_free(x3d_movie *movie);
X3D_C_API x3d_status x3d_movie_view(const x3d_movie *movie, x3d_movie_data *out, size_t out_size);
/* The picture shown at `seconds`, which a time before the start or past the end
 * (infinity too) clamps to. Going on costs one picture's decoding for each one
 * passed; a jump starts from the nearest intra picture before it. `out->rgba`
 * is valid until the next call with this movie. ERR_PARSE when nothing decodes. */
X3D_C_API x3d_status x3d_movie_frame_at(x3d_movie *movie, double seconds, x3d_movie_frame *out,
                                        size_t out_size);
/* The movie `node` shows from now on. Sends what x3d_session_report_movie sends,
 * from the movie, and plays its sound track where the scene hears `node`, when
 * the session has audio. The session keeps what it needs, so the movie may be
 * freed. NULL is no movie: hasSound FALSE and silence. ERR_TYPE for a node that
 * is not a MovieTexture. */
X3D_C_API x3d_status x3d_session_set_movie(x3d_session *session, const x3d_node *node,
                                           const x3d_movie *movie);

/* What a host's own decoder found in a MovieTexture (§18.4.5 and the X3D 4.1
 * outputs). */
typedef struct x3d_movie_report {
  uint32_t struct_size;
  uint32_t width, height;      /* Frame size; 0 leaves width, height and colorDepth unsent. */
  uint32_t components;         /* colorDepth, 1 to 4 (0 with a frame size: 3). */
  double duration;             /* Seconds, sent as duration_changed when positive and
                                * finite; 0 or -1: unknown, nothing sent. */
  uint8_t has_sound;           /* hasSound: 1 when the movie has an audio track. */
} x3d_movie_report;
/* For a host that decodes movies itself, in place of x3d_session_set_movie:
 * sends the report's outputs from `movie`, delivered on the next tick.
 * ERR_TYPE for a node that is not a MovieTexture, ERR_ARGUMENT for components
 * above 4 or another duration. */
X3D_C_API x3d_status x3d_session_report_movie(x3d_session *session, const x3d_node *movie,
                                             const x3d_movie_report *report);

/* §12.4.1 AcousticProperties: the surface's sound-propagation coefficients,
 * each in [0, 1], for a host's acoustic engine. */
typedef struct x3d_acoustic_data {
  uint8_t enabled;
  float absorption, diffuse, refraction, specular;
  const char *description;    /* NUL-terminated; valid until the material is freed. */
} x3d_acoustic_data;

/* Appearance.acousticProperties. ERR_NOT_FOUND without one. */
X3D_C_API x3d_status x3d_material_acoustic(const x3d_material *material,
                                          x3d_acoustic_data *out, size_t out_size);
X3D_C_API void x3d_material_free(x3d_material *material);

typedef struct x3d_camera_data {
  float view[16];             /* Column-major world-to-eye matrix. */
  float field_of_view;        /* Radians, across the smaller viewport side. */
  float near_plane, far_plane;
  uint8_t ortho;
  float ortho_extent[4];      /* OrthoViewpoint left, bottom, right, top. */
  uint8_t far_limited;        /* far_plane is a scene limit (farDistance or
                                 visibilityLimit). If zero, it is only a hint. */
} x3d_camera_data;

/* The navigation layer's camera: the bound viewpoint with the user's
 * navigation, or the viewer pose. It reads the current scene, so after a tick it
 * can be ahead of the items until the next extraction. */
X3D_C_API x3d_status x3d_session_camera(const x3d_session *session, x3d_camera_data *out,
                                        size_t out_size);

/* Column-major reverse-Z projection, depth 0..w. ERR_ARGUMENT unless aspect and
 * near_plane are positive (an ortho camera's near may be anything), far_plane is
 * past near_plane where it clips, and camera_size reaches far_limited. */
X3D_C_API x3d_status x3d_reverse_projection(const x3d_camera_data *camera, size_t camera_size,
                                            float aspect, float *out16);
/* An axis-aligned world box; `empty` when it holds nothing. */
typedef struct x3d_bounds {
  float min[3];
  float max[3];
  uint8_t empty;
} x3d_bounds;
/* The union of every placement's world box in the last extraction. */
X3D_C_API x3d_status x3d_session_bounds(const x3d_session *session, x3d_bounds *out);
/* The world box of the geometry the last tick left visible (Switch and LOD
 * choices, visible fields), over every layer and without camera clipping. It
 * is computed on each call and needs no extraction. ERR_BUSY from a callback. */
X3D_C_API x3d_status x3d_session_visible_bounds(const x3d_session *session, x3d_bounds *out);
/* A perspective camera that frames `bounds`: it looks at the centre from
 * `direction` (centre toward eye; NULL: +Z), far enough for the bounding
 * sphere to fit `field_of_view` (radians, the smaller side) times `margin`
 * (<= 0: 1). Near and far as x3d_fit_clip_planes. An empty box frames the
 * unit sphere at the origin. For hosts with no bound Viewpoint. ERR_ARGUMENT for
 * a non-finite argument, or a box with min above max, here and in
 * x3d_fit_clip_planes. */
X3D_C_API x3d_status x3d_fit_camera(const x3d_bounds *bounds, float field_of_view,
                                    const float *direction, float margin, x3d_camera_data *out,
                                    size_t out_size);
/* Sets near and far so `bounds` lies between them for the camera's view: far
 * at least 100 diagonals past, near a thousandth of the diagonal. An empty or
 * zero-size box leaves them. */
X3D_C_API x3d_status x3d_fit_clip_planes(x3d_camera_data *camera, size_t camera_size,
                                         const x3d_bounds *bounds);
/* Rectangular wall seen from the front. Writes separate projection and view
 * matrices. far_limited 0 puts the far plane at infinity; reverse_z selects
 * near=1 instead of near=0. Both use depth 0..w. ERR_ARGUMENT for a wall or eye
 * that gives no finite projection. */
X3D_C_API x3d_status x3d_off_axis_projection(const float *eye, const float *lower_left,
    const float *lower_right, const float *upper_left, float near_plane, float far_plane,
    uint8_t far_limited, uint8_t reverse_z, float *projection16, float *view16);

/* Which placements of the last extraction each view may see, for 1 to 16 views
 * of one struct_size (they need not be the registered ones; their eyes are
 * unused). Bit i of masks[id] means potentially visible in view i. Without a
 * size a view keeps every point, line and splat placement. Dormant slots are
 * zero. On short capacity only count is written (required slots including gaps,
 * X3D_OK). masks may be NULL for capacity zero. ERR_ARGUMENT for no views, more
 * than 16 or a malformed one. */
X3D_C_API x3d_status x3d_session_visible_items(const x3d_session *session, const x3d_view *views,
                                               uint32_t view_count, uint16_t *masks,
                                               size_t capacity, size_t *count);

typedef struct x3d_lights x3d_lights;

typedef enum x3d_light_type X3D_ENUM_BASE(uint32_t) {
  X3D_LIGHT_DIRECTIONAL = 1, X3D_LIGHT_POINT = 2, X3D_LIGHT_SPOT = 3
} x3d_light_type;

typedef struct x3d_light_data {
  x3d_light_type type;
  float color[3];
  float intensity, ambient_intensity;
  float direction[3];         /* World, normalized (directional and spot). */
  float location[3];          /* World (point and spot). */
  /* For world distance d: 1 / max(a[0] + a[1] d + a[2] d^2, 1). The
     coefficients and radius are resolved to world units by the light's
     ancestor scale (ISO/IEC 19775-1 17.2.2.3 measures d in the light's
     coordinate system). */
  float attenuation[3];
  float radius, beam_width, cut_off_angle;
  uint8_t global;             /* 0: lights only placements inside its group. */
  uint8_t shadows;
  float shadow_intensity;
  /* Column-major world-to-falloff map (point and spot), with no translation:
     the inverse of the light's world rotation and scale, multiplied by its
     largest axis scale. Apply it to a world offset from `location` to get the
     vector whose length and angle to `direction` (mapped the same way) the
     attenuation, radius and cone use (17.2.2.3). Identity for directional
     lights. Under nonuniform scale it cannot be rebuilt from the fields above. */
  float world_to_falloff[16];
} x3d_light_data;

/* The lights in the last extraction. x3d_session_item_lights lists which
 * of them light a placement. Free the list with x3d_lights_free. */
X3D_C_API x3d_status x3d_session_lights(const x3d_session *session, x3d_lights **out);
X3D_C_API x3d_status x3d_lights_count(const x3d_lights *lights, size_t *out);
X3D_C_API x3d_status x3d_lights_at(const x3d_lights *lights, size_t index, x3d_light_data *out,
                                   size_t out_size);
X3D_C_API void x3d_lights_free(x3d_lights *lights);
/* Indices into x3d_session_lights for the lights reaching the placement.
 * Read them again for every placement when a delta sets lights_changed: a
 * light that arrives or leaves can shift the indices of all of them.
 * Writes up to `capacity` indices and sets *count to the total, so a call
 * with capacity 0 sizes the buffer. */
X3D_C_API x3d_status x3d_session_item_lights(const x3d_session *session, uint32_t id,
                                            uint32_t *indices, size_t capacity, size_t *count);

typedef struct x3d_environment x3d_environment;

typedef enum x3d_fog_type X3D_ENUM_BASE(uint32_t) {
  X3D_FOG_LINEAR = 1, X3D_FOG_EXPONENTIAL = 2
} x3d_fog_type;

typedef struct x3d_environment_data {
  uint8_t has_background;
  const float *sky_color;     /* 3 floats per colour. */
  size_t sky_color_count;
  const float *sky_angle;     /* sky_color_count - 1 angles, or fewer. */
  size_t sky_angle_count;
  const float *ground_color;
  size_t ground_color_count;
  const float *ground_angle;
  size_t ground_angle_count;
  float background_transparency;
  float background_orientation[16]; /* Column-major. */
  float fog_color[3];
  x3d_fog_type fog_type;
  float fog_visibility_range; /* 0 disables fog. */
  uint8_t headlight;          /* The bound NavigationInfo headlight. */
} x3d_environment_data;

/* The navigation layer's bound Background, Fog and NavigationInfo headlight, as
 * the scene stands at the call. Free it with x3d_environment_free, until which
 * the arrays and textures of its views stay valid. */
X3D_C_API x3d_status x3d_session_environment(const x3d_session *session, x3d_environment **out);
X3D_C_API x3d_status x3d_environment_view(const x3d_environment *environment,
                                         x3d_environment_data *out, size_t out_size);
/* Background panorama face 0-5 (front, back, left, right, top, bottom).
 * ERR_NOT_FOUND for a face the Background does not author, ERR_ARGUMENT for a
 * face above 5. */
X3D_C_API x3d_status x3d_environment_face(const x3d_environment *environment, size_t face,
                                         x3d_texture_data *out, size_t out_size);
X3D_C_API void x3d_environment_free(x3d_environment *environment);

/* ---- Render feed: placement state, layers, scoped lights and fog ---- */

typedef enum x3d_item_kind X3D_ENUM_BASE(uint32_t) {
  X3D_ITEM_KIND_MESH = 1,       /* x3d_session_item_mesh */
  X3D_ITEM_KIND_PARTICLES = 2,  /* x3d_session_item_particles (§40) */
  X3D_ITEM_KIND_VOLUME = 3,     /* x3d_session_item_volume (§41); the mesh is its box */
  X3D_ITEM_KIND_SPLATS = 4      /* x3d_session_item_splats; mesh positions are the centres */
} x3d_item_kind;
typedef enum x3d_item_role X3D_ENUM_BASE(uint32_t) {
  X3D_ITEM_ROLE_VISUAL = 1,
  X3D_ITEM_ROLE_COLLISION_PROXY = 2 /* §37 collision geometry; only with collision proxies on */
} x3d_item_role;

#define X3D_MAX_CLIP_PLANES 6

typedef struct x3d_item_info {
  x3d_item_kind kind;          /* X3D_ITEM_KIND_MESH, _PARTICLES, _VOLUME or _SPLATS. */
  x3d_item_role role;          /* X3D_ITEM_ROLE_VISUAL or _COLLISION_PROXY; the numbers overlap kind's. */
  int32_t layer;               /* x3d_layer_data.ordinal of the layer it is drawn in. */
  float viewport[4];           /* left, right, bottom, top: fractions of the surface. */
  uint8_t cast_shadow;         /* X3DShapeNode.castShadow. */
  uint8_t beyond_visibility_limit; /* Past the far distance; may be skipped. */
  int32_t local_fog;           /* Index into the LocalFog list, or -1 (global fog). */
  uint32_t clip_plane_count;
  float clip_planes[24];       /* X3D_MAX_CLIP_PLANES world planes (a, b, c, d),
                                * 4 floats each: visible where a*x + b*y + c*z + d >= 0. */
  /* The rectangle that clips the item's LayoutLayer content (§36.4.3) as left,
   * right, bottom, top fractions of the surface; 0 1 0 1 outside a LayoutLayer
   * with a Layout. A scissor only: project the item into `viewport` and draw
   * where both overlap. A change arrives as a replaced baseline. */
  float clip[4];
  /* 0 in the main scene. A placement inside a RenderedTexture's scene has that
   * texture's x3d_rendered_texture_data.target and belongs only in its image. */
  uint64_t render_target;
  /* Identity of the placement's shared mesh: placements with equal (source,
   * version) carry the same mesh data, so a host uploads one buffer for every USE. */
  uint64_t mesh_source;
  uint32_t mesh_version;
  /* The mesh's box in the item's local frame, before x3d_session_item_transform,
   * computed once per shared mesh. A skinned item gives its undeformed mesh, a
   * particle system the particles of the last tick. */
  x3d_bounds bounds;
} x3d_item_info;
/* What a renderer needs to place and cull the item, without copying its mesh. */
X3D_C_API x3d_status x3d_session_item_info(const x3d_session *session, uint32_t id,
                                          x3d_item_info *out, size_t out_size);
typedef struct x3d_local_fog_data {
  float color[3];
  x3d_fog_type fog_type;
  float visibility_range;      /* World units; 0 disables it. */
} x3d_local_fog_data;
/* The enabled LocalFogs of the last extraction (§24.4.4), indexed by
 * x3d_item_info.local_fog. */
X3D_C_API x3d_status x3d_session_local_fog_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_local_fog_at(const x3d_session *session, size_t index,
                                              x3d_local_fog_data *out, size_t out_size);

typedef struct x3d_layer_data {
  int32_t ordinal;             /* 0: content outside a LayerSet; k: LayerSet.layers[k-1]. */
  float viewport[4];           /* Layer.viewport: left, right, bottom, top fractions. */
  uint8_t pickable;
  uint8_t active;              /* The navigation layer (LayerSet.activeLayer). */
  uint8_t headlight;           /* The layer's bound NavigationInfo headlight. */
} x3d_layer_data;
/* The layers to draw, back to front in LayerSet.order (§35); one entry,
 * ordinal 0, without a LayerSet. Each draws the items whose
 * x3d_item_info.layer equals its ordinal, after clearing depth. The four layer
 * calls read the scene as it stands and need no extraction. */
X3D_C_API x3d_status x3d_session_layer_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_layer_at(const x3d_session *session, size_t index,
                                          x3d_layer_data *out, size_t out_size);
/* The layer's bound viewpoint. */
X3D_C_API x3d_status x3d_session_layer_camera(const x3d_session *session, size_t index,
                                              x3d_camera_data *out, size_t out_size);
/* The layer's bound Background, Fog and headlight, as x3d_session_environment. */
X3D_C_API x3d_status x3d_session_layer_environment(const x3d_session *session, size_t index,
                                                  x3d_environment **out);
/* The drawing surface in pixels (§36 Layout PIXEL units, ScreenGroup and
 * ScreenFontStyle are measured against it), and the pixels in one point (1/72
 * inch) for ScreenFontStyle.pointSize; 0 keeps the default 96/72. Call it when
 * the target size or pixel density changes; the next tick re-publishes the
 * affected placements. Default 800 x 600. A width or height of 0 or above
 * 65536, or a negative or non-finite density, is X3D_ERR_ARGUMENT. */
X3D_C_API x3d_status x3d_session_set_surface(x3d_session *session, uint32_t width,
                                            uint32_t height, float pixels_per_point);

typedef struct x3d_projectors x3d_projectors;
typedef enum x3d_projector_type X3D_ENUM_BASE(uint32_t) {
  X3D_PROJECTOR_PERSPECTIVE = 1, X3D_PROJECTOR_PARALLEL = 2
} x3d_projector_type;
typedef struct x3d_projector_data {
  x3d_projector_type type;
  float color[3];
  float intensity, ambient_intensity;
  uint8_t shadows;
  float shadow_intensity;
  float location[3], direction[3], up[3]; /* World. */
  float near_distance, far_distance;      /* World units; <= 0: unbounded. */
  float aspect_ratio;                     /* Image width / height. */
  float field_of_view;                    /* Perspective, shorter image side. */
  float parallel_field_of_view[4];        /* Parallel: min x, min y, max x, max y. */
  float view[16];                         /* Column-major world to projector eye. */
  float projection[16];                   /* Column-major eye to clip. */
  uint8_t global;
} x3d_projector_data;
/* §42 TextureProjector and TextureProjectorParallel nodes as the scene stands: a
 * light whose colour is filtered by its texture inside the projection volume.
 * Free the list with x3d_projectors_free, until which its texture views last. */
X3D_C_API x3d_status x3d_session_projectors(const x3d_session *session, x3d_projectors **out);
X3D_C_API x3d_status x3d_projectors_count(const x3d_projectors *projectors, size_t *out);
X3D_C_API x3d_status x3d_projectors_at(const x3d_projectors *projectors, size_t index,
                                       x3d_projector_data *out, size_t out_size);
X3D_C_API x3d_status x3d_projectors_texture(const x3d_projectors *projectors, size_t index,
                                           x3d_texture_data *out, size_t out_size);
X3D_C_API void x3d_projectors_free(x3d_projectors *projectors);
/* Indices into `projectors` of those reaching the live item `id` of the
 * session that made them (scoping, §42); sized as x3d_session_item_lights.
 * ERR_ARGUMENT for another session. */
X3D_C_API x3d_status x3d_projectors_for_item(const x3d_projectors *projectors,
                                            const x3d_session *session, uint32_t id,
                                            uint32_t *indices, size_t capacity, size_t *count);

typedef struct x3d_environment_lights x3d_environment_lights;
typedef struct x3d_environment_light_data {
  float color[3];
  float intensity, ambient_intensity;
  uint8_t shadows;
  float shadow_intensity;
  /* 27 floats, or NULL: nine RGB spherical-harmonic coefficients of irradiance.
   * Divide by pi for the light a white diffuse surface reflects. */
  const float *diffuse_coefficients;
  float origin[3];                   /* World: where a generated cube map looks from. */
  float environment_to_world[16];    /* Column-major rotation. */
  uint8_t global;
  uint8_t has_diffuse_texture, has_specular_texture;
  int32_t layer;                      /* x3d_layer_data.ordinal, 0 outside a LayerSet. */
  uint64_t target;                    /* x3d_rendered_texture_data.target, 0 in the main scene. */
} x3d_environment_light_data;
/* X3D 4.1 EnvironmentLight nodes (image-based lighting) as the scene stands.
 * Free the list with x3d_environment_lights_free, until which the views last. */
X3D_C_API x3d_status x3d_session_environment_lights(const x3d_session *session,
                                                   x3d_environment_lights **out);
X3D_C_API x3d_status x3d_environment_lights_count(const x3d_environment_lights *lights,
                                                 size_t *out);
X3D_C_API x3d_status x3d_environment_lights_at(const x3d_environment_lights *lights,
                                               size_t index, x3d_environment_light_data *out,
                                               size_t out_size);
typedef enum x3d_environment_texture X3D_ENUM_BASE(uint32_t) {
  X3D_ENVIRONMENT_DIFFUSE = 1, X3D_ENVIRONMENT_SPECULAR = 2
} x3d_environment_texture;
/* Its diffuseTexture or specularTexture. ERR_NOT_FOUND when not authored. */
X3D_C_API x3d_status x3d_environment_lights_texture(const x3d_environment_lights *lights,
                                                   size_t index, x3d_environment_texture which,
                                                   x3d_texture_data *out, size_t out_size);
/* A stage of that texture. ComposedCubeMapTexture stages 0-5 are front, back,
 * left, right, top, bottom. The view borrows from lights until it is freed. */
X3D_C_API x3d_status x3d_environment_lights_texture_stage_at(const x3d_environment_lights *lights,
                                                             size_t index,
                                                             x3d_environment_texture which,
                                                             size_t stage, x3d_texture_data *out,
                                                             size_t out_size);
X3D_C_API void x3d_environment_lights_free(x3d_environment_lights *lights);
/* Indices into `lights` of those reaching the live item `id`, as
 * x3d_projectors_for_item. */
X3D_C_API x3d_status x3d_environment_lights_for_item(const x3d_environment_lights *lights,
                                                    const x3d_session *session, uint32_t id,
                                                    uint32_t *indices, size_t capacity,
                                                    size_t *count);

/* Counters, never 0, that advance when these lights change. No delta flag covers
 * them: ask after each delta and read them again only when a counter moved.
 * While `bindings` stands still, so do the number of lights, their textures,
 * layers, targets and scopes, and whether they have diffuse coefficients.
 * Placements a delta adds or updates still need their indices. */
typedef struct x3d_projected_light_revisions {
  uint64_t projectors, projector_bindings;                 /* x3d_session_projectors */
  uint64_t environment_lights, environment_light_bindings; /* x3d_session_environment_lights */
} x3d_projected_light_revisions;
/* Added in minor 6. */
X3D_C_API x3d_status x3d_session_projected_light_revisions(const x3d_session *session,
                                                           x3d_projected_light_revisions *out,
                                                           size_t out_size);

typedef struct x3d_rendered_texture_data {
  uint64_t target;             /* Equals x3d_item_info.render_target of its items
                                * and x3d_texture_data.target of textures sampling it. */
  uint32_t width, height;
  uint32_t color_depth;        /* Channels, 1-4. */
  uint8_t depth_map;           /* Store depth instead of colour. */
  uint8_t render;              /* Draw it this frame; 0 keeps the last image. */
  uint8_t headlight;
  uint8_t write;               /* The host may save this frame to the first writable url. */
  const x3d_string *urls;
  size_t url_count;
  const char *base_url;
  int32_t frame;               /* 1-based file number within the output series. */
} x3d_rendered_texture_data;
/* X3D 4.1 RenderedTexture nodes (§18.4.7) of the last extraction. `urls` and
 * `base_url` belong to the session until the next extraction, tick or edit. */
X3D_C_API x3d_status x3d_session_rendered_texture_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_rendered_texture_at(const x3d_session *session, size_t index,
                                                     x3d_rendered_texture_data *out, size_t out_size);
X3D_C_API x3d_status x3d_session_rendered_texture_camera(const x3d_session *session, size_t index,
                                                        x3d_camera_data *out, size_t out_size);
/* Its Background (cleared to transparent black without one), Fog and headlight. */
X3D_C_API x3d_status x3d_session_rendered_texture_environment(const x3d_session *session,
                                                             size_t index,
                                                             x3d_environment **out);

typedef struct x3d_generated_cube_maps x3d_generated_cube_maps;
/* GeneratedCubeMapTexture.update */
typedef enum x3d_cube_map_update X3D_ENUM_BASE(uint32_t) {
  X3D_CUBE_MAP_NONE = 1, X3D_CUBE_MAP_NEXT_FRAME_ONLY = 2, X3D_CUBE_MAP_ALWAYS = 3
} x3d_cube_map_update;
typedef struct x3d_generated_cube_map_data {
  uint64_t target;             /* Equals x3d_texture_data.target of the GENERATED_CUBE
                                * textures sampling it. */
  uint32_t size;               /* Face width and height in pixels. */
  uint8_t render;              /* update is not NONE: draw the faces before this frame;
                                * 0 keeps the last faces. */
  x3d_cube_map_update update;
  float origin[3];             /* World point the six views look out from. */
  size_t user_count;           /* Placements left out of the faces. */
} x3d_generated_cube_map_data;
/* §34.4.2 GeneratedCubeMapTexture nodes sampled in the last extraction. Draw
 * six size x size views with a 90-degree field of view from `origin` along
 * the world axes, in the order front -Z, back +Z, left -X, right +X, top +Y,
 * bottom -Y (each upright seen from the centre; top looks up with +Z as image
 * up, bottom down with -Z), without the user placements. The lights, background
 * and fog are those of the layer of the EnvironmentLight that uses it, else of
 * the first user's layer (the main scene's without either). Free the list with
 * x3d_generated_cube_maps_free. */
X3D_C_API x3d_status x3d_session_generated_cube_maps(const x3d_session *session,
                                                    x3d_generated_cube_maps **out);
X3D_C_API x3d_status x3d_generated_cube_maps_count(const x3d_generated_cube_maps *maps,
                                                  size_t *out);
X3D_C_API x3d_status x3d_generated_cube_maps_at(const x3d_generated_cube_maps *maps,
                                                size_t index,
                                                x3d_generated_cube_map_data *out, size_t out_size);
/* The live item ids sampling cube `index`, in x3d_session_item_order; the
 * first one's local origin is `origin` unless an EnvironmentLight draws the
 * cube. Sized as x3d_session_item_lights. */
X3D_C_API x3d_status x3d_generated_cube_maps_users(const x3d_generated_cube_maps *maps,
                                                  size_t index, uint32_t *ids,
                                                  size_t capacity, size_t *count);
X3D_C_API void x3d_generated_cube_maps_free(x3d_generated_cube_maps *maps);

/* ---- Render feed: renderer hints ---- */

typedef struct x3d_bbox_display_data {
  const x3d_node *node;        /* Valid until the session is destroyed. */
  float world[16];             /* Column-major; maps the box to world space. */
  float center[3];             /* In the node's coordinate system. */
  float size[3];
  uint8_t authored;            /* 1: from bboxSize; 0: computed from associated geometry. */
  int32_t layer;               /* x3d_layer_data.ordinal of the layer it is drawn in. */
  uint64_t target;             /* x3d_item_info.render_target of the placements below. */
} x3d_bbox_display_data;
/* §10.3.1: authored or computed boxes for selected placements with
 * bboxDisplay TRUE, including hidden content. */
X3D_C_API x3d_status x3d_session_bbox_display_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_bbox_display_at(const x3d_session *session, size_t index,
                                                 x3d_bbox_display_data *out, size_t out_size);

typedef struct x3d_pdu_visual_data {
  const x3d_node *node;        /* ReceiverPdu, SignalPdu or TransmitterPdu. */
  float world[16];             /* Column-major. */
  int32_t which_geometry;      /* 0 text trace, 1 default geometry, >1 host states. */
  float bbox_center[3];
  float bbox_size[3];          /* -1 -1 -1 when unspecified. */
} x3d_pdu_visual_data;
/* §28.4.4-28.4.6: the displayed radio PDU placements whose whichGeometry is
 * not -1, for the host to visualize. Values are read at the call. */
X3D_C_API x3d_status x3d_session_pdu_visual_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_pdu_visual_at(const x3d_session *session, size_t index,
                                               x3d_pdu_visual_data *out, size_t out_size);

/* ---- Render feed: particles, volumes, splats ---- */

typedef struct x3d_particles x3d_particles;
typedef enum x3d_particle_type X3D_ENUM_BASE(uint32_t) {
  X3D_PARTICLE_LINE = 1, X3D_PARTICLE_POINT = 2, X3D_PARTICLE_QUAD = 3,
  X3D_PARTICLE_SPRITE = 4, X3D_PARTICLE_TRIANGLE = 5, X3D_PARTICLE_GEOMETRY = 6
} x3d_particle_type;
typedef struct x3d_particle_data {
  x3d_particle_type type;      /* ParticleSystem.geometryType. */
  size_t count;
  const float *positions;      /* 3 floats per particle, in the item's local frame. */
  const float *velocities;     /* 3 floats per particle. */
  const float *sizes;          /* 2 floats per particle: particleSize at birth. */
  const float *ages;           /* Seconds since birth. */
  const float *lifetimes;
  const float *colors;         /* 4 floats per particle, or NULL without a colour ramp. */
  const float *texcoords;      /* 8 floats per particle (4 corners counter-clockwise
                                * from lower left; LINE: tail, head), or NULL. */
} x3d_particle_data;
/* The live particles of a particle item (§40), copied at the call. Empty
 * when the system has no particles yet. ERR_ARGUMENT for another kind of item.
 * Free the copy with x3d_particles_free. */
X3D_C_API x3d_status x3d_session_item_particles(const x3d_session *session, uint32_t id,
                                               x3d_particles **out);
X3D_C_API x3d_status x3d_particles_view(const x3d_particles *particles, x3d_particle_data *out,
                                        size_t out_size);
X3D_C_API void x3d_particles_free(x3d_particles *particles);
/* The particles as a mesh in the item's local frame: quads, triangles, lines,
 * points or copies of the GEOMETRY template. Sprites face a camera with world
 * right and up axes `camera_right` and `camera_up` (NULL: +X and +Y).
 * ERR_ARGUMENT for another kind of item. Free the mesh with x3d_mesh_free. */
X3D_C_API x3d_status x3d_session_item_particle_mesh(const x3d_session *session, uint32_t id,
                                                   const float camera_right[3],
                                                   const float camera_up[3], x3d_mesh **out);

typedef struct x3d_volume x3d_volume;
typedef enum x3d_volume_kind X3D_ENUM_BASE(uint32_t) {
  X3D_VOLUME_KIND_DATA = 1, X3D_VOLUME_KIND_ISO_SURFACE = 2, X3D_VOLUME_KIND_SEGMENTED = 3
} x3d_volume_kind;
typedef struct x3d_volume_data {
  x3d_volume_kind kind;
  float dimensions[3];         /* Local box size, centred on the origin. */
  int32_t voxels;              /* Texture indices (x3d_volume_texture_at), -1 when NULL. */
  int32_t gradients;           /* ISO_SURFACE. */
  int32_t segment_identifiers; /* SEGMENTED. */
  size_t texture_count;
  size_t style_count;          /* Top-level styles: indices 0 .. style_count-1. */
  size_t total_style_count;    /* With nested Composed and Blended styles. */
  float contour_step_size, surface_tolerance; /* ISO_SURFACE. */
  const float *surface_values;
  size_t surface_value_count;
  const uint8_t *segment_enabled; /* SEGMENTED; segments past the list are on. */
  size_t segment_enabled_count;
} x3d_volume_data;

typedef enum x3d_volume_style_kind X3D_ENUM_BASE(uint32_t) {
  X3D_VOLUME_STYLE_OPACITY_MAP = 1, X3D_VOLUME_STYLE_BOUNDARY_ENHANCEMENT = 2,
  X3D_VOLUME_STYLE_CARTOON = 3, X3D_VOLUME_STYLE_COMPOSED = 4,
  X3D_VOLUME_STYLE_EDGE_ENHANCEMENT = 5, X3D_VOLUME_STYLE_PROJECTION = 6,
  X3D_VOLUME_STYLE_SILHOUETTE_ENHANCEMENT = 7, X3D_VOLUME_STYLE_SHADED = 8,
  X3D_VOLUME_STYLE_TONE_MAPPED = 9, X3D_VOLUME_STYLE_BLENDED = 10
} x3d_volume_style_kind;
typedef enum x3d_volume_weight X3D_ENUM_BASE(uint32_t) {
  X3D_WEIGHT_CONSTANT = 1, X3D_WEIGHT_ALPHA1 = 2, X3D_WEIGHT_ALPHA2 = 3,
  X3D_WEIGHT_ONE_MINUS_ALPHA1 = 4, X3D_WEIGHT_ONE_MINUS_ALPHA2 = 5, X3D_WEIGHT_TABLE = 6
} x3d_volume_weight;
typedef enum x3d_volume_projection X3D_ENUM_BASE(uint32_t) {
  X3D_PROJECTION_MAX = 1, X3D_PROJECTION_MIN = 2, X3D_PROJECTION_AVERAGE = 3
} x3d_volume_projection;

/* One render style (§41.4.4 to §41.4.13). Texture fields index
 * x3d_volume_texture_at, -1 when NULL. Fields of other kinds hold defaults. */
typedef struct x3d_volume_style_data {
  x3d_volume_style_kind kind;
  uint8_t enabled;
  int32_t surface_normals;
  int32_t transfer_function;   /* OPACITY_MAP. */
  float retained_opacity, boundary_opacity, opacity_factor; /* BOUNDARY_ENHANCEMENT. */
  int32_t color_steps;         /* CARTOON. */
  float orthogonal_color[4], parallel_color[4];
  float edge_color[4];         /* EDGE_ENHANCEMENT. */
  float gradient_threshold;
  x3d_volume_projection projection_type; /* PROJECTION. */
  float intensity_threshold;
  float silhouette_boundary_opacity, silhouette_retained_opacity, silhouette_sharpness;
  uint8_t lighting, shadows, henyey_greenstein; /* SHADED. */
  uint8_t has_material;
  float diffuse[3], specular[3], emissive[3];
  float ambient_intensity, shininess, transparency;
  float cool_color[4], warm_color[4]; /* TONE_MAPPED. */
  int32_t voxels;              /* BLENDED: the second voxels. */
  float weight_constant1, weight_constant2;
  x3d_volume_weight weight_function1, weight_function2;
  int32_t weight_transfer_function1, weight_transfer_function2;
  /* COMPOSED: its styles in order; BLENDED: at most one, its renderStyle.
   * Indices into this volume's styles. */
  size_t first_child, child_count;
} x3d_volume_style_data;

/* A volume item's data, styles and textures (§41), copied at the call.
 * VOLUME has one style; ISO_SURFACE one per surface value (the last repeats);
 * SEGMENTED one per segment identifier. ERR_ARGUMENT for another kind of item.
 * Free the copy with x3d_volume_free, until which its views last. */
X3D_C_API x3d_status x3d_session_item_volume(const x3d_session *session, uint32_t id,
                                            x3d_volume **out);
X3D_C_API x3d_status x3d_volume_view(const x3d_volume *volume, x3d_volume_data *out,
                                     size_t out_size);
X3D_C_API x3d_status x3d_volume_texture_at(const x3d_volume *volume, size_t index,
                                           x3d_texture_data *out, size_t out_size);
X3D_C_API x3d_status x3d_volume_style_at(const x3d_volume *volume, size_t index,
                                         x3d_volume_style_data *out, size_t out_size);
X3D_C_API void x3d_volume_free(x3d_volume *volume);

/* The voxels of an ImageTexture3D file. Added in minor 27. */
typedef struct x3d_voxels x3d_voxels;
typedef struct x3d_voxel_data {
  uint32_t width, height, depth;
  uint32_t components;         /* Colour channels in the file, 1 to 4 (§18.2.1). */
  const uint8_t *rgba;         /* 4 bytes per voxel, x fastest, then y, then z. The first
                                * voxel is at texture coordinate (0, 0, 0). */
} x3d_voxel_data;
/* Decodes the bytes of a volume file the host fetched for an ImageTexture3D: NRRD,
 * DICOM, .vol or a DDS volume. It takes no session and may run on any thread.
 * ERR_PARSE for anything else. Free the voxels with x3d_voxels_free, until
 * which their view lasts. Added in minor 27. */
X3D_C_API x3d_status x3d_voxels_decode(const uint8_t *data, size_t size, x3d_voxels **out);
X3D_C_API x3d_status x3d_voxels_view(const x3d_voxels *voxels, x3d_voxel_data *out,
                                     size_t out_size);
X3D_C_API void x3d_voxels_free(x3d_voxels *voxels);

typedef struct x3d_splats x3d_splats;
typedef struct x3d_splat_data {
  size_t count;                /* Parallel to the item mesh positions (the centres). */
  const float *scales;         /* 3 floats per splat, linear. */
  const float *rotations;      /* 4 floats per splat: unit quaternion x, y, z, w. */
  const float *opacities;
  int32_t sh_degree;           /* 0-3. */
  const float *sh;             /* (sh_degree + 1)^2 RGB coefficients per splat. */
  uint8_t linear_color;        /* Colours are linear, not sRGB-encoded. */
  const float *positions;      /* 3 floats per splat: the centres. Added in minor 4. */
  /* Only for x3d_splats_parents, NULL otherwise. Added in minor 5. */
  const float *extents;        /* Root mean square one-sigma extent, in local units. */
  const float *reaches;        /* Radius that holds what the parent and all below it draw. */
  const uint32_t *leaves;      /* The source splat of node count + i. */
} x3d_splat_data;
/* An X3D 4.1 GaussianSplats item's splat attributes, as of the call.
 * ERR_ARGUMENT for another kind of item. Free the handle with x3d_splats_free,
 * until which its views last, also across ticks. */
X3D_C_API x3d_status x3d_session_item_splats(const x3d_session *session, uint32_t id,
                                            x3d_splats **out);
X3D_C_API x3d_status x3d_splats_view(const x3d_splats *splats, x3d_splat_data *out,
                                     size_t out_size);
X3D_C_API void x3d_splats_free(x3d_splats *splats);

/* One view of a splat level of detail. Added in minor 4. */
typedef struct x3d_splat_lod {
  uint32_t struct_size;
  uint32_t budget;             /* Most splats over all placements of the call, 1 or more. */
  double pixels;               /* Refine splats wider than this many pixels, above 0. */
  float view[16];              /* Column-major, world to eye. */
  float projection[16];        /* Column-major, eye to clip. */
  uint32_t width, height;      /* The viewport in pixels. */
} x3d_splat_lod;
/* Merged splats to draw in place of `count` placements in one view. `worlds`
 * holds a column-major local-to-world matrix per placement (NULL: identity) and
 * `out` receives as many results, in order, to view and free like any other
 * splats. A placement past the budget gets no splats. The first cut of a splat
 * payload builds its hierarchy, which the session shares between all handles
 * and placements of that payload while it draws it. Makes no session call, so
 * a render thread may cut handles while the session ticks. ERR_ARGUMENT for a
 * malformed `lod` or a result of x3d_splats_parents; then no result is made.
 * Added in minor 4. */
X3D_C_API x3d_status x3d_splats_cut(const x3d_splats *const *splats, const float *worlds,
                                    size_t count, const x3d_splat_lod *lod, x3d_splats **out);
/* The merged splats of a payload's hierarchy, for a host that takes the cut
 * itself, such as on a GPU. The result views as `count` splats like the source.
 * Node 1 is the root, node i has children 2i and 2i + 1, and the authored
 * splats are nodes count to 2 count - 1 in the order of `leaves`. Splat i of the
 * result is node i, and splat 0 is unused. It has no hierarchy of its own to
 * cut. May run on any thread like x3d_splats_cut. Added in minor 5. */
X3D_C_API x3d_status x3d_splats_parents(const x3d_splats *splats, x3d_splats **out);
/* The rows that x3d_splats_cut multiplies with a node's centre (x, y, z, 1) in
 * one placement and view (ADR-0121). A parent is extent / dot(row 0) pixels
 * wide, unbounded where that is not positive, and is not refined if one of
 * rows 1 to 5 gives less than -reach. `world` NULL is the identity. Added in
 * minor 5. */
X3D_C_API x3d_status x3d_splats_lod_rows(const x3d_splat_lod *lod, const float *world,
                                         float out[24]);

/* ---- Node and field introspection ---- */
typedef enum x3d_access X3D_ENUM_BASE(uint32_t) {
  X3D_ACCESS_INITIALIZE_ONLY = 1, X3D_ACCESS_INPUT_ONLY = 2,
  X3D_ACCESS_OUTPUT_ONLY = 3, X3D_ACCESS_INPUT_OUTPUT = 4
} x3d_access;
typedef struct x3d_field_desc {
  const char *name;            /* Valid until the session or document is freed. */
  x3d_field_type type;         /* 0 for a type the C API cannot carry. */
  x3d_access access;
} x3d_field_desc;
/* The node's X3D type name, valid until the session is destroyed. */
X3D_C_API x3d_status x3d_session_node_type(const x3d_session *session, const x3d_node *node,
                                          x3d_string *out);
/* The node's fields: its reflected fields, then the ones a Script or shader
 * declares. A PROTO instance has metadata and the fields of its interface. */
X3D_C_API x3d_status x3d_session_field_count(const x3d_session *session, const x3d_node *node,
                                            size_t *out);
X3D_C_API x3d_status x3d_session_field_at(const x3d_session *session, const x3d_node *node,
                                          size_t index, x3d_field_desc *out, size_t out_size);
/* One field by name. A PROTO instance answers for its interface and for the
 * node its body begins with. ERR_NOT_FOUND for an unknown name. */
X3D_C_API x3d_status x3d_session_find_field(const x3d_session *session, const x3d_node *node,
                                           const char *field, x3d_field_desc *out, size_t out_size);

/* ---- Editing a document ----
 * These calls change an x3d_doc in place, the way an authoring tool does:
 * x3d_doc_write saves the result and x3d_doc_validate checks it. Edit before
 * x3d_session_create, which consumes the document.
 *
 * An x3d_doc_node is a borrowed handle owned by its document and valid until
 * x3d_doc_free. It keeps naming its node while the node is out of the scene,
 * so a removed node can be inserted again. A PROTO instance is one node whose
 * type is the PROTO name and whose fields are the PROTO interface. Its body is
 * not reachable through these calls. Setting one of its fields rebuilds the
 * body; handles to the instance follow it. */
typedef struct x3d_doc_node x3d_doc_node;

/* A detached node of a built-in type, or an instance of a PROTO or
 * EXTERNPROTO the scene declares. Insert it to place it in the scene.
 * ERR_ARGUMENT for an unknown type, ERR_UNSUPPORTED for a declaration that has no
 * body to instance. */
X3D_C_API x3d_status x3d_doc_create_node(x3d_doc *doc, const char *type, x3d_doc_node **out);
/* The node a DEF name binds, else ERR_NOT_FOUND. */
X3D_C_API x3d_status x3d_doc_find_def(x3d_doc *doc, const char *def_name, x3d_doc_node **out);

typedef struct x3d_doc_node_info {
  x3d_string type;        /* node type, or the PROTO name of an instance; valid until
                           * the document is freed */
  x3d_string def;         /* empty when the node has no DEF name; valid until the
                           * document's next edit */
  uint8_t proto_instance;
  uint8_t in_scene;       /* reachable from a root node */
} x3d_doc_node_info;
X3D_C_API x3d_status x3d_doc_node_describe(x3d_doc *doc, const x3d_doc_node *node,
                                          x3d_doc_node_info *out, size_t out_size);
/* Bind a DEF name; NULL or "" removes it. A malformed name or one in use
 * elsewhere is ERR_ARGUMENT, and so is removing a name a ROUTE or a second USE
 * needs.
 * Renaming follows the ROUTEs that name the node. */
X3D_C_API x3d_status x3d_doc_set_def(x3d_doc *doc, x3d_doc_node *node, const char *def_name);

/* Fields: the node's reflected fields, then its author-declared fields
 * (Script, shader); for a PROTO instance, its interface. */
X3D_C_API x3d_status x3d_doc_field_count(x3d_doc *doc, const x3d_doc_node *node, size_t *out);
X3D_C_API x3d_status x3d_doc_field_at(x3d_doc *doc, const x3d_doc_node *node, size_t index,
                                      x3d_field_desc *out, size_t out_size);
/* A value as XML attribute text (MFString quoted, enums as tokens). Node
 * fields are ERR_TYPE: walk them with x3d_doc_child_at. A field with no stored
 * value (inputOnly) is ERR_NOT_READABLE; an outputOnly one gives its initial
 * value. ERR_NOT_FOUND for an unknown field. The caller frees *out. */
X3D_C_API x3d_status x3d_doc_get_field_text(x3d_doc *doc, const x3d_doc_node *node,
                                           const char *field, x3d_buffer *out);
/* Parse text for the field's type and store it. Malformed text is ERR_PARSE
 * and leaves the field unchanged; node fields are ERR_TYPE; an inputOnly or
 * outputOnly field is ERR_NOT_WRITABLE; an unknown one ERR_NOT_FOUND. */
X3D_C_API x3d_status x3d_doc_set_field_text(x3d_doc *doc, x3d_doc_node *node, const char *field,
                                           const char *text);

/* Node slots. A NULL parent names the scene's root nodes; field is then
 * ignored. A NULL or empty field in x3d_doc_insert takes the child's
 * containerField. An index past the end, such as SIZE_MAX, appends; an SFNode
 * slot holds at most one node and must be empty before an insert. Inserting a
 * node that is already
 * in the scene shares it (DEF/USE), giving it a DEF name when it has none.
 * Removing the last use of a node deletes the ROUTEs, IMPORTs and EXPORTs
 * that name it and unbinds its DEF name.
 * An unknown field is ERR_NOT_FOUND. A field that holds no nodes is ERR_TYPE to
 * the reads and ERR_ARGUMENT to insert and remove. ERR_ARGUMENT also for a full
 * SFNode slot, a child that contains its parent, and a remove index past the
 * end; x3d_doc_child_at gives ERR_NOT_FOUND for that. The node fields of a PROTO
 * instance are ERR_UNSUPPORTED, and so is changing one a Script or shader
 * declares. */
X3D_C_API x3d_status x3d_doc_child_count(x3d_doc *doc, const x3d_doc_node *parent,
                                        const char *field, size_t *out);
X3D_C_API x3d_status x3d_doc_child_at(x3d_doc *doc, const x3d_doc_node *parent, const char *field,
                                      size_t index, x3d_doc_node **out);
X3D_C_API x3d_status x3d_doc_insert(x3d_doc *doc, x3d_doc_node *parent, const char *field,
                                   size_t index, x3d_doc_node *child);
X3D_C_API x3d_status x3d_doc_remove(x3d_doc *doc, x3d_doc_node *parent, const char *field,
                                   size_t index);

typedef struct x3d_route_info {
  x3d_string from_node, from_field, to_node, to_field;  /* DEF names and fields */
} x3d_route_info;
X3D_C_API x3d_status x3d_doc_route_count(x3d_doc *doc, size_t *out);
/* Strings stay valid until the document's next edit. */
X3D_C_API x3d_status x3d_doc_route_at(x3d_doc *doc, size_t index, x3d_route_info *out,
                                      size_t out_size);
/* From an output to an input of the same type. An endpoint without a DEF name
 * gets a generated one. ERR_ARGUMENT for a node that is not in the scene or a
 * field of the wrong direction, ERR_TYPE for types that differ, ERR_NOT_FOUND for
 * an unknown field. */
X3D_C_API x3d_status x3d_doc_add_route(x3d_doc *doc, x3d_doc_node *from, const char *from_field,
                                      x3d_doc_node *to, const char *to_field);
/* ERR_NOT_FOUND for an index past the end. Later ROUTEs move down one. */
X3D_C_API x3d_status x3d_doc_remove_route(x3d_doc *doc, size_t index);

/* ---- Editing a running session (ADR-0126) ----
 * The x3d_doc slot calls on a running scene, with the same argument order and
 * index rules: a NULL parent names the root nodes and field is then ignored;
 * index SIZE_MAX appends. An edit changes the scene when it is made, and
 * transforms, bounds, sensors and the render feed follow at the next tick,
 * whose delta lists the added and removed items. Values queued with
 * x3d_session_set_field are delivered at that tick, after the edits. From a
 * callback the calls that edit are ERR_BUSY. A refused edit changes nothing; any
 * other failure inside one fails the session. A session edit is not
 * written to any x3d_doc. */
/* The nodes in a node field, or the root nodes. ERR_NOT_FOUND for an unknown
 * field, ERR_TYPE for one that holds no nodes. */
X3D_C_API x3d_status x3d_session_child_count(const x3d_session *session, const x3d_node *parent,
                                            const char *field, size_t *out);
X3D_C_API x3d_status x3d_session_child_at(const x3d_session *session, const x3d_node *parent,
                                          const char *field, size_t index, const x3d_node **out);
/* All of them at once, for a list that may be long: x3d_session_child_at reads
 * the whole list on each call. Sized as x3d_session_item_lights. An empty place
 * in the list is NULL. Added in minor 34. */
X3D_C_API x3d_status x3d_session_children(const x3d_session *session, const x3d_node *parent,
                                          const char *field, const x3d_node **out, size_t capacity,
                                          size_t *count);
/* One line of the running scene as an indented list, for a scene tree. The
 * strings are valid until the outline is freed. The outline calls were added in
 * minor 15. */
typedef struct x3d_outline_row {
  const x3d_node *node;
  x3d_string type;             /* X3D node type. */
  x3d_string def;              /* Local DEF, empty for an unnamed node. */
  x3d_string field;            /* Parent field, empty for a scene root. */
  size_t index;                /* Root or MFNode index, 0 for SFNode. */
  size_t depth;                /* 0 for the root nodes of the scene. */
  x3d_string proto_name;       /* Nonempty when node is a PROTO instance, whose
                                * type and children are those of its body. */
  uint8_t has_children;        /* It has rows below it when it is open. */
  uint8_t enters_inline;       /* A loaded Inline: the scene roots below it are
                                * the ones of its scene. */
} x3d_outline_row;
/* The root nodes, and below each node of `open` its children in every node
 * field and the loaded scene of an Inline, depth first. A node placed twice
 * has a row in each place. The children of a StaticGroup are left out. Nodes
 * of `open` that have left the scene are ignored. At most max_rows rows;
 * *truncated, which may be NULL, is 1 when there are more. Free the result with
 * x3d_outline_free, before or after the session. */
X3D_C_API x3d_status x3d_session_outline(const x3d_session *session, const x3d_node *const *open,
                                         size_t open_count, size_t max_rows, x3d_outline **out,
                                         uint8_t *truncated);
X3D_C_API x3d_status x3d_outline_count(const x3d_outline *outline, size_t *out);
X3D_C_API x3d_status x3d_outline_at(const x3d_outline *outline, size_t index, x3d_outline_row *out,
                                    size_t out_size);
X3D_C_API void x3d_outline_free(x3d_outline *outline);
/* Parse X3D text (XML, ClassicVRML or JSON; a whole document or a fragment
 * of nodes) into new nodes outside the scene, under the load limits of the
 * session's document (ERR_LIMIT) and within the scene's declared profile and
 * components. The text's
 * PROTO instances, ROUTEs and Script fields work once the nodes are placed;
 * its DEF and IMPORT names stay local to it. Its EXTERNPROTOs load as the
 * scene's do, and its Inlines load once placed. The root nodes' handles go to
 * out[0..*count).
 * Text with more than `capacity` root nodes is ERR_LIMIT and creates
 * nothing. ERR_PARSE for text that does not parse, has no nodes or exceeds
 * the scene's profile. A created node's handle is ERR_DETACHED to every call
 * but x3d_session_insert and x3d_session_edit until it is placed; nodes that
 * are never placed, and all handles, stay allocated until the session is
 * destroyed. */
X3D_C_API x3d_status x3d_session_create_nodes(x3d_session *session, const char *text,
                                             const x3d_node **out, size_t capacity,
                                             size_t *count);
/* What the last x3d_session_create_nodes left out of its text (nothing for text
 * that did not become nodes), as X3D_DIAGNOSTIC_CATEGORY_READER warnings (an
 * unknown node or field, a bad value, a USE of an unknown name, a missing PROTO
 * declaration) and X3D_DIAGNOSTIC_CATEGORY_ROUTE errors (a ROUTE that does not
 * bind). Added in minor 20. */
X3D_C_API x3d_status x3d_session_create_diagnostics(const x3d_session *session,
                                                   x3d_diagnostics **out);
/* Valid content that has no effect: a first view with nothing in it, a rotation
 * in degrees, a sensor with no shape to point at, an animation nothing starts, a
 * Script input without a function. Every entry has X3D_DIAGNOSTIC_CATEGORY_HINT
 * and X3D_DIAGNOSTIC_SEVERITY_HINT. Meant for a scene as it starts: call after the
 * first x3d_session_tick. Takes a full snapshot of its own, which costs time in a
 * large scene, and changes nothing. Added in minor 35. */
X3D_C_API x3d_status x3d_session_hints(const x3d_session *session, x3d_diagnostics **out);
/* Place child, a created node or one already in the scene (which is then
 * shared, DEF/USE), in an inputOutput node field. A NULL or empty field takes
 * the child's containerField. An index past the end appends. An SFNode field
 * must be empty first.
 * ERR_NOT_FOUND for an unknown field, ERR_TYPE for a field that holds no
 * nodes, ERR_NOT_WRITABLE for one that is not inputOutput, ERR_ARGUMENT for
 * a full SFNode field, a child that contains the parent, a node type the field
 * does not take, or a node the scene does not allow there. */
X3D_C_API x3d_status x3d_session_insert(x3d_session *session, const x3d_node *parent,
                                       const char *field, size_t index, const x3d_node *child);
/* A node left with no placement leaves the scene with its subtree: their
 * handles report ERR_DETACHED from then on and their ROUTEs are deleted. To
 * move a node, use x3d_session_edit.
 * ERR_NOT_FOUND when there is no node at index. */
X3D_C_API x3d_status x3d_session_remove(x3d_session *session, const x3d_node *parent,
                                       const char *field, size_t index);
/* ROUTEs between nodes in the scene, with the rules of a document ROUTE:
 * set_ and _changed aliases are accepted and PROTO interfaces followed. A
 * ROUTE is deleted with either node. ERR_NOT_FOUND for an unknown field or,
 * from remove_route, a ROUTE that does not exist. ERR_TYPE when the source
 * is not an output, the destination not an input, or their types differ. */
X3D_C_API x3d_status x3d_session_add_route(x3d_session *session, const x3d_node *from,
                                          const char *from_field, const x3d_node *to,
                                          const char *to_field);
X3D_C_API x3d_status x3d_session_remove_route(x3d_session *session, const x3d_node *from,
                                             const char *from_field, const x3d_node *to,
                                             const char *to_field);

typedef enum x3d_scene_edit_kind X3D_ENUM_BASE(uint32_t) {
  X3D_SCENE_EDIT_INSERT = 1,     /* place node; one in the scene already is then shared */
  X3D_SCENE_EDIT_MOVE = 2,       /* take node out of one place and put it in another */
  X3D_SCENE_EDIT_REMOVE = 3,     /* take node out of one place */
  X3D_SCENE_EDIT_REMOVE_ALL = 4, /* take node out of every place */
  X3D_SCENE_EDIT_ADD_ROUTE = 5,
  X3D_SCENE_EDIT_REMOVE_ROUTE = 6
} x3d_scene_edit_kind;

/* One edit of x3d_session_edit. Members its kind does not name are ignored. */
typedef struct x3d_scene_edit {
  uint32_t struct_size;
  x3d_scene_edit_kind kind;
  const x3d_node *node;        /* The node to place or take out; a ROUTE's source. */
  const char *field;           /* INSERT, MOVE: the new parent's field, NULL or empty
                                * for the node's containerField. A ROUTE: the
                                * source field. */
  const x3d_node *into;        /* INSERT, MOVE: the new parent. NULL: the parent of
                                * before, else the root nodes. */
  const x3d_node *before;      /* INSERT, MOVE: the sibling to stand in front of.
                                * NULL: at the end. */
  uint8_t has_from;            /* MOVE, REMOVE: the from_ members name the place to
                                * leave, needed when the node has several. */
  const x3d_node *from_parent; /* NULL: the root nodes. */
  const char *from_field;      /* NULL or empty: any field of from_parent. */
  size_t from_index;           /* SIZE_MAX: any index. */
  const x3d_node *to;          /* A ROUTE's destination and its field. */
  const char *to_field;
} x3d_scene_edit;

/* Make `count` edits, all of one struct_size, as one change of the scene, or
 * none of them. Each is checked against the scene that the ones before it
 * leave, so an edit can place nodes in a created node that an earlier one
 * placed. ROUTEs are bound last and need both ends in the scene. A node that
 * moves never leaves the scene: its clocks run on, a bound viewpoint stays
 * bound, and its handle, ROUTEs and values last. A refused edit has the status
 * that x3d_session_insert, _remove or _add_route give it, ERR_ARGUMENT too for a
 * node or sibling with several places where one is needed; its index goes to
 * *failed, which may be NULL and is otherwise `count`. Added in minor 21. */
X3D_C_API x3d_status x3d_session_edit(x3d_session *session, const x3d_scene_edit *edits, size_t count,
                                      size_t *failed);

/* The running scene as text that loads as the same scene: with the edits, field
 * values and ROUTEs of anyone since the document loaded. With `node`, that node,
 * what is below it, the ROUTEs between those nodes and the PROTO declarations
 * they use. An Inline keeps its url and a PROTO instance its interface values,
 * so what changed inside either is not in the text. Comments and layout are
 * lost, an animated value is written as it stands, and Scripts start again when
 * the text loads. A DEF name that two nodes share gets a number (Lamp_2).
 * A 4.0 document whose content now needs 4.1 is written as 4.1.
 * XML, CLASSIC or JSON; any other encoding is ERR_ARGUMENT, as is a node of a PROTO
 * instance's body. ERR_LIMIT when the text is longer than max_bytes; 0: no limit.
 * `omitted`, unless NULL, receives an X3D_DIAGNOSTIC_CATEGORY_OMITTED warning for each
 * ROUTE the text cannot say. The scene stays as it is, but DEF names and pick
 * paths borrowed from the session end here. Free *out with x3d_buffer_free.
 * Added in minor 25. */
X3D_C_API x3d_status x3d_session_write(x3d_session *session, const x3d_node *node, x3d_encoding encoding,
                                       uint64_t max_bytes, x3d_buffer *out, x3d_diagnostics **omitted);

/* ---- Render feed: §31 programmable shaders ---- */

/* The program a placement draws with instead of its material: the first
 * supported, valid entry of Appearance.shaders (§31.2.2.3), assembled from a
 * ComposedShader's ShaderParts or a ProgramShader's ShaderPrograms. */
typedef struct x3d_shader x3d_shader;

typedef enum x3d_shader_stage X3D_ENUM_BASE(uint32_t) {
  X3D_SHADER_STAGE_VERTEX = 1, X3D_SHADER_STAGE_FRAGMENT = 2,
  X3D_SHADER_STAGE_GEOMETRY = 3, X3D_SHADER_STAGE_TESS_CONTROL = 4,
  X3D_SHADER_STAGE_TESS_EVALUATION = 5
} x3d_shader_stage;

typedef struct x3d_shader_data {
  const char *language;        /* The selected shader's language: "GLSL". */
  size_t stage_count;          /* In part order. */
  size_t field_count;          /* ComposedShader fields, or each ShaderProgram's in order. */
} x3d_shader_data;

typedef struct x3d_shader_stage_data {
  x3d_shader_stage stage;
  x3d_string source;           /* The resolved source text (inline, data: or fetched url). */
  const char *entry_point;
} x3d_shader_stage_data;

/* One author-declared <field> of the shader with its current value.
 * `value` is the field's GLSL uniform form (Annex I Table I.3):
 *   SFFloat, SFDouble, SFTime          -> X3D_SFFLOAT (float)
 *   SFInt32, SFBool, SFString          -> the same type
 *   SFVec2f/3f/4f and the d variants   -> X3D_SFVEC2F/3F/4F
 *   SFRotation (x y z angle), SFQuaternion -> X3D_SFVEC4F
 *   SFColor, SFColorRGBA               -> the same type
 *   SFMatrix3f/3d, SFMatrix4f/4d       -> X3D_SFMATRIX3F/4F (row by row)
 *   an MF field                        -> the MF of its SF element's form
 *   SFImage, MFImage                   -> X3D_MFINT32: width, height,
 *     components, then one packed int per pixel (images one after another)
 * MFString, SFNode and MFNode fields, and an SF field without a value (an
 * inputOnly field before its first event), have no uniform value (type 0,
 * count 0); a node field's textures are read with x3d_shader_field_texture_at. */
typedef struct x3d_shader_field_data {
  const char *name;
  x3d_field_type type;         /* The authored type. */
  x3d_access access;
  x3d_value value;
  size_t texture_count;        /* X3DTextureNodes in an SFNode/MFNode field, in order. */
} x3d_shader_field_data;

/* An owned copy of the placement's shader program. X3D_ERR_NOT_FOUND when the
 * placement draws with its material (no Appearance.shaders entry is supported
 * and valid). updated_material in a delta also covers a program change. The
 * program's per-vertex inputs are the mesh's x3d_mesh_vertex_attribute_at streams,
 * bound by name. */
X3D_C_API x3d_status x3d_session_item_shader(const x3d_session *session, uint32_t id,
                                            x3d_shader **out);
/* Views and strings, also of its stages, fields and textures, remain valid until
 * the program is freed with x3d_shader_free. */
X3D_C_API x3d_status x3d_shader_view(const x3d_shader *shader, x3d_shader_data *out,
                                     size_t out_size);
X3D_C_API x3d_status x3d_shader_stage_at(const x3d_shader *shader, size_t index,
                                         x3d_shader_stage_data *out, size_t out_size);
X3D_C_API x3d_status x3d_shader_field_at(const x3d_shader *shader, size_t index,
                                         x3d_shader_field_data *out, size_t out_size);
/* Texture `texture` of field `field`, resolved like a material texture, for a
 * sampler uniform (Annex I Table I.2: X3D_TEXTURE_SOURCE_3D to sampler3D, CUBE and
 * GENERATED_CUBE to samplerCube, others to sampler2D). */
X3D_C_API x3d_status x3d_shader_field_texture_at(const x3d_shader *shader, size_t field,
                                                 size_t texture, x3d_texture_data *out,
                                                 size_t out_size);
/* Stage `stage` of that texture (see x3d_texture_data.stage_count). */
X3D_C_API x3d_status x3d_shader_field_texture_stage_at(const x3d_shader *shader, size_t field,
                                                       size_t texture, size_t stage,
                                                       x3d_texture_data *out, size_t out_size);
X3D_C_API void x3d_shader_free(x3d_shader *shader);

/* A program rewritten for a host without OpenGL's GLSL: WebGPU, wgpu, Vulkan.
 * Authors write GLSL 1.x to 3.x or GLSL ES; the rewritten stages are GLSL 4.50
 * in the Vulkan form, which naga, glslang and Slang compile. All of it is
 * derived from the x3d_shader, with no graphics API involved. Added in minor 9,
 * as is the rest down to x3d_session_shader_uniforms. */
typedef struct x3d_shader_translation x3d_shader_translation;

typedef struct x3d_shader_translation_data {
  x3d_string vertex;           /* Entry point main; empty for a program without the stage. */
  x3d_string fragment;         /* Writes the colour, clamped to 0..1, to location 0. */
  /* For points: the vertex stage that draws each one as a square of
   * gl_PointSize pixels. Draw 4 vertices as a triangle strip per point, with the
   * attributes stepped per instance. Empty when the program uses neither
   * gl_PointSize nor gl_PointCoord: draw one-pixel points with `vertex`. */
  x3d_string point_vertex;
  /* For Text's glyph quads: both stages with a vec2 of atlas coordinates
   * (x3d_mesh_data.texcoords) at location glyph_location, and the glyph atlas at
   * set 2 binding 0 with a linear, clamped sampler at binding 1. A fragment with
   * less than half the atlas's coverage (the smaller of its red and alpha) is
   * discarded. Empty when the program's
   * interface is full: draw the material instead. */
  x3d_string glyph_vertex, glyph_fragment;
  uint32_t glyph_location;
  size_t uniform_bytes;        /* Set 0 binding 0: a read-only storage buffer. */
  size_t attribute_count;
  size_t sampler_count;
} x3d_shader_translation_data;

typedef enum x3d_shader_stream X3D_ENUM_BASE(uint32_t) {
  X3D_SHADER_STREAM_NONE = 0, X3D_SHADER_STREAM_POSITION = 1, X3D_SHADER_STREAM_NORMAL = 2,
  X3D_SHADER_STREAM_COLOR = 3, X3D_SHADER_STREAM_TEXCOORD = 4, X3D_SHADER_STREAM_FOG_DEPTH = 5
} x3d_shader_stream;
typedef enum x3d_shader_scalar X3D_ENUM_BASE(uint32_t) {
  X3D_SHADER_SCALAR_FLOAT = 1, X3D_SHADER_SCALAR_INT = 2, X3D_SHADER_SCALAR_UINT = 3
} x3d_shader_scalar;

/* A vertex input. It reads the mesh's x3d_mesh_vertex_attribute_at stream of
 * its name when there is one, else `stream`, else zeros. */
typedef struct x3d_shader_attribute_data {
  const char *name;
  uint32_t location;           /* A matrix takes one location per column. */
  x3d_shader_scalar scalar;
  uint32_t columns, rows;      /* columns is 1 for a scalar or vector of `rows`. */
  x3d_shader_stream stream;
  uint32_t texcoord_set;       /* For X3D_SHADER_STREAM_TEXCOORD. */
} x3d_shader_attribute_data;

typedef enum x3d_shader_sampler_kind X3D_ENUM_BASE(uint32_t) {
  X3D_SHADER_SAMPLER_2D = 1, X3D_SHADER_SAMPLER_3D = 2, X3D_SHADER_SAMPLER_CUBE = 3
} x3d_shader_sampler_kind;

/* Sampler k: its texture is set 1 binding 2k and its sampler binding 2k + 1. */
typedef struct x3d_shader_sampler_data {
  const char *name;            /* An array element is "name[2]". */
  x3d_shader_sampler_kind kind;
  /* 1: x3d_shader_translation_texture gives the texture. 0: nothing in the scene
   * feeds it, or a texture of another kind does; bind white. */
  uint8_t has_texture;
  /* 1: a shader field's texture, sampled as stored. 0: a texture of the
   * material, decoded as the host does for the material itself. */
  uint8_t from_field;
} x3d_shader_sampler_data;

/* X3D_ERR_UNSUPPORTED, with the reason in x3d_last_error, for source that does
 * not parse or a program with no rewritten form (GEOMETRY and tessellation
 * parts, uniform blocks, shadow and integer samplers). A compiler can still
 * reject the text it gives. The result depends on the stage sources and the
 * field names alone, except for its textures. */
X3D_C_API x3d_status x3d_shader_translate(const x3d_shader *shader, x3d_shader_translation **out);
/* One stage on its own, for an x3d_shader_stage_compiler. */
X3D_C_API x3d_status x3d_shader_stage_translate(const x3d_shader_stage_data *stage,
                                                x3d_shader_translation **out);
/* Views remain valid until x3d_shader_translation_free. */
X3D_C_API x3d_status x3d_shader_translation_view(const x3d_shader_translation *translation,
                                                 x3d_shader_translation_data *out, size_t out_size);
X3D_C_API x3d_status x3d_shader_translation_attribute_at(const x3d_shader_translation *translation,
                                                         size_t index,
                                                         x3d_shader_attribute_data *out,
                                                         size_t out_size);
X3D_C_API x3d_status x3d_shader_translation_sampler_at(const x3d_shader_translation *translation,
                                                       size_t index, x3d_shader_sampler_data *out,
                                                       size_t out_size);
/* The texture sampler `index` reads, as the scene had it when the x3d_shader
 * was copied. X3D_ERR_NOT_FOUND when has_texture is 0. */
X3D_C_API x3d_status x3d_shader_translation_texture(const x3d_shader_translation *translation,
                                                    size_t index, x3d_texture_data *out,
                                                    size_t out_size);
/* Stage `stage` of that texture (see x3d_texture_data.stage_count). */
X3D_C_API x3d_status x3d_shader_translation_texture_stage(const x3d_shader_translation *translation,
                                                          size_t index, size_t stage,
                                                          x3d_texture_data *out, size_t out_size);
X3D_C_API void x3d_shader_translation_free(x3d_shader_translation *translation);

/* The view a translated program draws in. */
typedef struct x3d_shader_frame {
  uint32_t struct_size;
  float view[16];
  /* In the host's own clip space. The program gets it with the depth taken back
   * to OpenGL's -w..w. */
  float projection[16];
  /* The placement's world matrix: x3d_session_item_transform's, or the host's
   * own for a Billboard drawn for several eyes. */
  float model[16];
  /* The host's clip z in terms of OpenGL's: depth_scale * z + depth_offset * w.
   * 0.5 and 0.5 for a depth of 0..1, -0.5 and 0.5 for x3d_reverse_projection.
   * A depth_scale of 0 selects the latter. */
  float depth_scale, depth_offset;
  float viewport[4];           /* x, y from the bottom, width, height in pixels. */
  float target_height;         /* Rows of the colour target. */
  float near_plane, far_plane;
  uint8_t headlight;           /* Adds the viewer's headlight after the scene's lights. */
  /* The fog of the layer, x3d_session_environment's. A placement in a LocalFog
   * gets that one instead. */
  float fog_color[3];
  x3d_fog_type fog_type;
  float fog_visibility_range;
} x3d_shader_frame;

/* Write the uniform buffer of placement `id`, uniform_bytes long: the values of
 * the shader's fields, and what the scene gives the names in the uniform
 * vocabulary and X_ITE's and Castle's names, as of the last extraction. The
 * time uniforms hold the last tick's time. ERR_ARGUMENT for a `capacity` below
 * uniform_bytes. */
X3D_C_API x3d_status x3d_session_shader_uniforms(const x3d_session *session, uint32_t id,
                                                 const x3d_shader_translation *translation,
                                                 const x3d_shader_frame *frame, void *out,
                                                 size_t capacity);

/* Results of the two callbacks below. PENDING was added in minor 9. */
enum {
  X3D_SHADER_CHECK_INVALID = 0, X3D_SHADER_CHECK_VALID = 1, X3D_SHADER_CHECK_PENDING = 2
};

/* A host compile and link check, called on the ticking thread while a program
 * is selected (during ticks and extraction). `shader` is borrowed for the call;
 * the x3d_shader_* reads work on it. Return X3D_SHADER_CHECK_VALID if the program is
 * usable, else X3D_SHADER_CHECK_INVALID and optionally point *error at a
 * NUL-terminated message, copied before the call returns. X3D_SHADER_CHECK_PENDING
 * says there is no verdict yet: the next tick asks again. Session calls made
 * from it return X3D_ERR_BUSY. */
typedef uint8_t (*x3d_shader_validator)(void *user, const x3d_shader *shader,
                                         const char **error);

/* Compile one GLSL stage without linking or changing the active program.
 * The stage and its strings are borrowed for the call. Return X3D_SHADER_CHECK_VALID
 * only after successful compilation. On X3D_SHADER_CHECK_INVALID, *error may point to
 * a diagnostic string, copied immediately after the callback returns.
 * X3D_SHADER_CHECK_PENDING asks again on the next tick. Session calls from the
 * callback return X3D_ERR_BUSY. */
typedef uint8_t (*x3d_shader_stage_compiler)(void *user,
                                             const x3d_shader_stage_data *stage,
                                             const char **error);
/* Check every shader again on the next tick, after the host's compiler became
 * available or changed. A ComposedShader keeps its program until the verdict.
 * Added in minor 9. */
X3D_C_API x3d_status x3d_session_revalidate_shaders(x3d_session *session);

/* ---- Interaction: pointer, keys, navigation, viewpoints, Anchors ---- */

/* An Anchor activation that reaches a non-fragment url (§9.4.1). Every view
 * is valid only during the callback, which runs inside x3d_session_tick. The
 * host loads the url (a new world, a page) after the tick returns. */
typedef struct x3d_anchor_activation {
  const x3d_node *anchor;      /* NULL unless the Anchor has a DEF name. */
  const x3d_string *urls;      /* The complete authored list, in order. */
  size_t url_count;
  const x3d_string *parameters;
  size_t parameter_count;
  const char *base_url;        /* Directory of the document that authored it. */
  const char *description;
} x3d_anchor_activation;
/* Called for each external url of an activated Anchor in order, `candidate`
 * counting from zero in activation->urls. READY accepts the target for
 * dispatch after the tick, PENDING retries this entry on a later tick, and
 * FAILED tries the next url. Use the activation's base_url to resolve relative
 * targets. For parsed X3D worlds, call x3d_session_check_anchor_world before
 * scheduling replacement. */
typedef x3d_resource_status (*x3d_anchor_handler)(
    void *user, const x3d_anchor_activation *activation, size_t candidate);
/* Call within the session's Anchor handler. The document is borrowed.
 * X3D_ERR_UNSUPPORTED rejects this candidate and continues the URL list.
 * X3D_ERR_ARGUMENT indicates a call outside that handler or a NULL document. */
X3D_C_API x3d_status x3d_session_check_anchor_world(const x3d_session *session,
                                                   const x3d_doc *world);

/* Typed resource-load reports (ADR-0079). */
typedef enum x3d_resource_reason X3D_ENUM_BASE(uint32_t) {
  X3D_RESOURCE_REASON_UNRESOLVED = 1,  /* no candidate resolved, or an Anchor #Viewpoint is missing */
  X3D_RESOURCE_REASON_PENDING = 2,     /* PENDING where only READY or FAILED is legal */
  X3D_RESOURCE_REASON_MALFORMED = 3,   /* bytes arrived but did not decode or parse; `detail`
                                        * has the parser's message */
  X3D_RESOURCE_REASON_UNSUPPORTED = 4,
  X3D_RESOURCE_REASON_CYCLE = 5,       /* the load would recurse into a loading document */
  X3D_RESOURCE_REASON_SOURCE = 6,      /* a warning inside a fetched child document */
  X3D_RESOURCE_REASON_CAPABILITY_MISMATCH = 7,
  X3D_RESOURCE_REASON_INTERFACE_MISMATCH = 8
} x3d_resource_reason;
typedef struct x3d_resource_diagnostic {
  x3d_resource_reason reason;
  x3d_string source_url;  /* Base of the document that authored the request. */
  x3d_string url;         /* The candidate concerned; empty for a list of several. */
  x3d_string node_type;   /* "Inline", "Anchor", ... */
  x3d_string node_def;    /* DEF of the authoring node; may be empty. */
  x3d_string field;       /* Authoring field, e.g. "url". */
  x3d_string detail;      /* Human-readable text. */
  /* The Inline's line in the world's own file, from 1. 0: unknown, in another
   * file, or an Anchor. */
  uint32_t line;
} x3d_resource_diagnostic;
typedef struct x3d_resource_diagnostics x3d_resource_diagnostics;
/* Inline load reports appended since *cursor, which the host keeps (start it
 * at 0 to include the parse-time ones); advances *cursor past them. Deferred
 * Inline loads report during x3d_session_tick. Free the list with
 * x3d_resource_diagnostics_free. */
X3D_C_API x3d_status x3d_session_inline_diagnostics(const x3d_session *session, size_t *cursor,
                                                   x3d_resource_diagnostics **out);
/* Every in-scene #Viewpoint an Anchor activation missed, in activation order. */
X3D_C_API x3d_status x3d_session_anchor_diagnostics(const x3d_session *session,
                                                   x3d_resource_diagnostics **out);
X3D_C_API x3d_status x3d_resource_diagnostics_count(const x3d_resource_diagnostics *diagnostics,
                                                   size_t *out);
/* Strings are borrowed until the list is freed. */
X3D_C_API x3d_status x3d_resource_diagnostics_at(const x3d_resource_diagnostics *diagnostics,
                                                 size_t index, x3d_resource_diagnostic *out,
                                                 size_t out_size);
X3D_C_API void x3d_resource_diagnostics_free(x3d_resource_diagnostics *diagnostics);

/* A Script's external Browser.loadURL or Browser.replaceWorld request.
 * The host loads the URL or makes the next session after the tick returns.
 * Every view is valid only during the callback, which runs inside
 * x3d_session_tick in call order. */
typedef enum x3d_browser_request_kind X3D_ENUM_BASE(uint32_t) {
  X3D_BROWSER_LOAD_URL = 1, X3D_BROWSER_REPLACE_WORLD = 2
} x3d_browser_request_kind;
typedef struct x3d_world x3d_world;
typedef struct x3d_browser_request {
  x3d_browser_request_kind kind;
  const x3d_node *script;      /* NULL unless the Script has a DEF name. */
  const x3d_string *urls;      /* LOAD_URL: the url list in preference order. */
  size_t url_count;
  const x3d_string *parameters; /* LOAD_URL: e.g. "target=_blank" (as for Anchor). */
  size_t parameter_count;
  const char *base_url;        /* Directory of the document that authored the Script. */
  const x3d_world *world;      /* REPLACE_WORLD: see x3d_world_document. Else NULL. */
} x3d_browser_request;
typedef void (*x3d_browser_handler)(void *user, const x3d_browser_request *request);
/* The REPLACE_WORLD nodes as a new document that shares no node with the
 * session: written as XML and read back, with the Scripts' and PROTO
 * instances' author fields; ROUTEs are not carried. It keeps the session's
 * load limits and x3d_load_options.extensions. Its Inline and
 * EXTERNPROTO urls load as the session's do (resource_handler, else the local
 * file system) against base_url. Pass it to x3d_session_create
 * after the tick, or free it. Only during the handler. */
X3D_C_API x3d_status x3d_world_document(const x3d_world *world, x3d_doc **out);

/* §15 Text glyphs from the host's fonts (ADR-0025). The runtime asks for one
 * code point of a resolved family ("SERIF", "SANS", "TYPEWRITER" or a named
 * family; a family probe asks for 'A'), a style ("PLAIN", "BOLD", "ITALIC",
 * "BOLDITALIC") and the FontStyle.language tag (may be ""). Strings are valid
 * for the call. Called inside ticks and extraction, on the calling thread;
 * session calls made from it return X3D_ERR_BUSY. A Text whose textured
 * glyphs come from more than one atlas gets no quads. */
typedef struct x3d_glyph_request {
  const char *family;
  const char *style;
  uint32_t codepoint;          /* UTF-32. */
  const char *language;
  uint64_t scope;              /* The file that holds the Text: 0 is the main world. A family of
                                * a FontLibrary counts only when x3d_font_library_data.scopes
                                * holds this number. Added in minor 28. */
} x3d_glyph_request;
/* Em units: multiply by FontStyle.size for local units. The handler starts
 * from the defaults: advance_em 0, the 0.6 x 1 em monospace box (top 0.8),
 * ascent 0.8, descent -0.2, no glyph box, no atlas texcoords. */
typedef struct x3d_glyph_metrics {
  uint32_t struct_size;        /* Set by the library: fill only members that fit. */
  float advance_em;            /* Pen advance along the line. */
  uint8_t has_glyph_box;       /* 0: an advance-cell quad from descent to ascent. */
  float bearing_x;             /* Box left of the pen. */
  float size_x, size_y;        /* Box width and height. */
  float top;                   /* Box top above the baseline. */
  float ascent, descent;       /* Font ascent (>= 0) and descent (<= 0). */
  uint8_t has_atlas_uv;        /* 1: the quad samples [u0, v0]-[u1, v1] of `atlas`. */
  float u0, v0, u1, v1;        /* Normalized, bottom-left origin. */
  uint64_t atlas;              /* Host atlas identity, echoed by x3d_mesh_data.glyph_atlas. */
} x3d_glyph_metrics;
/* PENDING: the glyph has no quad yet and is asked for again on a later tick.
 * FAILED: the font lacks it (the next family, or no quad). */
typedef enum x3d_glyph_status X3D_ENUM_BASE(uint32_t) {
  X3D_GLYPH_READY = 1, X3D_GLYPH_PENDING = 2, X3D_GLYPH_FAILED = 3
} x3d_glyph_status;
typedef x3d_glyph_status (*x3d_glyph_handler)(void *user, const x3d_glyph_request *request,
                                              x3d_glyph_metrics *out);

/* One line of Text for a host that shapes: kerning, ligatures, scripts whose
 * letters join or change places, and lines of mixed direction. Strings are
 * valid for the call. Added in minor 12. */
typedef struct x3d_text_request {
  x3d_string text;             /* Valid UTF-8; may hold NULs. */
  const char *family;          /* As in x3d_glyph_request. */
  const char *style;
  const char *language;
  uint8_t horizontal, left_to_right, top_to_bottom; /* FontStyle. */
  uint64_t scope;              /* As in x3d_glyph_request. Added in minor 28. */
} x3d_text_request;
/* A glyph's rectangle in em units from the start of the line, y up, and where
 * `atlas` holds it (as in x3d_glyph_metrics). The line runs along +x, or -x
 * when it is not left_to_right; along -y, or +y when a vertical line is not
 * top_to_bottom. */
typedef struct x3d_text_quad {
  float left, top, width, height;
  float u0, v0, u1, v1;
} x3d_text_quad;
typedef struct x3d_text_line {
  uint32_t struct_size;        /* Set by the library: fill only members that fit. */
  float advance_em;            /* Length of the line, >= 0. */
  /* How far the line reaches to either side: above and below the baseline, or
   * right and left of a vertical line's axis. Default 0.8 and -0.2. */
  float ascent, descent;
  const x3d_text_quad *quads;  /* Copied when the handler returns. */
  size_t quad_count;
  uint64_t atlas;              /* The one atlas of all the quads. */
  uint8_t pending;             /* 1: the line is asked for again on a later tick. */
} x3d_text_line;
/* Nonzero: `out` is the line. 0: the glyph handler lays it out one code point
 * at a time. Called as x3d_glyph_handler is, which still chooses the family. */
typedef uint8_t (*x3d_text_handler)(void *user, const x3d_text_request *request,
                                    x3d_text_line *out);

/* A Script host outside the library: Script programs run elsewhere (a
 * browser Worker, another process) and talk to the session over the X3DRC
 * script-host wire, one JSON-RPC 2.0 message per line in each direction
 * (docs/wiki/reference/script-host-wire.md). The library frames
 * messages and enforces every rule; these callbacks only start hosts and move
 * bytes. Each Script gets its own host. The callbacks run on the ticking
 * thread, inside the session call that runs the Script, and must not call the
 * session. A timeout is in milliseconds; a negative timeout waits without
 * limit. */
typedef enum x3d_script_io X3D_ENUM_BASE(uint32_t) {
  X3D_SCRIPT_IO_OK = 0,       /* written whole / at least one byte read */
  X3D_SCRIPT_IO_TIMEOUT = 1,  /* nothing written or read before the timeout */
  X3D_SCRIPT_IO_BROKEN = 2,   /* part of a write went out: the stream is unusable */
  X3D_SCRIPT_IO_CLOSED = 3    /* the host is gone */
} x3d_script_io;
/* Start a host; *link names it in the other calls. Nonzero: it cannot start. */
typedef int32_t (*x3d_script_host_open)(void *user, uint64_t *link);
typedef x3d_script_io (*x3d_script_host_write)(void *user, uint64_t link,
                                               const uint8_t *data, size_t size,
                                               double timeout_ms);
/* Copy up to `capacity` bytes that arrive within the timeout into `buffer`. */
typedef x3d_script_io (*x3d_script_host_read)(void *user, uint64_t link, uint8_t *buffer,
                                              size_t capacity, size_t *size, double timeout_ms);
/* End the host; `kill` when it may be stuck in a call. */
typedef void (*x3d_script_host_close)(void *user, uint64_t link, uint8_t kill);
typedef struct x3d_script_host {
  uint32_t struct_size;
  x3d_script_host_open open;
  x3d_script_host_write write;
  x3d_script_host_read read;
  x3d_script_host_close close;
  void *user;
  /* A call that overruns this ends its host; the Script is loaded and
   * initialized again at the next timestamp (its state is lost), at most 3
   * times a minute. 0: 2000 ms. */
  uint32_t call_budget_ms;
} x3d_script_host;

/* ---- External geometry ---- */

/* glTF accessor component types of packed slabs. */
typedef uint16_t x3d_component_type;
enum {
  X3D_COMPONENT_BYTE = 5120, X3D_COMPONENT_UBYTE = 5121, X3D_COMPONENT_SHORT = 5122,
  X3D_COMPONENT_USHORT = 5123, X3D_COMPONENT_UINT = 5125, X3D_COMPONENT_FLOAT = 5126
};
/* Attribute slots of x3d_packed_mesh.attributes. */
enum {
  X3D_PACKED_POSITION = 0, X3D_PACKED_NORMAL = 1, X3D_PACKED_TANGENT = 2,
  X3D_PACKED_TEXCOORD0 = 3, X3D_PACKED_TEXCOORD1 = 4, X3D_PACKED_COLOR = 5,
  X3D_PACKED_JOINTS = 6, X3D_PACKED_WEIGHTS = 7, X3D_PACKED_SLOTS = 8
};
/* One little-endian vertex stream of vertex_count elements. */
typedef struct x3d_packed_attribute {
  const uint8_t *data;         /* NULL: the attribute is absent. */
  size_t size;                 /* Bytes readable at data. */
  uint32_t byte_offset;        /* Of the first element. */
  uint32_t byte_stride;        /* 0: tightly packed. */
  x3d_component_type component_type;
  uint8_t components;          /* Position, normal, colour: 3 or 4. Texcoords: 2.
                                * Tangent, joints, weights: 4. */
  uint8_t normalized;          /* Integer types map to [0, 1] or [-1, 1]. */
} x3d_packed_attribute;
/* A mesh in glTF accessor layout. Keep slabs readable after the handler
 * returns until the next callback or the enclosing C call returns. The
 * adapter copies them and rejects a layout whose views overrun their slabs, whose
 * counts disagree or whose indices exceed vertex_count. */
typedef struct x3d_packed_mesh {
  uint32_t struct_size;        /* Set by the library: fill only members that fit. */
  x3d_packed_attribute attributes[8]; /* X3D_PACKED_SLOTS; position is required. */
  const uint8_t *indices;      /* NULL: non-indexed. */
  size_t index_size;           /* Bytes readable at indices. */
  x3d_component_type index_type; /* X3D_COMPONENT_USHORT or _UINT. */
  uint32_t vertex_count;
  uint32_t index_count;
  x3d_topology topology;       /* 0 means X3D_TOPOLOGY_TRIANGLES. */
  uint8_t ccw, solid;          /* Zero-initialized: clockwise, two-sided. */
} x3d_packed_mesh;
/* A geometry node the SDK does not tessellate itself: an ExternalGeometry
 * node of a document loaded with x3d_load_options.extensions, or an instance
 * of an EXTERNPROTO that did not resolve (a host's own binary geometry node).
 * A host adapting private XML can put a descriptor key in ExternalGeometry's
 * url and look up the original attributes in its own callback state. Adapt
 * both the memory input and fetched Inline and EXTERNPROTO XML bytes.
 * Every pointer lasts only through the callback. */
typedef struct x3d_external_geometry_request {
  const x3d_node *node;        /* Valid for the session's lifetime. */
  const char *type_name;       /* Node type, or the PROTO name of an instance. */
  const char *base_url;        /* Directory of the document that holds the node,
                                * an Inline's own directory inside an Inline. */
  const char *const *urls;     /* An MFString url field or fieldValue, verbatim. */
  size_t url_count;
  const char *content_type;    /* An SFString contentType; empty when unset. */
} x3d_external_geometry_request;
/* READY with `out` filled emits the mesh. PENDING leaves the geometry
 * undrawn and asks again in the delta after each later tick, until READY or
 * FAILED. FAILED leaves it undrawn until a field edit of the node.
 * Session calls from the callback return X3D_ERR_BUSY. */
typedef x3d_resource_status (*x3d_external_geometry_handler)(
    void *user, const x3d_external_geometry_request *request, x3d_packed_mesh *out);

/* One decoded image for x3d_texture_decoder (§18.2.1). */
typedef struct x3d_texture_pixels {
  uint32_t struct_size;        /* Set by the library: fill only members that fit. */
  /* RGBA8 rows from the bottom, layer after layer and slice after slice:
   * width * height * 4 * layers * depth bytes. Copied before the call that
   * asked returns. */
  const uint8_t *rgba;
  uint32_t width, height;
  uint32_t layers;             /* 6 for an ImageCubeMapTexture image (faces in X3D order
                                * front, back, left, right, top, bottom), else 1. 0 means 1. */
  uint32_t depth;              /* Slices of an ImageTexture3D volume, else 1. 0 means 1. */
  uint32_t components;         /* Channels in the source, 1 to 4; 0 when unknown. */
  /* Set by the library, added in minor 10: as x3d_resource_reply_refresh. The
   * old image shows while a refresh is PENDING. */
  uint64_t refresh;
} x3d_texture_pixels;
/* Decodes the image at `url` (authored, possibly a data: URL) relative to
 * `base_url` (the authoring document's directory). READY with `out` filled:
 * the pixels reach x3d_texture_data.rgba, the X3D 4.1 width, height, depth and
 * colorDepth outputs, and LoadSensor (isLoaded waits for the decode). PENDING
 * asks again on a later tick or extraction. FAILED means not an image here,
 * and the next url is tried. Runs inside ticks and extraction on the calling
 * thread; session calls from it return X3D_ERR_BUSY. */
typedef x3d_resource_status (*x3d_texture_decoder)(void *user, const char *url,
                                                   const char *base_url, x3d_texture_pixels *out);

/* What the host draws with (ISO/IEC 19775-2 Table 6.5), for
 * Browser.getRenderingProperties in Scripts. Added in minor 10. */
typedef struct x3d_rendering_properties {
  uint32_t struct_size;
  const char *shading;         /* "Phong" (NULL), "Gouraud", "Flat", "Wireframe". Copied. */
  uint32_t max_texture_width, max_texture_height; /* Pixels. */
  uint32_t texture_units;      /* Textures one Shape can combine. */
  uint32_t color_depth;        /* Bits per pixel. */
  float texture_memory;        /* Megabytes. */
  uint8_t antialiased;
} x3d_rendering_properties;
/* A browser option of ISO/IEC 19775-1 Table 9.2 and its value. A Boolean is
 * "TRUE" or "FALSE"; values match without regard to case. Added in minor 10. */
typedef struct x3d_browser_option {
  const char *name;            /* "TextureQuality", spelled as in the table. */
  const char *value;           /* "High" */
} x3d_browser_option;

/* What a session does with the host's pointer and keys. */
typedef uint32_t x3d_interaction;
enum {
  X3D_INTERACTION_SENSORS = 1,     /* pointing-device, touch and key-device sensors */
  X3D_INTERACTION_ANCHORS = 2,     /* a click follows an Anchor */
  X3D_INTERACTION_NAVIGATION = 4,  /* NavigationInfo gestures move the viewer */
  X3D_INTERACTION_ALL = 7
};
/* A MicrophoneSource or StreamAudioSource that is being heard. Added in minor 17. */
typedef struct x3d_audio_input_request {
  uint8_t microphone;           /* 1: a MicrophoneSource. 0: a StreamAudioSource. */
  const x3d_node *node;         /* Tells sources apart. */
  const char *media_device_id;  /* mediaDeviceID. Empty: the default microphone. */
  const x3d_string *streams;    /* streamIdentifier, in order of preference. */
  size_t stream_count;
  uint32_t frames;              /* Wanted, at `sample_rate` per second. */
  float sample_rate;
} x3d_audio_input_request;
/* Runs inside x3d_session_render_audio, on its thread, once for each source
 * that is enabled, active and on the way to an output. `samples` has room for
 * two channels of zeros. Write 1 or 2 interleaved channels from its start and
 * return their number; any other result is silence. It gets sizeof *request in
 * `request_size`, and may not use the session. */
typedef uint32_t (*x3d_audio_input_handler)(void *user, const x3d_audio_input_request *request,
                                            size_t request_size, float *samples);
/* Where DIS nodes want to send and hear PDUs over UDP. Added in minor 17. */
typedef struct x3d_dis_request {
  const char *address;
  int32_t port;
  const char *relay_address;    /* multicastRelayHost. Empty: none. */
  int32_t relay_port;
} x3d_dis_request;
/* Runs inside a tick for each node whose address is not open yet. Nonzero
 * opens it, for every node there. 0 leaves this node without a network until
 * x3d_session_dis_reopen, so a host can ask its user meanwhile. It gets
 * sizeof *request in `request_size`, and may not use the session. */
typedef int (*x3d_dis_handler)(void *user, const x3d_dis_request *request, size_t request_size);
typedef struct x3d_session_options {
  uint32_t struct_size;
  /* X3D_INTERACTION_* bits. Without any, x3d_session_set_pointer and
   * x3d_session_set_layer_rays return ERR_UNSUPPORTED; the KeySensor and
   * StringSensor calls need SENSORS, and the x3d_session_nav_*, nav_key, nav_mode
   * and view_offset calls NAVIGATION. x3d_session_navigation (mode X3D_NAV_MODE_NONE),
   * x3d_session_pointer_target (no hit) and the viewpoint calls always work. */
  x3d_interaction interaction;
  /* Decides each external url of an activated Anchor. NULL: they are dropped. */
  x3d_anchor_handler anchor_handler;
  void *anchor_user;
  /* Emit §37 collision geometry (RigidBodyCollection, CollisionCollection,
   * CollisionSensor.collider) as X3D_ITEM_ROLE_COLLISION_PROXY items. */
  uint8_t emit_collision_proxies;
  /* Fetches Inline documents loaded at run time (load TRUE, a new url, or
   * content that was pending) and LoadSensor resources. NULL: Inlines load
   * from the document's directory on the local file system. */
  x3d_resource_handler resource_handler;
  void *resource_user;
  /* Run Script nodes (§29) on the engine this library was built with
   * (x3d_build_info.script_engine). Script url entries are fetched through
   * resource_handler (X3D_RESOURCE_KIND_SCRIPT), else from the document's directory.
   * Without an engine or script_host, creation returns X3D_ERR_UNSUPPORTED. */
  uint8_t scripts;
  /* Receives external Browser.loadURL and replaceWorld requests. NULL: those
   * requests throw in script code. Local Viewpoint fragments bind in the SDK. */
  x3d_browser_handler browser_handler;
  void *browser_user;
  /* URL of the loaded world. A matching #DEF selects the initial Viewpoint,
   * even with scripts disabled. Also reports Browser.getWorldURL and
   * currentScene.worldURL. NULL: empty. Copied. */
  const char *world_url;
  /* Stops x3d_session_create, and is checked before each tick (the tick then
   * changes nothing, queued events included) and during snapshot and delta
   * walks; each returns X3D_ERR_CANCELLED. After a cancelled snapshot or delta
   * the next delta returns X3D_ERR_CANCELLED until x3d_session_snapshot
   * succeeds. NULL: none. Must outlive the session. */
  const x3d_cancel *cancel;
  /* §31 shaders: ShaderPart and ShaderProgram urls other than data: are
   * fetched through resource_handler (X3D_RESOURCE_KIND_SHADER), else from the
   * document's directory. shader_validator replaces the built-in check (one
   * VERTEX and one FRAGMENT part, no duplicate types); NULL keeps it. */
  x3d_shader_validator shader_validator;
  void *shader_user;
  /* Glyph metrics and atlas texcoords for Text. NULL: the SDK's monospace
   * metrics without texcoords. */
  x3d_glyph_handler glyph_handler;
  void *glyph_user;
  /* Annex I GLSL stage compilation before linking, including live URL edits.
   * NULL: rely on the program validator for compilation. */
  x3d_shader_stage_compiler shader_stage_compiler;
  void *shader_stage_user;
  /* With `scripts`, ECMAScript Script programs run on this host instead of
   * the linked engine (a library built without one can run Scripts this way).
   * Copied; `user` must outlive the session. NULL: the linked engine. */
  const x3d_script_host *script_host;
  /* Nonzero disables rigid-body physics for this session. Zero enables it
   * when the library has a backend (x3d_build_info.physics_backend). */
  uint8_t disable_physics;
  uint8_t enable_audio;        /* Nonzero: the built-in audio backend. */
  /* Decodes external geometry. NULL: the SDK reads binary STL (.stl url
   * entries) through resource_handler as X3D_RESOURCE_KIND_EXTERNAL_GEOMETRY,
   * else from the document's directory. */
  x3d_external_geometry_handler external_geometry;
  void *external_geometry_user;
  /* Decodes url textures (ImageTexture, ImageCubeMapTexture, ImageTexture3D
   * and their MultiTexture, cube and slice uses). NULL: the SDK decodes none;
   * texture data carries urls only, and a LoadSensor counts arrived bytes as
   * loaded. */
  x3d_texture_decoder texture_decoder;
  void *texture_decoder_user;

  /* The members from here on were added in minor 2; 0 keeps each default. */

  /* The linked engine's limits: wall-clock time of one call into script code
   * (2000 ms), and heap bytes of one Script (256 MiB) and of all of them
   * together (1 GiB). UINT32_MAX or UINT64_MAX removes a limit. With
   * script_host, its own call_budget_ms applies and its process bounds memory. */
  uint32_t script_call_budget_ms;
  /* Physics: the most steps one tick takes (16); time past them is dropped. */
  uint32_t physics_max_substeps;
  uint64_t script_memory_bytes;
  uint64_t script_total_memory_bytes;
  /* Browser.getName() and getVersion() in Scripts. NULL: "x3d-cpp" and
   * "4.1". Copied. */
  const char *browser_name;
  const char *browser_version;
  /* Seconds of one physics step (1/60, at most 1), and the longest elapsed time
   * one tick integrates (0.25). Negative or not finite is X3D_ERR_ARGUMENT. */
  double physics_fixed_step;
  double physics_max_frame;
  /* Bodies one RigidBodyCollection holds (1024, at most 400000); a body past
   * it is not simulated. Memory grows by at least 10 KiB per body. */
  uint32_t physics_max_bodies;
  /* Physics threads, at most 256. Without any, results do not depend on the
   * machine; with N they are repeatable only for the same N. */
  uint32_t physics_worker_threads;
  /* Extraction limits: node visits of one snapshot or delta walk (1,000,000;
   * a walk past it sets x3d_render_changes.truncated), and vertices of one
   * geometry (64,000,000; a geometry past it has no item and also sets
   * truncated). */
  uint64_t max_walk_visits;
  uint64_t max_mesh_vertices;
  /* Tessellation, each at most 4096: Sphere bands from pole to pole (16) and
   * segments around it (16), and segments around a Cone or Cylinder (24). */
  uint32_t sphere_rings;
  uint32_t sphere_segments;
  uint32_t radial_slices;
  /* Sound and SpatialSound nodes heard at once, the highest ranked by
   * §16.2.2 first. Default: all of them. */
  uint32_t max_voices;
  /* Added in minor 8. Vertices of all the distinct meshes the session keeps
   * (64,000,000), at about 40 bytes each, for extraction and again for
   * picking. Geometry that does not fit has no item and sets
   * x3d_render_changes.truncated. */
  uint64_t max_scene_vertices;

  /* The members from here on were added in minor 10. */

  /* The time all Scripts together run in one tick, in ms. Once they have used
   * it no further call into script code starts, so a tick passes it by at most
   * the calls of one Script. What is left waits for the next tick: loads, and
   * up to 1024 events per Script. 0: no limit beside script_call_budget_ms. */
  uint32_t script_tick_budget_ms;
  /* The browser options this host honours, at their starting values (see
   * x3d_session_set_browser_option). Copied. */
  const x3d_browser_option *browser_options;
  size_t browser_option_count;
  /* NULL: Scripts see none until x3d_session_set_rendering_properties. */
  const x3d_rendering_properties *rendering_properties;

  /* Added in minor 12. Shapes whole lines of Text. NULL: glyph_handler lays
   * them out one code point at a time. */
  x3d_text_handler text_handler;
  void *text_user;

  /* Added in minor 17. With enable_audio, the sound of every MicrophoneSource
   * and StreamAudioSource. NULL: they are silent. */
  x3d_audio_input_handler audio_input_handler;
  void *audio_input_user;
  /* Added in minor 17. Lets the DIS nodes use the network. NULL: they stay
   * standalone. X3D_ERR_UNSUPPORTED without X3D_FEATURE_DIS. */
  x3d_dis_handler dis_handler;
  void *dis_user;
  /* Added in minor 19. The time of day, or any other time in seconds, at which
   * the session starts: what a Script's initialize() reads, and the earliest
   * time of a tick. Not finite is X3D_ERR_ARGUMENT. */
  double start_time;
  /* Added in minor 31. Nonzero: each tick keeps the contacts of the rigid
   * bodies for x3d_session_contact_at. */
  uint8_t report_contacts;
} x3d_session_options;
/* A session that runs the document. NULL options keep every default.
 *
 * An argument the library rejects, or a feature it lacks (X3D_ERR_ARGUMENT,
 * X3D_ERR_UNSUPPORTED), leaves *doc unchanged and usable. Once construction
 * starts it edits the scene in place, so from then on the document is consumed
 * and *doc cleared, on failure too (ERR_CANCELLED included). Consuming the
 * document ends its x3d_doc_node handles. Handlers can already run inside this
 * call. Keep every handler's user data valid until x3d_session_destroy. */
X3D_C_API x3d_status x3d_session_create(x3d_doc **doc, const x3d_session_options *options,
                                        x3d_session **out);
/* The text the session's Scripts wrote since the previous call: Browser.print
 * output and the errors their programs raised while loading or handling
 * events, one "NAME: line" per line, NAME being the Script's DEF name or
 * "Script". Each Script logs at most 1 MiB over its lifetime, which reading does
 * not renew, and output past that is dropped. *out is
 * empty when nothing was written; free it with x3d_buffer_free. */
X3D_C_API x3d_status x3d_session_script_log(x3d_session *session, x3d_buffer *out);
/* The description of the running world that a Script (Browser.description) or
 * the host set last, for a window title. Empty at first. Valid until the next
 * tick or edit. Added in minor 10, as are the four calls that follow. */
X3D_C_API x3d_status x3d_session_description(const x3d_session *session, const char **out);
/* Set it. Copied; ERR_LIMIT past 64 KiB. */
X3D_C_API x3d_status x3d_session_set_description(x3d_session *session, const char *text);
/* Replace what Scripts read as the rendering properties. */
X3D_C_API x3d_status x3d_session_set_rendering_properties(
    x3d_session *session, const x3d_rendering_properties *properties);
/* Declare that the host honours an option, and set its value. From then on
 * Browser.setBrowserOption changes it and returns TRUE, and the host reads it
 * back after a tick; for any other option it returns FALSE. The library itself
 * honours "EnableInlineViewpoints" (TRUE): with FALSE the viewpoint list has
 * no viewpoint of an Inline; and "PrimitiveQuality" ("Medium"): "Low" halves
 * and "High" doubles the faces of a Sphere, Cone and Cylinder in each
 * direction, and the next delta reports their geometry. ERR_ARGUMENT for a
 * name or value that ISO/IEC 19775-1 Table 9.2 lacks. */
X3D_C_API x3d_status x3d_session_set_browser_option(x3d_session *session, const char *name,
                                                    const char *value);
/* An option's value, as the table spells it. Valid until the next tick or
 * edit. ERR_NOT_FOUND for an option the host has not declared. */
X3D_C_API x3d_status x3d_session_browser_option(const x3d_session *session, const char *name,
                                                const char **out);

/* ---- H-Anim (§26) ---- */

typedef enum x3d_hanim_table X3D_ENUM_BASE(uint32_t) {
  X3D_HANIM_JOINTS = 1, X3D_HANIM_SEGMENTS = 2, X3D_HANIM_SITES = 3
} x3d_hanim_table;
typedef struct x3d_hanim_name {
  x3d_string name;    /* Static storage. A Site name appends _pt, _tip or _view. */
  x3d_string parent;  /* Its parent in the full hierarchy; empty for the root. */
  int32_t loa;        /* The first level of articulation that includes it. */
} x3d_hanim_name;
/* The HAnim 2.0 standard joint, segment and site (feature point) names.
 * ERR_ARGUMENT for an unknown table. */
X3D_C_API x3d_status x3d_hanim_name_count(x3d_hanim_table table, size_t *out);
X3D_C_API x3d_status x3d_hanim_name_at(x3d_hanim_table table, size_t index, x3d_hanim_name *out,
                                       size_t out_size);

/* §26.3.4 combined mass of an HAnimHumanoid's `segments`, in world space. */
typedef struct x3d_mass_properties {
  float mass;              /* Sum of the segments' positive masses. */
  float center_of_mass[3]; /* Mass-weighted; the origin when mass is 0. */
  float inertia[9];        /* About center_of_mass, world axes; symmetric. */
  int32_t segments;        /* Segments that contributed mass. */
} x3d_mass_properties;
/* ERR_TYPE unless `humanoid` is an HAnimHumanoid. Each segment is placed by
 * its first-path world transform as of the last tick. */
X3D_C_API x3d_status x3d_session_hanim_mass(const x3d_session *session, const x3d_node *humanoid,
                                           x3d_mass_properties *out, size_t out_size);
/* §26.3.3 inverse kinematics by stiffness-weighted cyclic coordinate
 * descent: rotations for `chain` (HAnimJoints, root to tip, each the parent of
 * the next) that move `effector` (a point in the tip joint's frame, such as an
 * HAnimSite's translation) toward the world point `target`, within each
 * joint's limits. The frame above the first joint comes from the last tick.
 * Writes `count` axis-angle rotations (4 floats each, root first) to
 * `rotations`; nothing changes in the scene until the host sets them.
 * `iterations` (<= 0: 16, at most 256) bounds the sweeps; the solve stops once
 * the effector is within `tolerance` (< 0: 1e-4) of the target. A chain
 * entry that is not an HAnimJoint keeps its rotation. ERR_LIMIT for a chain of
 * more than 4096, ERR_ARGUMENT for an empty one or a non-finite point. */
X3D_C_API x3d_status x3d_session_hanim_ik(const x3d_session *session, const x3d_node *const *chain,
                                         size_t count, const float effector[3],
                                         const float target[3], int32_t iterations,
                                         float tolerance, float *rotations);

/* §37 RigidBody state from the physics engine, in world coordinates. */
typedef struct x3d_body_state {
  float position[3];
  float orientation[4];       /* Axis and angle. */
  float linear_velocity[3];
  float angular_velocity[3];
  uint8_t awake;              /* 0 while the engine has put the body to sleep (autoDisable). */
} x3d_body_state;
/* ERR_TYPE unless `body` is a RigidBody. ERR_NOT_FOUND when the engine does
 * not simulate it: no backend, physics disabled, not in an enabled
 * RigidBodyCollection, disabled, or dropped. */
X3D_C_API x3d_status x3d_session_body_state(const x3d_session *session, const x3d_node *body,
                                           x3d_body_state *out, size_t out_size);

/* Whether two collidables met in the last tick. */
typedef enum x3d_contact_phase X3D_ENUM_BASE(uint32_t) {
  X3D_CONTACT_PHASE_BEGAN = 1,    /* They touched for the first time, or again after parting. */
  X3D_CONTACT_PHASE_TOUCHING = 2, /* They touched in an earlier tick and have not parted. */
  X3D_CONTACT_PHASE_ENDED = 3     /* They parted. impulse and approach_speed are 0; the rest is
                                   * that of their last contact. */
} x3d_contact_phase;
/* One pair of CollidableShapes in the last tick. bodies[i] is the RigidBody
 * that holds shapes[i], NULL for a shape that no body holds. A pair of bodies
 * with several shapes can have several entries. World coordinates. */
typedef struct x3d_contact_data {
  const x3d_node *bodies[2];
  const x3d_node *shapes[2];
  x3d_contact_phase phase;
  float point[3];             /* Where they touched; of several places, the strongest contact. */
  float normal[3];            /* Unit vector from bodies[0] to bodies[1]. */
  float depth;                /* Penetration along the normal, in metres. */
  /* The impulse along the normal that kept them apart, in newton seconds, summed
   * over the tick's physics steps and without friction. At rest it is the
   * supported weight times the time stepped. */
  float impulse;
  /* The highest speed at which the touching points closed along the normal
   * before a step stopped them, in metres per second. */
  float approach_speed;
} x3d_contact_data;
/* The contacts of the last tick, with or without a CollisionSensor: pairs that
 * touch, then pairs that parted. The list lasts until the next tick. A tick
 * that takes no physics step lists what still touches as TOUCHING with impulse
 * 0. Bodies that a joint holds together do not collide and have no entry.
 * ERR_UNSUPPORTED unless the session has physics and
 * x3d_session_options.report_contacts. A node that has left the scene since its
 * contact keeps its entry, and its handle reports ERR_DETACHED. Added in minor
 * 31. */
X3D_C_API x3d_status x3d_session_contact_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_contact_at(const x3d_session *session, size_t index,
                                           x3d_contact_data *out, size_t out_size);
/* The host changed atlas `atlas` (new glyphs drawn into it): the next delta
 * lists the Text placements using it in updated_geometry, even without a tick. */
X3D_C_API x3d_status x3d_session_invalidate_glyphs(x3d_session *session, uint64_t atlas);
/* The host's set of fonts changed: the next delta asks the glyph handler again
 * and lays out every Text, including one that drew no glyph before. Added in
 * minor 2. */
X3D_C_API x3d_status x3d_session_invalidate_text(x3d_session *session);
/* A FontLibrary whose `load` is TRUE (X3D 4.1): a font the scene brings along,
 * which the host loads. Its text is valid until the next tick, live edit or
 * x3d_session_font_library_count. Added in minor 12, as are the two calls. */
typedef struct x3d_font_library_data {
  const x3d_node *node;        /* Valid until the session is destroyed. */
  x3d_string family;           /* A second name for the file's font; may be empty. */
  const x3d_string *urls;      /* Candidates in order, resolved against base_url. */
  size_t url_count;
  x3d_string base_url;         /* Directory of the document that holds the node. */
  uint64_t refresh_generation; /* Grows when autoRefresh wants the file again. */
  /* The files whose Text can use the font: the one that holds the node and
   * those around it, out to the main world (0). An Inline does not see the
   * fonts of the scene it is in. Added in minor 28. */
  const uint64_t *scopes;
  size_t scope_count;
} x3d_font_library_data;
/* Takes the list as of the last snapshot or delta, which x3d_session_font_library_at
 * reads. The first library with a font for a family and style provides it. When
 * the fonts the host has change, call x3d_session_invalidate_text. */
X3D_C_API x3d_status x3d_session_font_library_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_font_library_at(const x3d_session *session, size_t index,
                                                 x3d_font_library_data *out, size_t out_size);

typedef uint32_t x3d_modifiers;
enum { X3D_MODIFIER_SHIFT = 1, X3D_MODIFIER_CTRL = 2, X3D_MODIFIER_ALT = 4 };
typedef struct x3d_pointer {
  uint32_t struct_size;
  float screen_x, screen_y;    /* Normalized view position: x right, y up, [0, 1]. */
  float ray_origin[3];         /* World-space ray through the cursor. */
  float ray_direction[3];
  uint8_t present;             /* Inside the view. */
  uint8_t button;              /* Primary button held. */
  x3d_modifiers modifiers;     /* Held modifier keys; EXPLORE navigation reads them. */
} x3d_pointer;
/* The pointer for the next tick. Pointing sensors pick with the ray;
 * navigation drags with the screen position. Call it for each button press
 * and release as it happens: every change of `button` is queued with this
 * position, and each tick takes one, so a click shorter than a frame is not
 * lost. A non-finite position or ray component is X3D_ERR_ARGUMENT, and a
 * session without any interaction bit X3D_ERR_UNSUPPORTED, as in
 * x3d_session_set_layer_rays. */
X3D_C_API x3d_status x3d_session_set_pointer(x3d_session *session, const x3d_pointer *pointer);
/* The pointer's ray in one layer of a LayerSet scene. Added in minor 2. */
typedef struct x3d_layer_ray {
  uint32_t struct_size;
  int32_t layer;               /* x3d_layer_data.ordinal. */
  float ray_origin[3];         /* World-space ray through the cursor, with this layer's camera. */
  float ray_direction[3];
  /* The farthest hit, as a world distance along the ray: the layer's far
   * plane, or INFINITY. 0 where the cursor is outside the layer's viewport:
   * the ray then steers a drag in progress and hits nothing. */
  float pick_distance;
} x3d_layer_ray;
/* Rays for a LayerSet scene. Each layer has its own camera, so one cursor
 * position is a different world ray in each. Pass one entry per layer, in
 * x3d_session_layer_at order and each with the same struct_size, before the
 * x3d_session_set_pointer call for that position. They are copied and stay
 * until the next call; count 0 returns to the pointer's ray for every layer. A
 * layer without an entry is not tested. ERR_ARGUMENT for an ordinal the scene
 * does not have, or a ray that is not finite. Added in minor 2. */
X3D_C_API x3d_status x3d_session_set_layer_rays(x3d_session *session, const x3d_layer_ray *rays,
                                                size_t count);

/* The pointer as a window reports it. Added in minor 33, as is the call. */
typedef struct x3d_window_pointer {
  uint32_t struct_size;
  float x, y;                  /* Pixels of the x3d_session_set_surface size, from its TOP left. */
  uint8_t present;             /* Over the surface, or dragging from it. */
  uint8_t button;              /* Primary button held. */
  x3d_modifiers modifiers;     /* Held modifier keys, as in x3d_pointer. */
} x3d_window_pointer;
/* x3d_session_set_pointer and x3d_session_set_layer_rays from a window position:
 * the library works out the ray through the pixel with the camera of each layer
 * as it stands. For a host that draws the whole surface with the session's
 * cameras; one with a projection of its own passes its own ray. The next
 * x3d_session_set_pointer goes by its own ray for every layer. Call it for
 * each press and release: a tick takes one change of `button`, so a click is a
 * press, a tick, a release and a tick. Errors as x3d_session_set_pointer. */
X3D_C_API x3d_status x3d_session_set_window_pointer(x3d_session *session,
                                                    const x3d_window_pointer *pointer);

typedef enum x3d_nav_key X3D_ENUM_BASE(int32_t) {
  X3D_NAV_KEY_FORWARD = 1, X3D_NAV_KEY_BACK = 2, X3D_NAV_KEY_LEFT = 3, X3D_NAV_KEY_RIGHT = 4
} x3d_nav_key;
/* Navigation keys (arrows / WASD), held until released. ERR_UNSUPPORTED without
 * X3D_INTERACTION_NAVIGATION, as every navigation input call below up to
 * x3d_session_set_nav_collision, except x3d_session_advance_viewer and
 * x3d_session_set_viewer_pose. */
X3D_C_API x3d_status x3d_session_set_nav_key(x3d_session *session, x3d_nav_key key, uint8_t down);
/* KeySensor and StringSensor input (§21): one produced UTF-8 character, an
 * action key (§21 Table 21.2 code, 1-20), or a modifier (1 shift, 2 control,
 * 3 alt). Anything else is X3D_ERR_ARGUMENT. These calls and
 * x3d_session_string_key are X3D_ERR_UNSUPPORTED without
 * X3D_INTERACTION_SENSORS. */
X3D_C_API x3d_status x3d_session_key_character(x3d_session *session, const char *utf8,
                                              uint8_t down);
X3D_C_API x3d_status x3d_session_action_key(x3d_session *session, int32_t code, uint8_t down);
X3D_C_API x3d_status x3d_session_modifier_key(x3d_session *session, int32_t which, uint8_t down);
/* StringSensor editing keys (§21.4.2): the key that ends the string
 * (finalText) and the key that deletes the preceding character. */
typedef enum x3d_string_key X3D_ENUM_BASE(uint32_t) {
  X3D_STRING_KEY_TERMINATE = 1, X3D_STRING_KEY_DELETE = 2
} x3d_string_key;
X3D_C_API x3d_status x3d_session_string_key(x3d_session *session, x3d_string_key key);

typedef enum x3d_nav_mode X3D_ENUM_BASE(uint32_t) {
  X3D_NAV_MODE_SCENE = 0,      /* Setter only: follow NavigationInfo.type. */
  X3D_NAV_MODE_NONE = 1, X3D_NAV_MODE_EXAMINE = 2, X3D_NAV_MODE_FLY = 3,
  X3D_NAV_MODE_WALK = 4, X3D_NAV_MODE_LOOKAT = 5, X3D_NAV_MODE_EXPLORE = 6
} x3d_nav_mode;
/* Give the viewer `seconds` beyond the scene's time, before the next tick. A
 * paused host ticks at an unchanged time and passes the time that went by, so
 * that held keys, x3d_session_nav_move, x3d_session_nav_look, WALK's fall and
 * the transitions to a viewpoint or an object go on in the still scene. Events
 * keep the scene's time. ERR_ARGUMENT unless finite and not negative. Added in
 * minor 23. */
X3D_C_API x3d_status x3d_session_advance_viewer(x3d_session *session, double seconds);
/* Browser gestures for the next tick. Zoom > 0 moves toward the point of
 * rotation (distance times exp(-zoom)) or forward (FLY/WALK: zoom * 10 s of
 * travel at speed). Pan is a normalized screen drag that grabs the world.
 * Move is analog travel in [-1, 1] per axis, held until changed. A non-finite
 * amount is ERR_ARGUMENT. */
X3D_C_API x3d_status x3d_session_nav_zoom(x3d_session *session, float amount);
X3D_C_API x3d_status x3d_session_nav_pan(x3d_session *session, float dx, float dy);
X3D_C_API x3d_status x3d_session_nav_move(x3d_session *session, float forward, float right,
                                         float up);
/* Analog turning, such as a gamepad's second stick, in [-1, 1] per axis and
 * held until changed. FLY and WALK turn the view right and up, EXAMINE and
 * EXPLORE orbit the eye right and up: 2 radians per second at full deflection.
 * A non-finite amount is ERR_ARGUMENT. Added in minor 10. */
X3D_C_API x3d_status x3d_session_nav_look(x3d_session *session, float right, float up);
/* Turn the view right and up by radians on the next tick, as a captured mouse
 * does. Only FLY and WALK turn. Calls before one tick add up, to at most a full
 * turn per axis. A non-finite amount is ERR_ARGUMENT. Added in minor 24. */
X3D_C_API x3d_status x3d_session_nav_look_delta(x3d_session *session, float right, float up);
/* Frame the whole scene (§23.4.6 viewAll), or return to the bound viewpoint. */
X3D_C_API x3d_status x3d_session_nav_view_all(x3d_session *session);
X3D_C_API x3d_status x3d_session_nav_reset(x3d_session *session);
/* Go to the object under the last x3d_session_set_pointer on the next tick, as
 * a click does in LOOKAT, or frame the whole scene where the pointer is on
 * none. Suits a double click. Added in minor 13. */
X3D_C_API x3d_status x3d_session_nav_view_object(x3d_session *session);
/* Turn the view to the horizon on the next tick, without pitch or roll, where
 * the eye is and in the direction it faces. Added in minor 18. */
X3D_C_API x3d_status x3d_session_nav_level(x3d_session *session);
/* The user's navigation offset from the bound viewpoint as of the last tick:
 * a column-major 4x4 matrix in the viewpoint's frame, identity before the
 * first tick. Setting one replaces the offset on the next tick. A host keeps
 * the view across a reload of the same world by reading the offset and the
 * bound viewpoint before the reload, then binding that viewpoint and setting
 * the offset after it, all before the new session's first tick. A transition
 * between viewpoints runs through this offset: read meanwhile, it is the way
 * still to go, and one set meanwhile is overwritten. A non-finite element is
 * ERR_ARGUMENT. */
X3D_C_API x3d_status x3d_session_view_offset(const x3d_session *session, float out16[16]);
X3D_C_API x3d_status x3d_session_set_view_offset(x3d_session *session, const float matrix16[16]);
/* Place the viewer from host tracking: a rigid, column-major camera-to-world
 * matrix that replaces the bound viewpoint and the user's navigation offset as
 * the active layer's camera, for sensors, LOD, Billboards, sound and
 * extraction. It holds across ticks and viewpoint binds until replaced; NULL
 * returns to the bound viewpoint. ERR_ARGUMENT for a matrix that is not finite
 * and rigid leaves the current pose. */
X3D_C_API x3d_status x3d_session_set_viewer_pose(x3d_session *session, const float matrix16[16]);
/* Override NavigationInfo.type; X3D_NAV_MODE_SCENE restores it. Browser menus
 * use x3d_session_navigation().offered_modes to restrict user choices. */
X3D_C_API x3d_status x3d_session_set_nav_mode(x3d_session *session, x3d_nav_mode mode);
/* The user's own factor on the scene's navigation speed, 1 by default. It holds
 * across viewpoint and NavigationInfo binds, and x3d_navigation_data.speed
 * stays the scene's. ERR_ARGUMENT unless positive and finite. Added in minor
 * 13. */
X3D_C_API x3d_status x3d_session_set_nav_speed(x3d_session *session, float scale);
/* Zero lets FLY and WALK pass through geometry, and Collision nodes report no
 * contact. WALK still stands on the ground. On by default. Added in minor
 * 13. */
X3D_C_API x3d_status x3d_session_set_nav_collision(x3d_session *session, uint8_t on);
/* Nonzero turns the user about the centre of the visible scene where the bound
 * viewpoint's centerOfRotation is 0 0 0, its default, in EXAMINE, EXPLORE and
 * LOOKAT. Off by default: the standard makes the origin the centre (23.3.1).
 * Added in minor 36. */
X3D_C_API x3d_status x3d_session_set_nav_orbit_scene(x3d_session *session, uint8_t on);

typedef struct x3d_navigation_data {
  x3d_nav_mode mode;           /* Mode used by the last tick (NONE before one). */
  uint32_t offered_modes;      /* Bit (1 << mode) per recognized NavigationInfo.type.
                                * Every mode for ANY, no NavigationInfo, or an unrecognized list. */
  float speed;
  float avatar_size[3];        /* Collision radius, eye height, step height. */
  float visibility_limit;      /* 0: unlimited. */
  float near_distance, far_distance; /* Bound viewpoint's; -1 when not authored. */
  int32_t bound_viewpoint;     /* Index into the viewpoint list, or -1. */
} x3d_navigation_data;
/* The navigation state, for menus and a renderer's clip planes. Works on any
 * session. */
X3D_C_API x3d_status x3d_session_navigation(const x3d_session *session, x3d_navigation_data *out,
                                            size_t out_size);

typedef struct x3d_viewpoint_data {
  const x3d_node *node;        /* Valid until the session is destroyed. */
  const char *description;     /* Valid until the next tick or edit. */
  x3d_string type;             /* "Viewpoint", "OrthoViewpoint" or "GeoViewpoint";
                                * valid until the session is destroyed. */
  uint8_t bound;
  x3d_string def;              /* DEF, a name for one without a description. Empty when it
                                * has none; valid until the next tick or edit. Added in minor 18. */
  float pose[16];              /* Viewpoint to world, column-major, as the scene places it:
                                * without the user's offset. Added in minor 18. */
} x3d_viewpoint_data;
/* The scene's viewpoints in document order (the browser viewpoint list). */
X3D_C_API x3d_status x3d_session_viewpoint_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_viewpoint_at(const x3d_session *session, size_t index,
                                              x3d_viewpoint_data *out, size_t out_size);
typedef struct x3d_viewpoint_group_data {
  const x3d_node *node;        /* Valid until the session is destroyed. */
  const char *description;     /* Valid until the next tick or edit. */
  uint8_t displayed;           /* The authored displayed field. */
  uint8_t in_range;            /* size 0 0 0, or the viewer is inside center +- size/2. */
  uint8_t retain_user_offsets; /* The authored retainUserOffsets field. */
} x3d_viewpoint_group_data;
/* The ViewpointGroups enclosing viewpoint `index` (ISO 19775-1 23.4.7), outermost
 * first at `depth` 0: the viewpoint's path in a tree-shaped viewpoint list. A
 * viewpoint is usable when every group is in range, and belongs in the list when
 * it is usable and every group is displayed. in_range is tested against the
 * viewer of the last tick. */
X3D_C_API x3d_status x3d_session_viewpoint_group_count(const x3d_session *session, size_t index,
                                                      size_t *out);
X3D_C_API x3d_status x3d_session_viewpoint_group_at(const x3d_session *session, size_t index,
                                                    size_t depth, x3d_viewpoint_group_data *out,
                                                    size_t out_size);
/* Queue selection of viewpoint `index` for the next tick. Selection replaces
 * the current binding. Reselecting the current viewpoint restores its authored
 * pose unless it retains user offsets. X3D_ERR_NOT_FOUND for an index past the
 * end, X3D_ERR_ARGUMENT when an enclosing ViewpointGroup is out of range. */
X3D_C_API x3d_status x3d_session_bind_viewpoint(x3d_session *session, size_t index);
typedef enum x3d_viewpoint_step X3D_ENUM_BASE(uint32_t) {
  X3D_VIEWPOINT_FIRST = 1, X3D_VIEWPOINT_LAST = 2, X3D_VIEWPOINT_NEXT = 3,
  X3D_VIEWPOINT_PREVIOUS = 4
} x3d_viewpoint_step;
/* Queue the selection of a layer's first, last, next or previous usable
 * viewpoint for the next tick, as Browser.changeViewpoint does in a Script and
 * the Home, End, Page Down and Page Up keys of ISO/IEC 19775-1 Annex G do.
 * `layer` is 0 for the base layer, 1 on for the LayerSet's, -1 for the active
 * one. Next and previous wrap around, and steps queued for one tick add up.
 * ERR_NOT_FOUND for a layer the scene does not have. Added in minor 10. */
X3D_C_API x3d_status x3d_session_change_viewpoint(x3d_session *session, x3d_viewpoint_step step,
                                                  int32_t layer);

/* ---- Room and tracked devices ---- */

/* One tracked device's sample, for the TrackedDeviceSensors that name it. */
typedef struct x3d_room_device {
  uint32_t struct_size;
  const char *name;            /* "HEAD", "WAND" or an application's own name. */
  uint8_t valid;               /* Zero: tracking is lost; the pose and controls are ignored. */
  float position[3];           /* Device origin in the room, metres. */
  float orientation[4];        /* Room-from-device rotation: axis x y z, angle in radians. */
  const uint8_t *buttons;      /* 0 or 1 each; HEAD reports none. */
  size_t button_count;
  float joystick[2];           /* +X right, +Y forward, clamped to [-1, 1]. */
} x3d_room_device;
typedef struct x3d_room_frame {
  uint32_t struct_size;
  uint8_t valid;               /* Zero: no usable room frame; every CAVE sensor goes inactive. */
  float room_from_world[16];   /* Column-major. A rotation, translation and uniform scale. */
  const x3d_room_device *devices; /* The first sample of a name wins. */
  size_t device_count;
} x3d_room_frame;
/* The room input the extension nodes read (TrackedDeviceSensor,
 * RoomFrameSensor, RoomGroup) from the next tick on. Submit one complete
 * snapshot per application frame, before the tick: it is copied, replaces the
 * previous one and holds until replaced. The room is in metres with a
 * floor-centre origin, +Y up and the front wall at -Z. The frame and every
 * device must set struct_size, equal across the device array. ERR_ARGUMENT for a
 * device without a name or a missing array keeps the previous snapshot. Input the nodes
 * reject is reported by x3d_session_room_diagnostics. ERR_UNSUPPORTED unless
 * the document was loaded with x3d_load_options.extensions. */
X3D_C_API x3d_status x3d_session_submit_room_frame(x3d_session *session, const x3d_room_frame *frame);
/* What the last tick found wrong with the room input and with RoomGroup
 * placement, as X3D_DIAGNOSTIC_CATEGORY_ROOM warnings. Empty when the scene has no CAVE
 * sensors. ERR_UNSUPPORTED as x3d_session_submit_room_frame. */
X3D_C_API x3d_status x3d_session_room_diagnostics(const x3d_session *session, x3d_diagnostics **out);

typedef struct x3d_pointer_target {
  uint8_t hit;
  float point[3];              /* World hit point. */
  uint8_t sensor;              /* A press would activate a pointing-device sensor. */
  uint8_t anchor;              /* A press would follow an Anchor. Set with `sensor` for a sensor
                                * directly in the Anchor: a press activates both. */
  const char *description;     /* The sensor's, else the Anchor's. Valid until the next tick or edit. */
} x3d_pointer_target;
/* What is under the current pointer, for cursor feedback. Leaves pointer,
 * hover and grab state untouched. */
X3D_C_API x3d_status x3d_session_pointer_target(const x3d_session *session, x3d_pointer_target *out,
                                                size_t out_size);

typedef struct x3d_ray {
  float origin[3], direction[3]; /* World space. Direction need not be normalized. */
} x3d_ray;

typedef struct x3d_pick_step {
  const x3d_node *node;
  x3d_string def;              /* Local DEF, empty for an unnamed node. */
  x3d_string field;            /* Parent field, empty for a scene root. */
  size_t index;                /* Root or MFNode index, 0 for SFNode. */
  uint8_t enters_inline;       /* node is the Inline mounting the next scene. */
  x3d_string proto_name;       /* Nonempty when node is a PROTO instance. */
} x3d_pick_step;

typedef struct x3d_pick_hit {
  uint32_t item_id;            /* UINT32_MAX if absent from the last extracted feed. */
  uint32_t triangle_index;     /* Zero-based pick triangle, UINT32_MAX for non-triangle hits. */
  float barycentric[3];        /* Weights in triangle vertex order, otherwise all zero. */
  float distance;              /* World distance from the ray origin. For content of a
                                * Viewport node, where the ray is as deep as the hit. */
  float point[3], normal[3];   /* World space. */
  const x3d_node *shape;       /* Last path node, including self-placed surfaces. */
  const x3d_node *geometry;    /* Shape.geometry, self for splats/volumes, NULL for particles. */
  const x3d_pick_step *path;   /* From the outermost scene root through shape. */
  size_t path_count;
} x3d_pick_hit;

typedef enum x3d_pick_source X3D_ENUM_BASE(uint32_t) {
  X3D_PICK_POINTER = 0,  /* The current pointer; no hits while it is absent. */
  X3D_PICK_RAY = 1,      /* `ray`: finite, with a nonzero direction. */
  X3D_PICK_PIXEL = 2     /* Pixel (x, y) from the lower left of the view. */
} x3d_pick_source;
typedef struct x3d_pick_query {
  uint32_t struct_size;
  x3d_pick_source source;
  x3d_ray ray;
  float x, y;
} x3d_pick_query;
/* One hit per placement, nearest first. `view` is a registered view index,
 * whose eye picks the LOD levels and turns the Billboards of the navigation
 * layer, or X3D_VIEW_NONE for the tracked viewer; a view without an eye is
 * ERR_ARGUMENT. NULL query: the current pointer. A pixel needs a view, and uses
 * its size (otherwise the session surface) and clip range. No form changes
 * input, consumes a delta or needs an interactive session. Writes up to
 * `capacity` hits of `hit_size` (sizeof(x3d_pick_hit)) bytes each and sets
 * *count to the total. Pass NULL hits with capacity 0 to size. A traversal
 * budget overrun returns X3D_ERR_LIMIT. Paths and strings last until the next
 * pick, tick, edit or session destruction. Node handles follow the usual session
 * lifetime and detachment rules. StaticGroup descendants have NULL handles. */
X3D_C_API x3d_status x3d_session_pick(const x3d_session *session, uint32_t view,
                                     const x3d_pick_query *query, x3d_pick_hit *hits,
                                     size_t hit_size, size_t capacity, size_t *count);

/* The nodes a live item comes from, as in x3d_pick_hit.path: from a root node to
 * the Shape or other drawn node. Tells which node or Inline an item of `added`
 * belongs to, and tells the placements of one USE'd Shape apart. The path of an
 * item with a render_target starts at its RenderedTexture. ERR_DETACHED when a
 * node of the path has left the scene or moved since the last extraction. *path
 * lasts until the next x3d_session_item_path, tick, edit or session destruction.
 * The call searches the child lists on the way, so ask once for each item that
 * is added. Added in minor 33. */
X3D_C_API x3d_status x3d_session_item_path(const x3d_session *session, uint32_t id,
                                          const x3d_pick_step **path, size_t *count);

/* OGC 3D Tiles. Both handlers use the resource contract above. The asset
 * handler supplies original tile bytes. The Inline handler, or the asset
 * handler without one, supplies model bytes: glTF/GLB is imported by the
 * adapter, embedded GLB data URIs need no request, and anything else is
 * parsed as X3D. Keep both handlers and their user data valid until
 * tileset destruction. */
typedef struct x3d_tileset_options {
  uint32_t struct_size;
  x3d_resource_handler asset_handler; /* Required. */
  void *asset_user;
  x3d_resource_handler inline_handler; /* Optional. */
  void *inline_user;
  double origin[3];              /* Earth-fixed geocentric metres. */
  const double *basis;           /* Optional east, up, south vectors (9 doubles).
                                  NULL subtracts the origin without rotating. */
  /* Limits; 0 keeps the default given here. Content past one is reported by
   * x3d_tile_selection_error_at. */
  size_t json_bytes, content_bytes, resident_bytes; /* 4 MiB, 64 MiB, 256 MiB. */
  size_t tiles, depth, children, instances, points; /* 65,536; 48; 1,024; 100,000;
                                                     * 2,000,000. */
  size_t requests_per_tick, in_flight_requests, subtree_bits, metadata_values; /* 16; 32;
                                                     * 8,388,608; 1,048,576. */
} x3d_tileset_options;

typedef struct x3d_tile_view {
  uint32_t struct_size;          /* Equal across the array. */
  double eye[3];                 /* X3D world coordinates. */
  double vertical_fov;           /* Without a matrix, radians strictly between zero and pi. */
  double height_pixels;
  const float *world_to_clip;    /* Optional 16 column-major floats. */
  x3d_clip_depth clip_depth;
} x3d_tile_view;

typedef struct x3d_tile_content {
  x3d_string tileset_uri;        /* Declaring document and scope of group. */
  x3d_string uri;
  uint8_t has_group;
  size_t group;
  size_t placement_count;
} x3d_tile_content;

/* Where to put a tileset that is shown by itself. A root far from the earth's
 * centre is taken as earth-fixed: the origin is its transform's translation, or
 * the centre of its bounding volume where the transform has none, with east, up
 * and south as +X, +Y and +Z. Any other root keeps its origin, and its +Z
 * becomes +Y. */
typedef struct x3d_tileset_frame {
  double origin[3], basis[9];    /* For x3d_tileset_options. */
  float center[3], radius;       /* The root's bounding volume in the X3D world. */
} x3d_tileset_frame;
/* ERR_PARSE for JSON that is not a tileset, ERR_LIMIT over 16 MiB. Added in
 * minor 14. */
X3D_C_API x3d_status x3d_tileset_frame_of(const uint8_t *json, size_t size, x3d_tileset_frame *out,
                                          size_t out_size);
/* A controller for the tileset of a root JSON document; `document_uri` (not
 * empty) is the base of its relative uris. Creation copies the inputs and
 * requests nothing. ERR_PARSE for JSON that is not a tileset, ERR_LIMIT when it is
 * larger than json_bytes, ERR_ARGUMENT without an asset handler. */
X3D_C_API x3d_status x3d_tileset_create(const uint8_t *json, size_t size, const char *document_uri,
                                        const x3d_tileset_options *options, x3d_tileset **out);
/* From any thread while no call is in progress; ERR_BUSY from one of its own
 * handlers. NULL is a no-op. Selections stay valid. */
X3D_C_API x3d_status x3d_tileset_destroy(x3d_tileset *tileset);
/* Select the content to draw for up to 16 views of the same struct_size and
 * request what is missing. Zero views releases resident content. The largest
 * visible error governs refinement. Free *out with x3d_tile_selection_free.
 * ERR_ARGUMENT for a non-finite or negative error, more than 16 views or a
 * malformed one, ERR_BUSY from one of its own handlers. Content that fails to load
 * leaves the tick successful and is listed in the selection's errors. */
X3D_C_API x3d_status x3d_tileset_tick(x3d_tileset *tileset, const x3d_tile_view *views,
                                      size_t count, double maximum_error_pixels,
                                      x3d_tile_selection **out);
/* A selection owns its strings and scenes across ticks and tileset destruction. */
X3D_C_API void x3d_tile_selection_free(x3d_tile_selection *selection);
/* Nonzero while requests are outstanding, such as a PENDING answer: tick again.
 * One tick fetches a content's bytes and a later one converts them, so even a
 * handler that answers READY at once needs more than one tick. */
X3D_C_API x3d_status x3d_tile_selection_pending(const x3d_tile_selection *selection, uint8_t *out);
/* What failed to load, as text borrowed from the selection. */
X3D_C_API x3d_status x3d_tile_selection_error_count(const x3d_tile_selection *selection, size_t *out);
X3D_C_API x3d_status x3d_tile_selection_error_at(const x3d_tile_selection *selection, size_t index,
                                                 x3d_string *out);
/* The tile contents to draw. Strings are borrowed from the selection. */
X3D_C_API x3d_status x3d_tile_selection_count(const x3d_tile_selection *selection, size_t *out);
X3D_C_API x3d_status x3d_tile_selection_at(const x3d_tile_selection *selection, size_t index,
                                           x3d_tile_content *out, size_t out_size);
/* Copies one column-major model-to-world transform. */
X3D_C_API x3d_status x3d_tile_selection_placement_at(const x3d_tile_selection *selection, size_t index,
                                                     size_t placement, double out[16]);
/* Make the children of `parent`, a grouping node of the running scene, hold the
 * selected contents at their placements. Content shown by the last call for this
 * parent keeps its nodes, new content is added, and the rest is removed; other
 * children stay. The contents then are part of the scene: its lights, picking,
 * collision and render feed reach them at the next tick. NULL shows nothing. The
 * selection can be freed afterwards. An edit like x3d_session_insert, with its
 * errors. Added in minor 14. */
X3D_C_API x3d_status x3d_session_show_tiles(x3d_session *session, const x3d_node *parent,
                                            const x3d_tile_selection *selection);
/* An independent document of content `index`, for x3d_session_create or
 * x3d_doc_free. The host applies the placements. */
X3D_C_API x3d_status x3d_tile_selection_document(const x3d_tile_selection *selection, size_t index,
                                                x3d_doc **out);

/* Metadata on a live render item's path, outermost first. All returned
 * nodes belong to the session. Read name, reference and typed leaf value
 * with x3d_session_get_field. */
X3D_C_API x3d_status x3d_session_item_metadata_count(const x3d_session *session, uint32_t item,
                                                    size_t *out);
X3D_C_API x3d_status x3d_session_item_metadata_at(const x3d_session *session, uint32_t item,
                                                  size_t index, const x3d_node **out);
/* The children of a MetadataSet, ERR_TYPE for another node. */
X3D_C_API x3d_status x3d_session_metadata_count(const x3d_session *session, const x3d_node *set,
                                               size_t *out);
X3D_C_API x3d_status x3d_session_metadata_at(const x3d_session *session, const x3d_node *set,
                                             size_t index, const x3d_node **out);
/* A property table and a resolved feature ID yield the row MetadataSet.
 * A missing row returns X3D_ERR_NOT_FOUND, another kind of node X3D_ERR_TYPE. */
X3D_C_API x3d_status x3d_session_feature_properties(const x3d_session *session,
                                                   const x3d_node *property_table,
                                                   size_t feature_id, const x3d_node **out);

#undef X3D_ENUM_BASE

#ifdef __cplusplus
}
#endif
#endif
