/* A Node-API addon over the installed C library: what host.mjs needs, no more.
 * load(source, resolver) -> { tick(seconds), items(), close() }, where
 * resolver(url) returns an Inline's bytes as a Buffer or null. */
#define NAPI_VERSION 8
#include <node_api.h>
#include <x3d/x3d_c.h>

#include <stdlib.h>
#include <string.h>

typedef struct {
  napi_env env;
  napi_ref resolver;
  x3d_session *session;
} world;

static napi_value fail(napi_env env) {
  bool pending = false;
  napi_is_exception_pending(env, &pending);
  if (!pending) napi_throw_error(env, NULL, x3d_last_error());
  return NULL;
}

/* Runs inside the load or the tick that needs the bytes, on the calling thread. */
static x3d_resource_status serve(void *user, const char *url, x3d_resource_kind kind,
                                 x3d_resource_reply *reply) {
  world *w = user;
  napi_value resolver, receiver, argument, result;
  bool is_buffer = false;
  void *data;
  size_t size;
  if (kind != X3D_RESOURCE_KIND_INLINE ||
      napi_get_reference_value(w->env, w->resolver, &resolver) != napi_ok ||
      napi_get_undefined(w->env, &receiver) != napi_ok ||
      napi_create_string_utf8(w->env, url, NAPI_AUTO_LENGTH, &argument) != napi_ok ||
      napi_call_function(w->env, receiver, resolver, 1, &argument, &result) != napi_ok ||
      napi_is_buffer(w->env, result, &is_buffer) != napi_ok || !is_buffer ||
      napi_get_buffer_info(w->env, result, &data, &size) != napi_ok ||
      x3d_resource_reply_data(reply, data, size) != X3D_OK)
    return X3D_RESOURCE_STATUS_FAILED;
  return X3D_RESOURCE_STATUS_READY;
}

static void close_world(world *w) {
  x3d_session_destroy(w->session);
  w->session = NULL;
  if (w->resolver) napi_delete_reference(w->env, w->resolver);
  w->resolver = NULL;
}
static void finalize(napi_env env, void *data, void *hint) {
  (void)env, (void)hint;
  close_world(data);
  free(data);
}

static world *receiver(napi_env env, napi_callback_info info, size_t *count, napi_value *arguments) {
  napi_value self;
  void *w = NULL;
  napi_get_cb_info(env, info, count, arguments, &self, NULL);
  napi_unwrap(env, self, &w);
  return w;
}

static napi_value tick(napi_env env, napi_callback_info info) {
  napi_value argument;
  size_t count = 1;
  double seconds = 0;
  world *w = receiver(env, info, &count, &argument);
  if (!w || napi_get_value_double(env, argument, &seconds) != napi_ok ||
      x3d_session_tick(w->session, seconds) != X3D_OK)
    return fail(env);
  return NULL;
}

/* [{ vertices, transform: [16 numbers] }, ...] in drawing order. */
static napi_value items(napi_env env, napi_callback_info info) {
  size_t none = 0, count = 0, i, k;
  uint32_t ids[16];
  x3d_delta *delta = NULL;
  napi_value list;
  world *w = receiver(env, info, &none, NULL);
  if (!w || x3d_session_snapshot(w->session, X3D_VIEW_NONE, &delta) != X3D_OK) return fail(env);
  x3d_delta_free(delta);
  if (x3d_session_item_order(w->session, ids, sizeof ids / sizeof ids[0], &count) != X3D_OK)
    return fail(env);
  napi_create_array(env, &list);
  for (i = 0; i < count && i < sizeof ids / sizeof ids[0]; ++i) {
    float at[16];
    x3d_mesh *mesh = NULL;
    x3d_mesh_data data;
    x3d_status status;
    napi_value item, transform, number;
    if (x3d_session_item_transform(w->session, ids[i], at) != X3D_OK ||
        x3d_session_item_mesh(w->session, ids[i], &mesh) != X3D_OK)
      return fail(env);
    status = x3d_mesh_view(mesh, &data, sizeof data);
    if (status != X3D_OK) fail(env);
    x3d_mesh_free(mesh);
    if (status != X3D_OK) return NULL;
    napi_create_object(env, &item);
    napi_create_array(env, &transform);
    for (k = 0; k < 16; ++k) {
      napi_create_double(env, at[k], &number);
      napi_set_element(env, transform, (uint32_t)k, number);
    }
    napi_create_double(env, (double)data.vertex_count, &number);
    napi_set_named_property(env, item, "vertices", number);
    napi_set_named_property(env, item, "transform", transform);
    napi_set_element(env, list, (uint32_t)i, item);
  }
  return list;
}

static napi_value close_call(napi_env env, napi_callback_info info) {
  size_t none = 0;
  world *w = receiver(env, info, &none, NULL);
  if (w) close_world(w);
  return NULL;
}

static napi_value load(napi_env env, napi_callback_info info) {
  napi_value arguments[2], object;
  size_t count = 2, size = 0;
  void *data = NULL;
  x3d_load_options options;
  x3d_session_options running;
  x3d_doc *doc = NULL;
  const napi_property_descriptor methods[] = {
      {"tick", NULL, tick, NULL, NULL, NULL, napi_default, NULL},
      {"items", NULL, items, NULL, NULL, NULL, napi_default, NULL},
      {"close", NULL, close_call, NULL, NULL, NULL, napi_default, NULL}};
  world *w = calloc(1, sizeof *w);
  if (!w) return NULL;
  w->env = env;
  /* From napi_wrap on, the object frees `w`. */
  if (napi_get_cb_info(env, info, &count, arguments, NULL, NULL) != napi_ok ||
      napi_get_buffer_info(env, arguments[0], &data, &size) != napi_ok ||
      napi_create_object(env, &object) != napi_ok ||
      napi_wrap(env, object, w, finalize, NULL, NULL) != napi_ok) {
    free(w);
    napi_throw_type_error(env, NULL, "expected a Buffer and a function");
    return NULL;
  }
  napi_define_properties(env, object, sizeof methods / sizeof methods[0], methods);
  napi_create_reference(env, arguments[1], 1, &w->resolver);

  memset(&options, 0, sizeof options);
  options.struct_size = sizeof options;
  options.resource_handler = serve;
  options.resource_user = w;
  memset(&running, 0, sizeof running);
  running.struct_size = sizeof running;
  running.scripts = 1;
  if (x3d_doc_load_memory(data, size, &options, &doc) != X3D_OK) return fail(env);
  if (x3d_session_create(&doc, &running, &w->session) != X3D_OK) {
    fail(env); /* x3d_last_error, before the document is freed */
    x3d_doc_free(doc);
    return NULL;
  }
  return object;
}

static napi_value init(napi_env env, napi_value exports) {
  x3d_build_info info;
  napi_value function, number;
  if (x3d_get_build_info(&info, sizeof info) != X3D_OK) return fail(env);
  napi_create_function(env, "load", NAPI_AUTO_LENGTH, load, NULL, &function);
  napi_set_named_property(env, exports, "load", function);
  napi_create_uint32(env, info.abi_major, &number);
  napi_set_named_property(env, exports, "abiMajor", number);
  napi_create_uint32(env, info.abi_minor, &number);
  napi_set_named_property(env, exports, "abiMinor", number);
  return exports;
}
NAPI_MODULE(x3d_install_host, init)
