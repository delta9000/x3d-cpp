# The native upstream library includes the encoder. Compile the decoder
# translation units directly into the importer (including static SDK installs).
include(FetchContent)
FetchContent_Declare(draco
    URL https://codeload.github.com/google/draco/tar.gz/refs/tags/1.5.9
    URL_HASH SHA256=5b84e0e212ccc7b03ace681760a65a66fe2481a5f54df65154cfc8f0cbb87148
    INACTIVITY_TIMEOUT 60 # a stalled download fails and is tried again
    SOURCE_SUBDIR x3d-populate-only)
x3d_announce_fetch(X3D_CPP_BUILD_DRACO draco "Draco 1.5.9")
FetchContent_MakeAvailable(draco)

set(_draco_sources
    attributes/attribute_octahedron_transform.cc
    attributes/attribute_quantization_transform.cc
    attributes/attribute_transform.cc
    attributes/geometry_attribute.cc
    attributes/point_attribute.cc
    compression/attributes/attributes_decoder.cc
    compression/attributes/kd_tree_attributes_decoder.cc
    compression/attributes/sequential_attribute_decoder.cc
    compression/attributes/sequential_attribute_decoders_controller.cc
    compression/attributes/sequential_integer_attribute_decoder.cc
    compression/attributes/sequential_normal_attribute_decoder.cc
    compression/attributes/sequential_quantization_attribute_decoder.cc
    compression/bit_coders/direct_bit_decoder.cc
    compression/bit_coders/rans_bit_decoder.cc
    compression/bit_coders/symbol_bit_decoder.cc
    compression/decode.cc
    compression/entropy/symbol_decoding.cc
    compression/mesh/mesh_decoder.cc
    compression/mesh/mesh_edgebreaker_decoder.cc
    compression/mesh/mesh_edgebreaker_decoder_impl.cc
    compression/mesh/mesh_sequential_decoder.cc
    compression/point_cloud/point_cloud_decoder.cc
    compression/point_cloud/point_cloud_kd_tree_decoder.cc
    compression/point_cloud/point_cloud_sequential_decoder.cc
    core/bit_utils.cc
    core/data_buffer.cc
    core/decoder_buffer.cc
    core/divide.cc
    core/draco_types.cc
    core/hash_utils.cc
    core/options.cc
    core/quantization_utils.cc
    mesh/corner_table.cc
    mesh/mesh.cc
    mesh/mesh_attribute_corner_table.cc
    metadata/metadata_decoder.cc
    metadata/geometry_metadata.cc
    metadata/metadata.cc
    point_cloud/point_cloud.cc
    compression/point_cloud/algorithms/dynamic_integer_points_kd_tree_decoder.cc)
list(TRANSFORM _draco_sources PREPEND "${draco_SOURCE_DIR}/src/draco/")
add_library(x3d_draco_decoder OBJECT ${_draco_sources})
set_target_properties(x3d_draco_decoder PROPERTIES POSITION_INDEPENDENT_CODE ON)
# glTF bitstream 2.2 and point cloud bitstream 2.3.
file(GENERATE OUTPUT "${draco_BINARY_DIR}/draco/draco_features.h" CONTENT
"#pragma once
#define DRACO_MESH_COMPRESSION_SUPPORTED
#define DRACO_STANDARD_EDGEBREAKER_SUPPORTED
#define DRACO_NORMAL_ENCODING_SUPPORTED
#define DRACO_POINT_CLOUD_COMPRESSION_SUPPORTED
")
foreach(_t IN ITEMS x3d_draco_decoder x3d_cpp_import)
    target_include_directories(${_t} SYSTEM PRIVATE "${draco_SOURCE_DIR}/src" "${draco_BINARY_DIR}")
endforeach()
target_compile_options(x3d_draco_decoder PRIVATE "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>")
target_sources(x3d_cpp_import PRIVATE $<TARGET_OBJECTS:x3d_draco_decoder>)
target_compile_definitions(x3d_cpp_import PRIVATE X3D_HAVE_DRACO=1)
install(FILES "${draco_SOURCE_DIR}/LICENSE" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/x3d_cpp"
    RENAME DRACO_LICENSE)
