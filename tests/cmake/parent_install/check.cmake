# Nothing is built, so an x3d-cpp install rule that still applies fails the
# install or leaves its files in the prefix.
cmake_minimum_required(VERSION 3.21)
file(REMOVE_RECURSE "${FIXTURE_BINARY_DIR}")
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        -S "${CMAKE_CURRENT_LIST_DIR}" -B "${FIXTURE_BINARY_DIR}/build"
        -G "${FIXTURE_GENERATOR}"
        "-DX3D_CPP_SOURCE_DIR=${X3D_CPP_SOURCE_DIR}"
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${FIXTURE_BINARY_DIR}/build"
        --prefix "${FIXTURE_BINARY_DIR}/prefix"
    COMMAND_ERROR_IS_FATAL ANY)
file(GLOB_RECURSE _installed RELATIVE "${FIXTURE_BINARY_DIR}/prefix" "${FIXTURE_BINARY_DIR}/prefix/*")
if(NOT _installed STREQUAL "share/parent/CMakeLists.txt")
    message(FATAL_ERROR "x3d-cpp installed files into its parent's prefix: ${_installed}")
endif()
