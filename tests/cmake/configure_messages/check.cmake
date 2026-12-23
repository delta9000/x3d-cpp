# Configure x3d-cpp with one dependency hidden at a time. Each run must fail
# with a message that names the option and the package to install.
cmake_minimum_required(VERSION 3.21)

function(expect_message name)
    cmake_parse_arguments(PARSE_ARGV 1 _arg "" "" "ARGS;TEXT")
    file(REMOVE_RECURSE "${FIXTURE_BINARY_DIR}/${name}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}"
            -S "${X3D_CPP_SOURCE_DIR}" -B "${FIXTURE_BINARY_DIR}/${name}"
            -G "${FIXTURE_GENERATOR}"
            -DX3D_CPP_BUILD_TESTS=OFF ${_arg_ARGS}
        RESULT_VARIABLE _result OUTPUT_VARIABLE _output ERROR_VARIABLE _output)
    if(_result EQUAL 0)
        message(FATAL_ERROR "${name}: configure succeeded without the dependency")
    endif()
    # CMake wraps message text; compare without the line breaks.
    string(REGEX REPLACE "[ \n]+" " " _output "${_output}")
    foreach(_text IN LISTS _arg_TEXT)
        string(FIND "${_output}" "${_text}" _at)
        if(_at EQUAL -1)
            message(FATAL_ERROR "${name}: the configure output does not hold '${_text}':\n${_output}")
        endif()
    endforeach()
endfunction()

expect_message(git ARGS -DCMAKE_DISABLE_FIND_PACKAGE_Git=ON TEXT "needs git at configure time")
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    expect_message(old_macos ARGS -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 TEXT "needs macOS 13.3 or later")
endif()
expect_message(curl ARGS -DX3D_CPP_BUILD_CURL=ON -DCMAKE_DISABLE_FIND_PACKAGE_CURL=ON
    TEXT "X3D_CPP_BUILD_CURL=ON needs" libcurl4-openssl-dev)
expect_message(proj ARGS -DX3D_CPP_BUILD_PROJ=ON -DCMAKE_DISABLE_FIND_PACKAGE_PROJ=ON
    TEXT "X3D_CPP_BUILD_PROJ=ON needs" libproj-dev)
expect_message(mpg123 ARGS -DX3D_CPP_BUILD_MPG123=ON -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON
    TEXT "X3D_CPP_BUILD_MPG123=ON needs" libmpg123-dev)
expect_message(assimp ARGS -DX3D_CPP_BUILD_ASSIMP=ON -DCMAKE_DISABLE_FIND_PACKAGE_assimp=ON
    TEXT "X3D_CPP_BUILD_ASSIMP=ON needs" libassimp-dev)
expect_message(engine ARGS -DX3D_CPP_BUILD_C_API=ON -DX3D_C_API_SCRIPT_ENGINE=DUKTAPE
    TEXT "needs -DX3D_CPP_BUILD_DUKTAPE=ON")
