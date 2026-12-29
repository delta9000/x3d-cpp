# PROJECT_IS_TOP_LEVEL requires CMake 3.21.
cmake_minimum_required(VERSION 3.21)

project(x3d_cpp
    VERSION 0.1.0
    DESCRIPTION "Headless, renderer-agnostic X3D domain-runtime SDK: C++ node bindings generated from the X3D Unified Object Model, plus a compiled runtime"
    LANGUAGES CXX C)

# Extracted archives take the time of extraction (FetchContent URL downloads).
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
# Name a static library once where the linker needs no more (Apple's warns of repeats).
if(POLICY CMP0156)
    cmake_policy(SET CMP0156 NEW)
endif()

include(GNUInstallDirs)

# In a parent project, build and install only what the parent's targets use,
# also without add_subdirectory(... EXCLUDE_FROM_ALL) (FetchContent).
if(NOT PROJECT_IS_TOP_LEVEL)
    set_property(DIRECTORY PROPERTY EXCLUDE_FROM_ALL ON)
endif()

# The build is split by area under cmake/x3d/. Order matters: later fragments
# use options, targets and variables defined by earlier ones.
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/dependencies.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/dev-tooling.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/header-targets.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/compiler-flags.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/libraries.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/install.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/options.cmake")
if(X3D_CPP_BUILD_C_API)
    add_subdirectory(adapters/c_api)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/backends.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/picture.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/script-backend.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/x3drc.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/import.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/tests.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/sdk-examples.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/cli.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/consumers.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/ext.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/doctest-suites.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/fuzz.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/test-suites.cmake")
if(_x3d_ci_batches)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/ci-batches.cmake")
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/x3d/summary.cmake")
