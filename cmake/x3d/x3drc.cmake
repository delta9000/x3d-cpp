# cmake/x3d/x3drc.cmake — the X3DRC 0.1 control-protocol server (adapters/x3drc):
# the server library, its WebSocket and stdio transports, x3drc-serve, and the
# loopback and real-transport acceptance tests. POSIX sockets only.

option(X3D_CPP_BUILD_X3DRC "Build the X3DRC control-protocol server and x3drc-serve (POSIX)" OFF)

# The transports use POSIX sockets, poll and pipes. On Windows the presets'
# ON is skipped with a warning so the rest of the tree still builds.
if(X3D_CPP_BUILD_X3DRC AND WIN32)
    message(WARNING "X3D_CPP_BUILD_X3DRC: the X3DRC server needs POSIX sockets; skipped on Windows")
    set(X3D_CPP_BUILD_X3DRC OFF)
endif()

if(X3D_CPP_BUILD_X3DRC)
    find_package(Threads REQUIRED)
    set(_x3drc "${CMAKE_CURRENT_SOURCE_DIR}/adapters/x3drc")
    add_library(x3drc STATIC
        "${_x3drc}/src/address.cpp"
        "${_x3drc}/src/codec.cpp"
        "${_x3drc}/src/policy.cpp"
        "${_x3drc}/src/server.cpp"
        "${_x3drc}/src/stdio.cpp"
        "${_x3drc}/src/websocket.cpp")
    target_include_directories(x3drc
        PUBLIC "${_x3drc}/include"
        PRIVATE "${_x3drc}/src")
    target_link_libraries(x3drc PUBLIC x3d_cpp::x3d_cpp Threads::Threads)

    add_executable(x3drc_serve "${_x3drc}/tools/x3drc_serve.cpp")
    set_target_properties(x3drc_serve PROPERTIES OUTPUT_NAME "x3drc-serve")
    target_link_libraries(x3drc_serve PRIVATE x3drc x3d_cpp::sdk)
    target_compile_definitions(x3drc_serve PRIVATE X3DRC_SERVER_VERSION="${PROJECT_VERSION}")
    if(TARGET x3d_ecmascript_backend)
        target_link_libraries(x3drc_serve PRIVATE x3d_ecmascript_backend)
        target_compile_definitions(x3drc_serve PRIVATE X3DRC_HAVE_SCRIPT=1)
    endif()

    if(X3D_CPP_BUILD_TESTS)
        add_executable(x3drc_server_test
            "${_x3drc}/tests/codec_test.cpp"
            "${_x3drc}/tests/server_test.cpp")
        target_include_directories(x3drc_server_test PRIVATE "${_x3drc}/src")
        target_link_libraries(x3drc_server_test PRIVATE x3drc x3d_cpp::sdk x3d_doctest_main)
        add_test(NAME x3drc_server_test COMMAND x3drc_server_test)

        find_package(Python3 COMPONENTS Interpreter)
        if(Python3_FOUND)
            add_test(NAME x3drc_acceptance
                COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s "${_x3drc}/tests/acceptance" -v)
            set_tests_properties(x3drc_acceptance PROPERTIES
                ENVIRONMENT "X3DRC_SERVE=$<TARGET_FILE:x3drc_serve>;PYTHONPATH=${_x3drc}/python"
                TIMEOUT 300)
        endif()
    endif()
endif()
