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
  X3D_ERR_SESSION_FAILED = 14,
  X3D_ERR_IO = 15            /* the file could not be opened or read */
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
  X3D_DIAGNOSTIC_ROUTE = 6,
  X3D_DIAGNOSTIC_PROFILE = 7,         /* a component above the declared profile */
  X3D_DIAGNOSTIC_DUPLICATE_META = 8,
  X3D_DIAGNOSTIC_UNUSED_PROTO = 9,
  X3D_DIAGNOSTIC_COORD_INDEX = 10,    /* indexed geometry with points but no coordIndex */
  X3D_DIAGNOSTIC_HANIM = 11,
  X3D_DIAGNOSTIC_DEF_NAME = 12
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
  X3D_SFENUM = 41, X3D_MFENUM = 42,
  /* Reported by x3d_field_desc only: node values do not cross this API. */
  X3D_SFNODE = 43, X3D_MFNODE = 44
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
  /* Texture coordinate set 0, 2 floats per vertex, or NULL. Further sets are
   * read with x3d_mesh_texcoord_set; a texture's texcoord_set selects one. */
  const float *texcoords;
  size_t texcoord_set_count;
  /* 4 floats (RGBA) per vertex, or NULL. Per-vertex colour replaces the
   * material's diffuse or base colour. */
  const float *colors;
  /* 4 floats per vertex (xyz, bitangent sign in w), or NULL. */
  const float *tangents;
  /* 1 for Text glyph quads: texcoords locate glyphs in the host's atlas. */
  uint8_t glyph_mesh;
} x3d_mesh_data;

/* The count is for live placements in the last extracted feed. Get IDs from
 * the snapshot or by applying deltas. IDs can have gaps and can be reused. */
X3D_C_API x3d_status x3d_session_item_count(const x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_item_transform(const x3d_session *session, uint32_t id,
                                               float world[16]); /* Column-major. */
X3D_C_API x3d_status x3d_session_item_mesh(const x3d_session *session, uint32_t id, x3d_mesh **out);
/* Identity of the placement's shared mesh: placements with equal (source,
 * version) carry the same mesh data, so a host uploads one buffer for every USE. */
X3D_C_API x3d_status x3d_session_item_mesh_key(const x3d_session *session, uint32_t id,
                                              uint64_t *source, uint32_t *version);
/* The placement's mesh after skin deformation (HAnim). For an unskinned
 * placement this is the same data as x3d_session_item_mesh. */
X3D_C_API x3d_status x3d_session_item_deformed_mesh(const x3d_session *session, uint32_t id,
                                                   x3d_mesh **out);
/* 0 for a placement of the main scene. A placement inside a RenderedTexture's
 * scene reports that texture's target key and belongs only in its image. */
X3D_C_API x3d_status x3d_session_item_render_target(const x3d_session *session, uint32_t id,
                                                   uint64_t *out);
/* Arrays remain valid until the mesh is freed, even across ticks and destroy. */
X3D_C_API x3d_status x3d_mesh_view(const x3d_mesh *mesh, x3d_mesh_data *out);
/* 2 floats per vertex for set index < texcoord_set_count. */
X3D_C_API x3d_status x3d_mesh_texcoord_set(const x3d_mesh *mesh, size_t set, const float **out);
X3D_C_API void x3d_mesh_free(x3d_mesh *mesh);

typedef struct x3d_material x3d_material;

typedef uint32_t x3d_material_model;
enum { X3D_MATERIAL_PHONG = 1, X3D_MATERIAL_PHYSICAL = 2, X3D_MATERIAL_UNLIT = 3 };

typedef uint32_t x3d_alpha_mode;
enum { X3D_ALPHA_OPAQUE = 1, X3D_ALPHA_MASK = 2, X3D_ALPHA_BLEND = 3 };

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
} x3d_material_data;

typedef uint32_t x3d_texture_slot;
enum {
  X3D_TEXTURE_BASE_COLOR = 1, X3D_TEXTURE_NORMAL = 2, X3D_TEXTURE_EMISSIVE = 3,
  X3D_TEXTURE_OCCLUSION = 4, X3D_TEXTURE_METALLIC_ROUGHNESS = 5, X3D_TEXTURE_SPECULAR = 6,
  X3D_TEXTURE_DIFFUSE = 7, X3D_TEXTURE_SHININESS = 8, X3D_TEXTURE_AMBIENT = 9
};

typedef uint32_t x3d_texture_source;
enum {
  X3D_TEXTURE_URL = 1,      /* ImageTexture: resolve urls against base_url. */
  X3D_TEXTURE_PIXELS = 2,   /* PixelTexture: RGBA8 pixels below. */
  X3D_TEXTURE_MOVIE = 3,    /* MovieTexture: urls. */
  X3D_TEXTURE_MULTI = 4,    /* MultiTexture: x3d_material_texture_stage. */
  X3D_TEXTURE_CUBE = 5,     /* ComposedCubeMapTexture faces are stages 0-5
                             * (front, back, left, right, top, bottom);
                             * ImageCubeMapTexture has urls. */
  X3D_TEXTURE_GENERATED_CUBE = 6, /* Rendered by the host; face size in width/height. */
  X3D_TEXTURE_3D = 7,       /* X3DTexture3DNode: urls, or slices as stages. */
  X3D_TEXTURE_RENDERED = 8  /* RenderedTexture: drawn by the host; size in width/height. */
};

typedef struct x3d_texture_data {
  x3d_texture_slot slot;
  x3d_texture_source source;
  const x3d_string *urls;     /* Ordered fallbacks. */
  size_t url_count;
  const char *base_url;       /* Directory or URL the urls are relative to. */
  uint32_t texcoord_set;      /* Mesh texture coordinate set to sample. */
  uint8_t repeat_s, repeat_t;
  /* RGBA8 rows from the bottom, when the SDK holds pixels (PixelTexture, or
   * an image a texture resolver decoded); NULL otherwise. */
  const uint8_t *rgba;
  uint32_t width, height;
  uint32_t depth;             /* Layers in rgba: 1, 6 for a decoded cube map, or 3D slices. */
  /* GENERATED_CUBE and RENDERED: the render-target key, equal to
   * x3d_session_item_render_target of the placements drawn into it. 0 otherwise. */
  uint64_t target;
  size_t stage_count;         /* MULTI stages, cube faces, or 3D slices. */
  const char *multi_mode;     /* MultiTexture mode of this stage, or "". */
} x3d_texture_data;

/* An owned copy of the placement's material and texture descriptors. */
X3D_C_API x3d_status x3d_session_item_material(const x3d_session *session, uint32_t id,
                                              x3d_material **out);
/* Views remain valid until the material is freed. */
X3D_C_API x3d_status x3d_material_view(const x3d_material *material, x3d_material_data *out);
X3D_C_API x3d_status x3d_material_texture(const x3d_material *material, size_t index,
                                         x3d_texture_data *out);
/* Stage `stage` of texture `index` (see x3d_texture_data.stage_count). */
X3D_C_API x3d_status x3d_material_texture_stage(const x3d_material *material, size_t index,
                                               size_t stage, x3d_texture_data *out);
/* Appearance.backMaterial. ERR_NOT_FOUND without one. The result borrows
 * from `material` and needs no free. */
X3D_C_API x3d_status x3d_material_back(const x3d_material *material, const x3d_material **out);
X3D_C_API void x3d_material_free(x3d_material *material);

typedef struct x3d_camera_data {
  float view[16];             /* Column-major world-to-eye matrix. */
  float field_of_view;        /* Radians, across the smaller viewport side. */
  float near_plane, far_plane;
  uint8_t ortho;
  float ortho_extent[4];      /* OrthoViewpoint left, bottom, right, top. */
} x3d_camera_data;

/* The bound viewpoint of the navigation layer in the last extraction. */
X3D_C_API x3d_status x3d_session_camera(const x3d_session *session, x3d_camera_data *out);

typedef struct x3d_lights x3d_lights;

typedef uint32_t x3d_light_type;
enum { X3D_LIGHT_DIRECTIONAL = 1, X3D_LIGHT_POINT = 2, X3D_LIGHT_SPOT = 3 };

typedef struct x3d_light_data {
  x3d_light_type type;
  float color[3];
  float intensity, ambient_intensity;
  float direction[3];         /* World, normalized (directional and spot). */
  float location[3];          /* World (point and spot). */
  float attenuation[3];
  float radius, beam_width, cut_off_angle;
  uint8_t global;             /* 0: lights only placements inside its group. */
  uint8_t shadows;
  float shadow_intensity;
} x3d_light_data;

/* The lights in the last extraction. x3d_session_item_lights lists which
 * of them light a placement. */
X3D_C_API x3d_status x3d_session_lights(const x3d_session *session, x3d_lights **out);
X3D_C_API x3d_status x3d_lights_count(const x3d_lights *lights, size_t *out);
X3D_C_API x3d_status x3d_lights_get(const x3d_lights *lights, size_t index, x3d_light_data *out);
X3D_C_API void x3d_lights_free(x3d_lights *lights);
/* Indices into x3d_session_lights for the lights reaching the placement.
 * Writes up to `capacity` indices and sets *count to the total, so a call
 * with capacity 0 sizes the buffer. */
X3D_C_API x3d_status x3d_session_item_lights(const x3d_session *session, uint32_t id,
                                            uint32_t *indices, size_t capacity, size_t *count);

typedef struct x3d_environment x3d_environment;

typedef uint32_t x3d_fog_type;
enum { X3D_FOG_LINEAR = 1, X3D_FOG_EXPONENTIAL = 2 };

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

/* The navigation layer's bound Background, Fog and NavigationInfo headlight. */
X3D_C_API x3d_status x3d_session_environment(const x3d_session *session, x3d_environment **out);
X3D_C_API x3d_status x3d_environment_view(const x3d_environment *environment,
                                         x3d_environment_data *out);
/* Background panorama face 0-5 (front, back, left, right, top, bottom).
 * ERR_NOT_FOUND for a face the Background does not author. */
X3D_C_API x3d_status x3d_environment_face(const x3d_environment *environment, size_t face,
                                         x3d_texture_data *out);
X3D_C_API void x3d_environment_free(x3d_environment *environment);

/* ---- Node and field introspection ---- */
typedef uint32_t x3d_access;
enum {
  X3D_ACCESS_INITIALIZE_ONLY = 1, X3D_ACCESS_INPUT_ONLY = 2,
  X3D_ACCESS_OUTPUT_ONLY = 3, X3D_ACCESS_INPUT_OUTPUT = 4
};
typedef struct x3d_field_desc {
  const char *name;            /* Valid until the next field-description call. */
  x3d_field_type type;         /* 0 for a type the C API cannot carry. */
  x3d_access access;
} x3d_field_desc;
/* The node's X3D type name, valid until the next call of this function. */
X3D_C_API x3d_status x3d_session_node_type(x3d_session *session, const x3d_node *node,
                                          x3d_string *out);
/* The node's fields: its reflected fields, then any author-declared
 * (Script, PROTO interface) fields. */
X3D_C_API x3d_status x3d_session_field_count(x3d_session *session, const x3d_node *node,
                                            size_t *out);
X3D_C_API x3d_status x3d_session_field_desc(x3d_session *session, const x3d_node *node,
                                           size_t index, x3d_field_desc *out);
X3D_C_API x3d_status x3d_session_find_field(x3d_session *session, const x3d_node *node,
                                           const char *field, x3d_field_desc *out);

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
typedef void (*x3d_anchor_handler)(void *user, const x3d_anchor_activation *activation);

typedef struct x3d_session_options {
  uint32_t struct_size;        /* sizeof(x3d_session_options). */
  /* Pointing-device sensors, Anchors, key-device sensors and SDK navigation.
   * Without it, the pointer, key and navigation calls return ERR_UNSUPPORTED. */
  uint8_t interactive;
  x3d_anchor_handler anchor_handler; /* NULL: external Anchor urls do nothing. */
  void *anchor_user;
} x3d_session_options;
/* x3d_session_create with options. NULL options behave as x3d_session_create. */
X3D_C_API x3d_status x3d_session_create_with_options(x3d_doc **doc,
                                                    const x3d_session_options *options,
                                                    x3d_session **out);

typedef uint32_t x3d_modifiers;
enum { X3D_MODIFIER_SHIFT = 1, X3D_MODIFIER_CTRL = 2, X3D_MODIFIER_ALT = 4 };
typedef struct x3d_pointer {
  float screen_x, screen_y;    /* Normalized view position: x right, y up, [0, 1]. */
  float ray_origin[3];         /* World-space ray through the cursor. */
  float ray_direction[3];
  uint8_t present;             /* Inside the view. */
  uint8_t button;              /* Primary button held. */
  x3d_modifiers modifiers;     /* Held modifier keys; EXPLORE navigation reads them. */
} x3d_pointer;
/* The pointer for the next tick. Pointing sensors pick with the ray;
 * navigation drags with the screen position. */
X3D_C_API x3d_status x3d_session_set_pointer(x3d_session *session, const x3d_pointer *pointer);

typedef int32_t x3d_nav_key;
enum { X3D_NAV_KEY_FORWARD = 1, X3D_NAV_KEY_BACK = 2, X3D_NAV_KEY_LEFT = 3, X3D_NAV_KEY_RIGHT = 4 };
/* Navigation keys (arrows / WASD), held until released. */
X3D_C_API x3d_status x3d_session_set_nav_key(x3d_session *session, x3d_nav_key key, uint8_t down);
/* KeySensor and StringSensor input (§21): a produced UTF-8 character, an
 * action key (§21 Table 21.2 code), or a modifier (1 shift, 2 control, 3 alt). */
X3D_C_API x3d_status x3d_session_key_character(x3d_session *session, const char *utf8,
                                              uint8_t down);
X3D_C_API x3d_status x3d_session_action_key(x3d_session *session, int32_t code, uint8_t down);
X3D_C_API x3d_status x3d_session_modifier_key(x3d_session *session, int32_t which, uint8_t down);

typedef uint32_t x3d_nav_mode;
enum {
  X3D_NAV_SCENE = 0,           /* Setter only: follow NavigationInfo.type. */
  X3D_NAV_NONE = 1, X3D_NAV_EXAMINE = 2, X3D_NAV_FLY = 3, X3D_NAV_WALK = 4,
  X3D_NAV_LOOKAT = 5, X3D_NAV_EXPLORE = 6
};
/* Browser gestures for the next tick. Zoom > 0 moves toward the point of
 * rotation (distance times exp(-zoom)) or forward (FLY/WALK: zoom * 10 s of
 * travel at speed). Pan is a normalized screen drag that grabs the world.
 * Move is analog travel in [-1, 1] per axis, held until changed. */
X3D_C_API x3d_status x3d_session_nav_zoom(x3d_session *session, float amount);
X3D_C_API x3d_status x3d_session_nav_pan(x3d_session *session, float dx, float dy);
X3D_C_API x3d_status x3d_session_nav_move(x3d_session *session, float forward, float right,
                                         float up);
/* Frame the whole scene (§23.4.6 viewAll), or return to the bound viewpoint. */
X3D_C_API x3d_status x3d_session_nav_view_all(x3d_session *session);
X3D_C_API x3d_status x3d_session_nav_reset(x3d_session *session);
/* Override NavigationInfo.type; X3D_NAV_SCENE restores it. */
X3D_C_API x3d_status x3d_session_set_nav_mode(x3d_session *session, x3d_nav_mode mode);

typedef struct x3d_navigation_data {
  x3d_nav_mode mode;           /* Mode used by the last tick (NONE before one). */
  uint32_t offered_modes;      /* Bit (1 << mode) per mode NavigationInfo.type lists;
                                * every mode for ANY or no NavigationInfo. */
  float speed;
  float avatar_size[3];        /* Collision radius, eye height, step height. */
  float visibility_limit;      /* 0: unlimited. */
  float near_distance, far_distance; /* Bound viewpoint's; -1 when not authored. */
  int32_t bound_viewpoint;     /* Index into the viewpoint list, or -1. */
} x3d_navigation_data;
X3D_C_API x3d_status x3d_session_navigation(const x3d_session *session, x3d_navigation_data *out);

typedef struct x3d_viewpoint_data {
  const x3d_node *node;        /* Valid until the session is destroyed. */
  const char *description;     /* Valid until the next viewpoint call. */
  x3d_string type;             /* "Viewpoint", "OrthoViewpoint" or "GeoViewpoint";
                                * valid until the next viewpoint call. */
  uint8_t bound;
} x3d_viewpoint_data;
/* The scene's viewpoints in document order (the browser viewpoint list). */
X3D_C_API x3d_status x3d_session_viewpoint_count(x3d_session *session, size_t *out);
X3D_C_API x3d_status x3d_session_viewpoint(x3d_session *session, size_t index,
                                          x3d_viewpoint_data *out);
/* Queue set_bind TRUE on viewpoint `index` for the next tick. */
X3D_C_API x3d_status x3d_session_bind_viewpoint(x3d_session *session, size_t index);

typedef struct x3d_pointer_target {
  uint8_t hit;
  float point[3];              /* World hit point. */
  uint8_t sensor;              /* A press would activate a pointing-device sensor. */
  uint8_t anchor;              /* A press would follow an Anchor. */
  const char *description;     /* The Anchor's description, valid until the next call. */
} x3d_pointer_target;
/* What is under the current pointer, for cursor feedback. Leaves pointer,
 * hover and grab state untouched. */
X3D_C_API x3d_status x3d_session_pointer_target(x3d_session *session, x3d_pointer_target *out);

#ifdef __cplusplus
}
#endif
#endif
