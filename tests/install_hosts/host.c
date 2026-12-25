/* A C host. Prints what world.x3d shows at one second, to compare with
 * expected.txt. It links nothing: it opens the library named by its second
 * argument and looks every call up, as a plugin or an FFI host does. */
#include <x3d/x3d_c.h>

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CALLS(X)                                                                       \
  X(x3d_get_build_info) X(x3d_last_error) X(x3d_resource_reply_data)                   \
  X(x3d_doc_load_memory) X(x3d_doc_free) X(x3d_session_create) X(x3d_session_destroy)  \
  X(x3d_session_tick) X(x3d_session_snapshot) X(x3d_delta_free)                        \
  X(x3d_session_item_order) X(x3d_session_item_transform) X(x3d_session_item_mesh)     \
  X(x3d_mesh_view) X(x3d_mesh_free)
#define DECLARE(name) static __typeof__(&name) p_##name;
CALLS(DECLARE)
#define CALL(name) (*p_##name)

static int open_library(const char *path) {
  void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!library) {
    fprintf(stderr, "%s\n", dlerror());
    return 0;
  }
#define LOOK_UP(name)                                              \
  *(void **)&p_##name = dlsym(library, #name);                     \
  if (!p_##name) {                                                 \
    fprintf(stderr, "%s is not exported\n", #name);                \
    return 0;                                                      \
  }
  CALLS(LOOK_UP)
  return 1;
}

static char *read_file(const char *path, size_t *size) {
  FILE *file = fopen(path, "rb");
  char *data = NULL;
  long length;
  if (!file) return NULL;
  if (!fseek(file, 0, SEEK_END) && (length = ftell(file)) >= 0 && !fseek(file, 0, SEEK_SET) &&
      (data = malloc((size_t)length + 1)) != NULL)
    *size = fread(data, 1, (size_t)length, file);
  fclose(file);
  return data;
}

/* `user` is the world's directory, with a slash. */
static x3d_resource_status serve(void *user, const char *url, x3d_resource_kind kind,
                                 x3d_resource_reply *reply) {
  const char *name = strrchr(url, '/');
  char path[4096];
  char *data;
  size_t size = 0;
  x3d_status status;
  if (kind != X3D_RESOURCE_KIND_INLINE) return X3D_RESOURCE_STATUS_FAILED;
  snprintf(path, sizeof path, "%s%s", (const char *)user, name ? name + 1 : url);
  data = read_file(path, &size);
  if (!data) return X3D_RESOURCE_STATUS_FAILED;
  status = CALL(x3d_resource_reply_data)(reply, (const uint8_t *)data, size);
  free(data);
  return status == X3D_OK ? X3D_RESOURCE_STATUS_READY : X3D_RESOURCE_STATUS_FAILED;
}

#define TRY(call)                                                             \
  do {                                                                        \
    if ((call) != X3D_OK) {                                                   \
      fprintf(stderr, "%s: %s\n", #call, CALL(x3d_last_error)());             \
      return 1;                                                               \
    }                                                                         \
  } while (0)

int main(int argc, char **argv) {
  char directory[4096];
  char *world;
  size_t size = 0, count = 0, i;
  uint32_t ids[16];
  x3d_build_info info;
  x3d_load_options load;
  x3d_session_options options;
  x3d_doc *doc = NULL;
  x3d_session *session = NULL;
  x3d_delta *delta = NULL;

  if (argc != 3 || !open_library(argv[2])) return 2;
  snprintf(directory, sizeof directory, "%s/", argv[1]);
  snprintf(directory + strlen(directory), sizeof directory - strlen(directory), "world.x3d");
  world = read_file(directory, &size);
  if (!world) return 2;
  directory[strlen(argv[1]) + 1] = '\0';

  TRY(CALL(x3d_get_build_info)(&info, sizeof info));
  printf("abi %u.%u\n", (unsigned)info.abi_major, (unsigned)info.abi_minor);

  memset(&load, 0, sizeof load);
  load.struct_size = sizeof load;
  load.resource_handler = serve;
  load.resource_user = directory;
  TRY(CALL(x3d_doc_load_memory)((const uint8_t *)world, size, &load, &doc));
  free(world);
  memset(&options, 0, sizeof options);
  options.struct_size = sizeof options;
  options.scripts = 1;
  TRY(CALL(x3d_session_create)(&doc, &options, &session));
  TRY(CALL(x3d_session_tick)(session, 0));
  TRY(CALL(x3d_session_tick)(session, 1));
  TRY(CALL(x3d_session_snapshot)(session, X3D_VIEW_NONE, &delta));
  CALL(x3d_delta_free)(delta);
  TRY(CALL(x3d_session_item_order)(session, ids, sizeof ids / sizeof ids[0], &count));
  for (i = 0; i < count && i < sizeof ids / sizeof ids[0]; ++i) {
    float at[16];
    x3d_mesh *mesh = NULL;
    x3d_mesh_data data;
    TRY(CALL(x3d_session_item_transform)(session, ids[i], at));
    TRY(CALL(x3d_session_item_mesh)(session, ids[i], &mesh));
    TRY(CALL(x3d_mesh_view)(mesh, &data, sizeof data));
    printf("%u vertices at %.2f %.2f %.2f\n", (unsigned)data.vertex_count, at[12], at[13], at[14]);
    CALL(x3d_mesh_free)(mesh);
  }
  TRY(CALL(x3d_session_destroy)(session));

  if (CALL(x3d_doc_load_memory)((const uint8_t *)"<X3D", 4, NULL, &doc) == X3D_ERR_PARSE &&
      CALL(x3d_last_error)()[0])
    puts("broken world refused");
  CALL(x3d_doc_free)(doc);
  return 0;
}
