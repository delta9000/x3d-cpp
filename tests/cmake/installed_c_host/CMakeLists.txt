# A C99 host built against an installed prefix (scripts/verify_install_embed.sh).
# The package provides x3d_cpp::c_api and nothing else (ADR-0127).
cmake_minimum_required(VERSION 3.21)
project(x3d_installed_c_host LANGUAGES C)

find_package(x3d_cpp CONFIG REQUIRED)

get_directory_property(_imported IMPORTED_TARGETS)
if(NOT _imported STREQUAL "x3d_cpp::c_api")
    message(FATAL_ERROR "find_package(x3d_cpp) should import x3d_cpp::c_api alone, imported: ${_imported}")
endif()

set(_tests "${CMAKE_CURRENT_LIST_DIR}/../../../adapters/c_api/tests")
add_executable(c_api_host "${_tests}/c_api_test.c")
set_target_properties(c_api_host PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_compile_definitions(c_api_host PRIVATE X3D_C_TEST_MAIN X3D_C_TEST_FIXTURES="${_tests}/fixtures")
target_link_libraries(c_api_host PRIVATE x3d_cpp::c_api)

add_executable(c_api_features features.c)
set_target_properties(c_api_features PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_link_libraries(c_api_features PRIVATE x3d_cpp::c_api)
