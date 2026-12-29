# cmake/x3d/picture.cmake — pictures of a running scene for `x3d render` and
# x3drc-serve: the CPU renderer (examples/cpu_raster) as a static library.

add_library(x3d_picture STATIC EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/cpu_raster/cpuraster/Picture.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/cpu_raster/cpuraster/ImageWrite.cpp")
target_include_directories(x3d_picture
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/examples/cpu_raster/cpuraster"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/examples/cpu_raster" "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
target_link_libraries(x3d_picture PUBLIC x3d_cpp::x3d_cpp)
target_compile_features(x3d_picture PUBLIC cxx_std_20)
if(NOT MSVC)
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/examples/cpu_raster/cpuraster/ImageWrite.cpp"
        PROPERTIES COMPILE_OPTIONS "-w") # stb is noisy
endif()
# The PNG and JPEG decoder, whether or not this build offers it to hosts.
if(TARGET x3d_stb)
    target_link_libraries(x3d_picture PRIVATE x3d_stb)
else()
    x3d_add_stb_decoder(x3d_picture_stb EXCLUDE_FROM_ALL)
    if(TARGET x3d_ktx2)
        target_link_libraries(x3d_picture_stb PRIVATE x3d_ktx2)
        target_compile_definitions(x3d_picture_stb PRIVATE X3D_CPP_BUILD_KTX2=1)
    endif()
    target_link_libraries(x3d_picture PRIVATE x3d_picture_stb)
endif()
# The renderer holds the per-pixel code: optimize it when the build type is unset.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES
   AND NOT X3D_CPP_SAN AND NOT X3D_CPP_FUZZ AND NOT MSVC)
    target_compile_options(x3d_picture PRIVATE -O2)
endif()
