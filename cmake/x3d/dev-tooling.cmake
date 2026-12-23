# cmake/x3d/dev-tooling.cmake — compiler toolchain helpers for developers of this repo: ccache, fast linker, Ninja job pool.

# Cache launchers and global job pools affect a parent project, so developer
# tooling defaults off for add_subdirectory() consumers. Warning and sanitizer
# flags are directory-scoped. Contract: tests/cmake/dev_tooling/.
if(PROJECT_IS_TOP_LEVEL)
    option(X3D_CPP_ENABLE_DEV_TOOLING
           "Enable developer tooling that escapes this subtree: ccache launcher, fast linker, Ninja job pool" ON)
else()
    option(X3D_CPP_ENABLE_DEV_TOOLING
           "Enable developer tooling that escapes this subtree: ccache launcher, fast linker, Ninja job pool" OFF)
endif()

# Compiler launchers are cached across the consumer's build tree.
if(X3D_CPP_ENABLE_DEV_TOOLING)
    find_program(CCACHE_PROGRAM ccache)
    if(CCACHE_PROGRAM AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
        # The grouped doctest suites use precompiled headers (X3D_CPP_TEST_PCH),
        # and ccache refuses those compiles unless pch_defines and time_macros
        # are sloppy. ccache 4.8+ takes the setting on its command line; older
        # ccache needs CCACHE_SLOPPINESS in the environment.
        set(_x3d_ccache_launcher "${CCACHE_PROGRAM}")
        execute_process(COMMAND "${CCACHE_PROGRAM}" --version
                        OUTPUT_VARIABLE _x3d_ccache_version_text ERROR_QUIET)
        if(_x3d_ccache_version_text MATCHES "ccache version ([0-9]+\\.[0-9]+)"
           AND CMAKE_MATCH_1 VERSION_GREATER_EQUAL 4.8)
            list(APPEND _x3d_ccache_launcher "sloppiness=pch_defines,time_macros")
        endif()
        set(CMAKE_CXX_COMPILER_LAUNCHER "${_x3d_ccache_launcher}" CACHE STRING "ccache launcher")
        set(CMAKE_C_COMPILER_LAUNCHER "${_x3d_ccache_launcher}" CACHE STRING "ccache launcher")
        message(STATUS "x3d_cpp: ccache enabled (${CCACHE_PROGRAM})")
    endif()
endif()

# A Clang PCH records its headers' modification times. In a fresh checkout its
# hash therefore changes, and ccache misses every compile that uses it. Ninja's
# dependency files still rebuild the PCH when a header changes.
if(X3D_CPP_ENABLE_DEV_TOOLING AND CMAKE_CXX_COMPILER_LAUNCHER MATCHES "ccache"
   AND CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND NOT CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:SHELL:-Xclang -fno-pch-timestamp>")
endif()

# Linker selection is directory-scoped but remains opt-in for consumers. Apple's
# linker is already fast, and Homebrew's mold cannot write Mach-O.
if(X3D_CPP_ENABLE_DEV_TOOLING AND NOT APPLE)
    find_program(X3D_MOLD mold)
    find_program(X3D_LLD ld.lld)
    if(X3D_MOLD)
        add_link_options("-fuse-ld=mold")
        message(STATUS "x3d_cpp: linker = mold")
    elseif(X3D_LLD)
        add_link_options("-fuse-ld=lld")
        message(STATUS "x3d_cpp: linker = lld")
    endif()
endif()

# Ninja compile pools are global and also constrain a consumer's targets.
# Defaults to logical core count; lower X3D_CPP_COMPILE_JOBS on low-memory hosts.
if(X3D_CPP_ENABLE_DEV_TOOLING)
    cmake_host_system_information(RESULT _x3d_logical_cores QUERY NUMBER_OF_LOGICAL_CORES)
    set(X3D_CPP_COMPILE_JOBS "${_x3d_logical_cores}" CACHE STRING "Max concurrent compile jobs (Ninja job pool)")
    if(CMAKE_GENERATOR MATCHES "Ninja")
        set_property(GLOBAL PROPERTY JOB_POOLS x3d_compile=${X3D_CPP_COMPILE_JOBS})
        set(CMAKE_JOB_POOL_COMPILE x3d_compile)
        message(STATUS "x3d_cpp: Ninja compile job pool = ${X3D_CPP_COMPILE_JOBS}")
    endif()
endif()
