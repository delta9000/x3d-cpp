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

#ifdef __cplusplus
extern "C" {
#endif

#define X3D_C_API_VERSION 1u

typedef int32_t x3d_status;
enum {
  X3D_OK = 0,
  X3D_ERR_ARGUMENT = 1,
  X3D_ERR_PARSE = 2,
  X3D_ERR_LIMIT = 3,
  X3D_ERR_NOT_FOUND = 4,
  X3D_ERR_TYPE = 5,
  X3D_ERR_NOT_WRITABLE = 6,
  X3D_ERR_NOT_READABLE = 7,
  X3D_ERR_UNSUPPORTED = 8,
  X3D_ERR_DETACHED = 9,
  X3D_ERR_BUSY = 10,
  X3D_ERR_THREAD = 11,
  X3D_ERR_MEMORY = 12,
  X3D_ERR_INTERNAL = 13,
  X3D_ERR_SESSION_FAILED = 14
};

typedef struct x3d_doc x3d_doc;
typedef struct x3d_diagnostics x3d_diagnostics;
typedef struct x3d_session x3d_session;
typedef struct x3d_node x3d_node;
typedef struct x3d_field_value x3d_field_value;
typedef struct x3d_mesh x3d_mesh;
typedef struct x3d_delta x3d_delta;

X3D_C_API uint32_t x3d_abi_version(void);
/* Thread-local text, valid until the next status-returning API call on
 * this thread completes. Empty after success. */
X3D_C_API const char *x3d_last_error(void);

typedef uint32_t x3d_encoding;
enum {
  X3D_ENCODING_AUTO = 0,
  X3D_ENCODING_XML = 1,
  X3D_ENCODING_CLASSIC = 2,
  X3D_ENCODING_JSON = 3
};

typedef struct x3d_buffer {
  char *data;   /* Owned, NUL-terminated. */
  size_t size;  /* Bytes excluding the terminator. */
} x3d_buffer;

X3D_C_API x3d_status x3d_doc_load_file(const char *path, x3d_doc **out);
/* Exact byte count. A NULL or empty base_dir uses the current directory at load time. */
X3D_C_API x3d_status x3d_doc_load_memory(const char *data, size_t size,
                                        x3d_encoding encoding, const char *base_dir,
                                        x3d_doc **out);
X3D_C_API void x3d_doc_free(x3d_doc *doc);
/* AUTO is an input encoding. Use a specific encoding for output. */
X3D_C_API x3d_status x3d_doc_write(const x3d_doc *doc, x3d_encoding encoding,
                                  x3d_buffer *out);
X3D_C_API void x3d_buffer_free(x3d_buffer *buffer);

typedef uint32_t x3d_diagnostic_category;
enum {
  X3D_DIAGNOSTIC_RANGE = 1,
  X3D_DIAGNOSTIC_PROTO = 2,
  X3D_DIAGNOSTIC_INLINE = 3,
  X3D_DIAGNOSTIC_READER = 4,
  X3D_DIAGNOSTIC_VERSION = 5,
  X3D_DIAGNOSTIC_ROUTE = 6
};

typedef uint32_t x3d_diagnostic_severity;
enum { X3D_DIAGNOSTIC_WARNING = 1, X3D_DIAGNOSTIC_ERROR = 2 };

typedef struct x3d_diagnostic {
  x3d_diagnostic_category category;
  x3d_diagnostic_severity severity;
  const char *message;  /* Borrowed until the diagnostics are freed. */
} x3d_diagnostic;

X3D_C_API x3d_status x3d_doc_validate(const x3d_doc *doc, x3d_diagnostics **out);
X3D_C_API x3d_status x3d_diagnostics_count(const x3d_diagnostics *diagnostics, size_t *out);
X3D_C_API x3d_status x3d_diagnostics_get(const x3d_diagnostics *diagnostics, size_t index,
                                        x3d_diagnostic *out);
X3D_C_API void x3d_diagnostics_free(x3d_diagnostics *diagnostics);

/* After argument checks, consumes *doc and clears it even if construction fails.
 * All session calls belong to the creating thread. */
X3D_C_API x3d_status x3d_session_create(x3d_doc **doc, x3d_session **out);
X3D_C_API x3d_status x3d_session_tick(x3d_session *session, double now_seconds);
/* A NULL session is a no-op. A caller in a session callback gets ERR_BUSY. */
X3D_C_API x3d_status x3d_session_destroy(x3d_session *session);
/* A borrowed handle to a DEF binding, valid until the session is destroyed.
 * A detached binding is reported as ERR_DETACHED when its handle is used. */
X3D_C_API x3d_status x3d_session_find_def(x3d_session *session, const char *def_name,
                                         const x3d_node **out);

typedef uint32_t x3d_field_type;
enum {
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
  X3D_SFENUM = 41, X3D_MFENUM = 42
};

typedef struct x3d_string {
  const char *data;
  size_t size;  /* Bytes, excluding any terminator. */
} x3d_string;

/* Data is an array of uint8_t (bool 0/1), int32_t, float, double, or x3d_string
 * aligned for the selected element type. Tuples are flattened in X3D field order.
 * count is the number of X3D elements, 1 for SF and possibly 0 for MF.
 * A NULL data pointer is valid for an empty array. */
typedef struct x3d_value {
  x3d_field_type type;
  size_t count;
  const void *data;
} x3d_value;

X3D_C_API x3d_status x3d_session_get_field(const x3d_session *session, const x3d_node *node,
                                          const char *field, x3d_field_value **out);
/* The view and every string it references remain valid until value is freed. */
X3D_C_API x3d_status x3d_field_value_view(const x3d_field_value *value, x3d_value *out);
X3D_C_API void x3d_field_value_free(x3d_field_value *value);
/* Both calls copy the input and queue delivery for the next tick. set_field
 * accepts inputOutput storage. post_event also accepts inputOnly endpoints. */
X3D_C_API x3d_status x3d_session_set_field(x3d_session *session, const x3d_node *node,
                                          const char *field, const x3d_value *value);
X3D_C_API x3d_status x3d_session_post_event(x3d_session *session, const x3d_node *node,
                                           const char *field, const x3d_value *value);

/* Runs synchronously on the ticking thread. field and value are valid
 * throughout the callback, including across nested calls into this API.
 * Return normally to the library. */
typedef void (*x3d_field_listener)(void *user, const x3d_node *node,
                                    const char *field, const x3d_value *value);
typedef uint64_t x3d_listener_id;
X3D_C_API x3d_status x3d_session_add_field_listener(x3d_session *session, const x3d_node *node,
                                                   const char *field, x3d_field_listener callback,
                                                   void *user, x3d_listener_id *out);
X3D_C_API x3d_status x3d_session_remove_field_listener(x3d_session *session, x3d_listener_id id);

typedef struct x3d_item_ids {
  const uint32_t *data;
  size_t count;
} x3d_item_ids;

typedef struct x3d_render_changes {
  x3d_item_ids added, removed;
  x3d_item_ids updated_transform, updated_geometry, updated_skin_pose, updated_material;
  uint8_t camera_changed, background_changed, fog_changed, lights_changed;
} x3d_render_changes;

/* A full snapshot starts a new ID baseline. The first delta also starts one.
 * Apply removals before additions within a delta. */
X3D_C_API x3d_status x3d_session_snapshot(x3d_session *session, x3d_delta **out);
X3D_C_API x3d_status x3d_session_delta(x3d_session *session, x3d_delta **out);
/* Arrays remain valid until the delta is freed. */
X3D_C_API x3d_status x3d_delta_view(const x3d_delta *delta, x3d_render_changes *out);
X3D_C_API void x3d_delta_free(x3d_delta *delta);

typedef uint32_t x3d_topology;
enum { X3D_TRIANGLES = 1, X3D_LINES = 2, X3D_POINTS = 3 };

typedef struct x3d_mesh_data {
  const float *positions;    /* 3 floats per vertex. */
  const float *normals;      /* 3 floats per vertex, or NULL. */
  const uint32_t *indices;
  size_t vertex_count, index_count;
  x3d_topology topology;
  uint8_t ccw, solid;
} x3d_mesh_data;

/* The count is for live placements in the last extracted feed. Get IDs from
 * the snapshot or by applying deltas. IDs can have gaps and can be reused. */
X3D_C_API x3d_status x3d_session_item_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_item_transform(const x3d_session *session, uint32_t id,
                                               float world[16]); /* Column-major. */
X3D_C_API x3d_status x3d_session_item_mesh(const x3d_session *session, uint32_t id, x3d_mesh **out);
/* Arrays remain valid until the mesh is freed, even across ticks and destroy. */
X3D_C_API x3d_status x3d_mesh_view(const x3d_mesh *mesh, x3d_mesh_data *out);
X3D_C_API void x3d_mesh_free(x3d_mesh *mesh);

#ifdef __cplusplus
}
#endif
#endif
