# cmake/x3d/x3drc.cmake — the X3DRC 0.1 control-protocol server (adapters/x3drc):
# the server library, its WebSocket and stdio transports, x3drc-serve, and the
# loopback and real-transport acceptance tests. POSIX sockets only.

option(X3D_CPP_BUILD_X3DRC "Build the X3DRC control-protocol server and x3drc-serve (POSIX)" OFF)
option(X3D_CPP_X3DRC_REQUIRE_JAVA "Fail configure when Java 17+ is missing, instead of skipping the external Script host test" OFF)

if(X3D_CPP_BUILD_X3DRC)
    if(WIN32)
        message(FATAL_ERROR "X3D_CPP_BUILD_X3DRC needs POSIX sockets")
    endif()
    find_package(Threads REQUIRED)
    set(_x3drc "${CMAKE_CURRENT_SOURCE_DIR}/adapters/x3drc")
    add_library(x3drc STATIC
        "${_x3drc}/src/address.cpp"
        "${_x3drc}/src/codec.cpp"
        "${_x3drc}/src/policy.cpp"
        "${_x3drc}/src/script_host.cpp"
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

        # External Script hosts: a real JVM runs the Script programs.
        if(X3D_CPP_X3DRC_REQUIRE_JAVA)
            find_package(Java 17 REQUIRED COMPONENTS Development Runtime)
        else()
            find_package(Java 17 COMPONENTS Development Runtime)
        endif()
        if(Java_FOUND AND TARGET x3d_ecmascript_backend)
            set(_x3drc_classes "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/host")
            set(_x3drc_scene_classes "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/scene")
            file(GLOB_RECURSE _x3drc_host_java CONFIGURE_DEPENDS
                "${_x3drc}/java/*.java" "${_x3drc}/tests/java/host/*.java")
            file(GLOB_RECURSE _x3drc_scene_java CONFIGURE_DEPENDS "${_x3drc}/tests/java/scene/*.java")
            add_custom_command(
                OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/stamp"
                COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_x3drc_classes}" "${_x3drc_scene_classes}"
                COMMAND "${Java_JAVAC_EXECUTABLE}" -d "${_x3drc_classes}" ${_x3drc_host_java}
                COMMAND "${Java_JAVAC_EXECUTABLE}" -cp "${_x3drc_classes}" -d "${_x3drc_scene_classes}" ${_x3drc_scene_java}
                COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/stamp"
                DEPENDS ${_x3drc_host_java} ${_x3drc_scene_java}
                COMMENT "Compiling the Java script host and test scripts")
            add_custom_target(x3drc_java_classes DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/stamp")
            add_executable(x3drc_script_host_test "${_x3drc}/tests/script_host_test.cpp")
            add_dependencies(x3drc_script_host_test x3drc_java_classes)
            target_link_libraries(x3drc_script_host_test PRIVATE x3drc x3d_cpp::sdk x3d_ecmascript_backend x3d_doctest_main)
            target_compile_definitions(x3drc_script_host_test PRIVATE
                X3DRC_JAVA="${Java_JAVA_EXECUTABLE}"
                X3DRC_SCRIPT_CLASSPATH="${_x3drc_classes}"
                X3DRC_SCENE_CLASSES="${_x3drc_scene_classes}")
            add_test(NAME x3drc_script_host_test COMMAND x3drc_script_host_test)
            # Its own label: it needs a JDK, which the behavior and sanitizer suites do not.
            set_tests_properties(x3drc_script_host_test PROPERTIES TIMEOUT 300 LABELS java)
        endif()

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
