# cmake/x3d/install.cmake — what `cmake --install` provides (ADR-0127).
#
# The install holds the self-contained C library with x3d/x3d_c.h, the
# x3d_cpp::c_api CMake target, x3d_c.pc for pkg-config and the CX3D module map
# for Swift (adapters/c_api), the command-line tools
# (cli.cmake), the staged web viewer (X3D_CPP_WEB_SITE), the extension
# fallback scene (ext.cmake) and the licence texts. No C++ header, C++
# library or C++ CMake target is installed: C++ hosts build the source tree.

# The installed C library and tools link the runtime statically. A build with
# shared runtime libraries would install programs that need libraries the
# install does not provide, so it stops before copying anything.
if(X3D_CPP_SHARED_NODES)
    install(CODE "message(FATAL_ERROR \"x3d-cpp: cmake --install needs a build configured with -DX3D_CPP_SHARED_NODES=OFF (or the install preset); this build links the runtime as shared libraries, which are not installed.\")")
elseif(X3D_CPP_BUILD_C_API)
    install(CODE "if(NOT EXISTS \"$<TARGET_FILE:x3d_c>\")
  message(FATAL_ERROR \"x3d-cpp: ${CMAKE_BINARY_DIR} is configured but not built; run `cmake --build ${CMAKE_BINARY_DIR}` first.\")
endif()")
endif()

# Redistribution requires the license texts: LICENSE (MIT) plus NOTICE, which
# carries the attribution/license inventory for every vendored and fetched
# third-party component. An installed prefix without them is not redistributable.
install(FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
    "${CMAKE_CURRENT_SOURCE_DIR}/NOTICE"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/gltf/vendor/CGLTF_LICENSE.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/gltf/vendor/MESHOPTIMIZER_LICENSE.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/splats/vendor/ZSTD_LICENSE.txt"
    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/x3d_cpp")
