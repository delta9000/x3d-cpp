# cmake/x3d/ext.cmake — the opt-in x3d::runtime::ext extensions (X3D_CPP_BUILD_EXT)
# and their tests.

# Extension dependencies point toward core; core must not include ext. Default
# OFF; tests register only inside this block. Build with -DX3D_CPP_BUILD_EXT=ON
# or the `ext` preset (`mise run build-ext`, part of `mise run ci`).
if(X3D_CPP_BUILD_EXT)
    add_library(x3d_cpp_ext INTERFACE)
    add_library(x3d_cpp::ext ALIAS x3d_cpp_ext)
    target_include_directories(x3d_cpp_ext INTERFACE
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext/codecs>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
    # Scenes name the fallback PROTOs by URL; hosts resolve them from here.
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext/protos/cave-fallbacks.x3d"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/x3d_cpp/ext")
    target_compile_features(x3d_cpp_ext INTERFACE cxx_std_20)
    # Ext code may #include PackedMesh.hpp, Aabb.hpp, etc. from core.
    target_link_libraries(x3d_cpp_ext INTERFACE x3d_cpp::x3d_cpp)

    # Ext tests — registered inside the quarantine block only.
    if(X3D_CPP_BUILD_TESTS)
        enable_testing()

        add_executable(x3d_ext_stl_reader
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext/tests/stl_reader_test.cpp")
        target_link_libraries(x3d_ext_stl_reader PRIVATE x3d_cpp::ext x3d_doctest_main)
        add_test(NAME x3d_ext_stl_reader COMMAND x3d_ext_stl_reader)
        # examples/embed_minimal/ext.cpp reads the fallback PROTOs from a directory.
        add_executable(x3d_ext_embed_example
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/embed_minimal/ext.cpp")
        target_link_libraries(x3d_ext_embed_example PRIVATE x3d_cpp::sdk x3d_cpp::ext)
        add_test(NAME x3d_ext_embed_example
            COMMAND x3d_ext_embed_example "${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext/protos")

        # STL writer round-trip test: writeStlBinary → parseStlBinary (bit-exact).
        # Uses StlReader (ext-gated) to validate the writer output.
        add_executable(x3d_stl_write_test
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/stl_write_test.cpp")
        target_include_directories(x3d_stl_write_test PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli")
        target_link_libraries(x3d_stl_write_test PRIVATE x3d_cpp::ext x3d_doctest_main)
        add_test(NAME x3d_stl_write_test COMMAND x3d_stl_write_test)

        # Extract self-oracle: X3D → writeStlBinary → parseStlBinary → compare.
        # Proves extract path agrees with StlReader end-to-end.
        add_executable(x3d_extract_oracle_test
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/extract_oracle_test.cpp")
        target_include_directories(x3d_extract_oracle_test PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli")
        target_link_libraries(x3d_extract_oracle_test PRIVATE x3d_cpp::ext)
        add_test(NAME x3d_extract_oracle_test
            COMMAND x3d_extract_oracle_test
                "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/fixtures/simple.x3d"
                "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/fixtures/validate-clean.x3d")

        add_executable(x3d_ext_external_geometry_node
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext/tests/external_geometry_node_test.cpp")
        target_link_libraries(x3d_ext_external_geometry_node PRIVATE x3d_cpp::ext x3d_doctest_main)
        add_test(NAME x3d_ext_external_geometry_node COMMAND x3d_ext_external_geometry_node)

        add_executable(x3d_ext_external_geometry_roundtrip
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext/tests/external_geometry_roundtrip_test.cpp")
        target_link_libraries(x3d_ext_external_geometry_roundtrip PRIVATE x3d_cpp::ext x3d_doctest_main)
        add_test(NAME x3d_ext_external_geometry_roundtrip COMMAND x3d_ext_external_geometry_roundtrip)

        # Lazy ExternalGeometry materialization.
        add_executable(x3d_ext_external_geometry_e2e
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext/tests/external_geometry_e2e_test.cpp")
        target_link_libraries(x3d_ext_external_geometry_e2e PRIVATE x3d_cpp::ext x3d_doctest_main)
        add_test(NAME x3d_ext_external_geometry_e2e COMMAND x3d_ext_external_geometry_e2e)

        add_executable(x3d_ext_extension_registration
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext/tests/extension_registration_test.cpp")
        target_link_libraries(x3d_ext_extension_registration PRIVATE x3d_cpp::ext x3d_doctest_main)
        add_test(NAME x3d_ext_extension_registration COMMAND x3d_ext_extension_registration)

        add_executable(x3d_ext_cave_tests
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext/tests/cave_extensions_test.cpp")
        target_link_libraries(x3d_ext_cave_tests PRIVATE x3d_cpp::ext x3d_doctest_main)
        target_compile_definitions(x3d_ext_cave_tests PRIVATE
            X3D_EXT_PROTO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/runtime/ext/protos")
        # One CTest case per doctest case; each case is in a test suite named
        # after it. The pass expression also fails a filter that matches nothing.
        foreach(_case proto_routes room_same_tick tracking_lifecycle invalid_room room_placement placement_cache placement_idle placement_inline placement_geolod fallback recursive_resolver input_diagnostics
                room_rotation_order room_drift placement_fields placement_inline_same_tick
                metadata)
            add_test(NAME x3d_ext_cave_${_case}
                COMMAND x3d_ext_cave_tests --test-suite=${_case})
            set_tests_properties(x3d_ext_cave_${_case} PROPERTIES
                PASS_REGULAR_EXPRESSION "test cases: +1 \\| +1 passed \\| +0 failed")
        endforeach()

        # One aggregate so `mise run build-ext` and the GitHub ext-gate job
        # build exactly the executables registered above (ctest --preset ext).
        add_custom_target(x3d_ext_tests DEPENDS
            x3d_ext_stl_reader x3d_ext_embed_example x3d_stl_write_test x3d_extract_oracle_test
            x3d_ext_external_geometry_node x3d_ext_external_geometry_roundtrip
            x3d_ext_external_geometry_e2e x3d_ext_extension_registration
            x3d_ext_cave_tests)
        if(TARGET x3d_c_api_doctest)
            add_dependencies(x3d_ext_tests x3d_c_api_doctest)
        endif()
    endif()
endif()
