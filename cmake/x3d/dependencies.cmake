# cmake/x3d/dependencies.cmake — what configure needs from the host, and the
# messages that name a missing piece. Contract: tests/cmake/configure_messages/.

# The oldest compilers CI builds with (the cpp-matrix job); older ones are untested.
set(_x3d_min_compiler_GNU 11)
set(_x3d_min_compiler_Clang 14)
if(DEFINED _x3d_min_compiler_${CMAKE_CXX_COMPILER_ID}
   AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS _x3d_min_compiler_${CMAKE_CXX_COMPILER_ID})
    message(WARNING
        "x3d-cpp needs C++20; the oldest tested compilers are GCC 11 and Clang 14, and this is "
        "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} (${CMAKE_CXX_COMPILER}). "
        "Select another in a new build directory with -DCMAKE_CXX_COMPILER=<compiler> -DCMAKE_C_COMPILER=<compiler>.")
endif()

# Apple's C++ library formats floating-point numbers (std::to_chars) from macOS 13.3.
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND CMAKE_OSX_DEPLOYMENT_TARGET
   AND CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS 13.3)
    message(FATAL_ERROR
        "x3d-cpp needs macOS 13.3 or later, and CMAKE_OSX_DEPLOYMENT_TARGET is "
        "${CMAKE_OSX_DEPLOYMENT_TARGET}. Pass -DCMAKE_OSX_DEPLOYMENT_TARGET=13.3.")
endif()

# Vendored and fetched sources are patched with `git apply`.
find_package(Git QUIET)
if(NOT Git_FOUND)
    message(FATAL_ERROR
        "x3d-cpp needs git at configure time to patch vendored sources, also in a source archive. "
        "Install git, or name it with -DGIT_EXECUTABLE=<path>.")
endif()

# Stop because `option` is ON and its system package is missing.
function(x3d_missing_package option what debian fedora homebrew)
    message(FATAL_ERROR
        "${option}=ON needs ${what}, which CMake did not find. Install it:\n"
        "  Debian, Ubuntu: ${debian}\n"
        "  Fedora: ${fedora}\n"
        "  Homebrew: ${homebrew}\n"
        "For a copy in another prefix, pass -DCMAKE_PREFIX_PATH=<prefix>. "
        "To build without it, pass -D${option}=OFF.")
endfunction()

# Say what is about to be downloaded, for which option, and how to supply it
# offline. `name` is the FetchContent name.
function(x3d_announce_fetch option name what)
    string(TOUPPER "${name}" _name)
    string(TOLOWER "${name}" _dir)
    if(NOT FETCHCONTENT_SOURCE_DIR_${_name} AND NOT EXISTS "${FETCHCONTENT_BASE_DIR}/${_dir}-src")
        message(STATUS "x3d_cpp: ${option}=ON fetches ${what}; without network access, pass "
            "-DFETCHCONTENT_SOURCE_DIR_${_name}=<source directory>")
    endif()
endfunction()
