# cmake/x3d/compiler-flags.cmake — warning policy, -Werror, and the sanitizer / fuzz instrumentation switches.

# Warning flags are directory-scoped. Vendored targets suppress their own warnings.
# cl.exe rejects GCC/Clang flags with D8021; clang-cl accepts them.
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    add_compile_options(/W3)   # MSVC baseline; the tree is not yet /W4-clean
    # Sources are UTF-8 (U'\u00e9' literals, UTF-8 string tests); without this
    # cl reads them in the system code page.
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>)
    # Executables reserve 8 MB of main-thread stack, as Linux and macOS give,
    # instead of Windows' 1 MB: inputs at the nesting caps (RecursionLimits.hpp)
    # recurse deeper than 1 MB holds in an unoptimized build.
    string(APPEND CMAKE_EXE_LINKER_FLAGS " /STACK:8388608")
    # C4996 asks for the Windows-only *_s variants of standard functions.
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra)
    # No fused multiply-add contraction (ADR-0128): Clang contracts by default
    # and GCC does on targets with FMA (arm64), which moved results that sit on
    # an exact boundary (parallel vectors, a sensor's region edge) and every
    # golden trace. cl.exe does not contract under its default /fp:precise.
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-ffp-contract=off>)
endif()
# On Windows, give a program UTF-8 command-line arguments and file names (Windows
# 10 1903 and later) instead of the system code page's, and long paths where the
# system allows them. No effect elsewhere.
set(X3D_CPP_UTF8_MANIFEST "${CMAKE_CURRENT_LIST_DIR}/utf8.manifest")
function(x3d_utf8_executable target)
    if(MSVC)
        target_sources(${target} PRIVATE "${X3D_CPP_UTF8_MANIFEST}")
    endif()
endfunction()

option(X3D_CPP_WERROR "Treat compiler warnings as errors (the merge gate enables this via the ci preset)" OFF)
if(X3D_CPP_WERROR)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        add_compile_options(/WX)
    else()
        add_compile_options(-Werror)
    endif()
    message(STATUS "x3d_cpp: X3D_CPP_WERROR=ON -> warnings treated as errors")
endif()

# The san preset enables ASan/UBSan; fuzz additionally supplies parser coverage.
# `undefined` leaves float-cast-overflow out: a NaN or huge float converted to
# an integer, which gives a different value on each architecture.
option(X3D_CPP_SAN "Enable AddressSanitizer + UndefinedBehaviorSanitizer for every project target" OFF)
if(X3D_CPP_SAN)
    add_compile_options(-fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer -fno-sanitize-recover=all)
    # Line tables retain useful sanitizer stacks without full debugger records.
    add_compile_options(-g1)
    add_link_options(-fsanitize=address,undefined)
    # Every field write moves the value, so ASan reports a borrowed one that
    # is read after the write (SharedField, ADR-0132).
    add_compile_definitions(X3D_CPP_MOVE_WRITTEN_FIELDS)
    message(STATUS "x3d_cpp: X3D_CPP_SAN=ON -> ASan + UBSan enabled (-fno-sanitize-recover=all, -g1)")
endif()
# ThreadSanitizer cannot share a process with ASan, so it has its own build.
option(X3D_CPP_TSAN "Enable ThreadSanitizer for every project target" OFF)
if(X3D_CPP_TSAN)
    if(X3D_CPP_SAN OR X3D_CPP_FUZZ)
        message(FATAL_ERROR "X3D_CPP_TSAN excludes X3D_CPP_SAN and X3D_CPP_FUZZ")
    endif()
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer -g1)
    add_link_options(-fsanitize=thread)
    message(STATUS "x3d_cpp: X3D_CPP_TSAN=ON -> ThreadSanitizer enabled")
endif()
option(X3D_CPP_FUZZ "Build the libFuzzer harness for parseDocument (requires Clang)" OFF)
if(X3D_CPP_FUZZ)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "X3D_CPP_FUZZ requires Clang (libFuzzer driver). Detected: ${CMAKE_CXX_COMPILER_ID}")
    endif()
    # Parsing and node reflection live in compiled libraries. Instrument every
    # target built for the fuzz graph with coverage and sanitizers, but keep the
    # libFuzzer main out of the libraries; x3d_parse_fuzz owns the driver below.
    add_compile_options(
        -fsanitize=fuzzer-no-link,address,undefined,float-cast-overflow
        -fno-omit-frame-pointer
        -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
    message(STATUS "x3d_cpp: X3D_CPP_FUZZ=ON -> compiled runtime layers use SanitizerCoverage + ASan + UBSan")
endif()

# Release hardening for project targets: bounds-checked standard containers
# (libstdc++ assertions, libc++ fast hardening) in every configuration, and in
# optimized configurations FORTIFY_SOURCE=3 plus stack protection. Ubuntu's GCC
# already enables the latter two; other toolchains do not. Sanitizer and fuzz
# builds keep the container checks and skip FORTIFY, which ASan replaces.
option(X3D_CPP_HARDEN "Bounds-checked standard containers; FORTIFY and stack protection in optimized builds" ON)
if(X3D_CPP_HARDEN AND NOT MSVC)
    add_compile_definitions(
        _GLIBCXX_ASSERTIONS
        _LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST)
    if(NOT X3D_CPP_SAN AND NOT X3D_CPP_FUZZ)
        include(CheckCXXCompilerFlag)
        check_cxx_compiler_flag(-fstack-protector-strong X3D_CPP_HAVE_STACK_PROTECTOR)
        set(_x3d_opt "$<CONFIG:Release,RelWithDebInfo,MinSizeRel>")
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            add_compile_options("$<${_x3d_opt}:-U_FORTIFY_SOURCE;-D_FORTIFY_SOURCE=3>")
        endif()
        if(X3D_CPP_HAVE_STACK_PROTECTOR AND NOT EMSCRIPTEN AND NOT CMAKE_SYSTEM_NAME STREQUAL "WASI")
            add_compile_options("$<${_x3d_opt}:-fstack-protector-strong>")
        endif()
    endif()
    if(X3D_CPP_SAN OR X3D_CPP_FUZZ)
        message(STATUS "x3d_cpp: X3D_CPP_HARDEN=ON -> container bounds checks (FORTIFY left to ASan)")
    else()
        message(STATUS "x3d_cpp: X3D_CPP_HARDEN=ON -> container bounds checks; FORTIFY=3 + stack protector in optimized builds")
    endif()
endif()
