/* A host that exits without destroying anything. Leaked sessions (with a
 * running Script, audio, physics, a pending Inline and an unfreed delta) and
 * a leaked document must not crash static teardown at process exit. The test
 * passes when the process exits with status 0. */
#include "c_api_test.h"

#include <stdio.h>
#include <string.h>

static const char scene[] =
    "<X3D profile='Full' version='4.0'><Scene>"
    "<TimeSensor DEF='T' loop='true'/>"
    "<Script DEF='S'><field name='t' type='SFTime' accessType='inputOnly'/>"
    "<field name='out' type='SFVec3f' accessType='outputOnly'/><![CDATA[ecmascript:"
    "var kept = [];"
    "function t(v) { kept.push({ at: v, f: function () { return v; } });"
    " out = new SFVec3f(v, 0, 0); }"
    "]]></Script>"
    "<Transform DEF='X'/>"
    "<ROUTE fromNode='T' fromField='time' toNode='S' toField='t'/>"
    "<ROUTE fromNode='S' fromField='out' toNode='X' toField='set_translation'/>"
    "<Sound><AudioClip url='\"tone.wav\"' loop='true'/></Sound>"
    "<RigidBodyCollection><RigidBody DEF='B'><Sphere containerField='geometry'/>"
    "</RigidBody></RigidBodyCollection>"
    "<Inline url='\"child.x3d\"'/>"
    "<Shape><Appearance><ImageTexture url='\"t.png\"'/></Appearance><Box/></Shape>"
    "</Scene></X3D>";

static x3d_resource_status pending(void *user, const char *url, x3d_resource_kind kind,
                                   x3d_resource_reply *reply)
{
    (void)user, (void)url, (void)kind, (void)reply;
    return X3D_RESOURCE_STATUS_PENDING;
}

static int leak_session(int scripts)
{
    x3d_doc *doc = NULL;
    x3d_session *session = NULL;
    x3d_delta *delta = NULL;
    x3d_session_options options;
    int i;
    if (x3d_test_load(scene, strlen(scene), X3D_ENCODING_XML, "memory://host/",
                                           pending, NULL, &doc) != X3D_OK)
        return 1;
    memset(&options, 0, sizeof options);
    options.struct_size = sizeof options;
    options.interaction = X3D_INTERACTION_ALL;
    options.resource_handler = pending;
    options.scripts = (uint8_t)(scripts && x3d_test_build().script_engine != NULL);
    options.enable_audio = 1;
    if (x3d_session_create(&doc, &options, &session) != X3D_OK)
        return 2;
    for (i = 0; i < 5; ++i)
        if (x3d_session_tick(session, i * 0.05) != X3D_OK)
            return 3;
    if (x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) != X3D_OK)
        return 4;
    return 0;
}

int main(void)
{
    x3d_doc *doc = NULL;
    int status = leak_session(1);
    if (!status)
        status = leak_session(0);
    if (!status && x3d_test_load(scene, strlen(scene), X3D_ENCODING_XML, NULL, NULL, NULL, &doc) != X3D_OK)
        status = 5;
    if (status) {
        fprintf(stderr, "exit_leak step %d: %s\n", status, x3d_last_error());
        return status;
    }
    return 0; /* Nothing destroyed: the sessions, delta and document leak. */
}
