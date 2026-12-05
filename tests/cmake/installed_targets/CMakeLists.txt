# Contract: every installed imported target must exist after find_package().
#
# examples/embed_minimal only links x3d_cpp::sdk and x3d_cpp::authoring, so a
# broken EXPORT_NAME on any other installed target would not be caught -- the
# in-tree ALIAS would still resolve while the installed name silently differed.
#
# The two groups below are not the same promise. PUBLIC names are documented
# entry points: renaming one is a breaking change. IMPLEMENTATION names exist so
# the export set is closed over the dependency graph (a consumer linking
# x3d_cpp::sdk needs them to resolve); they are asserted because their absence
# breaks find_package(), not because they are promised as stable entry points.
# Do not cite this file as evidence that the implementation names are API.
cmake_minimum_required(VERSION 3.21)
project(x3d_installed_targets_contract LANGUAGES CXX)

find_package(x3d_cpp CONFIG REQUIRED)

# Documented entry points. Changing these is a breaking change.
set(_public
    x3d_cpp::sdk
    x3d_cpp::authoring
    x3d_cpp::import
    x3d_cpp::x3d_cpp)

if(EXPECT_C_API)
    list(APPEND _public x3d_cpp::c_api x3d_cpp::c_api_static)
endif()
if(EXPECT_PHYSICS)
    list(APPEND _public x3d_cpp::physics_jolt)
endif()

# Required for the export set to resolve. Restructurable; not promised.
set(_implementation
    x3d_cpp::headers
    x3d_cpp::nodes
    x3d_cpp::authoring_runtime
    x3d_cpp::runtime)

set(_missing_public "")
foreach(_t IN LISTS _public)
  if(NOT TARGET ${_t})
    list(APPEND _missing_public ${_t})
  endif()
endforeach()

set(_missing_impl "")
foreach(_t IN LISTS _implementation)
  if(NOT TARGET ${_t})
    list(APPEND _missing_impl ${_t})
  endif()
endforeach()

if(_missing_public)
  string(REPLACE ";" "\n  - " _msg "${_missing_public}")
  message(FATAL_ERROR
    "installed target contract FAILED -- missing PUBLIC entry points:\n  - ${_msg}\n"
    "These are documented names. Each installed target needs an explicit "
    "EXPORT_NAME matching its in-tree ALIAS, or the documented name will not "
    "exist downstream.")
endif()

if(_missing_impl)
  string(REPLACE ";" "\n  - " _msg "${_missing_impl}")
  message(FATAL_ERROR
    "installed target contract FAILED -- missing implementation targets:\n  - ${_msg}\n"
    "These are not public API, but the export set must be closed over them or "
    "find_package() cannot resolve the public entry points that depend on them.")
endif()

if(EXPECT_C_API)
    enable_language(C)
    set(_tests "${CMAKE_CURRENT_LIST_DIR}/../../../adapters/c_api/tests")
    foreach(_adapter IN ITEMS c_api c_api_static)
        add_executable(${_adapter}_host "${_tests}/c_api_test.c")
        set_target_properties(${_adapter}_host PROPERTIES
            C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
        target_compile_definitions(${_adapter}_host PRIVATE
            X3D_C_TEST_MAIN X3D_C_TEST_FIXTURES="${_tests}/fixtures")
        target_link_libraries(${_adapter}_host PRIVATE x3d_cpp::${_adapter})
    endforeach()
endif()

if(EXPECT_PHYSICS)
    # A session simulates a falling body through the installed Jolt backend.
    add_executable(physics_host "${CMAKE_CURRENT_LIST_DIR}/physics_host.cpp")
    target_compile_features(physics_host PRIVATE cxx_std_20)
    target_link_libraries(physics_host PRIVATE x3d_cpp::physics_jolt)
endif()

message(STATUS "installed target contract OK")
