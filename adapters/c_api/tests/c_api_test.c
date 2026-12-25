#include "c_api_test.h"

#include <x3d/x3d_c.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK_C(condition) do {                                                 \
    if (!(condition)) {                                                         \
        fprintf(stderr, "%s:%d: %s [%s]\n", __FILE__, __LINE__, #condition,       \
                x3d_last_error());                                              \
        return __LINE__;                                                        \
    }                                                                           \
} while (0)
#define OK(call) CHECK_C((call) == X3D_OK)

static x3d_status load_xml(const char *scene, x3d_doc **doc)
{
    return x3d_test_load(scene, strlen(scene), X3D_ENCODING_XML, NULL, NULL, NULL, doc);
}

int x3d_c_test_document(void)
{
    static const char source[] =
        "<X3D profile='Full' version='3.3'><Scene>"
        "<EnvironmentLight/><Mystery/>"
        "<Material DEF='Mat' transparency='2'/>"
        "<Inline url='&quot;missing-c-api-scene.x3d&quot;'/>"
        "<ProtoInstance name='Missing'/>"
        "<TimeSensor DEF='Timer'/>"
        "<Inline DEF='Deferred' load='false'/>"
        "<IMPORT inlineDEF='Deferred' importedDEF='Remote' AS='Pending'/>"
        "<ROUTE fromNode='Pending' fromField='value_changed' toNode='Timer' toField='enabled'/>"
        "<ROUTE fromNode='Timer' fromField='fraction_changed'"
        " toNode='Timer' toField='enabled'/>"
        "<ROUTE fromNode='Missing' fromField='fraction_changed'"
        " toNode='Timer' toField='enabled'/>"
        "</Scene></X3D>";
    x3d_doc *doc = NULL;
    x3d_diagnostics *diagnostics = NULL;
    x3d_buffer buffer;
    size_t count, index;
    unsigned int categories = 0;
    const char *const messages[] = {
        "transparency", "Missing", "missing-c-api-scene.x3d", "Mystery", "EnvironmentLight"
    };
    int missing_def = 0, mismatched_route = 0;
    x3d_encoding encoding;

    CHECK_C(x3d_abi_version() == X3D_C_API_VERSION);
    CHECK_C(x3d_abi_minor() == X3D_C_API_MINOR);
    CHECK_C(x3d_doc_load_file(X3D_C_TEST_FIXTURES "/no-such-file.x3d", NULL, &doc) == X3D_ERR_IO);
    CHECK_C(doc == NULL && x3d_last_error()[0] != '\0');
    CHECK_C(x3d_test_load("nonsense", 8, X3D_ENCODING_AUTO, NULL, NULL, NULL, &doc) == X3D_ERR_PARSE);
    CHECK_C(x3d_test_load(source, SIZE_MAX, X3D_ENCODING_XML, NULL, NULL, NULL, &doc) == X3D_ERR_LIMIT);
    CHECK_C(x3d_test_load(source, sizeof source - 1, UINT32_MAX, NULL, NULL, NULL, &doc) == X3D_ERR_ARGUMENT);
    CHECK_C(x3d_doc_validate(NULL, &diagnostics) == X3D_ERR_ARGUMENT);
    count = 123;
    CHECK_C(x3d_diagnostics_count(NULL, &count) == X3D_ERR_ARGUMENT && count == 0);
    OK(load_xml(source, &doc));
    CHECK_C(x3d_last_error()[0] == '\0');
    CHECK_C(x3d_session_create(&doc, NULL, NULL) == X3D_ERR_ARGUMENT && doc != NULL);
    CHECK_C(x3d_doc_write(doc, X3D_ENCODING_AUTO, &buffer) == X3D_ERR_ARGUMENT);
    CHECK_C(buffer.data == NULL && buffer.size == 0);
    OK(x3d_doc_validate(doc, &diagnostics));
    x3d_doc_free(doc);
    OK(x3d_diagnostics_count(diagnostics, &count));
    for (index = 0; index < count; ++index) {
        x3d_diagnostic entry;
        OK(x3d_diagnostics_at(diagnostics, index, &entry, sizeof entry));
        CHECK_C(entry.message != NULL && entry.message[0] != '\0');
        CHECK_C(entry.category >= X3D_DIAGNOSTIC_CATEGORY_RANGE && entry.category <= X3D_DIAGNOSTIC_CATEGORY_ROUTE);
        categories |= 1u << (entry.category - 1);
        if (entry.category == X3D_DIAGNOSTIC_CATEGORY_ROUTE) {
            CHECK_C(entry.severity == X3D_DIAGNOSTIC_SEVERITY_ERROR);
            if (strstr(entry.message, "ROUTE Missing.fraction_changed TO Timer.enabled"))
                ++missing_def;
            else if (strstr(entry.message, "type mismatch"))
                ++mismatched_route;
            else
                CHECK_C(0 && "unexpected ROUTE diagnostic");
        } else {
            CHECK_C(strstr(entry.message, messages[entry.category - 1]) != NULL);
        }
        CHECK_C(entry.severity == (entry.category >= X3D_DIAGNOSTIC_CATEGORY_VERSION
                                   ? X3D_DIAGNOSTIC_SEVERITY_ERROR : X3D_DIAGNOSTIC_SEVERITY_WARNING));
    }
    CHECK_C(categories == 0x3fu && missing_def == 1 && mismatched_route == 1);
    {
        x3d_diagnostic entry;
        CHECK_C(x3d_diagnostics_at(diagnostics, count, &entry, sizeof entry) == X3D_ERR_NOT_FOUND);
        CHECK_C(entry.message == NULL);
        CHECK_C(x3d_diagnostics_at(diagnostics, 0, NULL, sizeof(x3d_diagnostic)) == X3D_ERR_ARGUMENT);
    }
    x3d_diagnostics_free(diagnostics);

    OK(x3d_doc_load_file(X3D_C_TEST_FIXTURES "/child.x3d", NULL, &doc));
    for (encoding = X3D_ENCODING_XML; encoding <= X3D_ENCODING_JSON; ++encoding) {
        x3d_doc *converted = NULL;
        x3d_session *session = NULL;
        const x3d_node *node = NULL;
        const char *text;
        OK(x3d_doc_write(doc, encoding, &buffer));
        text = (const char *)buffer.data;
        CHECK_C(buffer.size == strlen(text));
        /* Check the requested wire encoding independently of the reader. */
        CHECK_C(encoding == X3D_ENCODING_XML ? text[0] == '<' :
                encoding == X3D_ENCODING_CLASSIC ? strncmp(text, "#X3D", 4) == 0 :
                text[0] == '{');
        OK(x3d_test_load(text, buffer.size, encoding, NULL, NULL, NULL, &converted));
        x3d_buffer_free(&buffer);
        CHECK_C(buffer.data == NULL && buffer.size == 0);
        OK(x3d_session_create(&converted, NULL, &session));
        CHECK_C(converted == NULL);
        OK(x3d_session_find_def(session, "Target", &node));
        OK(x3d_session_destroy(session));
    }
    x3d_doc_free(doc);
    return 0;
}

#define FIELD_PAIRS(X)                                                          \
    X(Bool, BOOL, booleans, 1) X(Int32, INT32, ints, 1)                          \
    X(Float, FLOAT, floats, 1) X(Double, DOUBLE, doubles, 1)                     \
    X(Time, TIME, doubles, 1) X(String, STRING, strings, 1)                      \
    X(Vec2f, VEC2F, floats, 2) X(Vec3f, VEC3F, floats, 3)                         \
    X(Vec4f, VEC4F, floats, 4) X(Vec2d, VEC2D, doubles, 2)                        \
    X(Vec3d, VEC3D, doubles, 3) X(Vec4d, VEC4D, doubles, 4)                       \
    X(Color, COLOR, floats, 3) X(ColorRGBA, COLORRGBA, floats, 4)                 \
    X(Rotation, ROTATION, floats, 4) X(Quaternion, QUATERNION, doubles, 4)       \
    X(Matrix3f, MATRIX3F, floats, 9) X(Matrix4f, MATRIX4F, floats, 16)            \
    X(Matrix3d, MATRIX3D, doubles, 9) X(Matrix4d, MATRIX4D, doubles, 16)

int x3d_c_test_values(void)
{
#define DECLARE_FIELDS(name, tag, data, width)                                   \
    "<field name='s" #name "' type='SF" #name "' accessType='inputOutput'/>"      \
    "<field name='m" #name "' type='MF" #name "' accessType='inputOutput'/>"
    static const char source[] =
        "<X3D profile='Full' version='4.1'><Scene><Script DEF='Fields'>"
        FIELD_PAIRS(DECLARE_FIELDS)
        "</Script></Scene></X3D>";
#undef DECLARE_FIELDS
    uint8_t booleans[2] = {1, 0};
    int32_t ints[2] = {INT32_MIN, INT32_MAX};
    float floats[32];
    double doubles[32];
    char embedded[] = {'a', '\0', 'b'};
    x3d_string strings[2] = {{embedded, sizeof embedded}, {NULL, 0}};
    x3d_doc *doc = NULL;
    x3d_session *session = NULL;
    const x3d_node *node = NULL;
    size_t i;
#define CASES(name, tag, data, width)                                           \
    {"s" #name, {X3D_SF##tag, 1, data}, width * sizeof((data)[0])},               \
    {"m" #name, {X3D_MF##tag, 2, data}, width * 2 * sizeof((data)[0])},
    const struct {
        const char *field;
        x3d_value input;
        size_t bytes;
    } cases[] = { FIELD_PAIRS(CASES) };
#undef CASES

    for (i = 0; i < 32; ++i) {
        floats[i] = (float)i / 64.0f;
        doubles[i] = 1.0 + (double)i / 32.0;
    }
    OK(load_xml(source, &doc));
    OK(x3d_session_create(&doc, NULL, &session));
    OK(x3d_session_find_def(session, "Fields", &node));
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        OK(x3d_session_set_field(session, node, cases[i].field, &cases[i].input));
    embedded[0] = 'z';
    OK(x3d_session_tick(session, 0));
    embedded[0] = 'a';
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        x3d_field_value *stored = NULL;
        x3d_value view;
        OK(x3d_session_get_field(session, node, cases[i].field, &stored));
        OK(x3d_field_value_view(stored, &view));
        CHECK_C(view.type == cases[i].input.type && view.count == cases[i].input.count);
        if (view.type == X3D_SFSTRING || view.type == X3D_MFSTRING) {
            const x3d_string *text = view.data;
            CHECK_C(text[0].size == sizeof embedded);
            CHECK_C(memcmp(text[0].data, embedded, sizeof embedded) == 0);
            if (view.count == 2)
                CHECK_C(text[1].size == 0);
        } else {
            CHECK_C(memcmp(view.data, cases[i].input.data, cases[i].bytes) == 0);
        }
        x3d_field_value_free(stored);
    }
    {
        const x3d_value bad_count = {X3D_SFVEC2F, 2, floats};
        const x3d_string null_string = {NULL, 1}, long_string = {"x", SIZE_MAX};
        const x3d_value null_text = {X3D_SFSTRING, 1, &null_string};
        const x3d_value long_text = {X3D_SFSTRING, 1, &long_string};
        const x3d_value misaligned = {X3D_SFVEC4D, 1, (const char *)doubles + 1};
        const x3d_value empty = {X3D_MFVEC4D, 0, NULL};
        const x3d_value too_large = {X3D_MFVEC4D, SIZE_MAX, doubles};
        x3d_field_value *stored = NULL;
        x3d_value view;
        CHECK_C(x3d_session_set_field(session, node, "sVec2f", &bad_count) == X3D_ERR_ARGUMENT);
        CHECK_C(x3d_session_set_field(session, node, "sString", &null_text) == X3D_ERR_ARGUMENT);
        CHECK_C(x3d_session_set_field(session, node, "sString", &long_text) == X3D_ERR_LIMIT);
        CHECK_C(x3d_session_set_field(session, node, "sVec4d", &misaligned) == X3D_ERR_ARGUMENT);
        CHECK_C(x3d_session_set_field(session, node, "mVec4d", &too_large) == X3D_ERR_LIMIT);
        OK(x3d_session_set_field(session, node, "mVec4d", &empty));
        OK(x3d_session_tick(session, 1));
        OK(x3d_session_get_field(session, node, "mVec4d", &stored));
        OK(x3d_session_destroy(session));
        OK(x3d_field_value_view(stored, &view));
        CHECK_C(view.count == 0 && view.type == X3D_MFVEC4D);
        x3d_field_value_free(stored);
    }
    return 0;
}

static void count_listener(void *user, const x3d_node *node, const char *field,
                           const x3d_value *value)
{
    int *count = user;
    (void)node;
    (void)field;
    (void)value;
    ++*count;
}

struct callback_state {
    x3d_session *session;
    x3d_listener_id id;
    int calls;
    int failure;
    x3d_listener_id cancel, late;
    int late_calls;
};

static void on_translation(void *user, const x3d_node *node, const char *field,
                           const x3d_value *value)
{
    struct callback_state *state = user;
    x3d_field_value *other = NULL;
    x3d_value view;
    x3d_delta *delta = NULL;
    const float *translation = value->data;
    const float scale[] = {2, 3, 4};
    const x3d_value scale_input = {X3D_SFVEC3F, 1, scale};

    ++state->calls;
    if (strcmp(field, "translation") != 0 || value->type != X3D_SFVEC3F || value->count != 1 ||
        x3d_session_destroy(state->session) != X3D_ERR_BUSY ||
        x3d_session_tick(state->session, 1) != X3D_ERR_BUSY ||
        x3d_session_snapshot(state->session, X3D_VIEW_NONE, &delta) != X3D_ERR_BUSY ||
        x3d_session_delta(state->session, X3D_VIEW_NONE, &delta) != X3D_ERR_BUSY ||
        x3d_session_get_field(state->session, node, "scale", &other) != X3D_OK ||
        x3d_field_value_view(other, &view) != X3D_OK ||
        ((const float *)view.data)[0] != 1 ||
        translation[0] != 5 || translation[1] != 6 || translation[2] != 7 ||
        x3d_session_post_event(state->session, node, "scale", &scale_input) != X3D_OK ||
        x3d_session_remove_field_listener(state->session, state->cancel) != X3D_OK ||
        x3d_session_add_field_listener(state->session, node, field, count_listener,
                                       &state->late_calls, &state->late) != X3D_OK ||
        x3d_session_remove_field_listener(state->session, state->id) != X3D_OK)
        state->failure = 1;
    x3d_field_value_free(other);
    x3d_delta_free(delta);
}

int x3d_c_test_runtime(void)
{
    static const char source[] =
        "<X3D profile='Immersive' version='4.0'><Scene>"
        "<Transform DEF='Root'><Shape DEF='Shape'><Appearance DEF='App'>"
        "<Material DEF='Mat'/></Appearance><Box DEF='Box'/></Shape></Transform>"
        "<PixelTexture DEF='Texture'/><FontStyle DEF='Font' justify='&quot;END&quot; &quot;MIDDLE&quot;'/>"
        "<PositionInterpolator DEF='Interpolator' key='0 1' keyValue='0 0 0 20 0 0'/>"
        "<ROUTE fromNode='Interpolator' fromField='value_changed' "
        "toNode='Root' toField='set_translation'/>"
        "</Scene></X3D>";
    x3d_doc *doc = NULL;
    x3d_session *session = NULL;
    const x3d_node *root = NULL, *material = NULL, *interpolator = NULL, *node = NULL;
    x3d_field_value *stored = NULL;
    x3d_value view;
    x3d_delta *snapshot = NULL, *delta = NULL;
    x3d_mesh *mesh = NULL;
    x3d_render_changes changes;
    x3d_mesh_data vertices;
    size_t count;
    uint32_t item;
    float world[16];
    float translation[] = {5, 6, 7};
    const float red[] = {1, 0, 0}, fraction = 0.5f;
    const uint8_t invalid_boolean = 2;
    const x3d_string opaque = {"OPAQUE", 6};
    const x3d_value translate = {X3D_SFVEC3F, 1, translation};
    const x3d_value color = {X3D_SFCOLOR, 1, red};
    const x3d_value none = {X3D_SFVEC3F, 1, NULL};
    const x3d_value input = {X3D_SFFLOAT, 1, &fraction};
    const x3d_value bad_bool = {X3D_SFBOOL, 1, &invalid_boolean};
    const x3d_value token_as_string = {X3D_SFSTRING, 1, &opaque};
    struct callback_state callback;
    int second_calls = 0, output_calls = 0, cancelled_calls = 0;
    x3d_listener_id second, output_id;

    CHECK_C(x3d_session_tick(NULL, 0) == X3D_ERR_ARGUMENT);
    CHECK_C(x3d_session_find_def(NULL, "Root", &root) == X3D_ERR_ARGUMENT);
    OK(x3d_session_destroy(NULL));
    OK(load_xml(source, &doc));
    OK(x3d_session_create(&doc, NULL, &session));
    CHECK_C(doc == NULL);
    OK(x3d_session_find_def(session, "Root", &root));
    OK(x3d_session_find_def(session, "Root", &node));
    CHECK_C(root == node);
    OK(x3d_session_find_def(session, "Mat", &material));
    OK(x3d_session_find_def(session, "Interpolator", &interpolator));
    CHECK_C(x3d_session_find_def(session, "Missing", &node) == X3D_ERR_NOT_FOUND && node == NULL);
    CHECK_C(x3d_session_get_field(session, NULL, "translation", &stored) == X3D_ERR_ARGUMENT);
    CHECK_C(x3d_session_get_field(session, root, "missing", &stored) == X3D_ERR_NOT_FOUND);
    CHECK_C(x3d_session_get_field(session, root, "children", &stored) == X3D_ERR_UNSUPPORTED);
    CHECK_C(x3d_session_get_field(session, interpolator, "set_fraction", &stored) == X3D_ERR_NOT_READABLE);
    CHECK_C(x3d_session_set_field(session, root, "translation", &input) == X3D_ERR_TYPE);
    CHECK_C(x3d_session_set_field(session, root, "translation", &none) == X3D_ERR_ARGUMENT);
    CHECK_C(x3d_session_set_field(session, root, "visible", &bad_bool) == X3D_ERR_ARGUMENT);
    CHECK_C(x3d_session_set_field(session, interpolator, "set_fraction", &input) == X3D_ERR_NOT_WRITABLE);
    CHECK_C(x3d_session_post_event(session, interpolator, "value_changed", &translate) == X3D_ERR_NOT_WRITABLE);
    OK(x3d_session_find_def(session, "Box", &node));
    CHECK_C(x3d_session_post_event(session, node, "size", &translate) == X3D_ERR_NOT_WRITABLE);
    OK(x3d_session_find_def(session, "App", &node));
    OK(x3d_session_get_field(session, node, "alphaMode", &stored));
    OK(x3d_field_value_view(stored, &view));
    CHECK_C(view.type == X3D_SFENUM && view.count == 1);
    CHECK_C(((const x3d_string *)view.data)->size == 4 &&
            memcmp(((const x3d_string *)view.data)->data, "AUTO", 4) == 0);
    CHECK_C(x3d_session_set_field(session, node, "alphaMode", &token_as_string) == X3D_ERR_TYPE);
    x3d_field_value_free(stored);
    OK(x3d_session_find_def(session, "Font", &node));
    OK(x3d_session_get_field(session, node, "justify", &stored));
    OK(x3d_field_value_view(stored, &view));
    CHECK_C(view.type == X3D_MFENUM && view.count == 2);
    {
        const x3d_string *tokens = view.data;
        CHECK_C(tokens[0].size == 3 && memcmp(tokens[0].data, "END", 3) == 0);
        CHECK_C(tokens[1].size == 6 && memcmp(tokens[1].data, "MIDDLE", 6) == 0);
    }
    x3d_field_value_free(stored);
    OK(x3d_session_find_def(session, "Shape", &node));
    CHECK_C(x3d_session_get_field(session, node, "geometry", &stored) == X3D_ERR_UNSUPPORTED);
    OK(x3d_session_find_def(session, "Texture", &node));
    /* Image values cross the field calls as x3d_image (minor 6). */
    OK(x3d_session_get_field(session, node, "image", &stored));
    OK(x3d_field_value_view(stored, &view));
    CHECK_C(view.type == X3D_SFIMAGE && view.count == 1);
    CHECK_C(((const x3d_image *)view.data)->width == 0);
    x3d_field_value_free(stored);
    CHECK_C(x3d_session_post_event(session, node, "image", &input) == X3D_ERR_TYPE);
    CHECK_C(x3d_session_add_field_listener(session, root, "translation", NULL, NULL, &second) ==
            X3D_ERR_ARGUMENT);
    OK(x3d_session_item_count(session, &count));
    CHECK_C(count == 0);
    OK(x3d_session_snapshot(session, X3D_VIEW_NONE, &snapshot));
    OK(x3d_delta_view(snapshot, &changes, sizeof changes));
    CHECK_C(changes.added.count == 1);
    item = changes.added.data[0];
    OK(x3d_session_item_count(session, &count));
    CHECK_C(count == 1);
    CHECK_C(x3d_session_item_mesh(session, UINT32_MAX, &mesh) == X3D_ERR_NOT_FOUND);
    OK(x3d_session_item_mesh(session, item, &mesh));
    OK(x3d_mesh_view(mesh, &vertices, sizeof vertices));
    CHECK_C(vertices.topology == X3D_TOPOLOGY_TRIANGLES && vertices.ccw && vertices.solid &&
            vertices.vertex_count == 36 && vertices.index_count == 36 && vertices.positions && vertices.normals &&
            vertices.indices[0] < vertices.vertex_count);
    OK(x3d_session_item_transform(session, item, world));
    CHECK_C(world[12] == 0 && world[15] == 1);

    callback = (struct callback_state){.session = session};
    CHECK_C(x3d_session_add_field_listener(session, interpolator, "set_fraction", count_listener,
                                           NULL, &second) == X3D_ERR_NOT_READABLE);
    OK(x3d_session_add_field_listener(session, root, "translation",
                                     on_translation, &callback, &callback.id));
    OK(x3d_session_add_field_listener(session, root, "translation", count_listener,
                                     &second_calls, &second));
    OK(x3d_session_add_field_listener(session, root, "translation", count_listener,
                                     &cancelled_calls, &callback.cancel));
    OK(x3d_session_add_field_listener(session, interpolator, "value_changed", count_listener,
                                     &output_calls, &output_id));
    OK(x3d_session_set_field(session, root, "translation", &translate));
    OK(x3d_session_set_field(session, material, "diffuseColor", &color));
    translation[0] = -1;
    OK(x3d_session_get_field(session, root, "translation", &stored));
    OK(x3d_field_value_view(stored, &view));
    CHECK_C(((const float *)view.data)[0] == 0);
    CHECK_C(x3d_session_tick(session, NAN) == X3D_ERR_ARGUMENT);
    OK(x3d_session_tick(session, 1));
    CHECK_C(callback.calls == 1 && second_calls == 1 && callback.failure == 0);
    CHECK_C(cancelled_calls == 0 && callback.late_calls == 0);
    CHECK_C(x3d_last_error()[0] == '\0');
    CHECK_C(((const float *)view.data)[0] == 0);
    x3d_field_value_free(stored);
    OK(x3d_session_delta(session, X3D_VIEW_NONE, &delta));
    OK(x3d_delta_view(delta, &changes, sizeof changes));
    OK(x3d_session_get_field(session, material, "diffuseColor", &stored));
    OK(x3d_field_value_view(stored, &view));
    CHECK_C(view.type == X3D_SFCOLOR && memcmp(view.data, red, sizeof red) == 0);
    x3d_field_value_free(stored);
    CHECK_C(changes.updated_transform.count == 1 && changes.updated_transform.data[0] == item);
    CHECK_C(changes.updated_material.count == 1 && changes.updated_material.data[0] == item);
    OK(x3d_session_item_transform(session, item, world));
    CHECK_C(world[12] == 5 && world[13] == 6 && world[14] == 7 && world[0] == 1);
    x3d_delta_free(delta);

    OK(x3d_session_post_event(session, interpolator, "set_fraction", &input));
    CHECK_C(x3d_session_tick(session, 0) == X3D_ERR_ARGUMENT);
    OK(x3d_session_tick(session, 1));
    OK(x3d_session_delta(session, X3D_VIEW_NONE, &delta));
    OK(x3d_delta_view(delta, &changes, sizeof changes));
    CHECK_C(changes.updated_transform.count == 1 && second_calls == 2 && output_calls == 1);
    CHECK_C(callback.late_calls == 1 && cancelled_calls == 0);
    OK(x3d_session_item_transform(session, item, world));
    CHECK_C(world[12] == 10 && world[0] == 2 && world[5] == 3 && world[10] == 4);
    x3d_delta_free(delta);

    CHECK_C(x3d_session_remove_field_listener(session, callback.id) == X3D_ERR_NOT_FOUND);
    OK(x3d_session_remove_field_listener(session, second));
    OK(x3d_session_remove_field_listener(session, callback.late));
    OK(x3d_session_remove_field_listener(session, output_id));
    OK(x3d_session_delta(session, X3D_VIEW_NONE, &delta));
    OK(x3d_delta_view(delta, &changes, sizeof changes));
    CHECK_C(changes.added.count == 0 && changes.removed.count == 0 &&
            changes.updated_transform.count == 0 && changes.updated_geometry.count == 0 &&
            changes.updated_material.count == 0 && changes.updated_skin_pose.count == 0);
    CHECK_C(!changes.camera_changed && !changes.background_changed &&
            !changes.fog_changed && !changes.lights_changed);
    CHECK_C(changes.replacement == X3D_REPLACEMENT_NONE);
    OK(x3d_session_destroy(session));
    OK(x3d_delta_view(snapshot, &changes, sizeof changes));
    CHECK_C(changes.added.count == 1 && changes.added.data[0] == item);
    x3d_delta_free(snapshot);
    x3d_delta_free(delta);
    x3d_mesh_free(mesh);
    return 0;
}

int x3d_c_test_retirement(void)
{
    x3d_doc *doc = NULL;
    x3d_session *session = NULL, *other = NULL;
    const x3d_node *inline_node = NULL, *imported = NULL, *replacement = NULL;
    x3d_field_value *value = NULL;
    x3d_delta *delta = NULL;
    x3d_render_changes changes;
    int old_calls = 0;
    x3d_listener_id old_listener;
    const float translation[] = {9, 8, 7};
    const x3d_value translated = {X3D_SFVEC3F, 1, translation};
    uint8_t load = 0;
    const x3d_value load_value = {X3D_SFBOOL, 1, &load};
    float world[16];
    uint32_t id;
    size_t count;

    OK(x3d_doc_load_file(X3D_C_TEST_FIXTURES "/parent.x3d", NULL, &doc));
    OK(x3d_session_create(&doc, NULL, &session));
    OK(x3d_doc_load_file(X3D_C_TEST_FIXTURES "/parent.x3d", NULL, &doc));
    OK(x3d_session_create(&doc, NULL, &other));
    OK(x3d_session_find_def(session, "In", &inline_node));
    OK(x3d_session_find_def(session, "Imported", &imported));
    CHECK_C(x3d_session_get_field(other, imported, "translation", &value) == X3D_ERR_ARGUMENT);
    OK(x3d_session_destroy(other));

    OK(x3d_session_delta(session, X3D_VIEW_NONE, &delta));
    OK(x3d_delta_view(delta, &changes, sizeof changes));
    CHECK_C(changes.added.count == 1);
    id = changes.added.data[0];
    x3d_delta_free(delta);

    OK(x3d_session_add_field_listener(session, imported, "translation", count_listener,
                                     &old_calls, &old_listener));
    OK(x3d_session_set_field(session, inline_node, "load", &load_value));
    OK(x3d_session_tick(session, 0));
    CHECK_C(x3d_session_get_field(session, imported, "translation", &value) == X3D_ERR_DETACHED);
    CHECK_C(x3d_session_find_def(session, "Imported", &replacement) == X3D_ERR_NOT_FOUND);
    OK(x3d_session_delta(session, X3D_VIEW_NONE, &delta));
    OK(x3d_delta_view(delta, &changes, sizeof changes));
    CHECK_C(changes.removed.count == 1 && changes.removed.data[0] == id);
    OK(x3d_session_item_count(session, &count));
    CHECK_C(count == 0);
    CHECK_C(x3d_session_item_transform(session, id, world) == X3D_ERR_NOT_FOUND);
    x3d_delta_free(delta);

    load = 1;
    OK(x3d_session_set_field(session, inline_node, "load", &load_value));
    OK(x3d_session_tick(session, 1));
    OK(x3d_session_find_def(session, "Imported", &replacement));
    CHECK_C(replacement != imported);
    CHECK_C(x3d_session_get_field(session, imported, "translation", &value) == X3D_ERR_DETACHED);
    OK(x3d_session_set_field(session, replacement, "translation", &translated));
    OK(x3d_session_tick(session, 2));
    CHECK_C(old_calls == 0);
    OK(x3d_session_remove_field_listener(session, old_listener));
    OK(x3d_session_get_field(session, replacement, "translation", &value));
    x3d_field_value_free(value);
    OK(x3d_session_destroy(session));
    return 0;
}

int x3d_c_test_render_feed(void)
{
    static const char source[] =
        "<X3D profile='Full' version='4.0'><Scene>"
        "<Viewpoint position='0 0 7' fieldOfView='0.6'/>"
        "<Background skyColor='0 0 1 0 1 0' skyAngle='1.2' groundColor='0.5 0.5 0.5'/>"
        "<Fog color='0.2 0.3 0.4' fogType='EXPONENTIAL' visibilityRange='50'/>"
        "<NavigationInfo headlight='false'/>"
        "<DirectionalLight direction='0 -1 0' intensity='0.5'/>"
        "<Group><PointLight location='1 2 3' radius='9' global='false'/>"
        "<Shape><Appearance>"
        "<PhysicalMaterial baseColor='1 0 0' metallic='0.25' roughness='0.75'>"
        "<PixelTexture containerField='baseTexture' image='2 1 3 0xFF0000 0x00FF00'/>"
        "</PhysicalMaterial>"
        "<Material containerField='backMaterial' diffuseColor='0 0 1'/>"
        "</Appearance>"
        "<IndexedFaceSet coordIndex='0 1 2 -1' solid='false'>"
        "<Coordinate point='0 0 0 1 0 0 0 1 0'/>"
        "<ColorRGBA color='1 0 0 1 0 1 0 0.5 0 0 1 1'/>"
        "<TextureCoordinate point='0 0 1 0 0 1'/>"
        "</IndexedFaceSet></Shape></Group>"
        "<Shape><Appearance><Material diffuseColor='0.1 0.2 0.3' transparency='0.5'/>"
        "<ImageTexture url='\"brick.png\" \"brick.jpg\"'/></Appearance>"
        "<Box/></Shape>"
        "</Scene></X3D>";
    x3d_doc *doc = NULL;
    x3d_session *session = NULL;
    x3d_delta *snapshot = NULL;
    x3d_render_changes changes;
    x3d_mesh *mesh = NULL, *deformed = NULL;
    x3d_mesh_data data;
    x3d_material *material = NULL;
    const x3d_material *back = NULL;
    x3d_material_data m;
    x3d_texture_data t;
    x3d_camera_data camera;
    x3d_lights *lights = NULL;
    x3d_light_data light;
    x3d_environment *env = NULL;
    x3d_environment_data e;
    const float *uv = NULL;
    uint32_t face_item = UINT32_MAX, box_item = UINT32_MAX, lit[4];
    x3d_item_info face_info;
    size_t i, count, n;

    OK(load_xml(source, &doc));
    OK(x3d_session_create(&doc, NULL, &session));
    OK(x3d_session_snapshot(session, X3D_VIEW_NONE, &snapshot));
    OK(x3d_delta_view(snapshot, &changes, sizeof changes));
    CHECK_C(changes.added.count == 2);
    for (i = 0; i < changes.added.count; ++i) {
        OK(x3d_session_item_mesh(session, changes.added.data[i], &mesh));
        OK(x3d_mesh_view(mesh, &data, sizeof data));
        if (data.vertex_count == 3) face_item = changes.added.data[i];
        else box_item = changes.added.data[i];
        x3d_mesh_free(mesh);
        mesh = NULL;
    }
    CHECK_C(face_item != UINT32_MAX && box_item != UINT32_MAX);

    /* Mesh attributes. */
    OK(x3d_session_item_mesh(session, face_item, &mesh));
    OK(x3d_mesh_view(mesh, &data, sizeof data));
    CHECK_C(data.colors && data.texcoords && data.texcoord_set_count == 1 && !data.glyph_mesh);
    CHECK_C(data.colors[0] == 1 && data.colors[3] == 1 && data.colors[5] == 1 && data.colors[7] == 0.5f);
    CHECK_C(data.texcoords[2] == 1 && data.texcoords[3] == 0 && data.texcoords[5] == 1);
    CHECK_C(!data.solid && data.tangents == NULL);
    OK(x3d_mesh_texcoord_set_at(mesh, 0, &uv));
    CHECK_C(uv == data.texcoords);
    CHECK_C(x3d_mesh_texcoord_set_at(mesh, 1, &uv) == X3D_ERR_NOT_FOUND && uv == NULL);
    OK(x3d_session_item_deformed_mesh(session, face_item, &deformed));
    OK(x3d_mesh_view(deformed, &data, sizeof data));
    CHECK_C(data.vertex_count == 3 && data.positions[3] == 1);
    OK(x3d_session_item_info(session, face_item, &face_info, sizeof face_info));
    CHECK_C(face_info.render_target == 0);

    /* Physical material, PixelTexture pixels and the back material. */
    OK(x3d_session_item_material(session, face_item, &material));
    OK(x3d_material_view(material, &m, sizeof m));
    CHECK_C(m.model == X3D_MATERIAL_PHYSICAL && m.base_color[0] == 1 && m.base_color[1] == 0);
    CHECK_C(m.metallic == 0.25f && m.roughness == 0.75f && m.has_back_material);
    CHECK_C(m.texture_count == 1);
    OK(x3d_material_texture_at(material, 0, &t, sizeof t));
    CHECK_C(t.slot == X3D_TEXTURE_SLOT_BASE_COLOR && t.source == X3D_TEXTURE_SOURCE_PIXELS);
    CHECK_C(t.width == 2 && t.height == 1 && t.depth == 1 && t.rgba);
    CHECK_C(t.rgba[0] == 255 && t.rgba[1] == 0 && t.rgba[3] == 255 && t.rgba[5] == 255);
    CHECK_C(t.texcoord_set == 0 && t.stage_count == 0 && t.target == 0);
    CHECK_C(x3d_material_texture_at(material, 1, &t, sizeof t) == X3D_ERR_NOT_FOUND);
    CHECK_C(x3d_material_texture_stage_at(material, 0, 0, &t, sizeof t) == X3D_ERR_NOT_FOUND);
    OK(x3d_material_back(material, &back));
    OK(x3d_material_view(back, &m, sizeof m));
    CHECK_C(m.model == X3D_MATERIAL_PHONG && m.diffuse[2] == 1);
    CHECK_C(x3d_material_back(back, &back) == X3D_ERR_NOT_FOUND);
    x3d_material_free(material);

    /* Phong material with a url texture. */
    OK(x3d_session_item_material(session, box_item, &material));
    OK(x3d_material_view(material, &m, sizeof m));
    CHECK_C(m.model == X3D_MATERIAL_PHONG && m.diffuse[1] == 0.2f && m.transparency == 0.5f);
    CHECK_C(!m.has_back_material && m.texture_count == 1);
    OK(x3d_material_texture_at(material, 0, &t, sizeof t));
    CHECK_C(t.source == X3D_TEXTURE_SOURCE_URL && t.url_count == 2 && t.rgba == NULL);
    CHECK_C(t.urls[1].size == 9 && memcmp(t.urls[1].data, "brick.jpg", 9) == 0);
    CHECK_C(t.base_url != NULL && t.repeat_s && t.repeat_t);
    x3d_material_free(material);

    /* Camera. */
    OK(x3d_session_camera(session, &camera, sizeof camera));
    CHECK_C(camera.view[14] == -7 && camera.field_of_view == 0.6f && !camera.ortho);
    CHECK_C(camera.near_plane > 0 && camera.far_plane > camera.near_plane);
    CHECK_C(camera.far_limited == 0);

    /* Lights and per-placement scope. */
    OK(x3d_session_lights(session, &lights));
    OK(x3d_lights_count(lights, &count));
    CHECK_C(count == 2);
    for (i = 0; i < count; ++i) {
        OK(x3d_lights_at(lights, i, &light, sizeof light));
        if (light.type == X3D_LIGHT_POINT)
            CHECK_C(light.location[2] == 3 && light.radius == 9 && !light.global);
        else
            CHECK_C(light.type == X3D_LIGHT_DIRECTIONAL && light.direction[1] == -1 &&
                    light.intensity == 0.5f);
    }
    CHECK_C(x3d_lights_at(lights, count, &light, sizeof light) == X3D_ERR_NOT_FOUND);
    OK(x3d_session_item_lights(session, face_item, NULL, 0, &n));
    CHECK_C(n == 2);
    OK(x3d_session_item_lights(session, face_item, lit, 4, &n));
    CHECK_C(n == 2 && lit[0] < count && lit[1] < count);
    OK(x3d_session_item_lights(session, box_item, lit, 4, &n));
    CHECK_C(n == 1);
    OK(x3d_lights_at(lights, lit[0], &light, sizeof light));
    CHECK_C(light.type == X3D_LIGHT_DIRECTIONAL);
    x3d_lights_free(lights);

    /* Background, fog and headlight. */
    OK(x3d_session_environment(session, &env));
    OK(x3d_environment_view(env, &e, sizeof e));
    CHECK_C(e.has_background && e.sky_color_count == 2 && e.sky_angle_count == 1);
    CHECK_C(e.sky_color[2] == 1 && e.sky_color[4] == 1 && e.ground_color_count == 1);
    CHECK_C(e.fog_type == X3D_FOG_EXPONENTIAL && e.fog_visibility_range == 50 && e.fog_color[1] == 0.3f);
    CHECK_C(!e.headlight && e.background_orientation[0] == 1);
    CHECK_C(x3d_environment_face(env, 0, &t, sizeof t) == X3D_ERR_NOT_FOUND);
    CHECK_C(x3d_environment_face(env, 6, &t, sizeof t) == X3D_ERR_ARGUMENT);
    x3d_environment_free(env);

    OK(x3d_session_destroy(session));
    /* Owned results outlive the session. */
    OK(x3d_mesh_view(mesh, &data, sizeof data));
    CHECK_C(data.colors[7] == 0.5f);
    x3d_mesh_free(mesh);
    x3d_mesh_free(deformed);
    x3d_delta_free(snapshot);
    return 0;
}

/* Same REPLACE trees, two-point batch and views as tiles_test.cpp. */
struct tile_host {
    uint8_t bytes[4096];
    int pending, models;
    x3d_tileset *set;
};

static size_t read_fixture(const char *path, uint8_t *bytes, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    size_t size;
    if (!file) return 0;
    size = fread(bytes, 1, capacity, file);
    if (!feof(file) || ferror(file)) size = 0;
    fclose(file);
    return size;
}

static x3d_resource_status tile_asset(void *user, const char *url, x3d_resource_kind kind,
                                      x3d_resource_reply *reply)
{
    struct tile_host *host = user;
    const char *path;
    size_t size;
    x3d_tile_selection *nested = NULL;
    if (kind != X3D_RESOURCE_KIND_INLINE || !host ||
        x3d_tileset_tick(host->set, NULL, 0, 0, &nested) != X3D_ERR_BUSY ||
        x3d_tileset_destroy(host->set) != X3D_ERR_BUSY) return X3D_RESOURCE_STATUS_FAILED;
    if (host->pending && (!strcmp(url, "city/b") || !strcmp(url, "s/1.0.1")))
        return X3D_RESOURCE_STATUS_PENDING;
    if (!strcmp(url, "s/0.0.0"))
        path = X3D_C_TEST_FIXTURES "/coarse.json";
    else if (!strcmp(url, "s/1.0.1"))
        path = X3D_C_TEST_FIXTURES "/fine.json";
    else if (!strcmp(url, "m/0.0.0") || !strcmp(url, "m/1.0.1"))
        path = X3D_C_TEST_FIXTURES "/../../../../runtime/import/tiles/tests/fixtures/TriangleFeatures.gltf";
    else if (!strcmp(url, "city/a") || !strcmp(url, "city/b") || !strcmp(url, "city/coarse"))
        path = X3D_C_TEST_FIXTURES "/trees.pnts";
    else
        return X3D_RESOURCE_STATUS_FAILED;
    size = read_fixture(path, host->bytes, sizeof host->bytes);
    return size ? x3d_test_reply(reply, host->bytes, size) : X3D_RESOURCE_STATUS_FAILED;
}

static x3d_resource_status tile_model(void *user, const char *url, x3d_resource_kind kind,
                                      x3d_resource_reply *reply)
{
    struct tile_host *host = user;
    size_t size;
    if (!host || kind != X3D_RESOURCE_KIND_INLINE ||
        (strcmp(url, "m/0.0.0") && strcmp(url, "m/1.0.1"))) return X3D_RESOURCE_STATUS_FAILED;
    ++host->models;
    size = read_fixture(X3D_C_TEST_FIXTURES "/triangle.x3d", host->bytes, sizeof host->bytes);
    return size ? x3d_test_reply(reply, host->bytes, size) : X3D_RESOURCE_STATUS_FAILED;
}

static int settle_tiles(x3d_tileset *set, const x3d_tile_view *views, size_t count,
                        double error, x3d_tile_selection **selection)
{
    unsigned int i;
    for (i = 0; i < 48; ++i) {
        uint8_t pending;
        size_t errors;
        OK(x3d_tileset_tick(set, views, count, error, selection));
        OK(x3d_tile_selection_error_count(*selection, &errors));
        CHECK_C(errors == 0);
        OK(x3d_tile_selection_pending(*selection, &pending));
        if (!pending) return 0;
        x3d_tile_selection_free(*selection);
    }
    return 1;
}

static int equal_text(x3d_string text, const char *expected)
{
    return text.size == strlen(expected) && !memcmp(text.data, expected, text.size);
}

static int metadata_child(x3d_session *session, const x3d_node *set, const char *name,
                          const x3d_node **out)
{
    size_t i, count;
    OK(x3d_session_metadata_count(session, set, &count));
    for (i = 0; i < count; ++i) {
        x3d_field_value *field;
        x3d_value value;
        int found;
        OK(x3d_session_metadata_at(session, set, i, out));
        OK(x3d_session_get_field(session, *out, "name", &field));
        OK(x3d_field_value_view(field, &value));
        CHECK_C(value.type == X3D_SFSTRING && value.count == 1);
        found = equal_text(*(const x3d_string *)value.data, name);
        x3d_field_value_free(field);
        if (found) return 0;
    }
    return 1;
}

static int check_picked_point(x3d_doc *doc)
{
    x3d_session *session;
    x3d_delta *snapshot;
    x3d_render_changes changes;
    const x3d_node *metadata, *batch, *table, *ids, *row, *property;
    x3d_field_value *field;
    x3d_value value;
    size_t count;
    OK(x3d_session_create(&doc, NULL, &session));
    OK(x3d_session_snapshot(session, X3D_VIEW_NONE, &snapshot));
    OK(x3d_delta_view(snapshot, &changes, sizeof changes));
    CHECK_C(changes.added.count == 1);
    OK(x3d_session_item_metadata_count(session, changes.added.data[0], &count));
    CHECK_C(count == 1);
    OK(x3d_session_item_metadata_at(session, changes.added.data[0], 0, &metadata));
    x3d_delta_free(snapshot);
    CHECK_C(!metadata_child(session, metadata, "batch", &batch));
    CHECK_C(!metadata_child(session, batch, "featureIds", &ids));
    CHECK_C(!metadata_child(session, batch, "propertyTable", &table));
    OK(x3d_session_get_field(session, ids, "value", &field));
    OK(x3d_field_value_view(field, &value));
    CHECK_C(value.type == X3D_MFINT32 && value.count == 2 && ((const int32_t *)value.data)[0] == 1);
    OK(x3d_session_feature_properties(session, table, ((const int32_t *)value.data)[0], &row));
    x3d_field_value_free(field);
    CHECK_C(!metadata_child(session, row, "name", &property));
    OK(x3d_session_get_field(session, property, "value", &field));
    CHECK_C(x3d_session_feature_properties(session, table, 2, &row) == X3D_ERR_NOT_FOUND && !row);
    CHECK_C(x3d_session_feature_properties(session, ids, 0, &row) == X3D_ERR_TYPE);
    OK(x3d_session_destroy(session));
    OK(x3d_field_value_view(field, &value));
    CHECK_C(value.type == X3D_MFSTRING && value.count == 1 &&
            equal_text(*(const x3d_string *)value.data, "oak"));
    x3d_field_value_free(field);
    return 0;
}

int x3d_c_test_tiles(void)
{
    struct tile_host host = {0};
    x3d_tileset_options opts = {0};
    x3d_tile_view views[2] = {
        {sizeof(x3d_tile_view), {0, 0, 103}, 1.5707963267948966, 1000, NULL, X3D_CLIP_GL},
        {sizeof(x3d_tile_view), {0, 0, 101}, 1.5707963267948966, 1000, NULL, X3D_CLIP_GL}
    };
    x3d_tile_view far_view = {sizeof(x3d_tile_view), {0, 0, 100000}, 1, 10, NULL, X3D_CLIP_GL};
    x3d_tile_view near_view = {sizeof(x3d_tile_view), {0, 0, 0}, 0.7853981633974483, 1080, NULL, X3D_CLIP_GL};
    uint8_t root[1024], pending;
    size_t count, size;
    double matrix[16];
    x3d_tile_selection *selected, *coarse;
    x3d_tile_content info;
    x3d_string error;
    x3d_doc *doc;
    x3d_session *scene;
    const x3d_node *target;
    opts.asset_handler = tile_asset;
    opts.asset_user = &host;
    size = read_fixture(X3D_C_TEST_FIXTURES "/explicit.json", root, sizeof root);
    CHECK_C(size > 0);
    CHECK_C(x3d_tileset_create(root, size, "city/root.json", &opts, &host.set)
            == X3D_ERR_ARGUMENT && !host.set);
    {
        x3d_tileset_frame frame;
        OK(x3d_tileset_frame_of(root, size, &frame, sizeof frame));
        CHECK_C(frame.origin[0] == 0 && frame.basis[5] == 1 && frame.basis[7] == -1 &&
                frame.center[1] == 0 && frame.radius == 2);
        CHECK_C(x3d_tileset_frame_of((const uint8_t *)"{}", 2, &frame, sizeof frame) == X3D_ERR_PARSE);
        CHECK_C(x3d_tileset_frame_of(NULL, 0, &frame, sizeof frame) == X3D_ERR_ARGUMENT);
    }
    opts.struct_size = sizeof opts;
    opts.json_bytes = 10;
    CHECK_C(x3d_tileset_create(root, size, "city/root.json", &opts, &host.set)
            == X3D_ERR_LIMIT && !host.set);
    opts.struct_size = offsetof(x3d_tileset_options, inline_handler);
    CHECK_C(x3d_tileset_create((const uint8_t *)"{}", 2, "set", &opts, &host.set) == X3D_ERR_PARSE);
    OK(x3d_tileset_create(root, size, "city/root.json", &opts, &host.set));
    CHECK_C(x3d_tileset_tick(host.set, NULL, 1, 20, &selected) == X3D_ERR_ARGUMENT && !selected);
    CHECK_C(x3d_tileset_tick(host.set, views, 17, 20, &selected) == X3D_ERR_ARGUMENT);
    CHECK_C(x3d_tileset_tick(host.set, views, 1, -1, &selected) == X3D_ERR_ARGUMENT);
    views[0].struct_size = 0;
    CHECK_C(x3d_tileset_tick(host.set, views, 1, 20, &selected) == X3D_ERR_ARGUMENT);
    views[0].struct_size = sizeof views[0];
    CHECK_C(!settle_tiles(host.set, views, 1, 20, &coarse));
    OK(x3d_tile_selection_count(coarse, &count));
    OK(x3d_tile_selection_at(coarse, 0, &info, sizeof info));
    CHECK_C(count == 1 && equal_text(info.tileset_uri, "city/root.json") &&
            equal_text(info.uri, "city/coarse") && info.has_group && info.group == 0);
    host.pending = 1;
    for (int i = 0; i < 3; ++i) {
        OK(x3d_tileset_tick(host.set, &views[1], 1, 20, &selected));
        OK(x3d_tile_selection_pending(selected, &pending));
        OK(x3d_tile_selection_at(selected, 0, &info, sizeof info));
        CHECK_C(pending && equal_text(info.uri, "city/coarse"));
        x3d_tile_selection_free(selected);
    }
    host.pending = 0;
    {
        struct extended_view { x3d_tile_view view; double extra; };
        struct extended_view pair[2] = {{views[0], 0}, {views[1], 0}};
        pair[0].view.struct_size = pair[1].view.struct_size = sizeof pair[0];
        CHECK_C(!settle_tiles(host.set, &pair[0].view, 2, 20, &selected));
    }
    OK(x3d_tile_selection_count(selected, &count));
    OK(x3d_tile_selection_at(selected, 0, &info, sizeof info));
    CHECK_C(count == 2 && equal_text(info.uri, "city/a") && !info.has_group);
    OK(x3d_tile_selection_at(selected, 1, &info, sizeof info));
    CHECK_C(equal_text(info.uri, "city/b"));
    CHECK_C(x3d_tile_selection_at(selected, 2, &info, sizeof info) == X3D_ERR_NOT_FOUND);
    x3d_tile_selection_free(selected);
    OK(x3d_tileset_tick(host.set, NULL, 0, 20, &selected));
    OK(x3d_tile_selection_count(selected, &count));
    CHECK_C(!count);
    x3d_tile_selection_free(selected);
    OK(x3d_tileset_destroy(host.set));
    OK(x3d_tile_selection_at(coarse, 0, &info, sizeof info));
    CHECK_C(info.placement_count == 1);
    OK(x3d_tile_selection_placement_at(coarse, 0, 0, matrix));
    CHECK_C(matrix[12] == 5 && matrix[13] == 6 && matrix[14] == 7);
    CHECK_C(x3d_tile_selection_placement_at(coarse, 0, 1, matrix) == X3D_ERR_NOT_FOUND);
    OK(x3d_tile_selection_document(coarse, 0, &doc));
    x3d_tile_selection_free(coarse);
    CHECK_C(!check_picked_point(doc));

    size = read_fixture(X3D_C_TEST_FIXTURES "/implicit.json", root, sizeof root);
    opts.struct_size = sizeof opts;
    opts.json_bytes = 0;
    opts.requests_per_tick = 1;
    opts.inline_handler = tile_model;
    opts.inline_user = &host;
    OK(x3d_tileset_create(root, size, "set", &opts, &host.set));
    CHECK_C(!settle_tiles(host.set, &far_view, 1, 16, &selected));
    OK(x3d_tile_selection_at(selected, 0, &info, sizeof info));
    CHECK_C(equal_text(info.uri, "m/0.0.0"));
    x3d_tile_selection_free(selected);
    host.pending = 1;
    OK(x3d_tileset_tick(host.set, &near_view, 1, 0, &selected));
    OK(x3d_tile_selection_pending(selected, &pending));
    OK(x3d_tile_selection_at(selected, 0, &info, sizeof info));
    CHECK_C(pending && equal_text(info.uri, "m/0.0.0"));
    x3d_tile_selection_free(selected);
    host.pending = 0;
    CHECK_C(!settle_tiles(host.set, &near_view, 1, 0, &selected));
    OK(x3d_tile_selection_count(selected, &count));
    OK(x3d_tile_selection_at(selected, 0, &info, sizeof info));
    CHECK_C(count == 1 && equal_text(info.uri, "m/1.0.1") && host.models == 2);
    {
        const char *world = "<X3D profile='Immersive' version='4.1'><Scene><Group DEF='Tiles'>"
                            "<Shape/></Group><TimeSensor DEF='Clock'/></Scene></X3D>";
        const x3d_node *parent, *placed;
        OK(x3d_doc_load_memory((const uint8_t *)world, strlen(world), NULL, &doc));
        OK(x3d_session_create(&doc, NULL, &scene));
        OK(x3d_session_find_def(scene, "Tiles", &parent));
        CHECK_C(x3d_session_show_tiles(scene, NULL, selected) == X3D_ERR_ARGUMENT);
        for (int i = 0; i < 2; ++i) { /* the second call changes nothing */
            OK(x3d_session_show_tiles(scene, parent, selected));
            OK(x3d_session_child_count(scene, parent, "children", &count));
            CHECK_C(count == 2);
        }
        OK(x3d_session_child_at(scene, parent, "children", 1, &placed));
        OK(x3d_session_tick(scene, 1));
        {
            x3d_outline *outline;
            x3d_outline_row line;
            uint8_t more;
            const x3d_node *none = NULL;
            CHECK_C(x3d_session_outline(scene, NULL, 1, 10, &outline, &more) == X3D_ERR_ARGUMENT);
            CHECK_C(x3d_session_outline(scene, &none, 1, 10, &outline, NULL) == X3D_ERR_ARGUMENT);
            OK(x3d_session_outline(scene, &parent, 1, 2, &outline, &more));
            OK(x3d_outline_count(outline, &count));
            CHECK_C(count == 2 && more == 1);
            x3d_outline_free(outline);
            OK(x3d_session_outline(scene, &parent, 1, 100, &outline, &more));
            CHECK_C(more == 0);
            OK(x3d_outline_at(outline, 2, &line, sizeof line));
            CHECK_C(line.node == placed && line.depth == 1 && line.index == 1);
            CHECK_C(line.field.size == 8 && !memcmp(line.field.data, "children", 8));
            OK(x3d_outline_count(outline, &count));
            CHECK_C(x3d_outline_at(outline, count, &line, sizeof line) == X3D_ERR_NOT_FOUND);
            x3d_outline_free(outline);
            x3d_outline_free(NULL);
        }
        OK(x3d_session_show_tiles(scene, parent, NULL));
        OK(x3d_session_child_count(scene, parent, "children", &count));
        CHECK_C(count == 1);
        OK(x3d_session_find_def(scene, "Clock", &parent));
        CHECK_C(x3d_session_show_tiles(scene, parent, selected) == X3D_ERR_NOT_FOUND);
        OK(x3d_session_destroy(scene));
    }
    OK(x3d_tile_selection_placement_at(selected, 0, 0, matrix));
    CHECK_C(matrix[6] == 1 && matrix[9] == -1);
    OK(x3d_tile_selection_document(selected, 0, &doc));
    OK(x3d_session_create(&doc, NULL, &scene));
    OK(x3d_session_find_def(scene, "Target", &target));
    {
        const x3d_node *table, *row, *reading;
        x3d_field_value *field;
        x3d_value value;
        OK(x3d_session_find_def(scene, "Table", &table));
        OK(x3d_session_feature_properties(scene, table, 2, &row));
        CHECK_C(!metadata_child(scene, row, "reading", &reading));
        OK(x3d_session_get_field(scene, reading, "value", &field));
        OK(x3d_field_value_view(field, &value));
        CHECK_C(value.type == X3D_MFINT32 && value.count == 1 && *(const int32_t *)value.data == 30);
        x3d_field_value_free(field);
    }
    OK(x3d_session_destroy(scene));
    x3d_tile_selection_free(selected);
    OK(x3d_tileset_destroy(host.set));

    opts.content_bytes = 1;
    OK(x3d_tileset_create(root, size, "set", &opts, &host.set));
    OK(x3d_tileset_tick(host.set, &far_view, 1, 16, &selected));
    OK(x3d_tile_selection_error_count(selected, &count));
    OK(x3d_tile_selection_error_at(selected, 0, &error));
    CHECK_C(count == 1 && error.size > 7 && !memcmp(error.data, "s/0.0.0", 7));
    CHECK_C(x3d_tile_selection_error_at(selected, 1, &error) == X3D_ERR_NOT_FOUND);
    x3d_tile_selection_free(selected);
    OK(x3d_tileset_destroy(host.set));
    OK(x3d_tileset_destroy(NULL));
    x3d_tile_selection_free(NULL);
    return 0;
}

#ifdef X3D_C_TEST_MAIN
int main(void)
{
    if (x3d_c_test_document() || x3d_c_test_values() ||
        x3d_c_test_runtime() || x3d_c_test_retirement() ||
        x3d_c_test_render_feed() || x3d_c_test_tiles())
        return 1;
    puts("C API document, field, runtime, reentrancy, retirement, render feed and tile checks passed");
    return 0;
}
#endif
