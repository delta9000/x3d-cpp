# A C++ host builds x3d-cpp from source inside its own build (ADR-0127).
# X3D_CPP_SOURCE_DIR defaults to this checkout; FetchContent works the same way.
cmake_minimum_required(VERSION 3.21)
project(x3d_embed_minimal LANGUAGES CXX)

set(X3D_CPP_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH "x3d-cpp source tree")
option(X3D_EMBED_EXT "Build the runtime/ext extension example" OFF)
set(X3D_CPP_BUILD_EXT ${X3D_EMBED_EXT} CACHE BOOL "" FORCE)
add_subdirectory("${X3D_CPP_SOURCE_DIR}" x3d_cpp EXCLUDE_FROM_ALL)

add_executable(x3d_embed_minimal main.cpp)
target_link_libraries(x3d_embed_minimal PRIVATE x3d_cpp::sdk)

add_executable(x3d_embed_authoring authoring.cpp)
target_link_libraries(x3d_embed_authoring PRIVATE x3d_cpp::authoring)

add_executable(x3d_embed_native_host native_host.cpp)
target_link_libraries(x3d_embed_native_host PRIVATE x3d_cpp::sdk)

add_executable(x3d_embed_script script.cpp)
target_link_libraries(x3d_embed_script PRIVATE x3d_cpp::sdk x3d_cpp::quickjs)

if(X3D_EMBED_EXT)
    add_executable(x3d_embed_ext ext.cpp)
    target_link_libraries(x3d_embed_ext PRIVATE x3d_cpp::sdk x3d_cpp::ext)
endif()
