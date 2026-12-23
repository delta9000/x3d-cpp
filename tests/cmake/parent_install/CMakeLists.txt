# A parent that adds x3d-cpp as FetchContent does, without EXCLUDE_FROM_ALL.
cmake_minimum_required(VERSION 3.21)
project(x3d_parent_install_fixture LANGUAGES CXX)
set(X3D_CPP_BUILD_C_API ON)
add_subdirectory("${X3D_CPP_SOURCE_DIR}" x3d_cpp_sub)
install(FILES CMakeLists.txt DESTINATION share/parent)
