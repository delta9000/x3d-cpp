include(src/sources.cmake)
set(_sources ${_x3d_c_sources} ${_x3d_builtin_dsp_sources})

# Reuse the same position-independent objects for both artifacts when the
# compiler uses the same export annotation for archives and shared libraries.
if(NOT WIN32)
    add_library(x3d_c_objects OBJECT ${_sources})
    target_compile_definitions(x3d_c_objects PRIVATE X3D_C_SDK_VERSION="${PROJECT_VERSION}")
    set_target_properties(x3d_c_objects PROPERTIES
        POSITION_INDEPENDENT_CODE ON VISIBILITY_INLINES_HIDDEN ON)
    # libc++ compares type_info by address, so a std::any or field view boxed in
    # the shared node libraries would not match the adapter's own typeid of the
    # same type if that were hidden. There the lists below limit the exports.
    if(NOT APPLE AND NOT X3D_CPP_SHARED_NODES)
        set_target_properties(x3d_c_objects PROPERTIES CXX_VISIBILITY_PRESET hidden)
    endif()
    target_include_directories(x3d_c_objects PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${PROJECT_SOURCE_DIR}/include")
    target_link_libraries(x3d_c_objects PRIVATE x3d_cpp::x3d_cpp x3d_cpp::import)
    set(_sources $<TARGET_OBJECTS:x3d_c_objects>)
endif()

add_library(x3d_c SHARED ${_sources})
add_library(x3d_c_static STATIC ${_sources})
add_library(x3d_cpp::c_api ALIAS x3d_c)
add_library(x3d_cpp::c_api_static ALIAS x3d_c_static)
# The shared library's SOVERSION is the C ABI major the header declares.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/x3d/x3d_c.h" _abi
    REGEX "^#define X3D_C_API_VERSION [0-9]+u$")
string(REGEX REPLACE "^#define X3D_C_API_VERSION ([0-9]+)u$" "\\1" _abi "${_abi}")
set_target_properties(x3d_c PROPERTIES EXPORT_NAME c_api VERSION ${_abi}.0.0 SOVERSION ${_abi})
# Windows finds a DLL next to the executable, not through an rpath: put
# x3d_c.dll beside the tests and tools in the top build directory, or they
# stop at a "DLL not found" dialog.
if(WIN32 AND NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set_target_properties(x3d_c PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()
target_compile_definitions(x3d_c PRIVATE X3D_C_BUILDING_LIBRARY)
foreach(_target IN ITEMS x3d_c x3d_c_static)
    target_compile_definitions(${_target} PRIVATE X3D_C_SDK_VERSION="${PROJECT_VERSION}")
endforeach()
target_compile_definitions(x3d_c_static PUBLIC X3D_C_STATIC)
foreach(_target IN ITEMS x3d_c x3d_c_static)
    target_include_directories(${_target} PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
        PRIVATE "${PROJECT_SOURCE_DIR}/include")
    target_link_libraries(${_target} PRIVATE x3d_cpp::x3d_cpp x3d_cpp::import)
endforeach()

# The optional backend and C ABI tests are declared after this directory.
function(_x3d_c_link_physics)
    if(TARGET x3d_cpp::physics_jolt)
        set_target_properties(x3d_physics_jolt Jolt PROPERTIES POSITION_INDEPENDENT_CODE ON)
        foreach(_target IN ITEMS x3d_c_objects x3d_c x3d_c_static)
            if(TARGET ${_target})
                target_link_libraries(${_target} PRIVATE x3d_cpp::physics_jolt)
            endif()
        endforeach()
        if(TARGET x3d_c_api_doctest)
            target_compile_definitions(x3d_c_api_doctest PRIVATE X3D_HAVE_PHYSICS=1)
        endif()
    endif()
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL _x3d_c_link_physics)

# X3D_CPP_BUILD_EXT adds x3d_load_options.extensions and the built-in STL
# reader for ExternalGeometry; the ext target is declared after this directory.
function(_x3d_c_link_ext)
    if(TARGET x3d_cpp::ext)
        foreach(_target IN ITEMS x3d_c_objects x3d_c x3d_c_static x3d_c_api_doctest)
            if(TARGET ${_target})
                target_link_libraries(${_target} PRIVATE x3d_cpp::ext)
                target_compile_definitions(${_target} PRIVATE X3D_HAVE_EXT=1)
            endif()
        endforeach()
    endif()
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL _x3d_c_link_ext)

# X3D_CPP_BUILD_MPG123 lets an audio-enabled session play MP3 files.
function(_x3d_c_link_mpg123)
    if(TARGET x3d_mpg123)
        foreach(_target IN ITEMS x3d_c_objects x3d_c x3d_c_static)
            if(TARGET ${_target})
                target_link_libraries(${_target} PRIVATE x3d_mpg123)
                target_compile_definitions(${_target} PRIVATE X3D_HAVE_MPG123=1)
            endif()
        endforeach()
    endif()
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL _x3d_c_link_mpg123)

# X3D_CPP_BUILD_PLMPEG adds x3d_movie_open, for MPEG-1 movies.
function(_x3d_c_link_plmpeg)
    if(TARGET x3d_plmpeg)
        set_target_properties(x3d_plmpeg PROPERTIES POSITION_INDEPENDENT_CODE ON)
        foreach(_target IN ITEMS x3d_c_objects x3d_c x3d_c_static)
            if(TARGET ${_target})
                target_link_libraries(${_target} PRIVATE x3d_plmpeg)
                target_compile_definitions(${_target} PRIVATE X3D_HAVE_PLMPEG=1)
            endif()
        endforeach()
        if(TARGET x3d_c_api_doctest)
            target_compile_definitions(x3d_c_api_doctest PRIVATE X3D_HAVE_PLMPEG=1
                X3D_C_TEST_MOVIES="${PROJECT_SOURCE_DIR}/runtime/io/plmpeg/tests/fixtures")
        endif()
    endif()
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL _x3d_c_link_plmpeg)

# X3D_CPP_BUILD_DIS lets a session with a dis_handler use the network.
function(_x3d_c_link_dis)
    if(TARGET x3d_dis_udp)
        set_target_properties(x3d_dis_udp PROPERTIES POSITION_INDEPENDENT_CODE ON)
        foreach(_target IN ITEMS x3d_c_objects x3d_c x3d_c_static)
            if(TARGET ${_target})
                target_link_libraries(${_target} PRIVATE x3d_dis_udp)
            endif()
        endforeach()
    endif()
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL _x3d_c_link_dis)

# x3d_get_build_info reports Draco when the glTF importer links the decoder.
function(_x3d_c_report_draco)
    if(TARGET x3d_draco_decoder)
        foreach(_target IN ITEMS x3d_c_objects x3d_c x3d_c_static)
            if(TARGET ${_target})
                target_compile_definitions(${_target} PRIVATE X3D_C_HAVE_DRACO=1)
            endif()
        endforeach()
    endif()
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL _x3d_c_report_draco)

if(NOT X3D_CPP_SHARED_NODES)
    # A shared C library can also embed the static implementation archives.
    set_target_properties(x3d_cpp_nodes x3d_cpp_authoring_runtime x3d_cpp_runtime x3d_cpp_import
        PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()
# x3d_c.map lists every exported function; the Mach-O list is derived from it.
set(_map "${CMAKE_CURRENT_SOURCE_DIR}/x3d_c.map")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${_map}" "${CMAKE_CURRENT_SOURCE_DIR}/include/x3d/x3d_c.h")
if(APPLE)
    file(STRINGS "${_map}" _symbols REGEX "^    x3d_[a-z0-9_]+;$")
    list(TRANSFORM _symbols REPLACE "^    (x3d_[a-z0-9_]+);$" "_\\1")
    list(JOIN _symbols "\n" _symbols)
    set(_exports "${CMAKE_CURRENT_BINARY_DIR}/x3d_c.exports")
    file(WRITE "${_exports}" "${_symbols}\n")
    target_link_options(x3d_c PRIVATE "LINKER:-exported_symbols_list,${_exports}")
elseif(UNIX)
    if(X3D_CPP_SHARED_NODES)
        file(READ "${_map}" _script)
        string(REPLACE "  local: *;" "    _ZTI*;\n    _ZTS*;\n  local: *;" _script "${_script}")
        set(_map "${CMAKE_CURRENT_BINARY_DIR}/x3d_c_shared_runtime.map")
        file(WRITE "${_map}" "${_script}")
    endif()
    target_link_options(x3d_c PRIVATE "LINKER:--version-script,${_map}")
    set_target_properties(x3d_c PROPERTIES LINK_DEPENDS "${_map}")
endif()

# The install provides the shared library with the runtime linked in, its
# header, and one way in for each kind of build (ADR-0127): the x3d_cpp::c_api
# target for find_package(x3d_cpp), x3d_c.pc for pkg-config, and a Clang module
# map for Swift.
# The static archive stays a build-tree target, and a build with shared runtime
# libraries installs nothing (install.cmake stops it).
if(NOT X3D_CPP_SHARED_NODES)
    install(TARGETS x3d_c EXPORT x3d_cppTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES include/x3d/x3d_c.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/x3d")
    install(FILES include/CX3D/module.modulemap include/CX3D/CX3D.h
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/CX3D")

    # x3d_c.pc finds the prefix from its own place, so that the prefix can move.
    # Absolute install directories, as distributions pass them, stay as they are.
    if(IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
        set(_pc_prefix "${CMAKE_INSTALL_PREFIX}")
        set(_pc_libdir "${CMAKE_INSTALL_LIBDIR}")
    else()
        file(RELATIVE_PATH _pc_prefix "/prefix/${CMAKE_INSTALL_LIBDIR}/pkgconfig" "/prefix")
        string(REGEX REPLACE "/$" "" _pc_prefix "\${pcfiledir}/${_pc_prefix}")
        set(_pc_libdir "\${prefix}/${CMAKE_INSTALL_LIBDIR}")
    endif()
    if(IS_ABSOLUTE "${CMAKE_INSTALL_INCLUDEDIR}")
        set(_pc_includedir "${CMAKE_INSTALL_INCLUDEDIR}")
    else()
        set(_pc_includedir "\${prefix}/${CMAKE_INSTALL_INCLUDEDIR}")
    endif()
    configure_file(x3d_c.pc.in "${CMAKE_CURRENT_BINARY_DIR}/x3d_c.pc" @ONLY)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/x3d_c.pc"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")

    include(CMakePackageConfigHelpers)
    install(EXPORT x3d_cppTargets
        FILE x3d_cppTargets.cmake
        NAMESPACE x3d_cpp::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/x3d_cpp")
    configure_package_config_file(
        "${PROJECT_SOURCE_DIR}/cmake/x3d_cppConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/x3d_cppConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/x3d_cpp")
    # 0.x minors may break the ABI, so a request matches its own minor only.
    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/x3d_cppConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}" COMPATIBILITY SameMinorVersion)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/x3d_cppConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/x3d_cppConfigVersion.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/x3d_cpp")
endif()

# The host interpreter must be able to load the target library. Like the
# installed C library smoke test, it uses an ordinary, uninstrumented host process.
if(X3D_CPP_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING AND NOT X3D_CPP_SAN
        AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}"
        CALL include adapters/c_api/python/tests/register.cmake)
endif()
