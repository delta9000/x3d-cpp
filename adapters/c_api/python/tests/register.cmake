find_package(Python3 3.10 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_executable(x3d_c_python_dump "${CMAKE_CURRENT_LIST_DIR}/dump.c")
    set_target_properties(x3d_c_python_dump PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
    target_link_libraries(x3d_c_python_dump PRIVATE x3d_cpp::c_api)
    add_dependencies(x3d_c_api_test x3d_c_python_dump)
    add_test(NAME x3d_c_python COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/test_binding.py" "$<TARGET_FILE:x3d_c>" "$<TARGET_FILE:x3d_c_python_dump>")
    add_test(NAME x3d_c_python_examples COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/test_examples.py" "$<TARGET_FILE:x3d_c>")
    set_tests_properties(x3d_c_python x3d_c_python_examples PROPERTIES LABELS behavior)
    if(TARGET x3drc)
        add_test(NAME x3d_c_python_x3drc COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_LIST_DIR}/test_x3drc.py" "$<TARGET_FILE:x3d_c>")
        set_tests_properties(x3d_c_python_x3drc PROPERTIES LABELS behavior TIMEOUT 40)
    endif()
endif()
