# cmake/x3d/script-backend.cmake — the ECMAScript ScriptEngine backends (ADR-0124):
# QuickJS (vendored quickjs-ng, ON by default) and Duktape (vendored ES5, opt-in).

# QuickJS (ADR-0022): ES2023, the engine every in-tree host links. Built
# independently of tests so production CLI builds can execute Script nodes.
option(X3D_CPP_BUILD_QUICKJS "Build the QuickJS ScriptEngine backend (vendored quickjs-ng, MIT; ON default)" ON)

if(X3D_CPP_BUILD_QUICKJS)
    set(_x3d_qjs "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/vendor/quickjs")
    add_library(qjs STATIC
        "${_x3d_qjs}/dtoa.c" "${_x3d_qjs}/libregexp.c" "${_x3d_qjs}/libunicode.c" "${_x3d_qjs}/quickjs.c")
    # quickjs-ng needs C11 atomics; MSVC gates <stdatomic.h> behind /std:c11
    # and /experimental:c11atomics, as in upstream's CMakeLists.
    set_target_properties(qjs PROPERTIES LINKER_LANGUAGE C
        C_STANDARD 11 C_STANDARD_REQUIRED ON)
    if(MSVC)
        target_compile_options(qjs PRIVATE /experimental:c11atomics)
    endif()
    target_include_directories(qjs PUBLIC "$<BUILD_INTERFACE:${_x3d_qjs}>")
    target_compile_definitions(qjs PRIVATE _GNU_SOURCE $<$<BOOL:${WIN32}>:WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0601>)
    # As upstream's CMakeLists: the thread library except on WASI, libdl, libm.
    find_package(Threads)
    target_link_libraries(qjs PUBLIC ${CMAKE_DL_LIBS})
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "WASI")
        target_link_libraries(qjs PUBLIC ${CMAKE_THREAD_LIBS_INIT})
    endif()
    find_library(X3D_QJS_LIBM m)
    if(X3D_QJS_LIBM)
        target_link_libraries(qjs PUBLIC m)
    endif()
    # The engine is third-party C; keep its warnings out of the build.
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(qjs PRIVATE -w)
    elseif(MSVC)
        target_compile_options(qjs PRIVATE /w)
    endif()

    # QuickJsBackend: the QuickJS-backed ScriptEngine implementation.
    add_library(x3d_quickjs STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/QuickJsBackend.cpp")
    target_link_libraries(x3d_quickjs PUBLIC x3d_cpp::x3d_cpp)
    # QuickJsBackend.hpp hides the engine behind a pImpl; only the archive is
    # needed downstream, to link a static backend.
    target_link_libraries(x3d_quickjs PRIVATE qjs)
    target_include_directories(x3d_quickjs PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/runtime/script>")
    # quickjs-ng headers are warning-noisy; silence them on this TU only.
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(x3d_quickjs PRIVATE -w)
    endif()
    add_library(x3d_cpp::quickjs ALIAS x3d_quickjs)

    # The C library and the tools link the engine; its licence ships with them.
    install(FILES "${_x3d_qjs}/QUICKJS_LICENSE.txt"
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/x3d_cpp")

    if(X3D_CPP_BUILD_TESTS)
        enable_testing()
        # Keep the prototype out of the engine used by hosts and the CLI.
        add_library(x3d_mfvec3f_probe STATIC EXCLUDE_FROM_ALL
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/QuickJsBackend.cpp")
        target_compile_definitions(x3d_mfvec3f_probe PRIVATE X3D_MFVEC3F_BENCH)
        target_include_directories(x3d_mfvec3f_probe PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script")
        target_link_libraries(x3d_mfvec3f_probe PUBLIC x3d_cpp::x3d_cpp PRIVATE qjs)
        if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
            target_compile_options(x3d_mfvec3f_probe PRIVATE -w)
        endif()
        add_executable(x3d_mfvec3f_bench EXCLUDE_FROM_ALL
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/mfvec3f_bench.cpp")
        target_link_libraries(x3d_mfvec3f_bench PRIVATE x3d_mfvec3f_probe)
        add_executable(x3d_mfvec3f_bench_test EXCLUDE_FROM_ALL
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/mfvec3f_bench_test.cpp")
        target_link_libraries(x3d_mfvec3f_bench_test PRIVATE x3d_mfvec3f_probe x3d_doctest_main)

        # Lifecycle: load/init/shutdown/prepareEvents/invoke/eventsProcessed,
        # syntax-error -> kInvalidScriptHandle, independent per-script contexts.
        add_executable(x3d_quickjs_backend_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/quickjs_backend_test.cpp")
        target_link_libraries(x3d_quickjs_backend_test PRIVATE x3d_quickjs x3d_doctest_main)
        # One case drives the vendored compiler with a failing allocator.
        target_include_directories(x3d_quickjs_backend_test SYSTEM PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/vendor/quickjs")
        add_test(NAME x3d_quickjs_backend COMMAND x3d_quickjs_backend_test)
    endif()
endif()

# Duktape: an ES5 engine kept as an opt-in alternative for embedders. The
# in-tree tools use QuickJS; with this ON the Duktape tests and the QuickJS
# swap test also build.
option(X3D_CPP_BUILD_DUKTAPE "Build the Duktape (ES5) ScriptEngine backend (vendored, MIT; OFF default)" OFF)

if(X3D_CPP_BUILD_DUKTAPE)
    # Duktape keeps extern "C" symbol names when compiled as C++.
    add_library(x3d_duktape STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/vendor/duktape/duktape.c")
    # Compiled as C++ so Duktape raises script errors as C++ exceptions
    # (DUK_USE_CPP_EXCEPTIONS, set for C++ in duk_config.h) rather than longjmp:
    # an error thrown while the backend marshals values (a getter, toJSON, a
    # Proxy trap) then unwinds the backend's C++ frames with destructors run,
    # up to the duk_safe_call the backend wraps every engine entry in.
    set_source_files_properties(
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/vendor/duktape/duktape.c"
        PROPERTIES LANGUAGE CXX)
    target_include_directories(x3d_duktape PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/vendor/duktape>")
    # Keep Duktape warnings from polluting the main build.
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(x3d_duktape PRIVATE -w)
    elseif(MSVC)
        # /EHs, not the default /EHsc: the Duktape API is extern "C" but
        # throws, and /EHsc assumes extern "C" functions never do.
        target_compile_options(x3d_duktape PRIVATE /w /EHs)
    endif()

    # EcmaScriptBackend: the Duktape-backed ScriptEngine implementation.
    add_library(x3d_ecmascript_backend STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/EcmaScriptBackend.cpp")
    if(MSVC)
        target_compile_options(x3d_ecmascript_backend PRIVATE /EHs)
    endif()
    target_link_libraries(x3d_ecmascript_backend PUBLIC x3d_cpp::x3d_cpp)
    # EcmaScriptBackend.hpp hides Duktape behind a pImpl; only the archive is
    # needed downstream, to link a static backend.
    target_link_libraries(x3d_ecmascript_backend PRIVATE x3d_duktape)
    target_include_directories(x3d_ecmascript_backend PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/runtime/script>")
    add_library(x3d_cpp::duktape ALIAS x3d_ecmascript_backend)

    # The C library and the tools link the engine; its licence ships with them.
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/vendor/duktape/DUKTAPE_LICENSE.txt"
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/x3d_cpp")
endif()

# The Script engine linked into the C API (x3d_session_options.scripts,
# x3d_build_info.script_engine). AUTO takes QuickJS when it is built, else Duktape.
set(X3D_C_API_SCRIPT_ENGINE "AUTO" CACHE STRING
    "Script engine in the C API: AUTO, QUICKJS, DUKTAPE or NONE")
set_property(CACHE X3D_C_API_SCRIPT_ENGINE PROPERTY STRINGS AUTO QUICKJS DUKTAPE NONE)
if(TARGET x3d_c)
    set(_c_engine "${X3D_C_API_SCRIPT_ENGINE}")
    if(_c_engine STREQUAL "AUTO")
        if(TARGET x3d_quickjs)
            set(_c_engine QUICKJS)
        elseif(TARGET x3d_ecmascript_backend)
            set(_c_engine DUKTAPE)
        else()
            set(_c_engine NONE)
        endif()
    endif()
    if(_c_engine STREQUAL "DUKTAPE")
        set(_c_engine_target x3d_ecmascript_backend)
    elseif(_c_engine STREQUAL "QUICKJS")
        set(_c_engine_target x3d_quickjs)
    elseif(NOT _c_engine STREQUAL "NONE")
        message(FATAL_ERROR "X3D_C_API_SCRIPT_ENGINE is '${_c_engine}'; use AUTO, QUICKJS, DUKTAPE or NONE.")
    endif()
    if(DEFINED _c_engine_target)
        if(NOT TARGET ${_c_engine_target})
            message(FATAL_ERROR "X3D_C_API_SCRIPT_ENGINE=${_c_engine} needs -DX3D_CPP_BUILD_${_c_engine}=ON.")
        endif()
        # The shared C library embeds the engine archive.
        set(_c_engine_archives ${_c_engine_target})
        if(_c_engine STREQUAL "DUKTAPE")
            list(APPEND _c_engine_archives x3d_duktape)
        elseif(TARGET qjs)
            list(APPEND _c_engine_archives qjs)
        endif()
        set_target_properties(${_c_engine_archives} PROPERTIES POSITION_INDEPENDENT_CODE ON)
        foreach(_target IN ITEMS x3d_c_objects x3d_c x3d_c_static)
            if(TARGET ${_target})
                target_link_libraries(${_target} PRIVATE ${_c_engine_target})
                target_compile_definitions(${_target} PRIVATE X3D_C_SCRIPT_${_c_engine})
            endif()
        endforeach()
    endif()
endif()
