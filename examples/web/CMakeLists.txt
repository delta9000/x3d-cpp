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
# x3d_viewer runs Scripts on QuickJS, which builds for wasm without platform
# code; x3d_viewer_pagejs leaves QuickJS out and runs them in Workers on the
# page's engine through an x3d_script_host (web/x3d-script-host.js).
set(X3D_CPP_BUILD_QUICKJS ON CACHE BOOL "" FORCE)
# Streamed 3D Tiles content is commonly Draco-compressed (KHR_draco_mesh_compression).
set(X3D_CPP_BUILD_DRACO ON CACHE BOOL "" FORCE)
# Rigid bodies (ISO/IEC 19775-1 clause 37) on Jolt, single-threaded.
set(X3D_CPP_BUILD_PHYSICS ON CACHE BOOL "" FORCE)
set(X3D_WASM_EH "-fwasm-exceptions" CACHE STRING "Exception model")
set(X3D_WASM_OPT "-Oz" CACHE STRING "Optimisation level")
option(X3D_WASM_LTO "Link-time optimisation" ON)
add_compile_options(${X3D_WASM_EH} ${X3D_WASM_OPT})
if(X3D_WASM_LTO)
  add_compile_options(-flto)
  add_link_options(-flto)
endif()
add_subdirectory(${X3D_CPP_SOURCE_DIR} x3d EXCLUDE_FROM_ALL)
# The web targets compile the built-in DSP backend and its node files directly.
get_directory_property(_dsp_nodes DIRECTORY "${X3D_CPP_SOURCE_DIR}" DEFINITION _x3d_builtin_dsp_nodes)
set(CAPI ${X3D_CPP_SOURCE_DIR}/adapters/c_api)
include("${CAPI}/src/sources.cmake")
set(X3DRC ${X3D_CPP_SOURCE_DIR}/adapters/x3drc)
file(READ ${X3D_WEB_GEN_DIR}/x3d_c.exports EXPORTS)
string(STRIP "${EXPORTS}" EXPORTS)
foreach(_viewer IN ITEMS x3d_viewer x3d_viewer_pagejs)
  add_executable(${_viewer} ${_x3d_c_sources}
                 ${X3D_CPP_SOURCE_DIR}/runtime/sound/dsp/BuiltinDspBackend.cpp
                 ${_dsp_nodes} ${X3D_WEB_GEN_DIR}/layout_check.c)
  target_include_directories(${_viewer} PRIVATE ${CAPI}/include ${CAPI}/src ${X3D_CPP_SOURCE_DIR}/include)
  target_link_options(${_viewer} PRIVATE ${X3D_WASM_EH} ${X3D_WASM_OPT}
    -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createX3D -sENVIRONMENT=web,worker,node
    -sALLOW_MEMORY_GROWTH=1 -sALLOW_TABLE_GROWTH=1 -sSTACK_SIZE=2097152 -sFILESYSTEM=0 --no-entry
    -sEXPORTED_FUNCTIONS=${EXPORTS}
    -sEXPORTED_RUNTIME_METHODS=HEAP8,HEAPU8,HEAP16,HEAPU16,HEAP32,HEAPU32,HEAPF32,HEAPF64,UTF8ToString,stringToUTF8,lengthBytesUTF8,addFunction,removeFunction)
  set_target_properties(${_viewer} PROPERTIES SUFFIX ".js")
endforeach()
# x3d_get_build_info reports the SDK release and the linked Draco decoder.
get_directory_property(_x3d_version DIRECTORY "${X3D_CPP_SOURCE_DIR}" DEFINITION PROJECT_VERSION)
foreach(_viewer IN ITEMS x3d_viewer x3d_viewer_pagejs)
  target_compile_definitions(${_viewer} PRIVATE X3D_C_SDK_VERSION="${_x3d_version}")
  if(TARGET x3d_draco_decoder)
    target_compile_definitions(${_viewer} PRIVATE X3D_C_HAVE_DRACO=1)
  endif()
endforeach()
target_compile_definitions(x3d_viewer PRIVATE X3D_C_STATIC X3D_C_SCRIPT_QUICKJS)
target_link_libraries(x3d_viewer PRIVATE x3d_cpp::x3d_cpp x3d_cpp::import x3d_cpp::physics_jolt x3d_quickjs)
# ProxyScriptEngine without its child-process link.
target_sources(x3d_viewer_pagejs PRIVATE ${X3DRC}/src/address.cpp ${X3DRC}/src/codec.cpp
               ${X3DRC}/src/script_host.cpp)
target_include_directories(x3d_viewer_pagejs PRIVATE ${X3DRC}/include ${X3DRC}/src)
target_compile_definitions(x3d_viewer_pagejs PRIVATE X3D_C_STATIC X3D_C_SCRIPT_HOST)
target_link_libraries(x3d_viewer_pagejs PRIVATE x3d_cpp::x3d_cpp x3d_cpp::import x3d_cpp::physics_jolt)
