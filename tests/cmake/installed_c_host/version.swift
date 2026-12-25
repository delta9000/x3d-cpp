// Prints the release of the installed library through its module map
// (scripts/verify_install_embed.sh).
import CX3D

var info = x3d_build_info()
guard x3d_get_build_info(&info, MemoryLayout<x3d_build_info>.size) == X3D_OK else {
  fatalError(String(cString: x3d_last_error()))
}
print(String(cString: info.sdk_version))
