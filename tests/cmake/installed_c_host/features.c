/* Prints the optional features of the installed C library, one name a line, for
 * scripts/verify_install_embed.sh to compare with the build's options. A
 * document with extensions on must load exactly when the feature is reported. */
#include <x3d/x3d_c.h>

#include <stdio.h>
#include <string.h>

int main(void) {
  static const struct { x3d_feature bit; const char *name; } names[] = {
      {X3D_FEATURE_SCRIPT_ENGINE, "script_engine"}, {X3D_FEATURE_SCRIPT_HOST, "script_host"},
      {X3D_FEATURE_PHYSICS, "physics"},             {X3D_FEATURE_EXTENSIONS, "extensions"},
      {X3D_FEATURE_DRACO, "draco"},                 {X3D_FEATURE_X3DRC, "x3drc"}};
  static const char scene[] = "<X3D profile='Full' version='4.0'><Scene><Group/></Scene></X3D>";
  x3d_build_info info;
  x3d_load_options options;
  x3d_doc *doc = NULL;
  x3d_status status;
  size_t i;

  memset(&info, 0, sizeof info);
  info.struct_size = sizeof info;
  if (x3d_get_build_info(&info) != X3D_OK) return 1;
  for (i = 0; i < sizeof names / sizeof names[0]; ++i)
    if (info.features & names[i].bit) puts(names[i].name);

  memset(&options, 0, sizeof options);
  options.struct_size = sizeof options;
  options.extensions = 1;
  options.encoding = X3D_ENCODING_XML;
  status = x3d_doc_load_memory_with_options(scene, sizeof scene - 1, &options, &doc);
  if (status != ((info.features & X3D_FEATURE_EXTENSIONS) ? X3D_OK : X3D_ERR_UNSUPPORTED)) {
    fprintf(stderr, "loading with extensions: status %d: %s\n", (int)status, x3d_last_error());
    return 1;
  }
  x3d_doc_free(doc);
  return 0;
}
