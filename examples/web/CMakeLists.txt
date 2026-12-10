# The x3d-cpp C ABI compiled to WebAssembly for the browser viewer and the
# WebGPU renderer. Configure with emcmake; `mise run web` drives it.
cmake_minimum_required(VERSION 3.21)
project(x3d_web LANGUAGES CXX C)
set(X3D_CPP_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "x3d-cpp checkout")
# gen_bindings.py writes x3d_c.js, x3d_c.exports and layout_check.c here.
set(X3D_WEB_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/gen" CACHE PATH "Generated binding directory")
set(X3D_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(X3D_CPP_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(X3D_CPP_PER_HEADER_CHECKS OFF CACHE BOOL "" FORCE)
set(X3D_CPP_SHARED_NODES OFF CACHE BOOL "" FORCE)
# Scripts run on QuickJS, which builds for wasm without platform code.
set(X3D_CPP_BUILD_SCRIPT OFF CACHE BOOL "" FORCE)
set(X3D_CPP_BUILD_QUICKJS ON CACHE BOOL "" FORCE)
set(X3D_WASM_EH "-fwasm-exceptions" CACHE STRING "Exception model")
set(X3D_WASM_OPT "-Oz" CACHE STRING "Optimisation level")
option(X3D_WASM_LTO "Link-time optimisation" ON)
add_compile_options(${X3D_WASM_EH} ${X3D_WASM_OPT})
if(X3D_WASM_LTO)
  add_compile_options(-flto)
  add_link_options(-flto)
endif()
add_subdirectory(${X3D_CPP_SOURCE_DIR} x3d EXCLUDE_FROM_ALL)
set(CAPI ${X3D_CPP_SOURCE_DIR}/adapters/c_api)
add_executable(x3d_viewer ${CAPI}/src/x3d_c.cpp ${CAPI}/src/field_value.cpp
               ${X3D_WEB_GEN_DIR}/layout_check.c)
target_include_directories(x3d_viewer PRIVATE ${CAPI}/include ${CAPI}/src ${X3D_CPP_SOURCE_DIR}/include)
target_compile_definitions(x3d_viewer PRIVATE X3D_C_STATIC X3D_C_SCRIPT_QUICKJS)
target_link_libraries(x3d_viewer PRIVATE x3d_cpp::x3d_cpp x3d_quickjs)
file(READ ${X3D_WEB_GEN_DIR}/x3d_c.exports EXPORTS)
string(STRIP "${EXPORTS}" EXPORTS)
target_link_options(x3d_viewer PRIVATE ${X3D_WASM_EH} ${X3D_WASM_OPT}
  -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createX3D -sENVIRONMENT=web,worker,node
  -sALLOW_MEMORY_GROWTH=1 -sALLOW_TABLE_GROWTH=1 -sSTACK_SIZE=2097152 -sFILESYSTEM=0 --no-entry
  -sEXPORTED_FUNCTIONS=${EXPORTS}
  -sEXPORTED_RUNTIME_METHODS=HEAP8,HEAPU8,HEAP16,HEAPU16,HEAP32,HEAPU32,HEAPF32,HEAPF64,UTF8ToString,stringToUTF8,lengthBytesUTF8,addFunction,removeFunction)
set_target_properties(x3d_viewer PROPERTIES SUFFIX ".js")
