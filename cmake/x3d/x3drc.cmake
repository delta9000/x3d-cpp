# cmake/x3d/x3drc.cmake — the X3DRC 0.2 control-protocol server (adapters/x3drc):
# the server library, its WebSocket and stdio transports, x3drc-serve, the Java
# Script host jar, and the loopback and real-transport acceptance tests.

option(X3D_CPP_BUILD_X3DRC "Build the X3DRC control-protocol server and x3drc-serve" OFF)
option(X3D_CPP_X3DRC_REQUIRE_JAVA "Fail configure when Java 17+ is missing, instead of building without the Java Script host" OFF)

if(X3D_CPP_BUILD_X3DRC)
    find_package(Threads REQUIRED)
    set(_x3drc "${CMAKE_CURRENT_SOURCE_DIR}/adapters/x3drc")
    # External Script hosts (ProxyScriptEngine) with the child-process link.
    # The browser build (examples/web) compiles the same sources without it.
    add_library(x3drc_script_host STATIC
        "${_x3drc}/src/address.cpp"
        "${_x3drc}/src/codec.cpp"
        "${_x3drc}/src/script_host.cpp"
        "${_x3drc}/src/script_host_process.cpp")
    if(WIN32)
        target_sources(x3drc_script_host PRIVATE "${_x3drc}/src/script_host_process_windows.cpp")
    endif()
    target_include_directories(x3drc_script_host
        PUBLIC "$<BUILD_INTERFACE:${_x3drc}/include>"
        PRIVATE "${_x3drc}/src")
    target_compile_definitions(x3drc_script_host PRIVATE X3DRC_HAVE_PROCESS_LINK=1)
    target_link_libraries(x3drc_script_host PUBLIC x3d_cpp::x3d_cpp)

    add_library(x3drc STATIC
        "${_x3drc}/src/policy.cpp"
        "${_x3drc}/src/rights.cpp"
        "${_x3drc}/src/server.cpp"
        "${_x3drc}/src/stdio.cpp"
        "${_x3drc}/src/structure.cpp"
        "${_x3drc}/src/websocket.cpp")
    target_include_directories(x3drc
        PUBLIC "${_x3drc}/include"
        PRIVATE "${_x3drc}/src")
    target_link_libraries(x3drc PUBLIC x3drc_script_host x3d_cpp::x3d_cpp Threads::Threads)
    if(WIN32)
        target_link_libraries(x3drc PRIVATE ws2_32)
    endif()
    # The C library embeds both archives. Web builds can use the Script
    # host without compiling the server or its transports.
    if(TARGET x3d_c)
        set_target_properties(x3drc x3drc_script_host PROPERTIES POSITION_INDEPENDENT_CODE ON)
        foreach(_target IN ITEMS x3d_c_objects x3d_c x3d_c_static)
            if(TARGET ${_target})
                target_link_libraries(${_target} PRIVATE x3drc)
                target_compile_definitions(${_target} PRIVATE X3D_C_SCRIPT_HOST X3D_C_X3DRC)
            endif()
        endforeach()
    endif()

    add_executable(x3drc_serve "${_x3drc}/tools/x3drc_serve.cpp")
    set_target_properties(x3drc_serve PROPERTIES OUTPUT_NAME "x3drc-serve")
    x3d_utf8_executable(x3drc_serve)
    target_link_libraries(x3drc_serve PRIVATE x3drc x3d_picture x3d_cpp::sdk)
    target_compile_definitions(x3drc_serve PRIVATE X3DRC_SERVER_VERSION="${PROJECT_VERSION}")
    if(TARGET x3d_quickjs)
        target_link_libraries(x3drc_serve PRIVATE x3d_quickjs)
        target_compile_definitions(x3drc_serve PRIVATE X3DRC_HAVE_SCRIPT=1)
    endif()
    # The console is one static page; `x3drc-serve --console` takes its path.
    install(TARGETS x3drc_serve RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "${_x3drc}/console/index.html"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/x3d_cpp" RENAME x3drc-console.html)

    # The Java Script host (adapters/x3drc/java), as a jar, when a JDK 17+ is
    # found. x3drc-serve and `x3d sim` run Java Scripts with it under --java.
    if(X3D_CPP_X3DRC_REQUIRE_JAVA)
        find_package(Java 17 REQUIRED COMPONENTS Development Runtime)
    else()
        find_package(Java 17 QUIET COMPONENTS Development Runtime)
    endif()
    if(Java_FOUND)
        set(X3DRC_JAVA_HOST_JAR "${CMAKE_CURRENT_BINARY_DIR}/x3drc-script-host.jar")
        set(_x3drc_host_classes "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/host")
        file(GLOB_RECURSE _x3drc_host_java CONFIGURE_DEPENDS "${_x3drc}/java/*.java")
        add_custom_command(
            OUTPUT "${X3DRC_JAVA_HOST_JAR}"
            COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_x3drc_host_classes}"
            COMMAND "${Java_JAVAC_EXECUTABLE}" --release 17 -d "${_x3drc_host_classes}" ${_x3drc_host_java}
            COMMAND "${Java_JAR_EXECUTABLE}" cf "${X3DRC_JAVA_HOST_JAR}" -C "${_x3drc_host_classes}" .
            DEPENDS ${_x3drc_host_java}
            COMMENT "Building the Java Script host jar")
        add_custom_target(x3drc_java_host ALL DEPENDS "${X3DRC_JAVA_HOST_JAR}")
        add_dependencies(x3drc_serve x3drc_java_host)
        target_compile_definitions(x3drc_serve PRIVATE
            X3DRC_HAVE_JAVA=1 X3DRC_JAVA_HOST_JAR="${X3DRC_JAVA_HOST_JAR}")
        # The API pages of org.web3d.x3d.sai: cmake --build build --target x3drc_java_docs
        set(_x3drc_javadoc "${Java_JAVADOC_EXECUTABLE}" -quiet -Xdoclint:all -Werror
            -sourcepath "${_x3drc}/java" org.web3d.x3d.sai)
        if(Java_JAVADOC_EXECUTABLE)
            add_custom_target(x3drc_java_docs
                COMMAND ${_x3drc_javadoc} -d "${CMAKE_CURRENT_BINARY_DIR}/x3drc-javadoc"
                COMMENT "Building the Java Script API pages in x3drc-javadoc/")
        endif()
        # The installed tools find the jar through tools/install_layout.hpp.
        install(FILES "${X3DRC_JAVA_HOST_JAR}" DESTINATION "${CMAKE_INSTALL_DATADIR}/x3d_cpp")
    endif()

    if(X3D_CPP_BUILD_TESTS)
        add_executable(x3drc_server_test
            "${_x3drc}/tests/codec_test.cpp"
            "${_x3drc}/tests/edit_test.cpp"
            "${_x3drc}/tests/script_host_version_test.cpp"
            "${_x3drc}/tests/server_test.cpp"
            "${_x3drc}/tests/structure_test.cpp"
            "${_x3drc}/tests/view_test.cpp")
        target_include_directories(x3drc_server_test PRIVATE "${_x3drc}/src")
        target_link_libraries(x3drc_server_test PRIVATE x3drc x3d_cpp::sdk x3d_doctest_main)
        add_test(NAME x3drc_server_test COMMAND x3drc_server_test)

        # A public member of the Java API without a complete Javadoc comment fails.
        if(TARGET x3drc_java_docs)
            add_test(NAME x3drc_java_docs
                COMMAND ${_x3drc_javadoc} -d "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/javadoc-test")
            set_tests_properties(x3drc_java_docs PROPERTIES LABELS java)
        endif()

        # External Script hosts: a real JVM runs the test Script programs.
        if(TARGET x3drc_java_host AND TARGET x3d_quickjs)
            set(_x3drc_test_classes "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/test-host")
            set(_x3drc_scene_classes "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/scene")
            file(GLOB_RECURSE _x3drc_test_java CONFIGURE_DEPENDS "${_x3drc}/tests/java/host/*.java")
            file(GLOB_RECURSE _x3drc_scene_java CONFIGURE_DEPENDS "${_x3drc}/tests/java/scene/*.java"
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/java_script/*.java")
            add_custom_command(
                OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/test-stamp"
                COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_x3drc_test_classes}" "${_x3drc_scene_classes}"
                COMMAND "${Java_JAVAC_EXECUTABLE}" --release 17 -cp "${X3DRC_JAVA_HOST_JAR}"
                        -d "${_x3drc_test_classes}" ${_x3drc_test_java}
                COMMAND "${Java_JAVAC_EXECUTABLE}" --release 17 -cp "${X3DRC_JAVA_HOST_JAR}"
                        -d "${_x3drc_scene_classes}" ${_x3drc_scene_java}
                COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/test-stamp"
                DEPENDS ${_x3drc_test_java} ${_x3drc_scene_java} "${X3DRC_JAVA_HOST_JAR}"
                COMMENT "Compiling the Java test Scripts")
            add_custom_target(x3drc_java_test_classes DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/test-stamp")
            add_dependencies(x3drc_java_test_classes x3drc_java_host)
            add_executable(x3drc_script_host_test "${_x3drc}/tests/script_host_test.cpp")
            add_dependencies(x3drc_script_host_test x3drc_java_test_classes)
            target_link_libraries(x3drc_script_host_test PRIVATE x3drc x3d_cpp::sdk x3d_quickjs x3d_doctest_main)
            target_compile_definitions(x3drc_script_host_test PRIVATE
                X3DRC_JAVA="${Java_JAVA_EXECUTABLE}"
                X3DRC_JAVA_HOST_JAR="${X3DRC_JAVA_HOST_JAR}"
                X3DRC_TEST_CLASSES="${_x3drc_test_classes}"
                X3DRC_SCENE_CLASSES="${_x3drc_scene_classes}")
            add_test(NAME x3drc_script_host_test COMMAND x3drc_script_host_test)
            # Its own label: it needs a JDK, which the behavior and sanitizer suites do not.
            set_tests_properties(x3drc_script_host_test PROPERTIES TIMEOUT 300 LABELS java)
        endif()

        # The ECMAScript host on V8 (adapters/x3drc/ecmascript), checked with the
        # shared engine cases Duktape and QuickJS pass.
        find_program(X3DRC_NODE_EXECUTABLE node)
        if(X3DRC_NODE_EXECUTABLE)
            add_executable(x3drc_ecmascript_host_test "${_x3drc}/tests/ecmascript_host_test.cpp")
            target_include_directories(x3drc_ecmascript_host_test PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests")
            target_link_libraries(x3drc_ecmascript_host_test PRIVATE x3drc_script_host x3d_cpp::sdk x3d_doctest_main)
            target_compile_definitions(x3drc_ecmascript_host_test PRIVATE
                X3DRC_NODE="${X3DRC_NODE_EXECUTABLE}"
                X3DRC_NODE_HOST="${_x3drc}/ecmascript/node_host.js")
            # Left out: the heap caps (a host's heap is the engine's own; a
            # browser cannot cap a Worker's) and non-finite outputs (the X3DRC
            # codec refuses NaN and the infinities).
            add_test(NAME x3drc_ecmascript_host_test COMMAND x3drc_ecmascript_host_test
                "--subcase-exclude=scene creation under a heap limit*,T15k: engine-wide memory cap,readback sees node and non-finite*")
            set_tests_properties(x3drc_ecmascript_host_test PROPERTIES TIMEOUT 300)
            if(TARGET x3d_c_static)
                add_executable(x3d_c_script_host_test
                    "${CMAKE_CURRENT_SOURCE_DIR}/adapters/c_api/tests/c_api_script_host_test.cpp")
                target_link_libraries(x3d_c_script_host_test PRIVATE x3d_cpp::c_api_static x3drc_script_host x3d_doctest_main)
                target_compile_definitions(x3d_c_script_host_test PRIVATE
                    X3DRC_NODE="${X3DRC_NODE_EXECUTABLE}"
                    X3DRC_NODE_HOST="${_x3drc}/ecmascript/node_host.js")
                add_test(NAME x3d_c_script_host_test COMMAND x3d_c_script_host_test)
                set_tests_properties(x3d_c_script_host_test PROPERTIES TIMEOUT 120)
            endif()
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
