/* Reference stream for the ctypes test. One JSON object per extraction. */
#include <x3d/x3d_c.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

static void check(x3d_status status)
{
    if (status != X3D_OK) {
        fprintf(stderr, "C reference: %s\n", x3d_last_error());
        exit(EXIT_FAILURE);
    }
}

static void ids(const char *name, x3d_item_ids items)
{
    printf("\"%s\":[", name);
    for (size_t i = 0; i < items.count; ++i)
        printf("%s%" PRIu32, i ? "," : "", items.data[i]);
    fputs("],", stdout);
}

static const char *boolean(uint8_t value)
{
    return value ? "true" : "false";
}

static void dump(x3d_delta *delta)
{
    x3d_render_changes changes;
    check(x3d_delta_view(delta, &changes, sizeof changes));
    putchar('{');
    ids("added", changes.added);
    ids("removed", changes.removed);
    ids("updated_transform", changes.updated_transform);
    ids("updated_geometry", changes.updated_geometry);
    ids("updated_skin_pose", changes.updated_skin_pose);
    ids("updated_material", changes.updated_material);
    printf("\"camera_changed\":%s,\"background_changed\":%s,\"fog_changed\":%s,"
           "\"lights_changed\":%s,\"truncated\":%s,\"replacement\":%u}\n", boolean(changes.camera_changed),
           boolean(changes.background_changed), boolean(changes.fog_changed),
           boolean(changes.lights_changed), boolean(changes.truncated),
           (unsigned)changes.replacement);
    x3d_delta_free(delta);
}

int main(int argc, char **argv)
{
    x3d_doc *doc = NULL;
    x3d_session *session = NULL;
    x3d_delta *delta = NULL;
    const x3d_node *choice = NULL;
    if (argc != 2 && argc != 3)
        return EXIT_FAILURE;
    check(x3d_doc_load_file(argv[1], NULL, &doc));
    check(x3d_session_create(&doc, NULL, &session));
    if (argc == 3)
        check(x3d_session_find_def(session, argv[2], &choice));
    check(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta));
    dump(delta);
    for (int frame = 0; frame < 100; ++frame) {
        if (choice && (frame == 20 || frame == 60)) {
            const int32_t index = frame == 20 ? -1 : 1;
            const x3d_value value = {X3D_SFINT32, 1, &index};
            check(x3d_session_set_field(session, choice, "whichChoice", &value));
        }
        check(x3d_session_tick(session, frame / 60.0));
        check(x3d_session_delta(session, X3D_VIEW_NONE, &delta));
        dump(delta);
    }
    check(x3d_session_destroy(session));
    return EXIT_SUCCESS;
}
