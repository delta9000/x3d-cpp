#ifndef X3D_C_API_TEST_H
#define X3D_C_API_TEST_H

#include "x3d/x3d_c.h"

#include <string.h>

/* x3d_doc_load_memory over text, with the options most tests vary. */
static inline x3d_status x3d_test_load(const char *text, size_t size, x3d_encoding encoding,
                                       const char *base_dir, x3d_resource_handler handler,
                                       void *user, x3d_doc **out) {
    x3d_load_options options;
    memset(&options, 0, sizeof options);
    options.struct_size = sizeof options;
    options.encoding = encoding;
    options.base_dir = base_dir;
    options.resource_handler = handler;
    options.resource_user = user;
    return x3d_doc_load_memory((const uint8_t *)text, size, &options, out);
}

static inline x3d_status x3d_test_load_with(const char *text, size_t size,
                                            const x3d_load_options *options, x3d_doc **out) {
    return x3d_doc_load_memory((const uint8_t *)text, size, options, out);
}

/* All zero if the call fails. */
static inline x3d_build_info x3d_test_build(void) {
    x3d_build_info info;
    (void)x3d_get_build_info(&info, sizeof info);
    return info;
}

/* A resource handler's answer: READY with the bytes, FAILED when they are refused. */
static inline x3d_resource_status x3d_test_reply(x3d_resource_reply *reply, const void *data,
                                                 size_t size) {
    return x3d_resource_reply_data(reply, (const uint8_t *)data, size) == X3D_OK
        ? X3D_RESOURCE_STATUS_READY : X3D_RESOURCE_STATUS_FAILED;
}

#ifdef __cplusplus
extern "C" {
#endif
int x3d_c_test_document(void);
int x3d_c_test_tiles(void);
int x3d_c_test_values(void);
int x3d_c_test_runtime(void);
int x3d_c_test_retirement(void);
int x3d_c_test_render_feed(void);
#ifdef __cplusplus
}
#endif

#endif
