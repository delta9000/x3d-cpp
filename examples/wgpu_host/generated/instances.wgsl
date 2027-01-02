struct Material_std430_0
{
    @align(16) diffuse_0 : vec4<f32>,
    @align(16) emissive_0 : vec3<f32>,
    @align(4) ambientIntensity_0 : f32,
    @align(16) specular_0 : vec3<f32>,
    @align(4) shininess_0 : f32,
    @align(16) metallic_0 : f32,
    @align(4) roughness_0 : f32,
    @align(8) normalScale_0 : f32,
    @align(4) occlusionStrength_0 : f32,
};

struct Item_std430_0
{
    @align(16) slot_0 : u32,
    @align(16) material_0 : Material_std430_0,
    @align(16) backMaterial_0 : Material_std430_0,
    @align(16) shading_0 : u32,
    @align(4) hasColors_0 : u32,
    @align(8) lightStart_0 : u32,
    @align(4) hasNormals_0 : u32,
    @align(16) fogColor_0 : vec3<f32>,
    @align(4) fogType_0 : f32,
    @align(16) fogRange_0 : f32,
    @align(4) clipCount_0 : u32,
    @align(8) alphaMode_0 : u32,
    @align(4) alphaCutoff_0 : f32,
    @align(16) coords3_0 : u32,
    @align(4) projectorMask_0 : u32,
    @align(8) glyph_0 : u32,
    @align(4) indexed_0 : u32,
    @align(16) clip_0 : array<vec4<f32>, i32(6)>,
    @align(16) hatchColor_0 : vec3<f32>,
    @align(4) hatchStyle_0 : i32,
    @align(16) filled_0 : u32,
    @align(4) hatched_0 : u32,
    @align(8) hasBack_0 : u32,
    @align(4) framebufferHeight_0 : i32,
    @align(16) pointAttenuation_0 : vec3<f32>,
    @align(4) lineWidth_0 : f32,
    @align(16) pointScale_0 : f32,
    @align(4) pointMin_0 : f32,
    @align(8) pointMax_0 : f32,
    @align(4) pointSprite_0 : u32,
    @align(16) primitiveBlend_0 : u32,
    @align(4) envStart_0 : u32,
    @align(8) envCount_0 : u32,
    @align(16) padding_0 : vec4<u32>,
};

@binding(0) @group(1) var<storage, read> items_0 : array<Item_std430_0>;

struct _MatrixStorage_float4x4std430_0
{
    @align(16) data_0 : array<vec4<f32>, i32(4)>,
};

struct Transform_std430_0
{
    @align(16) model_0 : _MatrixStorage_float4x4std430_0,
    @align(16) normalModel_0 : _MatrixStorage_float4x4std430_0,
};

@binding(1) @group(1) var<storage, read> transforms_0 : array<Transform_std430_0>;

struct _MatrixStorage_float4x4std140_0
{
    @align(16) data_1 : array<vec4<f32>, i32(4)>,
};

struct Projector_std140_0
{
    @align(16) view_0 : _MatrixStorage_float4x4std140_0,
    @align(16) proj_0 : _MatrixStorage_float4x4std140_0,
    @align(16) region_0 : vec4<f32>,
    @align(16) wrap_0 : vec2<u32>,
    @align(8) mag_0 : u32,
    @align(4) parallel_0 : u32,
    @align(16) border_0 : vec4<f32>,
    @align(16) near_0 : f32,
    @align(4) far_0 : f32,
    @align(8) shadowIntensity_0 : f32,
    @align(4) inverseScale_0 : f32,
    @align(16) at_0 : vec4<f32>,
    @align(16) color_0 : vec4<f32>,
    @align(16) ambient_0 : vec4<f32>,
    @align(16) pad2_0 : vec4<f32>,
};

struct _Array_std140_Projector4_0
{
    @align(16) data_2 : array<Projector_std140_0, i32(4)>,
};

struct _MatrixStorage_float3x3std140_0
{
    @align(16) data_3 : array<vec4<f32>, i32(3)>,
};

struct _Array_std140_matrixx3Cfloatx2C4x2C4x3E48_0
{
    @align(16) data_4 : array<_MatrixStorage_float4x4std140_0, i32(48)>,
};

struct Frame_std140_0
{
    @align(16) view_1 : _MatrixStorage_float4x4std140_0,
    @align(16) proj_1 : _MatrixStorage_float4x4std140_0,
    @align(16) numLights_0 : u32,
    @align(4) headlight_0 : u32,
    @align(8) numProjectors_0 : u32,
    @align(4) splatDepth_0 : u32,
    @align(16) viewport_0 : vec2<f32>,
    @align(8) origin_0 : vec2<f32>,
    @align(16) projectors_0 : _Array_std140_Projector4_0,
    @align(16) eyeToWorld_0 : _MatrixStorage_float3x3std140_0,
    @align(16) shadowClip_0 : _Array_std140_matrixx3Cfloatx2C4x2C4x3E48_0,
};

@binding(0) @group(0) var<uniform> F_0 : Frame_std140_0;
@binding(2) @group(1) var<storage, read> slots_0 : array<u32>;

@binding(1) @group(3) var<storage, read> indices_0 : array<u32>;

@binding(0) @group(3) var<storage, read> verts_0 : array<f32>;

@binding(2) @group(3) var<storage, read> dash_0 : array<f32>;

struct Tex_std140_0
{
    @align(16) size_0 : vec2<f32>,
    @align(8) levels_0 : u32,
    @align(4) bound_0 : u32,
    @align(16) wrap_1 : vec2<u32>,
    @align(8) mag_1 : u32,
    @align(4) minf_0 : u32,
    @align(16) border_1 : vec4<f32>,
    @align(16) channel_0 : u32,
    @align(4) aniso_0 : f32,
    @align(8) modeRGB_0 : u32,
    @align(4) modeA_0 : u32,
    @align(16) source_0 : u32,
    @align(4) func_0 : u32,
    @align(8) genMode_0 : u32,
    @align(4) kind_0 : u32,
    @align(16) factor_0 : vec4<f32>,
    @align(16) gp0_0 : vec4<f32>,
    @align(16) gp1_0 : vec4<f32>,
    @align(16) gx0_0 : vec4<f32>,
    @align(16) gx1_0 : vec4<f32>,
    @align(16) gx2_0 : vec4<f32>,
    @align(16) m3d_0 : _MatrixStorage_float4x4std140_0,
    @align(16) faces_0 : array<vec4<f32>, i32(6)>,
    @align(16) srgb_0 : u32,
    @align(4) pad0b_0 : u32,
    @align(8) pad1b_0 : u32,
    @align(4) pad2b_0 : u32,
};

struct _Array_std140_Tex10_0
{
    @align(16) data_5 : array<Tex_std140_0, i32(10)>,
};

struct Texs_std140_0
{
    @align(16) t_0 : _Array_std140_Tex10_0,
    @align(16) stages_0 : u32,
    @align(4) pad0_0 : u32,
    @align(8) pad1_0 : u32,
    @align(4) pad2_1 : u32,
};

@binding(0) @group(2) var<uniform> T_0 : Texs_std140_0;
@binding(1) @group(2) var t0_0 : texture_2d_array<f32>;

@binding(2) @group(2) var t1_0 : texture_2d_array<f32>;

@binding(3) @group(2) var t2_0 : texture_2d_array<f32>;

@binding(4) @group(2) var t3_0 : texture_2d_array<f32>;

@binding(5) @group(2) var t4_0 : texture_2d_array<f32>;

@binding(6) @group(2) var t5_0 : texture_2d_array<f32>;

@binding(7) @group(2) var t6_0 : texture_2d_array<f32>;

@binding(8) @group(2) var t7_0 : texture_2d_array<f32>;

@binding(9) @group(2) var t8_0 : texture_2d_array<f32>;

@binding(10) @group(2) var t9_0 : texture_2d_array<f32>;

@binding(8) @group(0) var<storage, read> lightIndices_0 : array<u32>;

struct _MatrixStorage_float3x3std430_0
{
    @align(16) data_6 : array<vec3<f32>, i32(3)>,
};

struct Light_std430_0
{
    @align(16) dir_0 : vec3<f32>,
    @align(4) kind_1 : f32,
    @align(16) pos_0 : vec3<f32>,
    @align(4) radius_0 : f32,
    @align(16) color_1 : vec3<f32>,
    @align(4) beam_0 : f32,
    @align(16) ambient_1 : vec3<f32>,
    @align(4) cutoff_0 : f32,
    @align(16) atten_0 : vec3<f32>,
    @align(4) shadowIntensity_1 : f32,
    @align(16) eyeToFalloff_0 : _MatrixStorage_float3x3std430_0,
    @align(16) firstFace_0 : u32,
    @align(4) faceCount_0 : u32,
};

@binding(7) @group(0) var<storage, read> lights_0 : array<Light_std430_0>;

@binding(6) @group(0) var shadowDepth_0 : texture_depth_2d_array;

@binding(1) @group(0) var projectorAtlas_0 : texture_2d<f32>;

struct ProjectorNode_std430_0
{
    @align(16) a_0 : vec3<f32>,
    @align(4) skip_0 : u32,
    @align(16) b_0 : vec3<f32>,
    @align(16) c_0 : vec3<f32>,
};

@binding(9) @group(0) var<storage, read> projectorNodes_0 : array<ProjectorNode_std430_0>;

@binding(4) @group(0) var<storage, read> envIndices_0 : array<u32>;

struct EnvironmentLight_std430_0
{
    @align(16) environmentToWorld_0 : _MatrixStorage_float3x3std430_0,
    @align(16) direct_0 : vec3<f32>,
    @align(4) diffuseWorld_0 : u32,
    @align(16) ambient_2 : vec3<f32>,
    @align(4) specularWorld_0 : u32,
    @align(16) region_1 : vec2<u32>,
    @align(8) hasSpecular_0 : u32,
    @align(4) nearestMask_0 : u32,
    @align(16) faceSize_0 : array<vec2<u32>, i32(6)>,
    @align(16) sh_0 : array<vec4<f32>, i32(9)>,
};

@binding(3) @group(0) var<storage, read> environment_0 : array<EnvironmentLight_std430_0>;

@binding(5) @group(0) var specularAtlas_0 : texture_2d_array<f32>;

@binding(2) @group(0) var glyphAtlas_0 : texture_2d<f32>;

const offsets_0 : array<vec2<f32>, i32(4)> = array<vec2<f32>, i32(4)>( vec2<f32>(-0.125f, 0.375f), vec2<f32>(0.375f, 0.125f), vec2<f32>(-0.375f, -0.125f), vec2<f32>(0.125f, -0.375f) );
const corners_0 : array<u32, i32(6)> = array<u32, i32(6)>( u32(0), u32(1), u32(2), u32(2), u32(1), u32(3) );
override wideVertex : bool = false;

const samples_0 : array<vec2<f32>, i32(4)> = array<vec2<f32>, i32(4)>( vec2<f32>(-0.125f, -0.375f), vec2<f32>(0.375f, -0.125f), vec2<f32>(-0.375f, 0.125f), vec2<f32>(0.125f, 0.375f) );
override wideLine : bool = false;

override byteTarget : bool = true;

override smoothText : bool = false;

override fullCoverage : bool = false;

override plainTextures : bool = false;

override classicSurface : bool = false;

const corners_1 : array<u32, i32(6)> = array<u32, i32(6)>( u32(0), u32(1), u32(2), u32(2), u32(1), u32(3) );
const around_0 : array<vec2<f32>, i32(6)> = array<vec2<f32>, i32(6)>( vec2<f32>(-1.0f, -1.0f), vec2<f32>(1.0f, -1.0f), vec2<f32>(1.0f, -1.0f), vec2<f32>(1.0f, 1.0f), vec2<f32>(-1.0f, 1.0f), vec2<f32>(-1.0f, 1.0f) );
const fan_0 : array<u32, i32(12)> = array<u32, i32(12)>( u32(0), u32(1), u32(2), u32(0), u32(2), u32(3), u32(0), u32(3), u32(4), u32(0), u32(4), u32(5) );
const corners_2 : array<u32, i32(6)> = array<u32, i32(6)>( u32(0), u32(1), u32(2), u32(2), u32(1), u32(3) );
var<private> placement_0 : u32;

fn itemModel_0() -> mat4x4<f32>
{
    var _S1 : Transform_std430_0 = transforms_0[items_0[placement_0].slot_0];
    return mat4x4<f32>(_S1.model_0.data_0[i32(0)][i32(0)], _S1.model_0.data_0[i32(0)][i32(1)], _S1.model_0.data_0[i32(0)][i32(2)], _S1.model_0.data_0[i32(0)][i32(3)], _S1.model_0.data_0[i32(1)][i32(0)], _S1.model_0.data_0[i32(1)][i32(1)], _S1.model_0.data_0[i32(1)][i32(2)], _S1.model_0.data_0[i32(1)][i32(3)], _S1.model_0.data_0[i32(2)][i32(0)], _S1.model_0.data_0[i32(2)][i32(1)], _S1.model_0.data_0[i32(2)][i32(2)], _S1.model_0.data_0[i32(2)][i32(3)], _S1.model_0.data_0[i32(3)][i32(0)], _S1.model_0.data_0[i32(3)][i32(1)], _S1.model_0.data_0[i32(3)][i32(2)], _S1.model_0.data_0[i32(3)][i32(3)]);
}

fn snappedPosition_0( c_1 : vec4<f32>) -> vec4<f32>
{
    var _S2 : f32 = c_1.w;
    if((_S2 <= 0.0f))
    {
        return c_1;
    }
    var _S3 : vec2<f32> = vec2<f32>(8.0f) * F_0.viewport_0;
    var _S4 : vec2<f32> = vec2<f32>(_S2);
    var _S5 : vec2<f32> = vec2<f32>(1.0f);
    return vec4<f32>((floor((c_1.xy / _S4 + _S5) * _S3 + vec2<f32>(0.5f)) / _S3 - _S5) * _S4, c_1.zw);
}

struct vertexOutput_0
{
    @builtin(position) output_0 : vec4<f32>,
};

struct vertexInput_0
{
    @location(0) p_0 : vec3<f32>,
};

@vertex
fn vsDepth( _S6 : vertexInput_0, @builtin(instance_index) instance_0 : u32) -> vertexOutput_0
{
    placement_0 = instance_0;
    var _S7 : vertexOutput_0 = vertexOutput_0( snappedPosition_0(((((((mat4x4<f32>(F_0.proj_1.data_1[i32(0)][i32(0)], F_0.proj_1.data_1[i32(0)][i32(1)], F_0.proj_1.data_1[i32(0)][i32(2)], F_0.proj_1.data_1[i32(0)][i32(3)], F_0.proj_1.data_1[i32(1)][i32(0)], F_0.proj_1.data_1[i32(1)][i32(1)], F_0.proj_1.data_1[i32(1)][i32(2)], F_0.proj_1.data_1[i32(1)][i32(3)], F_0.proj_1.data_1[i32(2)][i32(0)], F_0.proj_1.data_1[i32(2)][i32(1)], F_0.proj_1.data_1[i32(2)][i32(2)], F_0.proj_1.data_1[i32(2)][i32(3)], F_0.proj_1.data_1[i32(3)][i32(0)], F_0.proj_1.data_1[i32(3)][i32(1)], F_0.proj_1.data_1[i32(3)][i32(2)], F_0.proj_1.data_1[i32(3)][i32(3)])) * ((((mat4x4<f32>(F_0.view_1.data_1[i32(0)][i32(0)], F_0.view_1.data_1[i32(0)][i32(1)], F_0.view_1.data_1[i32(0)][i32(2)], F_0.view_1.data_1[i32(0)][i32(3)], F_0.view_1.data_1[i32(1)][i32(0)], F_0.view_1.data_1[i32(1)][i32(1)], F_0.view_1.data_1[i32(1)][i32(2)], F_0.view_1.data_1[i32(1)][i32(3)], F_0.view_1.data_1[i32(2)][i32(0)], F_0.view_1.data_1[i32(2)][i32(1)], F_0.view_1.data_1[i32(2)][i32(2)], F_0.view_1.data_1[i32(2)][i32(3)], F_0.view_1.data_1[i32(3)][i32(0)], F_0.view_1.data_1[i32(3)][i32(1)], F_0.view_1.data_1[i32(3)][i32(2)], F_0.view_1.data_1[i32(3)][i32(3)])) * (itemModel_0()))))))) * (vec4<f32>(_S6.p_0, 1.0f))))) );
    return _S7;
}

struct VOut_0
{
    @builtin(position) clip_1 : vec4<f32>,
    @interpolate(flat) @location(4) frame_0 : vec4<f32>,
    @location(0) posEye_0 : vec3<f32>,
    @location(1) normalEye_0 : vec3<f32>,
    @location(2) color_2 : vec4<f32>,
    @location(3) posWorld_0 : vec3<f32>,
    @location(5) uv01_0 : vec4<f32>,
    @location(6) uv23_0 : vec4<f32>,
    @location(7) posLocal_0 : vec3<f32>,
    @location(8) normalLocal_0 : vec3<f32>,
    @location(9) tc3aFog_0 : vec4<f32>,
    @location(10) tc3b_0 : vec3<f32>,
    @location(11) tc3c_0 : vec3<f32>,
    @location(12) tc3d_0 : vec3<f32>,
    @location(13) weights_0 : vec4<f32>,
    @interpolate(flat) @location(14) slot_1 : u32,
};

fn VOut_x24init_0( clip_2 : vec4<f32>,  frame_1 : vec4<f32>,  posEye_1 : vec3<f32>,  normalEye_1 : vec3<f32>,  color_3 : vec4<f32>,  posWorld_1 : vec3<f32>,  uv01_1 : vec4<f32>,  uv23_1 : vec4<f32>,  posLocal_1 : vec3<f32>,  normalLocal_1 : vec3<f32>,  tc3aFog_1 : vec4<f32>,  tc3b_1 : vec3<f32>,  tc3c_1 : vec3<f32>,  tc3d_1 : vec3<f32>,  weights_1 : vec4<f32>,  slot_2 : u32) -> VOut_0
{
    var _S8 : VOut_0;
    _S8.clip_1 = clip_2;
    _S8.frame_0 = frame_1;
    _S8.posEye_0 = posEye_1;
    _S8.normalEye_0 = normalEye_1;
    _S8.color_2 = color_3;
    _S8.posWorld_0 = posWorld_1;
    _S8.uv01_0 = uv01_1;
    _S8.uv23_0 = uv23_1;
    _S8.posLocal_0 = posLocal_1;
    _S8.normalLocal_0 = normalLocal_1;
    _S8.tc3aFog_0 = tc3aFog_1;
    _S8.tc3b_0 = tc3b_1;
    _S8.tc3c_0 = tc3c_1;
    _S8.tc3d_0 = tc3d_1;
    _S8.weights_0 = weights_1;
    _S8.slot_1 = slot_2;
    return _S8;
}

override shadowPass : bool = false;

fn product_0( a_1 : vec4<f32>,  b_1 : f32) -> vec4<f32>
{
    var _S9 : vec4<f32> = a_1 * vec4<f32>(b_1);
    var _S10 : vec4<f32> = vec4<f32>(0.0f);
    return select(_S9, _S10, _S9 == _S10);
}

fn transformColumn_0( m_0 : mat4x4<f32>,  v_0 : vec4<f32>) -> vec4<f32>
{
    return product_0(m_0[i32(0)], v_0.x) + product_0(m_0[i32(1)], v_0.y) + product_0(m_0[i32(2)], v_0.z) + product_0(m_0[i32(3)], v_0.w);
}

fn clipColumn_0( v_1 : vec4<f32>) -> vec4<f32>
{
    return transformColumn_0(mat4x4<f32>(F_0.proj_1.data_1[i32(0)][i32(0)], F_0.proj_1.data_1[i32(0)][i32(1)], F_0.proj_1.data_1[i32(0)][i32(2)], F_0.proj_1.data_1[i32(0)][i32(3)], F_0.proj_1.data_1[i32(1)][i32(0)], F_0.proj_1.data_1[i32(1)][i32(1)], F_0.proj_1.data_1[i32(1)][i32(2)], F_0.proj_1.data_1[i32(1)][i32(3)], F_0.proj_1.data_1[i32(2)][i32(0)], F_0.proj_1.data_1[i32(2)][i32(1)], F_0.proj_1.data_1[i32(2)][i32(2)], F_0.proj_1.data_1[i32(2)][i32(3)], F_0.proj_1.data_1[i32(3)][i32(0)], F_0.proj_1.data_1[i32(3)][i32(1)], F_0.proj_1.data_1[i32(3)][i32(2)], F_0.proj_1.data_1[i32(3)][i32(3)]), transformColumn_0(mat4x4<f32>(F_0.view_1.data_1[i32(0)][i32(0)], F_0.view_1.data_1[i32(0)][i32(1)], F_0.view_1.data_1[i32(0)][i32(2)], F_0.view_1.data_1[i32(0)][i32(3)], F_0.view_1.data_1[i32(1)][i32(0)], F_0.view_1.data_1[i32(1)][i32(1)], F_0.view_1.data_1[i32(1)][i32(2)], F_0.view_1.data_1[i32(1)][i32(3)], F_0.view_1.data_1[i32(2)][i32(0)], F_0.view_1.data_1[i32(2)][i32(1)], F_0.view_1.data_1[i32(2)][i32(2)], F_0.view_1.data_1[i32(2)][i32(3)], F_0.view_1.data_1[i32(3)][i32(0)], F_0.view_1.data_1[i32(3)][i32(1)], F_0.view_1.data_1[i32(3)][i32(2)], F_0.view_1.data_1[i32(3)][i32(3)]), v_1));
}

fn captureClip_0( p_1 : vec3<f32>) -> vec4<f32>
{
    var _S11 : mat4x4<f32> = itemModel_0();
    return transformColumn_0(mat4x4<f32>(clipColumn_0(_S11[i32(0)]), clipColumn_0(_S11[i32(1)]), clipColumn_0(_S11[i32(2)]), clipColumn_0(_S11[i32(3)])), vec4<f32>(p_1, 1.0f));
}

fn itemNormalModel_0() -> mat4x4<f32>
{
    var _S12 : Transform_std430_0 = transforms_0[items_0[placement_0].slot_0];
    return mat4x4<f32>(_S12.normalModel_0.data_0[i32(0)][i32(0)], _S12.normalModel_0.data_0[i32(0)][i32(1)], _S12.normalModel_0.data_0[i32(0)][i32(2)], _S12.normalModel_0.data_0[i32(0)][i32(3)], _S12.normalModel_0.data_0[i32(1)][i32(0)], _S12.normalModel_0.data_0[i32(1)][i32(1)], _S12.normalModel_0.data_0[i32(1)][i32(2)], _S12.normalModel_0.data_0[i32(1)][i32(3)], _S12.normalModel_0.data_0[i32(2)][i32(0)], _S12.normalModel_0.data_0[i32(2)][i32(1)], _S12.normalModel_0.data_0[i32(2)][i32(2)], _S12.normalModel_0.data_0[i32(2)][i32(3)], _S12.normalModel_0.data_0[i32(3)][i32(0)], _S12.normalModel_0.data_0[i32(3)][i32(1)], _S12.normalModel_0.data_0[i32(3)][i32(2)], _S12.normalModel_0.data_0[i32(3)][i32(3)]);
}

override environmentLighting : bool = false;

fn eyeNormal_0( n_0 : vec3<f32>) -> vec3<f32>
{
    var _S13 : vec3<f32> = (((itemNormalModel_0()) * (vec4<f32>(n_0, 0.0f)))).xyz;
    var _S14 : bool;
    if(environmentLighting)
    {
        _S14 = true;
    }
    else
    {
        _S14 = shadowPass;
    }
    if(_S14)
    {
        return (((transpose(mat3x3<f32>(F_0.eyeToWorld_0.data_3[i32(0)][i32(0)], F_0.eyeToWorld_0.data_3[i32(0)][i32(1)], F_0.eyeToWorld_0.data_3[i32(0)][i32(2)], F_0.eyeToWorld_0.data_3[i32(1)][i32(0)], F_0.eyeToWorld_0.data_3[i32(1)][i32(1)], F_0.eyeToWorld_0.data_3[i32(1)][i32(2)], F_0.eyeToWorld_0.data_3[i32(2)][i32(0)], F_0.eyeToWorld_0.data_3[i32(2)][i32(1)], F_0.eyeToWorld_0.data_3[i32(2)][i32(2)]))) * (_S13)));
    }
    return (((mat4x4<f32>(F_0.view_1.data_1[i32(0)][i32(0)], F_0.view_1.data_1[i32(0)][i32(1)], F_0.view_1.data_1[i32(0)][i32(2)], F_0.view_1.data_1[i32(0)][i32(3)], F_0.view_1.data_1[i32(1)][i32(0)], F_0.view_1.data_1[i32(1)][i32(1)], F_0.view_1.data_1[i32(1)][i32(2)], F_0.view_1.data_1[i32(1)][i32(3)], F_0.view_1.data_1[i32(2)][i32(0)], F_0.view_1.data_1[i32(2)][i32(1)], F_0.view_1.data_1[i32(2)][i32(2)], F_0.view_1.data_1[i32(2)][i32(3)], F_0.view_1.data_1[i32(3)][i32(0)], F_0.view_1.data_1[i32(3)][i32(1)], F_0.view_1.data_1[i32(3)][i32(2)], F_0.view_1.data_1[i32(3)][i32(3)])) * (vec4<f32>(_S13, 0.0f)))).xyz;
}

fn triangleVertex_0( p_2 : vec3<f32>,  n_1 : vec3<f32>,  c_2 : vec4<f32>,  fd_0 : f32,  uv01_2 : vec4<f32>,  uv23_2 : vec4<f32>,  tc3_0 : array<vec3<f32>, i32(4)>,  weights_2 : vec4<f32>) -> VOut_0
{
    var _S15 : vec4<f32> = vec4<f32>(0.0f);
    var _S16 : vec3<f32> = vec3<f32>(0.0f);
    var o_0 : VOut_0 = VOut_x24init_0(_S15, _S15, _S16, _S16, _S15, _S16, _S15, _S15, _S16, _S16, _S15, _S16, _S16, _S16, _S15, u32(0));
    o_0.uv01_0 = uv01_2;
    o_0.uv23_0 = uv23_2;
    o_0.posLocal_0 = p_2;
    o_0.normalLocal_0 = n_1;
    o_0.tc3aFog_0 = vec4<f32>(tc3_0[i32(0)], fd_0);
    o_0.tc3b_0 = tc3_0[i32(1)];
    o_0.tc3c_0 = tc3_0[i32(2)];
    o_0.tc3d_0 = tc3_0[i32(3)];
    o_0.weights_0 = weights_2;
    var _S17 : vec4<f32> = vec4<f32>(p_2, 1.0f);
    var _S18 : vec4<f32> = (((itemModel_0()) * (_S17)));
    o_0.posWorld_0 = _S18.xyz;
    var _S19 : bool;
    if(shadowPass)
    {
        _S19 = true;
    }
    else
    {
        _S19 = (F_0.splatDepth_0) != u32(0);
    }
    if(_S19)
    {
        var _S20 : mat4x4<f32> = (((mat4x4<f32>(F_0.view_1.data_1[i32(0)][i32(0)], F_0.view_1.data_1[i32(0)][i32(1)], F_0.view_1.data_1[i32(0)][i32(2)], F_0.view_1.data_1[i32(0)][i32(3)], F_0.view_1.data_1[i32(1)][i32(0)], F_0.view_1.data_1[i32(1)][i32(1)], F_0.view_1.data_1[i32(1)][i32(2)], F_0.view_1.data_1[i32(1)][i32(3)], F_0.view_1.data_1[i32(2)][i32(0)], F_0.view_1.data_1[i32(2)][i32(1)], F_0.view_1.data_1[i32(2)][i32(2)], F_0.view_1.data_1[i32(2)][i32(3)], F_0.view_1.data_1[i32(3)][i32(0)], F_0.view_1.data_1[i32(3)][i32(1)], F_0.view_1.data_1[i32(3)][i32(2)], F_0.view_1.data_1[i32(3)][i32(3)])) * (itemModel_0())));
        o_0.clip_1 = select(captureClip_0(p_2), snappedPosition_0(((((((mat4x4<f32>(F_0.proj_1.data_1[i32(0)][i32(0)], F_0.proj_1.data_1[i32(0)][i32(1)], F_0.proj_1.data_1[i32(0)][i32(2)], F_0.proj_1.data_1[i32(0)][i32(3)], F_0.proj_1.data_1[i32(1)][i32(0)], F_0.proj_1.data_1[i32(1)][i32(1)], F_0.proj_1.data_1[i32(1)][i32(2)], F_0.proj_1.data_1[i32(1)][i32(3)], F_0.proj_1.data_1[i32(2)][i32(0)], F_0.proj_1.data_1[i32(2)][i32(1)], F_0.proj_1.data_1[i32(2)][i32(2)], F_0.proj_1.data_1[i32(2)][i32(3)], F_0.proj_1.data_1[i32(3)][i32(0)], F_0.proj_1.data_1[i32(3)][i32(1)], F_0.proj_1.data_1[i32(3)][i32(2)], F_0.proj_1.data_1[i32(3)][i32(3)])) * (_S20)))) * (_S17)))), shadowPass);
        o_0.posEye_0 = (((_S20) * (_S17))).xyz;
    }
    else
    {
        var _S21 : vec4<f32> = (((mat4x4<f32>(F_0.view_1.data_1[i32(0)][i32(0)], F_0.view_1.data_1[i32(0)][i32(1)], F_0.view_1.data_1[i32(0)][i32(2)], F_0.view_1.data_1[i32(0)][i32(3)], F_0.view_1.data_1[i32(1)][i32(0)], F_0.view_1.data_1[i32(1)][i32(1)], F_0.view_1.data_1[i32(1)][i32(2)], F_0.view_1.data_1[i32(1)][i32(3)], F_0.view_1.data_1[i32(2)][i32(0)], F_0.view_1.data_1[i32(2)][i32(1)], F_0.view_1.data_1[i32(2)][i32(2)], F_0.view_1.data_1[i32(2)][i32(3)], F_0.view_1.data_1[i32(3)][i32(0)], F_0.view_1.data_1[i32(3)][i32(1)], F_0.view_1.data_1[i32(3)][i32(2)], F_0.view_1.data_1[i32(3)][i32(3)])) * (_S18)));
        o_0.clip_1 = (((mat4x4<f32>(F_0.proj_1.data_1[i32(0)][i32(0)], F_0.proj_1.data_1[i32(0)][i32(1)], F_0.proj_1.data_1[i32(0)][i32(2)], F_0.proj_1.data_1[i32(0)][i32(3)], F_0.proj_1.data_1[i32(1)][i32(0)], F_0.proj_1.data_1[i32(1)][i32(1)], F_0.proj_1.data_1[i32(1)][i32(2)], F_0.proj_1.data_1[i32(1)][i32(3)], F_0.proj_1.data_1[i32(2)][i32(0)], F_0.proj_1.data_1[i32(2)][i32(1)], F_0.proj_1.data_1[i32(2)][i32(2)], F_0.proj_1.data_1[i32(2)][i32(3)], F_0.proj_1.data_1[i32(3)][i32(0)], F_0.proj_1.data_1[i32(3)][i32(1)], F_0.proj_1.data_1[i32(3)][i32(2)], F_0.proj_1.data_1[i32(3)][i32(3)])) * (_S21)));
        o_0.posEye_0 = _S21.xyz;
    }
    o_0.normalEye_0 = eyeNormal_0(n_1);
    o_0.color_2 = c_2;
    return o_0;
}

struct Vertex_0
{
     p_3 : vec3<f32>,
     n_2 : vec3<f32>,
     c_3 : vec4<f32>,
     fogDepth_0 : f32,
     uv01_3 : vec4<f32>,
     uv23_3 : vec4<f32>,
     tc3a_0 : vec3<f32>,
     tc3b_2 : vec3<f32>,
     tc3c_2 : vec3<f32>,
     tc3d_2 : vec3<f32>,
     weights_3 : vec4<f32>,
};

fn placedVertex_0( v_2 : Vertex_0) -> VOut_0
{
    var _S22 : vec4<f32> = vec4<f32>(1.0f);
    var q_0 : vec4<f32>;
    if((((items_0[placement_0].coords3_0) & (u32(32)))) != u32(0))
    {
        q_0 = v_2.weights_3;
    }
    else
    {
        q_0 = _S22;
    }
    var _S23 : array<vec3<f32>, i32(4)> = array<vec3<f32>, i32(4)>( v_2.tc3a_0 * vec3<f32>(q_0.x), v_2.tc3b_2 * vec3<f32>(q_0.y), v_2.tc3c_2 * vec3<f32>(q_0.z), v_2.tc3d_2 * vec3<f32>(q_0.w) );
    return triangleVertex_0(v_2.p_3, v_2.n_2, v_2.c_3, v_2.fogDepth_0, v_2.uv01_3 * q_0.xxyy, v_2.uv23_3 * q_0.zzww, _S23, q_0);
}

fn instanceVertex_0( v_3 : Vertex_0,  slot_3 : u32) -> VOut_0
{
    placement_0 = slot_3;
    var o_1 : VOut_0 = placedVertex_0(v_3);
    o_1.slot_1 = slot_3;
    return o_1;
}

struct vertexInput_1
{
    @interpolate(flat) @location(11) slot_4 : u32,
    @location(0) p_4 : vec3<f32>,
    @location(1) n_3 : vec3<f32>,
    @location(2) c_4 : vec4<f32>,
    @location(3) fogDepth_1 : f32,
    @location(4) uv01_4 : vec4<f32>,
    @location(5) uv23_4 : vec4<f32>,
    @location(6) tc3a_1 : vec3<f32>,
    @location(7) tc3b_3 : vec3<f32>,
    @location(8) tc3c_3 : vec3<f32>,
    @location(9) tc3d_3 : vec3<f32>,
    @location(10) weights_4 : vec4<f32>,
};

@vertex
fn vsInstanced( _S24 : vertexInput_1) -> VOut_0
{
    var _S25 : Vertex_0 = Vertex_0( _S24.p_4, _S24.n_3, _S24.c_4, _S24.fogDepth_1, _S24.uv01_4, _S24.uv23_4, _S24.tc3a_1, _S24.tc3b_3, _S24.tc3c_3, _S24.tc3d_3, _S24.weights_4 );
    var _S26 : VOut_0 = instanceVertex_0(_S25, _S24.slot_4);
    return _S26;
}

struct vertexInput_2
{
    @location(0) p_5 : vec3<f32>,
    @location(1) n_4 : vec3<f32>,
    @location(2) c_5 : vec4<f32>,
    @location(3) fogDepth_2 : f32,
    @location(4) uv01_5 : vec4<f32>,
    @location(5) uv23_5 : vec4<f32>,
    @location(6) tc3a_2 : vec3<f32>,
    @location(7) tc3b_4 : vec3<f32>,
    @location(8) tc3c_4 : vec3<f32>,
    @location(9) tc3d_4 : vec3<f32>,
    @location(10) weights_5 : vec4<f32>,
};

@vertex
fn vsLive( _S27 : vertexInput_2, @builtin(instance_index) instance_1 : u32) -> VOut_0
{
    var _S28 : Vertex_0 = Vertex_0( _S27.p_5, _S27.n_4, _S27.c_5, _S27.fogDepth_2, _S27.uv01_5, _S27.uv23_5, _S27.tc3a_2, _S27.tc3b_4, _S27.tc3c_4, _S27.tc3d_4, _S27.weights_5 );
    var _S29 : VOut_0 = instanceVertex_0(_S28, select(slots_0[instance_1], instance_1, shadowPass));
    return _S29;
}

struct vertexInput_3
{
    @location(0) p_6 : vec3<f32>,
    @location(1) n_5 : vec3<f32>,
    @location(2) c_6 : vec4<f32>,
    @location(3) fogDepth_3 : f32,
    @location(4) uv01_6 : vec4<f32>,
    @location(5) uv23_6 : vec4<f32>,
    @location(6) tc3a_3 : vec3<f32>,
    @location(7) tc3b_5 : vec3<f32>,
    @location(8) tc3c_5 : vec3<f32>,
    @location(9) tc3d_5 : vec3<f32>,
    @location(10) weights_6 : vec4<f32>,
};

@vertex
fn vs( _S30 : vertexInput_3) -> VOut_0
{
    var _S31 : Vertex_0 = Vertex_0( _S30.p_6, _S30.n_5, _S30.c_6, _S30.fogDepth_3, _S30.uv01_6, _S30.uv23_6, _S30.tc3a_3, _S30.tc3b_5, _S30.tc3c_5, _S30.tc3d_5, _S30.weights_6 );
    return placedVertex_0(_S31);
}

struct Prim_0
{
     clip_3 : vec4<f32>,
     posEye_2 : vec3<f32>,
     normalEye_2 : vec3<f32>,
     color_4 : vec4<f32>,
     fog_0 : f32,
     world_0 : vec3<f32>,
};

fn Prim_x24init_0( clip_4 : vec4<f32>,  posEye_3 : vec3<f32>,  normalEye_3 : vec3<f32>,  color_5 : vec4<f32>,  fog_1 : f32,  world_1 : vec3<f32>) -> Prim_0
{
    var _S32 : Prim_0;
    _S32.clip_3 = clip_4;
    _S32.posEye_2 = posEye_3;
    _S32.normalEye_2 = normalEye_3;
    _S32.color_4 = color_5;
    _S32.fog_0 = fog_1;
    _S32.world_0 = world_1;
    return _S32;
}

fn primVertex_0( i_0 : u32) -> Prim_0
{
    var _S33 : u32 = i_0 * u32(22);
    var _S34 : vec3<f32> = vec3<f32>(verts_0[_S33 + u32(3)], verts_0[_S33 + u32(4)], verts_0[_S33 + u32(5)]);
    var _S35 : vec4<f32> = (((itemModel_0()) * (vec4<f32>(vec3<f32>(verts_0[_S33], verts_0[_S33 + u32(1)], verts_0[_S33 + u32(2)]), 1.0f))));
    var _S36 : vec4<f32> = (((mat4x4<f32>(F_0.view_1.data_1[i32(0)][i32(0)], F_0.view_1.data_1[i32(0)][i32(1)], F_0.view_1.data_1[i32(0)][i32(2)], F_0.view_1.data_1[i32(0)][i32(3)], F_0.view_1.data_1[i32(1)][i32(0)], F_0.view_1.data_1[i32(1)][i32(1)], F_0.view_1.data_1[i32(1)][i32(2)], F_0.view_1.data_1[i32(1)][i32(3)], F_0.view_1.data_1[i32(2)][i32(0)], F_0.view_1.data_1[i32(2)][i32(1)], F_0.view_1.data_1[i32(2)][i32(2)], F_0.view_1.data_1[i32(2)][i32(3)], F_0.view_1.data_1[i32(3)][i32(0)], F_0.view_1.data_1[i32(3)][i32(1)], F_0.view_1.data_1[i32(3)][i32(2)], F_0.view_1.data_1[i32(3)][i32(3)])) * (_S35)));
    var r_0 : Prim_0;
    r_0.world_0 = _S35.xyz;
    r_0.posEye_2 = _S36.xyz;
    r_0.clip_3 = (((mat4x4<f32>(F_0.proj_1.data_1[i32(0)][i32(0)], F_0.proj_1.data_1[i32(0)][i32(1)], F_0.proj_1.data_1[i32(0)][i32(2)], F_0.proj_1.data_1[i32(0)][i32(3)], F_0.proj_1.data_1[i32(1)][i32(0)], F_0.proj_1.data_1[i32(1)][i32(1)], F_0.proj_1.data_1[i32(1)][i32(2)], F_0.proj_1.data_1[i32(1)][i32(3)], F_0.proj_1.data_1[i32(2)][i32(0)], F_0.proj_1.data_1[i32(2)][i32(1)], F_0.proj_1.data_1[i32(2)][i32(2)], F_0.proj_1.data_1[i32(2)][i32(3)], F_0.proj_1.data_1[i32(3)][i32(0)], F_0.proj_1.data_1[i32(3)][i32(1)], F_0.proj_1.data_1[i32(3)][i32(2)], F_0.proj_1.data_1[i32(3)][i32(3)])) * (_S36)));
    r_0.normalEye_2 = eyeNormal_0(_S34);
    r_0.color_4 = vec4<f32>(verts_0[_S33 + u32(6)], verts_0[_S33 + u32(7)], verts_0[_S33 + u32(8)], verts_0[_S33 + u32(9)]);
    r_0.fog_0 = verts_0[_S33 + u32(10)];
    return r_0;
}

fn lerpPrim_0( a_2 : Prim_0,  b_2 : Prim_0,  t_1 : f32) -> Prim_0
{
    var r_1 : Prim_0;
    var _S37 : vec4<f32> = vec4<f32>(t_1);
    r_1.clip_3 = mix(a_2.clip_3, b_2.clip_3, _S37);
    var _S38 : vec3<f32> = vec3<f32>(t_1);
    r_1.posEye_2 = mix(a_2.posEye_2, b_2.posEye_2, _S38);
    r_1.normalEye_2 = mix(a_2.normalEye_2, b_2.normalEye_2, _S38);
    r_1.color_4 = mix(a_2.color_4, b_2.color_4, _S37);
    r_1.fog_0 = mix(a_2.fog_0, b_2.fog_0, t_1);
    r_1.world_0 = mix(a_2.world_0, b_2.world_0, _S38);
    return r_1;
}

fn screen_0( c_7 : vec4<f32>) -> vec3<f32>
{
    var _S39 : vec3<f32> = c_7.xyz * vec3<f32>((1.0f / c_7.w));
    return vec3<f32>((_S39.xy * vec2<f32>(0.5f) + vec2<f32>(0.5f)) * F_0.viewport_0, _S39.z);
}

fn clipSegment_0( seg_0 : u32,  fa_0 : ptr<function, Prim_0>,  fb_0 : ptr<function, Prim_0>,  sa_0 : ptr<function, vec3<f32>>,  sb_0 : ptr<function, vec3<f32>>) -> bool
{
    var _S40 : bool;
    var _S41 : vec4<f32> = vec4<f32>(0.0f);
    var _S42 : vec3<f32> = vec3<f32>(0.0f);
    var _S43 : Prim_0 = Prim_x24init_0(_S41, _S42, _S42, _S41, 0.0f, _S42);
    (*fa_0) = _S43;
    (*fb_0) = _S43;
    (*sa_0) = _S42;
    (*sb_0) = _S42;
    var _S44 : u32 = u32(2) * seg_0;
    var _S45 : Prim_0 = primVertex_0(indices_0[_S44]);
    var _S46 : Prim_0 = primVertex_0(indices_0[_S44 + u32(1)]);
    var enter_0 : f32 = 0.0f;
    var leave_0 : f32 = 1.0f;
    var k_0 : i32 = i32(0);
    loop
    {
        if((k_0 < i32(6)))
        {
        }
        else
        {
            break;
        }
        var _S47 : i32 = k_0 / i32(2);
        var _S48 : f32 = select(-1.0f, 1.0f, ((k_0 & (i32(1)))) == i32(1));
        var da_0 : f32;
        var db_0 : f32;
        if((_S47 < i32(2)))
        {
            var _S49 : f32 = _S46.clip_3.w + _S48 * _S46.clip_3[_S47];
            da_0 = _S45.clip_3.w + _S48 * _S45.clip_3[_S47];
            db_0 = _S49;
        }
        else
        {
            if((_S48 < 0.0f))
            {
                var _S50 : f32 = _S46.clip_3.z;
                da_0 = _S45.clip_3.z;
                db_0 = _S50;
            }
            else
            {
                var _S51 : f32 = _S46.clip_3.w - _S46.clip_3.z;
                da_0 = _S45.clip_3.w - _S45.clip_3.z;
                db_0 = _S51;
            }
        }
        var _S52 : bool = (da_0 < 0.0f);
        if(_S52)
        {
            _S40 = (db_0 < 0.0f);
        }
        else
        {
            _S40 = false;
        }
        if(_S40)
        {
            leave_0 = -1.0f;
        }
        else
        {
            var enter_1 : f32;
            var leave_1 : f32;
            if(_S52)
            {
                enter_1 = max(enter_0, da_0 / (da_0 - db_0));
                leave_1 = leave_0;
            }
            else
            {
                if((db_0 < 0.0f))
                {
                    enter_1 = min(leave_0, da_0 / (da_0 - db_0));
                }
                else
                {
                    enter_1 = leave_0;
                }
                var _S53 : f32 = enter_1;
                enter_1 = enter_0;
                leave_1 = _S53;
            }
            enter_0 = enter_1;
            leave_0 = leave_1;
        }
        k_0 = k_0 + i32(1);
    }
    if((enter_0 > leave_0))
    {
        return false;
    }
    (*fa_0) = lerpPrim_0(_S45, _S46, enter_0);
    (*fb_0) = lerpPrim_0(_S45, _S46, leave_0);
    if((((*fa_0).clip_3.w) > 0.0f))
    {
        _S40 = (((*fb_0).clip_3.w) > 0.0f);
    }
    else
    {
        _S40 = false;
    }
    if(!_S40)
    {
        return false;
    }
    (*sa_0) = screen_0((*fa_0).clip_3);
    (*sb_0) = screen_0((*fb_0).clip_3);
    return true;
}

fn culled_0() -> VOut_0
{
    var _S54 : vec4<f32> = vec4<f32>(0.0f);
    var _S55 : vec3<f32> = vec3<f32>(0.0f);
    var o_2 : VOut_0 = VOut_x24init_0(_S54, _S54, _S55, _S55, _S54, _S55, _S54, _S54, _S55, _S55, _S54, _S55, _S55, _S55, _S54, u32(0));
    o_2.clip_1 = vec4<f32>(2.0f, 2.0f, 2.0f, 1.0f);
    return o_2;
}

fn walkedOffset_0( seg_1 : u32) -> f32
{
    var first_0 : u32 = seg_1;
    loop
    {
        var _S56 : bool;
        if((first_0 > u32(0)))
        {
            var _S57 : u32 = u32(2) * first_0;
            _S56 = indices_0[_S57 - u32(1)] == indices_0[_S57];
        }
        else
        {
            _S56 = false;
        }
        if(_S56)
        {
        }
        else
        {
            break;
        }
        first_0 = first_0 - u32(1);
    }
    var i_1 : u32 = first_0;
    var distance_0 : f32 = 0.0f;
    loop
    {
        if((i_1 < seg_1))
        {
        }
        else
        {
            break;
        }
        var fa_1 : Prim_0;
        var fb_1 : Prim_0;
        var sa_1 : vec3<f32>;
        var sb_1 : vec3<f32>;
        var _S58 : bool = clipSegment_0(i_1, &(fa_1), &(fb_1), &(sa_1), &(sb_1));
        if(_S58)
        {
            distance_0 = distance_0 + length(sb_1.xy - sa_1.xy);
        }
        i_1 = i_1 + u32(1);
    }
    return distance_0;
}

fn patternOffset_0( seg_2 : u32) -> f32
{
    if(dash_0[i32(2)] == 0.0f)
    {
        return walkedOffset_0(seg_2);
    }
    return dash_0[u32(3) + seg_2];
}

fn linetypeOn_0( lt_0 : u32,  along_0 : f32,  unit_0 : f32) -> bool
{
    var n_6 : i32;
    var runs_0 : array<f32, i32(6)>;
    switch(lt_0)
    {
    case u32(2):
        {
            n_6 = i32(2);
            runs_0[i32(0)] = 8.0f;
            runs_0[i32(1)] = 4.0f;
            runs_0[i32(2)] = 0.0f;
            runs_0[i32(3)] = 0.0f;
            runs_0[i32(4)] = 0.0f;
            runs_0[i32(5)] = 0.0f;
        }
    case u32(3):
        {
            n_6 = i32(2);
            runs_0[i32(0)] = 2.0f;
            runs_0[i32(1)] = 3.0f;
            runs_0[i32(2)] = 0.0f;
            runs_0[i32(3)] = 0.0f;
            runs_0[i32(4)] = 0.0f;
            runs_0[i32(5)] = 0.0f;
        }
    case u32(4):
        {
            n_6 = i32(4);
            runs_0[i32(0)] = 8.0f;
            runs_0[i32(1)] = 3.0f;
            runs_0[i32(2)] = 2.0f;
            runs_0[i32(3)] = 3.0f;
            runs_0[i32(4)] = 0.0f;
            runs_0[i32(5)] = 0.0f;
        }
    case u32(5):
        {
            n_6 = i32(6);
            runs_0[i32(0)] = 8.0f;
            runs_0[i32(1)] = 3.0f;
            runs_0[i32(2)] = 2.0f;
            runs_0[i32(3)] = 3.0f;
            runs_0[i32(4)] = 2.0f;
            runs_0[i32(5)] = 3.0f;
        }
    default :
        {
            return true;
        }
    }
    var i_2 : i32 = i32(0);
    var period_0 : f32 = 0.0f;
    loop
    {
        if((i_2 < n_6))
        {
        }
        else
        {
            break;
        }
        var period_1 : f32 = period_0 + runs_0[i_2] * unit_0;
        i_2 = i_2 + i32(1);
        period_0 = period_1;
    }
    var _S59 : f32 = max(0.0f, along_0);
    var _S60 : f32 = _S59 - floor(_S59 / period_0) * period_0;
    i_2 = i32(0);
    var at_1 : f32 = _S60;
    loop
    {
        if((i_2 < n_6))
        {
        }
        else
        {
            break;
        }
        var _S61 : f32 = runs_0[i_2] * unit_0;
        if((at_1 < _S61))
        {
            return (i_2 % i32(2)) == i32(0);
        }
        var at_2 : f32 = at_1 - _S61;
        i_2 = i_2 + i32(1);
        at_1 = at_2;
    }
    return true;
}

fn lround_0( x_0 : f32) -> f32
{
    return select(- floor(- x_0 + 0.5f), floor(x_0 + 0.5f), (x_0 >= 0.0f));
}

fn stampSide_0( size_1 : f32) -> f32
{
    return floor(clamp(size_1, 1.0f, 2.0f * max(F_0.viewport_0.x, F_0.viewport_0.y) + 1.0f) + 0.5f);
}

fn corner_0( i_3 : u32) -> vec2<f32>
{
    return vec2<f32>(f32((i_3 & (u32(1)))), f32((i_3 >> (u32(1)))));
}

fn primOut_0( px_0 : vec2<f32>,  z_0 : f32,  a_3 : Prim_0,  b_3 : Prim_0,  t_2 : f32) -> VOut_0
{
    var _S62 : vec4<f32> = vec4<f32>(0.0f);
    var _S63 : vec3<f32> = vec3<f32>(0.0f);
    var o_3 : VOut_0 = VOut_x24init_0(_S62, _S62, _S63, _S63, _S62, _S63, _S62, _S62, _S63, _S63, _S62, _S63, _S63, _S63, _S62, u32(0));
    o_3.clip_1 = vec4<f32>(px_0 / F_0.viewport_0 * vec2<f32>(2.0f) - vec2<f32>(1.0f), z_0, 1.0f);
    var _S64 : vec3<f32> = vec3<f32>(t_2);
    o_3.posEye_0 = mix(a_3.posEye_2, b_3.posEye_2, _S64);
    o_3.normalEye_0 = mix(a_3.normalEye_2, b_3.normalEye_2, _S64);
    o_3.color_2 = mix(a_3.color_4, b_3.color_4, vec4<f32>(t_2));
    o_3.tc3aFog_0[i32(3)] = mix(a_3.fog_0, b_3.fog_0, t_2);
    o_3.posWorld_0 = mix(a_3.world_0, b_3.world_0, _S64);
    o_3.normalLocal_0 = vec3<f32>(0.0f, 0.0f, 1.0f);
    return o_3;
}

@vertex
fn vsLine(@builtin(vertex_index) vertex_0 : u32, @builtin(instance_index) seg_3 : u32) -> VOut_0
{
    var fa_2 : Prim_0;
    var fb_2 : Prim_0;
    var sa_2 : vec3<f32>;
    var sb_2 : vec3<f32>;
    var _S65 : bool = clipSegment_0(seg_3, &(fa_2), &(fb_2), &(sa_2), &(sb_2));
    if(!_S65)
    {
        return culled_0();
    }
    var _S66 : u32 = max(u32(1), u32(ceil(max(abs(sb_2.x - sa_2.x), abs(sb_2.y - sa_2.y)))));
    var _S67 : u32 = select(vertex_0, vertex_0 / u32(6), wideLine);
    if((_S67 > _S66))
    {
        return culled_0();
    }
    var _S68 : f32 = f32(_S67) / f32(_S66);
    var _S69 : u32 = u32(dash_0[i32(0)]);
    var _S70 : bool;
    if((_S69 > u32(1)))
    {
        _S70 = !linetypeOn_0(_S69, patternOffset_0(seg_3) + _S68 * length(sb_2.xy - sa_2.xy), dash_0[i32(1)]);
    }
    else
    {
        _S70 = false;
    }
    if(_S70)
    {
        return culled_0();
    }
    var _S71 : f32 = sa_2.z + (sb_2.z - sa_2.z) * _S68;
    if((_S71 <= 0.0f))
    {
        _S70 = true;
    }
    else
    {
        _S70 = (_S71 > 1.0f);
    }
    if(_S70)
    {
        return culled_0();
    }
    var _S72 : vec2<f32> = vec2<f32>(lround_0(sa_2.x + (sb_2.x - sa_2.x) * _S68), lround_0(sa_2.y + (sb_2.y - sa_2.y) * _S68));
    var _S73 : vec2<f32> = _S72 + vec2<f32>(0.5f);
    var px_1 : vec2<f32>;
    if(wideLine)
    {
        var _S74 : f32 = stampSide_0(items_0[placement_0].lineWidth_0);
        px_1 = _S72 - vec2<f32>(floor(_S74 * 0.5f)) + corner_0(corners_2[vertex_0 % u32(6)]) * vec2<f32>(_S74);
    }
    else
    {
        px_1 = _S73;
    }
    return primOut_0(px_1, _S71, fa_2, fb_2, _S68);
}

@vertex
fn vsSegment(@builtin(vertex_index) vertex_1 : u32, @builtin(instance_index) seg_4 : u32) -> VOut_0
{
    var fa_3 : Prim_0;
    var fb_3 : Prim_0;
    var sa_3 : vec3<f32>;
    var sb_3 : vec3<f32>;
    var _S75 : bool = clipSegment_0(seg_4, &(fa_3), &(fb_3), &(sa_3), &(sb_3));
    if(!_S75)
    {
        return culled_0();
    }
    var _S76 : vec2<f32> = sb_3.xy - sa_3.xy;
    var _S77 : vec2<f32> = select(vec2<f32>(-1.0f), vec2<f32>(1.0f), (_S76 >= vec2<f32>(0.0f)));
    var end_0 : bool;
    var beyond_0 : f32;
    var centre_0 : f32;
    var offset_0 : vec2<f32>;
    if(wideLine)
    {
        var _S78 : f32 = stampSide_0(items_0[placement_0].lineWidth_0);
        var _S79 : u32 = vertex_1 % u32(12);
        if(((fan_0[_S79]) >= u32(2)))
        {
            end_0 = ((fan_0[_S79]) <= u32(4));
        }
        else
        {
            end_0 = false;
        }
        var _S80 : f32 = _S78 * 0.5f;
        var centre_1 : f32 = _S80 - floor(_S80);
        var _S81 : vec2<f32> = around_0[fan_0[_S79]] * _S77 * vec2<f32>(_S78) * vec2<f32>(0.5f) + vec2<f32>(centre_1);
        beyond_0 = 0.0f;
        offset_0 = _S81;
        centre_0 = centre_1;
    }
    else
    {
        var _S82 : vec2<f32> = vec2<f32>(0.5f);
        var _S83 : vec2<f32> = corner_0(corners_1[vertex_1 % u32(6)]) - _S82;
        var _S84 : f32 = abs(_S76.x);
        var _S85 : f32 = abs(_S76.y);
        var _S86 : bool = (_S84 >= _S85);
        var _S87 : f32 = select(_S85, _S84, _S86);
        var _S88 : f32 = _S83.x;
        var _S89 : f32 = _S88 / max(_S87, 1.0f);
        var _S90 : f32 = _S83.y;
        var _S91 : vec2<f32> = select(vec2<f32>(1.0f, 0.0f), _S76 / vec2<f32>(max(_S87, 9.99999997475242708e-07f)), (_S87 > 0.0f)) * vec2<f32>(_S88) + select(vec2<f32>(_S90, 0.0f), vec2<f32>(0.0f, _S90), _S86) + _S82;
        end_0 = (_S88 > 0.0f);
        beyond_0 = _S89;
        offset_0 = _S91;
        centre_0 = 0.5f;
    }
    var _S92 : f32 = select(0.0f, 1.0f, end_0);
    var _S93 : f32 = _S92 + beyond_0;
    var _S94 : vec2<f32> = mix(sa_3, sb_3, vec3<f32>(_S92)).xy;
    var o_4 : VOut_0 = primOut_0(_S94 + offset_0, clamp(mix(sa_3.z, sb_3.z, _S93), 0.0f, 1.0f), fa_3, fb_3, _S93);
    if((u32(dash_0[i32(0)]) > u32(1)))
    {
        o_4.uv01_0 = vec4<f32>(_S94 - sa_3.xy + offset_0 - vec2<f32>(centre_0), _S76);
        o_4.uv23_0 = vec4<f32>(patternOffset_0(seg_4), dash_0[i32(0)], dash_0[i32(1)], 0.0f);
    }
    return o_4;
}

@vertex
fn vsPoint(@builtin(vertex_index) vertex_2 : u32, @builtin(instance_index) i_4 : u32) -> VOut_0
{
    var _S95 : Prim_0 = primVertex_0(indices_0[i_4]);
    var _S96 : f32 = _S95.clip_3.w;
    var _S97 : bool;
    if(!(_S96 > 0.0f))
    {
        _S97 = true;
    }
    else
    {
        _S97 = ((abs(_S95.clip_3.x)) > _S96);
    }
    if(_S97)
    {
        _S97 = true;
    }
    else
    {
        _S97 = ((abs(_S95.clip_3.y)) > _S96);
    }
    if(_S97)
    {
        return culled_0();
    }
    var _S98 : vec3<f32> = screen_0(_S95.clip_3);
    var _S99 : f32 = _S98.z;
    if((_S99 <= 0.0f))
    {
        _S97 = true;
    }
    else
    {
        _S97 = (_S99 > 1.0f);
    }
    if(_S97)
    {
        return culled_0();
    }
    var _S100 : f32 = length(_S95.posEye_2);
    var _S101 : f32 = items_0[placement_0].pointAttenuation_0.x + items_0[placement_0].pointAttenuation_0.y * _S100 + items_0[placement_0].pointAttenuation_0.z * _S100 * _S100;
    var _S102 : f32 = items_0[placement_0].pointMax_0;
    var size_2 : f32;
    if((_S101 > 0.0f))
    {
        var _S103 : f32 = items_0[placement_0].pointScale_0 / _S101;
        size_2 = select(min(_S103, items_0[placement_0].pointMax_0), items_0[placement_0].pointMin_0, (_S103 < (items_0[placement_0].pointMin_0)));
    }
    else
    {
        size_2 = _S102;
    }
    if(!(size_2 > 0.0f))
    {
        return culled_0();
    }
    var _S104 : f32 = stampSide_0(size_2);
    var _S105 : vec2<f32> = vec2<f32>(lround_0(_S98.x), lround_0(_S98.y)) - vec2<f32>(floor(_S104 * 0.5f));
    var o_5 : VOut_0 = primOut_0(_S105 + corner_0(vertex_2) * vec2<f32>(_S104), _S99, _S95, _S95, 0.0f);
    if((items_0[placement_0].pointSprite_0) != u32(0))
    {
        o_5.uv01_0 = vec4<f32>(_S105 + F_0.origin_0, 1.0f / _S104, 0.0f);
    }
    return o_5;
}

fn perlinGrad_0( a_4 : i32,  b_4 : i32,  c_8 : i32,  dx_0 : f32,  dy_0 : f32,  dz_0 : f32,  seed_0 : u32) -> f32
{
    var h_0 : u32 = ((((((((u32(a_4) & (u32(255)))) * u32(374761393)) ^ ((((u32(b_4) & (u32(255)))) * u32(668265263))))) ^ ((((u32(c_8) & (u32(255)))) * u32(2246822519))))) ^ (seed_0));
    var h_1 : u32 = ((h_0 ^ (((h_0 >> (u32(13))))))) * u32(1274126177);
    var h_2 : u32 = (((h_1 ^ (((h_1 >> (u32(16))))))) & (u32(15)));
    var _S106 : f32 = select(dy_0, dx_0, (h_2 < u32(8)));
    var _S107 : bool = (h_2 < u32(4));
    var _S108 : bool;
    if(h_2 == u32(12))
    {
        _S108 = true;
    }
    else
    {
        _S108 = h_2 == u32(14);
    }
    var _S109 : f32 = select(select(dz_0, dx_0, _S108), dy_0, _S107);
    return select(_S106, - _S106, ((h_2 & (u32(1)))) != u32(0)) + select(_S109, - _S109, ((h_2 & (u32(2)))) != u32(0));
}

fn perlinNoise_0( p_7 : vec3<f32>,  seed_1 : u32) -> f32
{
    var _S110 : vec3<i32> = vec3<i32>(floor(p_7 % vec3<f32>(256.0f)));
    var _S111 : vec3<f32> = p_7 - floor(p_7);
    var _S112 : vec3<f32> = _S111 * _S111 * _S111 * (_S111 * (_S111 * vec3<f32>(6.0f) - vec3<f32>(15.0f)) + vec3<f32>(10.0f));
    var a_5 : array<f32, i32(2)>;
    var k_1 : i32 = i32(0);
    loop
    {
        if((k_1 < i32(2)))
        {
        }
        else
        {
            break;
        }
        var b_5 : array<f32, i32(2)>;
        var j_0 : i32 = i32(0);
        loop
        {
            if((j_0 < i32(2)))
            {
            }
            else
            {
                break;
            }
            var _S113 : i32 = _S110.x;
            var _S114 : i32 = _S110.y + j_0;
            var _S115 : i32 = _S110.z + k_1;
            var _S116 : f32 = _S111.x;
            var _S117 : f32 = _S111.y - f32(j_0);
            var _S118 : f32 = _S111.z - f32(k_1);
            b_5[j_0] = mix(perlinGrad_0(_S113, _S114, _S115, _S116, _S117, _S118, seed_1), perlinGrad_0(_S113 + i32(1), _S114, _S115, _S116 - 1.0f, _S117, _S118, seed_1), _S112.x);
            j_0 = j_0 + i32(1);
        }
        a_5[k_1] = mix(b_5[i32(0)], b_5[i32(1)], _S112.y);
        k_1 = k_1 + i32(1);
    }
    return mix(a_5[i32(0)], a_5[i32(1)], _S112.z);
}

fn genVec_0( mode_0 : u32,  slot_5 : u32,  pe_0 : vec3<f32>,  ne_0 : vec3<f32>,  pl_0 : vec3<f32>,  nlIn_0 : vec3<f32>,  front_0 : bool) -> vec3<f32>
{
    var _S119 : vec3<f32> = normalize(ne_0);
    var _S120 : vec3<f32> = select(- _S119, _S119, front_0);
    var _S121 : vec3<f32> = normalize(nlIn_0);
    var _S122 : vec3<f32> = select(- _S121, _S121, front_0);
    var _S123 : vec4<f32> = T_0.t_0.data_5[slot_5].gp0_0;
    var _S124 : vec4<f32> = T_0.t_0.data_5[slot_5].gp1_0;
    switch(mode_0)
    {
    case u32(5):
        {
            return _S122 * vec3<f32>(0.5f) + vec3<f32>(0.5f);
        }
    case u32(6):
        {
            return pl_0;
        }
    case u32(8), u32(9):
        {
            var _S125 : vec3<f32> = select(pe_0, pl_0, mode_0 == u32(8)) * _S123.xyz + vec3<f32>(_S123.w, _S124.x, _S124.y);
            return vec3<f32>(perlinNoise_0(_S125, u32(0)), perlinNoise_0(_S125, u32(1013)), perlinNoise_0(_S125, u32(2026)));
        }
    case u32(10), u32(11):
        {
            var _S126 : bool = mode_0 == u32(11);
            var _S127 : vec3<f32> = normalize(select(pe_0, pl_0 - _S123.yzw, _S126));
            var _S128 : vec3<f32> = - select(_S120, _S122, _S126);
            var _S129 : f32 = _S123.x;
            var _S130 : f32 = dot(_S128, _S127);
            var _S131 : f32 = 1.0f - _S129 * _S129 * (1.0f - _S130 * _S130);
            if((_S131 < 0.0f))
            {
                return vec3<f32>(0.0f);
            }
            return _S127 * vec3<f32>(_S129) - _S128 * vec3<f32>((_S129 * _S130 + sqrt(_S131)));
        }
    case u32(2):
        {
            return _S120;
        }
    case u32(3), u32(7):
        {
            return pe_0;
        }
    case u32(4):
        {
            return reflect(pe_0 / vec3<f32>(max(length(pe_0), 9.999999960041972e-13f)), ne_0 / vec3<f32>(max(length(ne_0), 9.999999960041972e-13f)));
        }
    default :
        {
            return _S120 * vec3<f32>(0.5f) + vec3<f32>(0.5f);
        }
    }
}

fn eyeSpaceGen_0( mode_1 : u32) -> bool
{
    var _S132 : bool;
    if(mode_1 == u32(2))
    {
        _S132 = true;
    }
    else
    {
        _S132 = mode_1 == u32(3);
    }
    if(_S132)
    {
        _S132 = true;
    }
    else
    {
        _S132 = mode_1 == u32(4);
    }
    if(_S132)
    {
        _S132 = true;
    }
    else
    {
        _S132 = mode_1 == u32(7);
    }
    if(_S132)
    {
        _S132 = true;
    }
    else
    {
        _S132 = mode_1 == u32(9);
    }
    if(_S132)
    {
        _S132 = true;
    }
    else
    {
        _S132 = mode_1 == u32(10);
    }
    return _S132;
}

struct CubeLookup_0
{
     uv_0 : vec2<f32>,
     face_0 : u32,
};

fn CubeLookup_x24init_0( uv_1 : vec2<f32>,  face_1 : u32) -> CubeLookup_0
{
    var _S133 : CubeLookup_0;
    _S133.uv_0 = uv_1;
    _S133.face_0 = face_1;
    return _S133;
}

fn cubeFaceUv_0( dir_1 : vec3<f32>) -> CubeLookup_0
{
    var _S134 : vec3<f32> = abs(dir_1);
    var _S135 : f32 = _S134.z;
    var _S136 : f32 = _S134.x;
    var _S137 : bool;
    if((_S135 >= _S136))
    {
        _S137 = (_S135 >= (_S134.y));
    }
    else
    {
        _S137 = false;
    }
    var uv_2 : vec2<f32>;
    var face_2 : u32;
    if(_S137)
    {
        var _S138 : f32 = dir_1.x / _S135;
        var _S139 : f32 = dir_1.y / _S135;
        if(((dir_1.z) < 0.0f))
        {
            uv_2 = vec2<f32>(_S138, _S139);
            face_2 = u32(0);
        }
        else
        {
            uv_2 = vec2<f32>(- _S138, _S139);
            face_2 = u32(1);
        }
    }
    else
    {
        var _S140 : f32 = _S134.y;
        if((_S136 >= _S140))
        {
            var _S141 : f32 = - dir_1.z / _S136;
            var _S142 : f32 = dir_1.y / _S136;
            if(((dir_1.x) > 0.0f))
            {
                uv_2 = vec2<f32>(- _S141, _S142);
                face_2 = u32(2);
            }
            else
            {
                uv_2 = vec2<f32>(_S141, _S142);
                face_2 = u32(3);
            }
        }
        else
        {
            var _S143 : f32 = dir_1.x / _S140;
            var _S144 : f32 = - dir_1.z / _S140;
            if(((dir_1.y) > 0.0f))
            {
                uv_2 = vec2<f32>(_S143, - _S144);
                face_2 = u32(4);
            }
            else
            {
                uv_2 = vec2<f32>(_S143, _S144);
                face_2 = u32(5);
            }
        }
    }
    var _S145 : vec2<f32> = vec2<f32>(0.5f);
    return CubeLookup_x24init_0(uv_2 * _S145 + _S145, face_2);
}

fn load_0( slot_6 : u32,  p_8 : vec2<i32>,  level_0 : u32,  layer_0 : u32) -> vec4<f32>
{
    switch(slot_6)
    {
    case u32(0):
        {
            var _S146 : vec4<i32> = vec4<i32>(p_8, i32(layer_0), i32(level_0));
            return (textureLoad((t0_0), ((_S146)).xy, i32(((_S146)).z), ((_S146)).w));
        }
    case u32(1):
        {
            var _S147 : vec4<i32> = vec4<i32>(p_8, i32(layer_0), i32(level_0));
            return (textureLoad((t1_0), ((_S147)).xy, i32(((_S147)).z), ((_S147)).w));
        }
    case u32(2):
        {
            var _S148 : vec4<i32> = vec4<i32>(p_8, i32(layer_0), i32(level_0));
            return (textureLoad((t2_0), ((_S148)).xy, i32(((_S148)).z), ((_S148)).w));
        }
    case u32(3):
        {
            var _S149 : vec4<i32> = vec4<i32>(p_8, i32(layer_0), i32(level_0));
            return (textureLoad((t3_0), ((_S149)).xy, i32(((_S149)).z), ((_S149)).w));
        }
    case u32(4):
        {
            var _S150 : vec4<i32> = vec4<i32>(p_8, i32(layer_0), i32(level_0));
            return (textureLoad((t4_0), ((_S150)).xy, i32(((_S150)).z), ((_S150)).w));
        }
    case u32(5):
        {
            var _S151 : vec4<i32> = vec4<i32>(p_8, i32(layer_0), i32(level_0));
            return (textureLoad((t5_0), ((_S151)).xy, i32(((_S151)).z), ((_S151)).w));
        }
    case u32(6):
        {
            var _S152 : vec4<i32> = vec4<i32>(p_8, i32(layer_0), i32(level_0));
            return (textureLoad((t6_0), ((_S152)).xy, i32(((_S152)).z), ((_S152)).w));
        }
    case u32(7):
        {
            var _S153 : vec4<i32> = vec4<i32>(p_8, i32(layer_0), i32(level_0));
            return (textureLoad((t7_0), ((_S153)).xy, i32(((_S153)).z), ((_S153)).w));
        }
    case u32(8):
        {
            var _S154 : vec4<i32> = vec4<i32>(p_8, i32(layer_0), i32(level_0));
            return (textureLoad((t8_0), ((_S154)).xy, i32(((_S154)).z), ((_S154)).w));
        }
    case u32(9):
        {
            var _S155 : vec4<i32> = vec4<i32>(p_8, i32(layer_0), i32(level_0));
            return (textureLoad((t9_0), ((_S155)).xy, i32(((_S155)).z), ((_S155)).w));
        }
    default :
        {
            return vec4<f32>(1.0f);
        }
    }
}

fn unormBytes_0( texel_0 : vec4<f32>) -> vec4<f32>
{
    var _S156 : vec4<f32> = round(texel_0 * vec4<f32>(255.0f));
    return (vec4<f32>((vec4<u32>(_S156) << (vec4<u32>(u32(8))))) + _S156 * vec4<f32>(1.0039216279983521f)) * vec4<f32>(1.52587890625e-05f);
}

fn srgbToLinear_0( c_9 : vec3<f32>) -> vec3<f32>
{
    return select(pow((c_9 + vec3<f32>(0.054999999701976776f)) / vec3<f32>(1.0549999475479126f), vec3<f32>(2.4000000953674316f)), c_9 / vec3<f32>(12.920000076293945f), (c_9 <= vec3<f32>(0.040449999272823334f)));
}

fn decode_0( c_10 : vec4<f32>) -> vec4<f32>
{
    return vec4<f32>(srgbToLinear_0(c_10.xyz), c_10.w);
}

fn fetch_0( slot_7 : u32,  p_9 : vec2<i32>,  level_1 : u32,  layer_1 : u32) -> vec4<f32>
{
    var _S157 : vec4<f32> = unormBytes_0(load_0(slot_7, p_9, level_1, layer_1));
    return select(_S157, decode_0(_S157), (T_0.t_0.data_5[slot_7].srgb_0) != u32(0));
}

fn faceTexel_0( slot_8 : u32,  f_0 : vec4<f32>,  x_1 : i32,  y_0 : i32) -> vec4<f32>
{
    return fetch_0(slot_8, vec2<i32>(clamp(x_1, i32(0), i32(f_0.y) - i32(1)), clamp(y_0, i32(0), i32(f_0.z) - i32(1)) + i32(f_0.x)), u32(0), u32(f_0.w) - u32(1));
}

fn sampleCube_0( slot_9 : u32,  dir_2 : vec3<f32>) -> vec4<f32>
{
    var _S158 : bool;
    if((T_0.t_0.data_5[slot_9].bound_0) == u32(0))
    {
        _S158 = true;
    }
    else
    {
        _S158 = (all((dir_2 == vec3<f32>(0.0f))));
    }
    if(_S158)
    {
        return vec4<f32>(1.0f);
    }
    var _S159 : CubeLookup_0 = cubeFaceUv_0(dir_2);
    var _S160 : vec4<f32> = T_0.t_0.data_5[slot_9].faces_0[_S159.face_0];
    if((T_0.t_0.data_5[slot_9].faces_0[_S159.face_0].w) == 0.0f)
    {
        return vec4<f32>(1.0f);
    }
    var _S161 : vec2<f32> = vec2<f32>(_S160.y, _S160.z);
    var _S162 : vec2<f32> = vec2<f32>(0.5f);
    var _S163 : vec2<f32> = _S162 / _S161;
    var _S164 : vec2<f32> = clamp(_S159.uv_0, _S163, vec2<f32>(1.0f) - _S163) * _S161 - _S162;
    var _S165 : u32 = T_0.t_0.data_5[slot_9].mag_1;
    if((T_0.t_0.data_5[slot_9].mag_1) == u32(3))
    {
        _S158 = true;
    }
    else
    {
        _S158 = _S165 == u32(4);
    }
    if(_S158)
    {
        return faceTexel_0(slot_9, _S160, i32(floor(_S164.x + 0.5f)), i32(floor(_S164.y + 0.5f)));
    }
    var _S166 : i32 = i32(floor(_S164.x));
    var _S167 : i32 = i32(floor(_S164.y));
    var _S168 : vec2<f32> = _S164 - floor(_S164);
    var _S169 : vec4<f32> = faceTexel_0(slot_9, _S160, _S166, _S167);
    var _S170 : i32 = _S167 + i32(1);
    var _S171 : vec4<f32> = faceTexel_0(slot_9, _S160, _S166, _S170);
    var _S172 : i32 = _S166 + i32(1);
    var _S173 : vec4<f32> = vec4<f32>(_S168.x);
    var _S174 : vec4<f32> = _S169 + (faceTexel_0(slot_9, _S160, _S172, _S167) - _S169) * _S173;
    return _S174 + (_S171 + (faceTexel_0(slot_9, _S160, _S172, _S170) - _S171) * _S173 - _S174) * vec4<f32>(_S168.y);
}

fn transformUv_0( slot_10 : u32,  uv_3 : vec2<f32>) -> vec2<f32>
{
    var _S175 : vec3<f32> = vec3<f32>(uv_3, 1.0f);
    var _S176 : f32 = dot(T_0.t_0.data_5[slot_10].gx2_0.xyz, _S175);
    return vec2<f32>(dot(T_0.t_0.data_5[slot_10].gx0_0.xyz, _S175), dot(T_0.t_0.data_5[slot_10].gx1_0.xyz, _S175)) / vec2<f32>(select(1.0f, _S176, _S176 != 0.0f));
}

fn genUv_0( slot_11 : u32,  pe_1 : vec3<f32>,  ne_1 : vec3<f32>,  pl_1 : vec3<f32>,  nl_0 : vec3<f32>,  front_1 : bool) -> vec2<f32>
{
    return transformUv_0(slot_11, genVec_0(T_0.t_0.data_5[slot_11].genMode_0, slot_11, pe_1, ne_1, pl_1, nl_0, front_1).xy);
}

fn volTexel_0( slot_12 : u32,  i_5 : vec3<i32>) -> vec4<f32>
{
    var _S177 : vec3<i32> = vec3<i32>(T_0.t_0.data_5[slot_12].faces_0[i32(0)].xyz);
    var _S178 : vec4<f32> = T_0.t_0.data_5[slot_12].faces_0[i32(1)];
    var j_1 : vec3<i32> = i_5;
    var a_6 : i32 = i32(0);
    loop
    {
        if((a_6 < i32(3)))
        {
        }
        else
        {
            break;
        }
        if((_S178[a_6]) == 1.0f)
        {
            var _S179 : i32 = a_6;
            var _S180 : i32 = a_6;
            var _S181 : i32 = i_5[a_6] % _S177[a_6];
            var _S182 : i32 = (_S181 + _S177[_S180]) % _S177[_S180];
            j_1[_S179] = _S182;
        }
        else
        {
            j_1[a_6] = clamp(i_5[a_6], i32(0), _S177[a_6] - i32(1));
        }
        a_6 = a_6 + i32(1);
    }
    var _S183 : i32 = i32(T_0.t_0.data_5[slot_12].faces_0[i32(0)].w);
    var _S184 : i32 = j_1.x;
    var _S185 : i32 = j_1.y;
    var _S186 : i32 = j_1.z % _S183;
    var _S187 : vec2<i32> = vec2<i32>(_S184, _S185 + _S186 * _S177.y);
    var _S188 : i32 = j_1.z / _S183;
    return load_0(slot_12, _S187, u32(0), u32(_S188));
}

fn sample3D_0( slot_13 : u32,  strIn_0 : vec3<f32>) -> vec4<f32>
{
    if((T_0.t_0.data_5[slot_13].bound_0) == u32(0))
    {
        return vec4<f32>(1.0f);
    }
    var _S189 : vec4<f32> = (((mat4x4<f32>(T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(0)][i32(0)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(0)][i32(1)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(0)][i32(2)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(0)][i32(3)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(1)][i32(0)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(1)][i32(1)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(1)][i32(2)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(1)][i32(3)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(2)][i32(0)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(2)][i32(1)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(2)][i32(2)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(2)][i32(3)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(3)][i32(0)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(3)][i32(1)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(3)][i32(2)], T_0.t_0.data_5[slot_13].m3d_0.data_1[i32(3)][i32(3)])) * (vec4<f32>(strIn_0, 1.0f))));
    var _S190 : f32 = _S189.w;
    var _S191 : vec3<f32> = _S189.xyz / vec3<f32>(select(1.0f, _S190, _S190 != 0.0f));
    var _S192 : vec3<f32> = T_0.t_0.data_5[slot_13].faces_0[i32(0)].xyz;
    var _S193 : vec4<f32> = T_0.t_0.data_5[slot_13].faces_0[i32(1)];
    var c_11 : vec3<f32>;
    var a_7 : i32 = i32(0);
    var inside_0 : f32 = 1.0f;
    loop
    {
        if((a_7 < i32(3)))
        {
        }
        else
        {
            break;
        }
        var _S194 : i32 = a_7;
        var _S195 : i32 = a_7;
        var x_2 : f32;
        var _S196 : bool;
        if((_S193[a_7]) == 5.0f)
        {
            var _S197 : f32 = _S191[_S194] - 2.0f * floor(_S191[_S194] * 0.5f);
            x_2 = select(_S197, 2.0f - _S197, (_S197 > 1.0f));
        }
        else
        {
            if((_S193[_S195]) == 2.0f)
            {
                _S196 = true;
            }
            else
            {
                _S196 = (_S193[_S195]) == 4.0f;
            }
            if(_S196)
            {
                if((_S193.w) != 0.0f)
                {
                    var _S198 : bool;
                    if((_S193[_S195]) == 4.0f)
                    {
                        if(((_S191[_S194]) < 0.0f))
                        {
                            _S198 = true;
                        }
                        else
                        {
                            _S198 = ((_S191[_S194]) >= 1.0f);
                        }
                    }
                    else
                    {
                        _S198 = false;
                    }
                    if(_S198)
                    {
                        x_2 = 0.0f;
                    }
                    else
                    {
                        x_2 = inside_0;
                    }
                }
                else
                {
                    var _S199 : i32 = a_7;
                    var _S200 : f32 = select(0.0f, 0.5f / _S192[a_7], (_S193[_S195]) == 4.0f);
                    var _S201 : f32 = clamp(_S191[_S194], - _S200, 1.0f + _S200) * _S192[a_7];
                    if((_S201 < 0.5f))
                    {
                        x_2 = inside_0 * (0.5f + _S201);
                    }
                    else
                    {
                        if((_S201 > (_S192[_S199] - 0.5f)))
                        {
                            x_2 = inside_0 * (_S192[_S199] + 0.5f - _S201);
                        }
                        else
                        {
                            x_2 = inside_0;
                        }
                    }
                }
            }
            else
            {
                x_2 = inside_0;
            }
            var _S202 : f32 = x_2;
            x_2 = _S191[_S194];
            inside_0 = _S202;
        }
        if(x_2 != x_2)
        {
            _S196 = true;
        }
        else
        {
            _S196 = ((abs(x_2)) > 3.39999995214436425e+38f);
        }
        if(_S196)
        {
            c_11[a_7] = 0.0f;
        }
        else
        {
            if((_S193[_S195]) == 1.0f)
            {
                c_11[a_7] = x_2 - floor(x_2);
            }
            else
            {
                c_11[a_7] = clamp(x_2, -1.0f, 2.0f);
            }
        }
        a_7 = a_7 + i32(1);
    }
    if((_S193.w) != 0.0f)
    {
        var _S203 : vec4<f32> = volTexel_0(slot_13, vec3<i32>(floor(c_11 * _S192)));
        return select(T_0.t_0.data_5[slot_13].border_1, select(_S203, decode_0(_S203), (T_0.t_0.data_5[slot_13].srgb_0) != u32(0)), inside_0 == 1.0f);
    }
    var _S204 : vec3<f32> = c_11 * _S192 - vec3<f32>(0.5f);
    var _S205 : vec3<f32> = floor(_S204);
    var _S206 : vec3<i32> = vec3<i32>(_S205);
    var _S207 : vec3<f32> = _S204 - _S205;
    var _S208 : vec4<f32> = vec4<f32>(0.0f);
    var k_2 : i32 = i32(0);
    var sum_0 : vec4<f32> = _S208;
    loop
    {
        if((k_2 < i32(8)))
        {
        }
        else
        {
            break;
        }
        var _S209 : i32 = (k_2 & (i32(1)));
        var _S210 : i32 = (((k_2 >> (u32(1)))) & (i32(1)));
        var _S211 : i32 = (((k_2 >> (u32(2)))) & (i32(1)));
        var _S212 : f32 = _S207.x;
        var _S213 : f32 = _S207.y;
        var _S214 : f32 = _S207.z;
        var _S215 : f32 = select(1.0f - _S212, _S212, _S209 == i32(1)) * select(1.0f - _S213, _S213, _S210 == i32(1)) * select(1.0f - _S214, _S214, _S211 == i32(1));
        var _S216 : vec4<f32> = volTexel_0(slot_13, _S206 + vec3<i32>(_S209, _S210, _S211));
        var sum_1 : vec4<f32> = sum_0 + _S216 * vec4<f32>(_S215);
        k_2 = k_2 + i32(1);
        sum_0 = sum_1;
    }
    var sum_2 : vec4<f32> = select(sum_0, decode_0(sum_0), (T_0.t_0.data_5[slot_13].srgb_0) != u32(0));
    if(inside_0 == 1.0f)
    {
        return sum_2;
    }
    return mix(T_0.t_0.data_5[slot_13].border_1, sum_2, vec4<f32>(inside_0));
}

fn levelSize_0( slot_14 : u32,  level_2 : u32) -> vec2<i32>
{
    var _S217 : vec2<i32> = vec2<i32>(T_0.t_0.data_5[slot_14].size_0);
    return max(vec2<i32>(i32(1)), vec2<i32>(((_S217.x) >> (level_2)), ((_S217.y) >> (level_2))));
}

fn wrapf_0( c_12 : f32,  m_1 : u32,  n_7 : i32) -> f32
{
    var _S218 : f32 = 0.5f / f32(n_7);
    if(m_1 == u32(1))
    {
        return c_12 - floor(c_12);
    }
    if(m_1 == u32(5))
    {
        var _S219 : f32 = floor(c_12);
        var _S220 : f32 = c_12 - _S219;
        return clamp(select(_S220, 1.0f - _S220, ((i32(_S219) & (i32(1)))) != i32(0)), _S218, 1.0f - _S218);
    }
    if(m_1 == u32(2))
    {
        return clamp(c_12, 0.0f, 1.0f);
    }
    if(m_1 == u32(3))
    {
        return clamp(c_12, _S218, 1.0f - _S218);
    }
    if(m_1 == u32(4))
    {
        return clamp(c_12, - _S218, 1.0f + _S218);
    }
    return clamp(c_12, 0.0f, 1.0f);
}

fn wrapIndex_0( x_3 : i32,  n_8 : i32,  m_2 : u32) -> i32
{
    if(m_2 == u32(1))
    {
        var _S221 : i32 = x_3 % n_8;
        var _S222 : i32 = (_S221 + n_8) % n_8;
        return _S222;
    }
    if(m_2 == u32(5))
    {
        var _S223 : i32 = i32(2) * n_8;
        var _S224 : i32 = x_3 % _S223;
        var _S225 : i32 = (_S224 + _S223) % _S223;
        return select(_S223 - i32(1) - _S225, _S225, (_S225 < n_8));
    }
    if(m_2 == u32(3))
    {
        return clamp(x_3, i32(0), n_8 - i32(1));
    }
    var _S226 : bool;
    if((x_3 < i32(0)))
    {
        _S226 = true;
    }
    else
    {
        _S226 = (x_3 >= n_8);
    }
    if(_S226)
    {
        return i32(-1);
    }
    return x_3;
}

fn texel_1( slot_15 : u32,  level_3 : u32,  x_4 : i32,  y_1 : i32) -> vec4<f32>
{
    var _S227 : vec2<i32> = levelSize_0(slot_15, level_3);
    var _S228 : vec2<u32> = T_0.t_0.data_5[slot_15].wrap_1;
    var _S229 : i32 = wrapIndex_0(x_4, _S227.x, T_0.t_0.data_5[slot_15].wrap_1.x);
    var _S230 : i32 = wrapIndex_0(y_1, _S227.y, _S228.y);
    var _S231 : bool;
    if((_S229 < i32(0)))
    {
        _S231 = true;
    }
    else
    {
        _S231 = (_S230 < i32(0));
    }
    if(_S231)
    {
        return T_0.t_0.data_5[slot_15].border_1;
    }
    return fetch_0(slot_15, vec2<i32>(_S229, _S230), level_3, u32(0));
}

fn nearestTexel_0( slot_16 : u32,  level_4 : u32,  fx_0 : f32,  fy_0 : f32) -> vec4<f32>
{
    var _S232 : vec2<i32> = levelSize_0(slot_16, level_4);
    var _S233 : vec2<u32> = T_0.t_0.data_5[slot_16].wrap_1;
    var ix_0 : i32 = i32(floor(fx_0 + 0.5f));
    var iy_0 : i32 = i32(floor(fy_0 + 0.5f));
    var _S234 : bool;
    if((T_0.t_0.data_5[slot_16].wrap_1.x) == u32(2))
    {
        _S234 = (ix_0 >= (_S232.x));
    }
    else
    {
        _S234 = false;
    }
    var ix_1 : i32;
    if(_S234)
    {
        ix_1 = _S232.x - i32(1);
    }
    else
    {
        ix_1 = ix_0;
    }
    if((_S233.y) == u32(2))
    {
        _S234 = (iy_0 >= (_S232.y));
    }
    else
    {
        _S234 = false;
    }
    var iy_1 : i32;
    if(_S234)
    {
        iy_1 = _S232.y - i32(1);
    }
    else
    {
        iy_1 = iy_0;
    }
    var _S235 : vec4<f32> = texel_1(slot_16, level_4, ix_1, iy_1);
    return _S235;
}

fn lerpTexel_0( a_8 : vec4<f32>,  b_6 : vec4<f32>,  t_3 : f32) -> vec4<f32>
{
    return a_8 + (b_6 - a_8) * vec4<f32>(t_3);
}

fn bilinear_0( slot_17 : u32,  level_5 : u32,  fx_1 : f32,  fy_1 : f32) -> vec4<f32>
{
    var _S236 : i32 = i32(floor(fx_1));
    var _S237 : i32 = i32(floor(fy_1));
    var _S238 : f32 = fx_1 - f32(_S236);
    var _S239 : f32 = fy_1 - f32(_S237);
    var _S240 : vec4<f32> = texel_1(slot_17, level_5, _S236, _S237);
    var _S241 : i32 = _S236 + i32(1);
    var _S242 : vec4<f32> = texel_1(slot_17, level_5, _S241, _S237);
    var _S243 : vec4<f32> = lerpTexel_0(_S240, _S242, _S238);
    var _S244 : i32 = _S237 + i32(1);
    var _S245 : vec4<f32> = texel_1(slot_17, level_5, _S236, _S244);
    var _S246 : vec4<f32> = texel_1(slot_17, level_5, _S241, _S244);
    return lerpTexel_0(_S243, lerpTexel_0(_S245, _S246, _S238), _S239);
}

fn at_3( slot_18 : u32,  level_6 : u32,  uv_4 : vec2<f32>,  nearest_0 : bool) -> vec4<f32>
{
    var _S247 : vec2<i32> = levelSize_0(slot_18, level_6);
    var _S248 : i32 = _S247.x;
    var _S249 : f32 = wrapf_0(uv_4.x, T_0.t_0.data_5[slot_18].wrap_1.x, _S248) * f32(_S248) - 0.5f;
    var _S250 : i32 = _S247.y;
    var _S251 : f32 = wrapf_0(uv_4.y, T_0.t_0.data_5[slot_18].wrap_1.y, _S250) * f32(_S250) - 0.5f;
    if(nearest_0)
    {
        var _S252 : vec4<f32> = nearestTexel_0(slot_18, level_6, _S249, _S251);
        return _S252;
    }
    var _S253 : vec4<f32> = bilinear_0(slot_18, level_6, _S249, _S251);
    return _S253;
}

fn sampleTex_0( slot_19 : u32,  uv_5 : vec2<f32>,  dx_1 : vec2<f32>,  dy_1 : vec2<f32>) -> vec4<f32>
{
    if((T_0.t_0.data_5[slot_19].bound_0) == u32(0))
    {
        return vec4<f32>(1.0f);
    }
    var _S254 : f32 = dx_1.x;
    var _S255 : f32 = T_0.t_0.data_5[slot_19].size_0.x;
    var _S256 : f32 = dx_1.y;
    var _S257 : f32 = T_0.t_0.data_5[slot_19].size_0.y;
    var _S258 : f32 = sqrt(_S254 * _S254 * _S255 * _S255 + _S256 * _S256 * _S257 * _S257);
    var _S259 : f32 = dy_1.x;
    var _S260 : f32 = dy_1.y;
    var _S261 : f32 = sqrt(_S259 * _S259 * _S255 * _S255 + _S260 * _S260 * _S257 * _S257);
    var _S262 : f32 = max(_S258, _S261);
    var _S263 : f32 = max(min(_S258, _S261), 1.0f);
    var nearest_1 : bool;
    if((T_0.t_0.data_5[slot_19].mag_1) == u32(3))
    {
        nearest_1 = true;
    }
    else
    {
        nearest_1 = (T_0.t_0.data_5[slot_19].mag_1) == u32(4);
    }
    var low_0 : u32;
    var high_0 : u32;
    var between_0 : f32;
    var taps_0 : i32;
    if(!(_S262 <= 1.0f))
    {
        var taps_1 : i32 = i32(ceil(min(_S262 / _S263, clamp(T_0.t_0.data_5[slot_19].aniso_0, 1.0f, 16.0f))));
        var _S264 : u32 = T_0.t_0.data_5[slot_19].minf_0;
        if((T_0.t_0.data_5[slot_19].minf_0) == u32(5))
        {
            nearest_1 = true;
        }
        else
        {
            nearest_1 = _S264 == u32(6);
        }
        if(nearest_1)
        {
            nearest_1 = true;
        }
        else
        {
            nearest_1 = _S264 == u32(7);
        }
        if(nearest_1)
        {
            nearest_1 = true;
        }
        else
        {
            nearest_1 = _S264 == u32(8);
        }
        var _S265 : bool = _S264 == u32(3);
        var _S266 : bool;
        if(_S265)
        {
            _S266 = true;
        }
        else
        {
            _S266 = _S264 == u32(4);
        }
        if(_S266)
        {
            _S266 = true;
        }
        else
        {
            _S266 = _S264 == u32(6);
        }
        if(_S266)
        {
            _S266 = true;
        }
        else
        {
            _S266 = _S264 == u32(7);
        }
        var _S267 : u32 = T_0.t_0.data_5[slot_19].levels_0 - u32(1);
        if(_S266)
        {
            _S266 = _S267 != u32(0);
        }
        else
        {
            _S266 = false;
        }
        if(_S266)
        {
            var _S268 : f32 = clamp(log2(max(_S262 / f32(taps_1), 1.0f)), 0.0f, f32(_S267));
            if(_S265)
            {
                _S266 = true;
            }
            else
            {
                _S266 = _S264 == u32(6);
            }
            if(_S266)
            {
                var low_1 : u32 = u32(floor(_S268));
                var _S269 : u32 = min(low_1 + u32(1), _S267);
                var _S270 : f32 = _S268 - f32(low_1);
                low_0 = low_1;
                between_0 = _S270;
                high_0 = _S269;
            }
            else
            {
                low_0 = u32(floor(_S268 + 0.5f));
                between_0 = 0.0f;
                high_0 = u32(0);
            }
        }
        else
        {
            low_0 = u32(0);
            between_0 = 0.0f;
            high_0 = u32(0);
        }
        taps_0 = taps_1;
    }
    else
    {
        taps_0 = i32(1);
        low_0 = u32(0);
        between_0 = 0.0f;
        high_0 = u32(0);
    }
    var _S271 : vec2<f32> = select(dy_1, dx_1, (_S258 >= _S261));
    var _S272 : vec4<f32> = vec4<f32>(0.0f);
    var i_6 : i32 = i32(0);
    var r_2 : vec4<f32> = _S272;
    loop
    {
        if((i_6 < taps_0))
        {
        }
        else
        {
            break;
        }
        var _S273 : vec2<f32> = uv_5 + _S271 * vec2<f32>(((f32(i_6) + 0.5f) / f32(taps_0) - 0.5f));
        var c_13 : vec4<f32> = at_3(slot_19, low_0, _S273, nearest_1);
        var c_14 : vec4<f32>;
        if((between_0 > 0.0f))
        {
            var _S274 : vec4<f32> = at_3(slot_19, high_0, _S273, nearest_1);
            c_14 = mix(c_13, _S274, vec4<f32>(between_0));
        }
        else
        {
            c_14 = c_13;
        }
        var r_3 : vec4<f32> = r_2 + c_14;
        i_6 = i_6 + i32(1);
        r_2 = r_3;
    }
    return r_2 * vec4<f32>((1.0f / f32(taps_0)));
}

fn combine_0( mode_2 : u32,  a1_0 : vec4<f32>,  a2_0 : vec4<f32>,  previous_0 : vec4<f32>,  diffuseAlpha_0 : f32,  factorAlpha_0 : f32) -> vec4<f32>
{
    var r_4 : vec4<f32>;
    switch(mode_2)
    {
    case u32(1):
        {
            r_4 = previous_0;
        }
    case u32(2):
        {
            r_4 = a1_0;
        }
    case u32(3):
        {
            r_4 = a2_0;
        }
    case u32(4):
        {
            r_4 = a1_0 * a2_0 * vec4<f32>(2.0f);
        }
    case u32(5):
        {
            r_4 = a1_0 * a2_0 * vec4<f32>(4.0f);
        }
    case u32(6):
        {
            r_4 = a1_0 + a2_0;
        }
    case u32(7):
        {
            r_4 = a1_0 + a2_0 - vec4<f32>(0.5f);
        }
    case u32(8):
        {
            r_4 = (a1_0 + a2_0 - vec4<f32>(0.5f)) * vec4<f32>(2.0f);
        }
    case u32(9):
        {
            r_4 = a1_0 - a2_0;
        }
    case u32(10):
        {
            r_4 = a1_0 + a2_0 - a1_0 * a2_0;
        }
    case u32(11), u32(12), u32(13), u32(14):
        {
            var _S275 : f32 = previous_0.w;
            var al_0 : f32;
            if(mode_2 == u32(11))
            {
                al_0 = diffuseAlpha_0;
            }
            else
            {
                if(mode_2 == u32(12))
                {
                    al_0 = a1_0.w;
                }
                else
                {
                    if(mode_2 == u32(13))
                    {
                        al_0 = factorAlpha_0;
                    }
                    else
                    {
                        al_0 = _S275;
                    }
                }
            }
            r_4 = a1_0 * vec4<f32>(al_0) + a2_0 * vec4<f32>((1.0f - al_0));
        }
    case u32(15):
        {
            var _S276 : f32 = a1_0.w;
            r_4 = vec4<f32>(a1_0.xyz + a2_0.xyz * vec3<f32>(_S276), _S276 * a2_0.w);
        }
    case u32(16):
        {
            var _S277 : f32 = a1_0.w;
            r_4 = vec4<f32>(a1_0.xyz + a2_0.xyz * vec3<f32>((1.0f - _S277)), _S277 * a2_0.w);
        }
    case u32(17):
        {
            var _S278 : f32 = a1_0.w;
            r_4 = vec4<f32>((vec3<f32>(1.0f) - a1_0.xyz) * a2_0.xyz + vec3<f32>(_S278), _S278 * a2_0.w);
        }
    case u32(18):
        {
            var _S279 : vec3<f32> = vec3<f32>(2.0f);
            var _S280 : vec3<f32> = vec3<f32>(1.0f);
            r_4 = vec4<f32>(dot(a1_0.xyz * _S279 - _S280, a2_0.xyz * _S279 - _S280));
        }
    default :
        {
            r_4 = a1_0 * a2_0;
        }
    }
    return clamp(r_4, vec4<f32>(0.0f), vec4<f32>(1.0f));
}

fn applyFog_0( c_15 : vec3<f32>,  posEye_4 : vec3<f32>,  fogDepth_4 : f32) -> vec3<f32>
{
    var _S281 : f32 = items_0[placement_0].fogRange_0;
    var _S282 : bool;
    if((items_0[placement_0].fogType_0) == 0.0f)
    {
        _S282 = true;
    }
    else
    {
        _S282 = (_S281 <= 0.0f);
    }
    if(_S282)
    {
        return c_15;
    }
    if((fogDepth_4 >= 0.0f))
    {
        return mix(c_15, items_0[placement_0].fogColor_0, vec3<f32>(min(fogDepth_4, 1.0f)));
    }
    var _S283 : f32 = length(posEye_4);
    var f_1 : f32;
    if((_S283 < _S281))
    {
        var _S284 : f32 = _S281 - _S283;
        f_1 = select(_S284 / _S281, exp(- _S283 / _S284), (items_0[placement_0].fogType_0) == 2.0f);
    }
    else
    {
        f_1 = 0.0f;
    }
    return c_15 * vec3<f32>(f_1) + items_0[placement_0].fogColor_0 * vec3<f32>((1.0f - f_1));
}

fn mapped_0( slot_20 : u32) -> bool
{
    var _S285 : bool;
    if(!classicSurface)
    {
        _S285 = (T_0.t_0.data_5[slot_20].bound_0) != u32(0);
    }
    else
    {
        _S285 = false;
    }
    return _S285;
}

fn wrapOct_0( p_10 : vec2<f32>) -> vec2<f32>
{
    return (vec2<f32>(1.0f) - abs(p_10.yx)) * select(vec2<f32>(-1.0f), vec2<f32>(1.0f), (p_10 >= vec2<f32>(0.0f)));
}

fn decodeOct_0( p_11 : vec2<f32>) -> vec3<f32>
{
    var _S286 : f32 = 1.0f - abs(p_11.x) - abs(p_11.y);
    return normalize(vec3<f32>(select(p_11, wrapOct_0(p_11), (_S286 < 0.0f)), _S286));
}

struct Surface_0
{
     N_0 : vec3<f32>,
     V_0 : vec3<f32>,
     base_0 : vec3<f32>,
     ambient_3 : vec3<f32>,
     specCol_0 : vec3<f32>,
     expo_0 : f32,
     physical_0 : bool,
     NdV_0 : f32,
     F0_0 : vec3<f32>,
     diffColor_0 : vec3<f32>,
     alpha2_0 : f32,
};

fn Surface_x24init_0( N_1 : vec3<f32>,  V_1 : vec3<f32>,  base_1 : vec3<f32>,  ambient_4 : vec3<f32>,  specCol_1 : vec3<f32>,  expo_1 : f32,  physical_1 : bool,  NdV_1 : f32,  F0_1 : vec3<f32>,  diffColor_1 : vec3<f32>,  alpha2_1 : f32) -> Surface_0
{
    var _S287 : Surface_0;
    _S287.N_0 = N_1;
    _S287.V_0 = V_1;
    _S287.base_0 = base_1;
    _S287.ambient_3 = ambient_4;
    _S287.specCol_0 = specCol_1;
    _S287.expo_0 = expo_1;
    _S287.physical_0 = physical_1;
    _S287.NdV_0 = NdV_1;
    _S287.F0_0 = F0_1;
    _S287.diffColor_0 = diffColor_1;
    _S287.alpha2_0 = alpha2_1;
    return _S287;
}

fn spotAngle_0( axis_0 : vec3<f32>,  fromLight_0 : vec3<f32>,  d_0 : f32) -> f32
{
    var _S288 : f32 = length(axis_0);
    var _S289 : f32 = clamp(dot(axis_0 / vec3<f32>(select(1.0f, _S288, (_S288 > 9.999999960041972e-13f))), fromLight_0) / d_0, -1.0f, 1.0f);
    return atan2(sqrt((1.0f - _S289) * (1.0f + _S289)), _S289);
}

fn resolveLight_0( L_0 : ptr<function, Light_std430_0>,  posEye_5 : vec3<f32>,  Lout_0 : ptr<function, vec3<f32>>,  att_0 : ptr<function, f32>) -> bool
{
    (*att_0) = 0.0f;
    var _S290 : f32 = (*L_0).kind_1;
    if(((*L_0).kind_1) == 0.0f)
    {
        (*Lout_0) = select(vec3<f32>(0.0f), normalize(- (*L_0).dir_0), ((length((*L_0).dir_0)) > 9.999999960041972e-13f));
        (*att_0) = 1.0f;
        return true;
    }
    var _S291 : vec3<f32> = (*L_0).pos_0 - posEye_5;
    var _S292 : f32 = length(_S291);
    (*Lout_0) = select(vec3<f32>(0.0f, 0.0f, 1.0f), _S291 * vec3<f32>((1.0f / _S292)), (_S292 > 9.99999997475242708e-07f));
    var _S293 : mat3x3<f32> = mat3x3<f32>((*L_0).eyeToFalloff_0.data_6[i32(0)][i32(0)], (*L_0).eyeToFalloff_0.data_6[i32(0)][i32(1)], (*L_0).eyeToFalloff_0.data_6[i32(0)][i32(2)], (*L_0).eyeToFalloff_0.data_6[i32(1)][i32(0)], (*L_0).eyeToFalloff_0.data_6[i32(1)][i32(1)], (*L_0).eyeToFalloff_0.data_6[i32(1)][i32(2)], (*L_0).eyeToFalloff_0.data_6[i32(2)][i32(0)], (*L_0).eyeToFalloff_0.data_6[i32(2)][i32(1)], (*L_0).eyeToFalloff_0.data_6[i32(2)][i32(2)]);
    var _S294 : vec3<f32> = (((_S293) * (- _S291)));
    var _S295 : f32 = length(_S294);
    if((_S295 > ((*L_0).radius_0)))
    {
        return false;
    }
    (*att_0) = 1.0f / max((*L_0).atten_0.x + (*L_0).atten_0.y * _S295 + (*L_0).atten_0.z * _S295 * _S295, 1.0f);
    var _S296 : bool;
    if(_S290 == 2.0f)
    {
        _S296 = (_S295 > 0.0f);
    }
    else
    {
        _S296 = false;
    }
    if(_S296)
    {
        var _S297 : f32 = spotAngle_0((((_S293) * ((*L_0).dir_0))), _S294, _S295);
        var _S298 : f32 = (*L_0).cutoff_0;
        if((_S297 >= ((*L_0).cutoff_0)))
        {
            return false;
        }
        var _S299 : f32 = (*L_0).beam_0;
        if((_S297 > ((*L_0).beam_0)))
        {
            _S296 = (_S298 > _S299);
        }
        else
        {
            _S296 = false;
        }
        if(_S296)
        {
            (*att_0) = (*att_0) * ((_S298 - _S297) / (_S298 - _S299));
        }
    }
    return true;
}

fn visibility_0( first_1 : u32,  count_0 : u32,  intensity_0 : f32,  posEye_6 : vec3<f32>,  normalEye_4 : vec3<f32>) -> f32
{
    var i_7 : u32 = first_1;
    loop
    {
        if((i_7 < (first_1 + count_0)))
        {
        }
        else
        {
            break;
        }
        var _S300 : mat4x4<f32> = mat4x4<f32>(F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(3)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(3)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(3)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(3)]);
        var c_16 : vec4<f32> = (((_S300) * (vec4<f32>(posEye_6, 1.0f))));
        var _S301 : f32 = c_16.w;
        var _S302 : bool;
        if((_S301 > 0.0f))
        {
            _S302 = (all((((abs(c_16.xy)) <= (c_16.ww)))));
        }
        else
        {
            _S302 = false;
        }
        var _S303 : bool;
        if(_S302)
        {
            _S303 = ((c_16.z) >= 0.0f);
        }
        else
        {
            _S303 = false;
        }
        var _S304 : bool;
        if(_S303)
        {
            _S304 = ((c_16.z) <= _S301);
        }
        else
        {
            _S304 = false;
        }
        if(!_S304)
        {
            i_7 = i_7 + u32(1);
            continue;
        }
        var _S305 : f32 = 2.0f * _S301 / (1024.0f * length(vec3<f32>(_S300[i32(0)].x, _S300[i32(1)].x, _S300[i32(2)].x)));
        var _S306 : f32 = length(normalEye_4);
        if((_S306 > 0.5f))
        {
            _S302 = (_S306 < 2.0f);
        }
        else
        {
            _S302 = false;
        }
        var c_17 : vec4<f32>;
        if(_S302)
        {
            var c_18 : vec4<f32> = (((_S300) * (vec4<f32>(posEye_6 + normalEye_4 * vec3<f32>(_S305), 1.0f))));
            if(!((c_18.w) > 0.0f))
            {
                return 1.0f;
            }
            c_17 = c_18;
        }
        else
        {
            c_17 = c_16;
        }
        var _S307 : f32 = c_17.w;
        var _S308 : vec2<i32> = vec2<i32>(i32(0));
        var _S309 : vec2<i32> = vec2<i32>(i32(1023));
        var _S310 : vec2<i32> = clamp(vec2<i32>(floor((vec2<f32>(0.5f) + vec2<f32>(0.5f, -0.5f) * (c_17.xy / vec2<f32>(_S307))) * vec2<f32>(1024.0f))), _S308, _S309);
        var _S311 : f32 = c_17.z / _S307 - 9.5367431640625e-07f;
        var dy_2 : i32 = i32(-1);
        var hits_0 : u32 = u32(0);
        loop
        {
            if((dy_2 <= i32(1)))
            {
            }
            else
            {
                break;
            }
            var dx_2 : i32 = i32(-1);
            var hits_1 : u32 = hits_0;
            loop
            {
                if((dx_2 <= i32(1)))
                {
                }
                else
                {
                    break;
                }
                var _S312 : vec4<i32> = vec4<i32>(clamp(_S310 + vec2<i32>(dx_2, dy_2), _S308, _S309), i32(i_7), i32(0));
                if((_S311 > (textureLoad((shadowDepth_0), ((_S312)).xy, i32(((_S312)).z), ((_S312)).w))))
                {
                    hits_1 = hits_1 + u32(1);
                }
                dx_2 = dx_2 + i32(1);
            }
            dy_2 = dy_2 + i32(1);
            hits_0 = hits_1;
        }
        return 1.0f - intensity_0 * (f32(hits_0) * 0.1111111119389534f);
    }
    return 1.0f;
}

fn lightTerm_0( S_0 : Surface_0,  L_1 : vec3<f32>,  direct_1 : vec3<f32>,  amb_0 : vec3<f32>) -> vec3<f32>
{
    if(S_0.physical_0)
    {
        var r_5 : vec3<f32> = S_0.diffColor_0 * amb_0;
        var _S313 : f32 = max(dot(S_0.N_0, L_1), 0.0f);
        var _S314 : bool;
        if((_S313 <= 0.0f))
        {
            _S314 = true;
        }
        else
        {
            _S314 = ((S_0.NdV_0) <= 0.0f);
        }
        if(_S314)
        {
            return r_5;
        }
        var _S315 : vec3<f32> = L_1 + S_0.V_0;
        var _S316 : f32 = length(_S315);
        var _S317 : vec3<f32> = select(vec3<f32>(0.0f), _S315 / vec3<f32>(_S316), (_S316 > 9.999999960041972e-13f));
        var _S318 : f32 = max(dot(S_0.N_0, _S317), 0.0f);
        var _S319 : f32 = _S318 * _S318 * (S_0.alpha2_0 - 1.0f) + 1.0f;
        var _S320 : f32 = S_0.NdV_0;
        var _S321 : f32 = 1.0f - S_0.alpha2_0;
        var _S322 : f32 = 1.0f - max(dot(S_0.V_0, _S317), 0.0f);
        var _S323 : f32 = _S322 * _S322 * _S322 * _S322 * _S322;
        return r_5 + (S_0.diffColor_0 * vec3<f32>((0.95999997854232788f * (1.0f - _S323) / 3.1415927410125732f)) + vec3<f32>((S_0.alpha2_0 / (3.1415927410125732f * _S319 * _S319) * (0.5f / max(_S313 * sqrt(_S320 * _S320 * _S321 + S_0.alpha2_0) + S_0.NdV_0 * sqrt(_S313 * _S313 * _S321 + S_0.alpha2_0), 9.9999997473787516e-06f)))) * (S_0.F0_0 + (vec3<f32>(1.0f) - S_0.F0_0) * vec3<f32>(_S323))) * direct_1 * vec3<f32>(_S313);
    }
    var _S324 : vec3<f32> = L_1 + S_0.V_0;
    var _S325 : f32 = length(_S324);
    return S_0.ambient_3 * amb_0 + S_0.base_0 * direct_1 * vec3<f32>(max(dot(S_0.N_0, L_1), 0.0f)) + S_0.specCol_0 * direct_1 * vec3<f32>(select(1.0f, pow(select(0.0f, max(dot(S_0.N_0, _S324) / _S325, 0.0f), (_S325 > 9.99999997475242708e-07f)), S_0.expo_0), ((S_0.expo_0) > 0.0f)));
}

fn shBasis_0( d_1 : vec3<f32>,  _S326 : ptr<function, array<f32, i32(9)>>)
{
    var _S327 : f32 = d_1.y;
    var _S328 : f32 = 0.48860299587249756f * _S327;
    var _S329 : f32 = d_1.z;
    var _S330 : f32 = 0.48860299587249756f * _S329;
    var _S331 : f32 = d_1.x;
    var _S332 : f32 = 0.48860299587249756f * _S331;
    var _S333 : f32 = 1.0925480127334595f * _S331;
    var _S334 : f32 = _S333 * _S327;
    var _S335 : f32 = 1.0925480127334595f * _S327 * _S329;
    var _S336 : f32 = 0.31539198756217957f * (3.0f * _S329 * _S329 - 1.0f);
    var _S337 : f32 = _S333 * _S329;
    var _S338 : f32 = 0.54627400636672974f * (_S331 * _S331 - _S327 * _S327);
    (*_S326)[i32(0)] = 0.28209498524665833f;
    (*_S326)[i32(1)] = _S328;
    (*_S326)[i32(2)] = _S330;
    (*_S326)[i32(3)] = _S332;
    (*_S326)[i32(4)] = _S334;
    (*_S326)[i32(5)] = _S335;
    (*_S326)[i32(6)] = _S336;
    (*_S326)[i32(7)] = _S337;
    (*_S326)[i32(8)] = _S338;
    return;
}

fn irradiance_0( i_8 : u32,  direction_0 : vec3<f32>) -> vec3<f32>
{
    var _S339 : f32 = length(direction_0);
    var _S340 : vec3<f32> = vec3<f32>(0.0f);
    var _S341 : array<f32, i32(9)>;
    shBasis_0(select(_S340, direction_0 / vec3<f32>(_S339), (_S339 > 9.999999960041972e-13f)), &(_S341));
    var _S342 : array<f32, i32(9)> = _S341;
    var k_3 : u32 = u32(0);
    var e_0 : vec3<f32> = _S340;
    loop
    {
        if((k_3 < u32(9)))
        {
        }
        else
        {
            break;
        }
        var e_1 : vec3<f32> = e_0 + environment_0[i_8].sh_0[k_3].xyz * vec3<f32>(_S342[k_3]);
        k_3 = k_3 + u32(1);
        e_0 = e_1;
    }
    return max(e_0, _S340);
}

fn envTexel_0( p_12 : vec2<i32>,  layer_2 : i32,  physical_2 : bool) -> vec3<f32>
{
    var _S343 : vec4<i32> = vec4<i32>(p_12, layer_2, i32(0));
    var _S344 : vec4<f32> = (textureLoad((specularAtlas_0), ((_S343)).xy, i32(((_S343)).z), ((_S343)).w));
    return select(_S344.xyz, decode_0(_S344).xyz, physical_2);
}

fn envSpecular_0( i_9 : u32,  direction_1 : vec3<f32>,  physical_3 : bool) -> vec3<f32>
{
    if((all((direction_1 == vec3<f32>(0.0f)))))
    {
        return vec3<f32>(1.0f);
    }
    var _S345 : CubeLookup_0 = cubeFaceUv_0(direction_1);
    var _S346 : vec2<i32> = vec2<i32>(environment_0[i_9].faceSize_0[_S345.face_0]);
    if((_S346.x) == i32(0))
    {
        return vec3<f32>(1.0f);
    }
    var _S347 : vec2<f32> = vec2<f32>(_S346);
    var _S348 : vec2<f32> = vec2<f32>(0.5f) / _S347;
    var _S349 : vec2<f32> = vec2<f32>(0.5f);
    var _S350 : vec2<f32> = clamp(_S345.uv_0, _S348, vec2<f32>(1.0f) - _S348) * _S347 - _S349;
    var _S351 : vec2<i32> = vec2<i32>(i32(0), i32(environment_0[i_9].region_1.x));
    var _S352 : i32 = i32(environment_0[i_9].region_1.y + _S345.face_0);
    if((((environment_0[i_9].nearestMask_0) & (((u32(1) << ((_S345.face_0))))))) != u32(0))
    {
        return envTexel_0(vec2<i32>(floor(_S350 + _S349)) + _S351, _S352, physical_3);
    }
    var _S353 : vec2<i32> = vec2<i32>(floor(_S350));
    var _S354 : vec2<i32> = max(_S353, vec2<i32>(i32(0))) + _S351;
    var _S355 : vec2<i32> = vec2<i32>(i32(1));
    var _S356 : vec2<i32> = min(_S353 + _S355, _S346 - _S355) + _S351;
    var _S357 : vec2<f32> = fract(_S350);
    var _S358 : vec3<f32> = envTexel_0(_S354, _S352, physical_3);
    var _S359 : vec3<f32> = envTexel_0(vec2<i32>(_S354.x, _S356.y), _S352, physical_3);
    var _S360 : vec3<f32> = vec3<f32>(_S357.x);
    var _S361 : vec3<f32> = _S358 + (envTexel_0(vec2<i32>(_S356.x, _S354.y), _S352, physical_3) - _S358) * _S360;
    return _S361 + (_S359 + (envTexel_0(_S356, _S352, physical_3) - _S359) * _S360 - _S361) * vec3<f32>(_S357.y);
}

fn envBRDF_0( F0_2 : vec3<f32>,  roughness_1 : f32,  NdV_2 : f32) -> vec3<f32>
{
    var _S362 : vec4<f32> = vec4<f32>(-1.0f, -0.027499999850988388f, -0.57200002670288086f, 0.02199999988079071f) * vec4<f32>(roughness_1) + vec4<f32>(1.0f, 0.042500000447034836f, 1.0399999618530273f, -0.039999999105930328f);
    var _S363 : f32 = _S362.x;
    var _S364 : f32 = min(_S363 * _S363, exp2(-9.2799997329711914f * NdV_2)) * _S363 + _S362.y;
    return F0_2 * vec3<f32>((-1.0399999618530273f * _S364 + _S362.z)) + vec3<f32>((1.0399999618530273f * _S364 + _S362.w));
}

fn linearToSrgbUnbounded_0( c_19 : vec3<f32>) -> vec3<f32>
{
    return select(vec3<f32>(1.0549999475479126f) * pow(c_19, vec3<f32>(0.4166666567325592f)) - vec3<f32>(0.054999999701976776f), c_19 * vec3<f32>(12.920000076293945f), (c_19 < vec3<f32>(0.0031308000907301903f)));
}

fn environmentTerm_0( i_10 : u32,  S_1 : Surface_0,  roughness_2 : f32,  N_2 : vec3<f32>,  R_0 : vec3<f32>) -> vec3<f32>
{
    var _S365 : mat3x3<f32> = transpose(mat3x3<f32>(environment_0[i_10].environmentToWorld_0.data_6[i32(0)][i32(0)], environment_0[i_10].environmentToWorld_0.data_6[i32(0)][i32(1)], environment_0[i_10].environmentToWorld_0.data_6[i32(0)][i32(2)], environment_0[i_10].environmentToWorld_0.data_6[i32(1)][i32(0)], environment_0[i_10].environmentToWorld_0.data_6[i32(1)][i32(1)], environment_0[i_10].environmentToWorld_0.data_6[i32(1)][i32(2)], environment_0[i_10].environmentToWorld_0.data_6[i32(2)][i32(0)], environment_0[i_10].environmentToWorld_0.data_6[i32(2)][i32(1)], environment_0[i_10].environmentToWorld_0.data_6[i32(2)][i32(2)]));
    var _S366 : vec3<f32> = (((_S365) * (R_0)));
    var _S367 : bool = (environment_0[i_10].diffuseWorld_0) != u32(0);
    var _S368 : vec3<f32> = irradiance_0(i_10, select((((_S365) * (N_2))), N_2, _S367));
    var _S369 : bool = (environment_0[i_10].hasSpecular_0) != u32(0);
    var _S370 : vec3<f32> = vec3<f32>(0.0f);
    var specular_1 : vec3<f32>;
    if(_S369)
    {
        specular_1 = envSpecular_0(i_10, select(_S366, R_0, (environment_0[i_10].specularWorld_0) != u32(0)), S_1.physical_0);
    }
    else
    {
        specular_1 = _S370;
    }
    var _S371 : vec3<f32> = environment_0[i_10].direct_0;
    var _S372 : vec3<f32> = environment_0[i_10].ambient_2;
    if(S_1.physical_0)
    {
        var radiance_0 : vec3<f32> = irradiance_0(i_10, select(_S366, R_0, _S367));
        var radiance_1 : vec3<f32>;
        if(_S369)
        {
            radiance_1 = specular_1 + (radiance_0 - specular_1) * vec3<f32>(roughness_2);
        }
        else
        {
            radiance_1 = radiance_0;
        }
        return S_1.diffColor_0 * _S372 + (S_1.diffColor_0 * vec3<f32>((1.0f - envBRDF_0(vec3<f32>(0.039999999105930328f), roughness_2, S_1.NdV_0).x)) * _S368 + radiance_1 * envBRDF_0(S_1.F0_0, roughness_2, S_1.NdV_0)) * _S371;
    }
    return S_1.ambient_3 * _S372 + S_1.base_0 * linearToSrgbUnbounded_0(_S368) * _S371 + S_1.specCol_0 * specular_1 * _S371;
}

fn linearToSrgb_0( c_20 : vec3<f32>) -> vec3<f32>
{
    return select(vec3<f32>(1.0549999475479126f) * pow(clamp(c_20, vec3<f32>(0.0f), vec3<f32>(1.0f)), vec3<f32>(0.4166666567325592f)) - vec3<f32>(0.054999999701976776f), c_20 * vec3<f32>(12.920000076293945f), (c_20 < vec3<f32>(0.0031308000907301903f)));
}

struct Material_0
{
     diffuse_0 : vec4<f32>,
     emissive_0 : vec3<f32>,
     ambientIntensity_0 : f32,
     specular_0 : vec3<f32>,
     shininess_0 : f32,
     metallic_0 : f32,
     roughness_0 : f32,
     normalScale_0 : f32,
     occlusionStrength_0 : f32,
};

fn projTexel_0( _S373 : u32,  _S374 : i32,  _S375 : i32) -> vec4<f32>
{
    var _S376 : vec4<f32> = F_0.projectors_0.data_2[_S373].region_0;
    var _S377 : vec2<i32> = vec2<i32>(F_0.projectors_0.data_2[_S373].region_0.yz);
    var _S378 : vec2<u32> = F_0.projectors_0.data_2[_S373].wrap_0;
    var _S379 : i32 = wrapIndex_0(_S374, _S377.x, F_0.projectors_0.data_2[_S373].wrap_0.x);
    var _S380 : i32 = wrapIndex_0(_S375, _S377.y, _S378.y);
    var _S381 : bool;
    if((_S379 < i32(0)))
    {
        _S381 = true;
    }
    else
    {
        _S381 = (_S380 < i32(0));
    }
    if(_S381)
    {
        return F_0.projectors_0.data_2[_S373].border_0;
    }
    var _S382 : vec3<i32> = vec3<i32>(vec2<i32>(_S379, _S380 + i32(_S376.x)), i32(0));
    return (textureLoad((projectorAtlas_0), ((_S382)).xy, ((_S382)).z));
}

fn projected_0( _S383 : u32,  _S384 : vec3<f32>,  _S385 : ptr<function, vec3<f32>>) -> bool
{
    var _S386 : vec4<f32> = (((mat4x4<f32>(F_0.projectors_0.data_2[_S383].view_0.data_1[i32(0)][i32(0)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(0)][i32(1)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(0)][i32(2)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(0)][i32(3)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(1)][i32(0)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(1)][i32(1)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(1)][i32(2)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(1)][i32(3)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(2)][i32(0)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(2)][i32(1)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(2)][i32(2)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(2)][i32(3)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(3)][i32(0)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(3)][i32(1)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(3)][i32(2)], F_0.projectors_0.data_2[_S383].view_0.data_1[i32(3)][i32(3)])) * (vec4<f32>(_S384, 1.0f))));
    var _S387 : f32 = - _S386.z;
    if(select((_S387 <= 0.0f), (_S387 < 0.0f), (F_0.projectors_0.data_2[_S383].parallel_0) != u32(0)))
    {
        return false;
    }
    var _S388 : f32 = F_0.projectors_0.data_2[_S383].near_0;
    var _S389 : bool;
    if(((F_0.projectors_0.data_2[_S383].near_0) > 0.0f))
    {
        _S389 = (_S387 < _S388);
    }
    else
    {
        _S389 = false;
    }
    if(_S389)
    {
        return false;
    }
    var _S390 : f32 = F_0.projectors_0.data_2[_S383].far_0;
    if(((F_0.projectors_0.data_2[_S383].far_0) > 0.0f))
    {
        _S389 = (_S387 > _S390);
    }
    else
    {
        _S389 = false;
    }
    if(_S389)
    {
        return false;
    }
    var _S391 : vec4<f32> = (((mat4x4<f32>(F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(0)][i32(0)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(0)][i32(1)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(0)][i32(2)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(0)][i32(3)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(1)][i32(0)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(1)][i32(1)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(1)][i32(2)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(1)][i32(3)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(2)][i32(0)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(2)][i32(1)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(2)][i32(2)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(2)][i32(3)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(3)][i32(0)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(3)][i32(1)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(3)][i32(2)], F_0.projectors_0.data_2[_S383].proj_0.data_1[i32(3)][i32(3)])) * (_S386)));
    var _S392 : f32 = _S391.w;
    if((_S392 <= 0.0f))
    {
        _S389 = true;
    }
    else
    {
        _S389 = ((_S391.x) < (- _S392));
    }
    if(_S389)
    {
        _S389 = true;
    }
    else
    {
        _S389 = ((_S391.x) > _S392);
    }
    if(_S389)
    {
        _S389 = true;
    }
    else
    {
        _S389 = ((_S391.y) < (- _S392));
    }
    if(_S389)
    {
        _S389 = true;
    }
    else
    {
        _S389 = ((_S391.y) > _S392);
    }
    if(_S389)
    {
        return false;
    }
    var _S393 : vec4<f32> = F_0.projectors_0.data_2[_S383].region_0;
    if((F_0.projectors_0.data_2[_S383].region_0.w) == 0.0f)
    {
        (*_S385) = vec3<f32>(1.0f);
        return true;
    }
    var _S394 : vec2<f32> = _S391.xy / vec2<f32>(_S392) * vec2<f32>(0.5f) + vec2<f32>(0.5f);
    var _S395 : vec2<i32> = vec2<i32>(_S393.yz);
    var _S396 : u32 = F_0.projectors_0.data_2[_S383].wrap_0.x;
    var _S397 : i32 = _S395.x;
    var _S398 : f32 = wrapf_0(_S394.x, _S396, _S397) * f32(_S397) - 0.5f;
    var _S399 : u32 = F_0.projectors_0.data_2[_S383].wrap_0.y;
    var _S400 : i32 = _S395.y;
    var _S401 : f32 = wrapf_0(_S394.y, _S399, _S400) * f32(_S400) - 0.5f;
    var _S402 : u32 = F_0.projectors_0.data_2[_S383].mag_0;
    if((F_0.projectors_0.data_2[_S383].mag_0) == u32(3))
    {
        _S389 = true;
    }
    else
    {
        _S389 = _S402 == u32(4);
    }
    var t_4 : vec4<f32>;
    if(_S389)
    {
        var ix_2 : i32 = i32(floor(_S398 + 0.5f));
        var iy_2 : i32 = i32(floor(_S401 + 0.5f));
        if(_S396 == u32(2))
        {
            _S389 = (ix_2 >= _S397);
        }
        else
        {
            _S389 = false;
        }
        var ix_3 : i32;
        if(_S389)
        {
            ix_3 = _S397 - i32(1);
        }
        else
        {
            ix_3 = ix_2;
        }
        if(_S399 == u32(2))
        {
            _S389 = (iy_2 >= _S400);
        }
        else
        {
            _S389 = false;
        }
        var iy_3 : i32;
        if(_S389)
        {
            iy_3 = _S400 - i32(1);
        }
        else
        {
            iy_3 = iy_2;
        }
        var _S403 : vec4<f32> = projTexel_0(_S383, ix_3, iy_3);
        t_4 = _S403;
    }
    else
    {
        var _S404 : i32 = i32(floor(_S398));
        var _S405 : i32 = i32(floor(_S401));
        var _S406 : f32 = _S398 - f32(_S404);
        var _S407 : f32 = _S401 - f32(_S405);
        var _S408 : vec4<f32> = projTexel_0(_S383, _S404, _S405);
        var _S409 : i32 = _S404 + i32(1);
        var _S410 : vec4<f32> = projTexel_0(_S383, _S409, _S405);
        var _S411 : vec4<f32> = vec4<f32>(_S406);
        var _S412 : vec4<f32> = mix(_S408, _S410, _S411);
        var _S413 : i32 = _S405 + i32(1);
        var _S414 : vec4<f32> = projTexel_0(_S383, _S404, _S413);
        var _S415 : vec4<f32> = projTexel_0(_S383, _S409, _S413);
        t_4 = mix(_S412, mix(_S414, _S415, _S411), vec4<f32>(_S407));
    }
    (*_S385) = t_4.xyz * vec3<f32>(t_4.w);
    return true;
}

fn elements_0() -> u32
{
    var _S416 : vec2<u32> = vec2<u32>(arrayLength(&projectorNodes_0), 48);
    return _S416.x;
}

fn projectorVisibility_0( _S417 : u32,  _S418 : vec3<f32>,  _S419 : vec3<f32>,  _S420 : f32) -> f32
{
    var _S421 : vec3<f32> = _S418 * vec3<f32>(F_0.projectors_0.data_2[_S417].inverseScale_0) + _S419 * vec3<f32>(9.9999997473787516e-06f);
    var _S422 : f32 = _S420 * F_0.projectors_0.data_2[_S417].inverseScale_0 - 9.9999997473787516e-06f;
    var _S423 : vec3<f32> = vec3<f32>(9.99999968265522539e-21f);
    var _S424 : vec3<f32> = vec3<f32>(1.0f) / select(_S419, _S423, ((abs(_S419)) < _S423));
    var _S425 : u32 = elements_0();
    var i_11 : u32 = u32(0);
    loop
    {
        if((i_11 < _S425))
        {
        }
        else
        {
            break;
        }
        var _S426 : ProjectorNode_std430_0 = projectorNodes_0[i_11];
        var _S427 : u32 = i_11 + u32(1);
        var _S428 : bool;
        var _S429 : bool;
        if((_S426.skip_0) != u32(0))
        {
            var _S430 : vec3<f32> = (_S426.a_0 - _S421) * _S424;
            var _S431 : vec3<f32> = (_S426.b_0 - _S421) * _S424;
            var _S432 : vec3<f32> = min(_S430, _S431);
            var _S433 : vec3<f32> = max(_S430, _S431);
            var _S434 : f32 = max(max(_S432.x, _S432.y), _S432.z);
            var _S435 : f32 = min(min(_S433.x, _S433.y), _S433.z);
            if((_S434 <= _S435))
            {
                _S428 = (_S435 >= 0.0f);
            }
            else
            {
                _S428 = false;
            }
            if(_S428)
            {
                if((F_0.projectors_0.data_2[_S417].parallel_0) != u32(0))
                {
                    _S429 = true;
                }
                else
                {
                    _S429 = (_S434 <= _S422);
                }
            }
            else
            {
                _S429 = false;
            }
            var i_12 : u32;
            if(!_S429)
            {
                i_12 = _S426.skip_0;
            }
            else
            {
                i_12 = _S427;
            }
            i_11 = i_12;
            continue;
        }
        var _S436 : vec3<f32> = _S426.b_0 - _S426.a_0;
        var _S437 : vec3<f32> = _S426.c_0 - _S426.a_0;
        var _S438 : vec3<f32> = cross(_S419, _S437);
        var _S439 : f32 = dot(_S436, _S438);
        if(((abs(_S439)) <= (8.88178419700125232e-16f * dot(abs(_S436), abs(_S438)))))
        {
            i_11 = _S427;
            continue;
        }
        var _S440 : vec3<f32> = _S421 - _S426.a_0;
        var _S441 : vec3<f32> = cross(_S440, _S436);
        var _S442 : f32 = dot(_S440, _S438) / _S439;
        var _S443 : f32 = dot(_S419, _S441) / _S439;
        var _S444 : f32 = dot(_S437, _S441) / _S439;
        if((_S442 >= 0.0f))
        {
            _S428 = (_S443 >= 0.0f);
        }
        else
        {
            _S428 = false;
        }
        if(_S428)
        {
            _S429 = ((_S442 + _S443) <= 1.0f);
        }
        else
        {
            _S429 = false;
        }
        var _S445 : bool;
        if(_S429)
        {
            _S445 = (_S444 > 9.9999997473787516e-06f);
        }
        else
        {
            _S445 = false;
        }
        var _S446 : bool;
        if(_S445)
        {
            if((F_0.projectors_0.data_2[_S417].parallel_0) != u32(0))
            {
                _S446 = true;
            }
            else
            {
                _S446 = (_S444 < _S422);
            }
        }
        else
        {
            _S446 = false;
        }
        if(_S446)
        {
            return 1.0f - F_0.projectors_0.data_2[_S417].shadowIntensity_0;
        }
        i_11 = _S427;
    }
    return 1.0f;
}

fn surfaceColor_0( v_4 : VOut_0,  front_2 : bool,  sprite_0 : bool) -> vec4<f32>
{
    var _S447 : bool;
    var _S448 : bool;
    var d_2 : vec3<f32>;
    var i_13 : u32;
    var _S449 : VOut_0 = v_4;
    var _S450 : bool;
    if(shadowPass)
    {
        _S450 = (items_0[placement_0].alphaMode_0) != u32(2);
    }
    else
    {
        _S450 = false;
    }
    if(_S450)
    {
        return vec4<f32>(0.0f);
    }
    if((((items_0[placement_0].coords3_0) & (u32(32)))) != u32(0))
    {
        var _S451 : vec4<f32> = select(vec4<f32>(1.0f), _S449.weights_0, (_S449.weights_0) != vec4<f32>(0.0f));
        _S449.uv01_0 = _S449.uv01_0 / _S451.xxyy;
        _S449.uv23_0 = _S449.uv23_0 / _S451.zzww;
        var _S452 : vec3<f32> = _S449.tc3aFog_0.xyz / vec3<f32>(_S451.x);
        _S449.tc3aFog_0.x = _S452.x;
        _S449.tc3aFog_0.y = _S452.y;
        _S449.tc3aFog_0.z = _S452.z;
        _S449.tc3b_0 = _S449.tc3b_0 / vec3<f32>(_S451.y);
        _S449.tc3c_0 = _S449.tc3c_0 / vec3<f32>(_S451.z);
        _S449.tc3d_0 = _S449.tc3d_0 / vec3<f32>(_S451.w);
    }
    var _S453 : vec4<f32> = dpdxFine(_S449.uv01_0);
    var _S454 : vec4<f32> = dpdyFine(_S449.uv01_0);
    var _S455 : vec4<f32> = dpdxFine(_S449.uv23_0);
    var _S456 : vec4<f32> = dpdyFine(_S449.uv23_0);
    var _S457 : vec3<f32> = dpdxFine(_S449.posEye_0);
    var _S458 : vec3<f32> = dpdyFine(_S449.posEye_0);
    var _S459 : vec2<f32> = _S449.uv01_0.zw;
    var _S460 : vec2<f32> = _S449.uv23_0.xy;
    var _S461 : vec2<f32> = _S449.uv23_0.zw;
    var uvs_0 : array<vec2<f32>, i32(4)>;
    uvs_0[i32(0)] = _S449.uv01_0.xy;
    uvs_0[i32(1)] = _S459;
    uvs_0[i32(2)] = _S460;
    uvs_0[i32(3)] = _S461;
    var _S462 : vec2<f32> = _S453.zw;
    var _S463 : vec2<f32> = _S455.xy;
    var _S464 : vec2<f32> = _S455.zw;
    var dxs_0 : array<vec2<f32>, i32(4)>;
    dxs_0[i32(0)] = _S453.xy;
    dxs_0[i32(1)] = _S462;
    dxs_0[i32(2)] = _S463;
    dxs_0[i32(3)] = _S464;
    var _S465 : vec2<f32> = _S454.zw;
    var _S466 : vec2<f32> = _S456.xy;
    var _S467 : vec2<f32> = _S456.zw;
    var dys_0 : array<vec2<f32>, i32(4)>;
    dys_0[i32(0)] = _S454.xy;
    dys_0[i32(1)] = _S465;
    dys_0[i32(2)] = _S466;
    dys_0[i32(3)] = _S467;
    var k_4 : u32;
    if(sprite_0)
    {
        var _S468 : vec2<f32> = vec2<f32>(_S449.clip_1.x, f32(items_0[placement_0].framebufferHeight_0) - _S449.clip_1.y);
        var _S469 : f32 = _S449.uv01_0.z;
        k_4 = u32(0);
        loop
        {
            if((k_4 < u32(4)))
            {
            }
            else
            {
                break;
            }
            uvs_0[k_4] = (_S468 - _S449.uv01_0.xy) * vec2<f32>(_S469);
            dxs_0[k_4] = vec2<f32>(_S469, 0.0f);
            dys_0[k_4] = vec2<f32>(0.0f, _S469);
            k_4 = k_4 + u32(1);
        }
    }
    var _S470 : vec3<f32> = dpdxFine(_S449.normalEye_0);
    var _S471 : vec3<f32> = dpdyFine(_S449.normalEye_0);
    var _S472 : vec3<f32> = dpdxFine(_S449.posLocal_0);
    var _S473 : vec3<f32> = dpdyFine(_S449.posLocal_0);
    var _S474 : vec3<f32> = dpdxFine(_S449.normalLocal_0);
    var _S475 : vec3<f32> = dpdyFine(_S449.normalLocal_0);
    var _S476 : mat3x3<f32> = transpose(mat3x3<f32>(F_0.view_1.data_1[i32(0)].xyz, F_0.view_1.data_1[i32(1)].xyz, F_0.view_1.data_1[i32(2)].xyz));
    var eyeToWorld_1 : mat3x3<f32>;
    if(shadowPass)
    {
        eyeToWorld_1 = mat3x3<f32>(F_0.eyeToWorld_0.data_3[i32(0)][i32(0)], F_0.eyeToWorld_0.data_3[i32(0)][i32(1)], F_0.eyeToWorld_0.data_3[i32(0)][i32(2)], F_0.eyeToWorld_0.data_3[i32(1)][i32(0)], F_0.eyeToWorld_0.data_3[i32(1)][i32(1)], F_0.eyeToWorld_0.data_3[i32(1)][i32(2)], F_0.eyeToWorld_0.data_3[i32(2)][i32(0)], F_0.eyeToWorld_0.data_3[i32(2)][i32(1)], F_0.eyeToWorld_0.data_3[i32(2)][i32(2)]);
    }
    else
    {
        eyeToWorld_1 = _S476;
    }
    var _S477 : array<vec3<f32>, i32(4)> = array<vec3<f32>, i32(4)>( _S449.tc3aFog_0.xyz, _S449.tc3b_0, _S449.tc3c_0, _S449.tc3d_0 );
    var _S478 : vec4<f32> = vec4<f32>(0.0f);
    var texels_0 : array<vec4<f32>, i32(10)>;
    texels_0[i32(0)] = _S478;
    texels_0[i32(1)] = _S478;
    texels_0[i32(2)] = _S478;
    texels_0[i32(3)] = _S478;
    texels_0[i32(4)] = _S478;
    texels_0[i32(5)] = _S478;
    texels_0[i32(6)] = _S478;
    texels_0[i32(7)] = _S478;
    texels_0[i32(8)] = _S478;
    texels_0[i32(9)] = _S478;
    var _S479 : u32 = min(T_0.t_0.data_5[i32(4)].channel_0, u32(3));
    var duvx_0 : vec2<f32> = dxs_0[_S479];
    var duvy_0 : vec2<f32> = dys_0[_S479];
    k_4 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S450 = (k_4 < u32(10));
        }
        else
        {
            _S450 = false;
        }
        if(_S450)
        {
        }
        else
        {
            break;
        }
        var _S480 : u32 = k_4;
        var _S481 : u32 = min(T_0.t_0.data_5[_S480].channel_0, u32(3));
        var _S482 : u32 = T_0.t_0.data_5[_S480].genMode_0;
        var _S483 : bool = (((((items_0[placement_0].coords3_0) >> (_S481))) & (u32(1)))) != u32(0);
        if(!plainTextures)
        {
            _S447 = (T_0.t_0.data_5[_S480].kind_0) == u32(1);
        }
        else
        {
            _S447 = false;
        }
        var duvx_1 : vec2<f32>;
        var duvy_1 : vec2<f32>;
        if(_S447)
        {
            if(_S482 != u32(0))
            {
                var d_3 : vec3<f32> = genVec_0(_S482, k_4, _S449.posEye_0, _S449.normalEye_0, _S449.posLocal_0, _S449.normalLocal_0, front_2);
                if(eyeSpaceGen_0(_S482))
                {
                    d_2 = (((eyeToWorld_1) * (d_3)));
                }
                else
                {
                    d_2 = d_3;
                }
            }
            else
            {
                if(_S483)
                {
                    d_2 = _S477[_S481];
                }
                else
                {
                    d_2 = (((eyeToWorld_1) * (genVec_0(u32(4), k_4, _S449.posEye_0, _S449.normalEye_0, _S449.posLocal_0, _S449.normalLocal_0, front_2))));
                }
            }
            var _S484 : vec4<f32> = (((mat4x4<f32>(T_0.t_0.data_5[_S480].m3d_0.data_1[i32(0)][i32(0)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(0)][i32(1)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(0)][i32(2)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(0)][i32(3)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(1)][i32(0)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(1)][i32(1)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(1)][i32(2)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(1)][i32(3)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(2)][i32(0)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(2)][i32(1)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(2)][i32(2)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(2)][i32(3)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(3)][i32(0)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(3)][i32(1)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(3)][i32(2)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(3)][i32(3)])) * (vec4<f32>(d_2, 1.0f))));
            var _S485 : f32 = _S484.w;
            texels_0[k_4] = sampleCube_0(k_4, _S484.xyz / vec3<f32>(select(1.0f, _S485, _S485 != 0.0f)));
            duvx_1 = duvx_0;
            duvy_1 = duvy_0;
        }
        else
        {
            if(!plainTextures)
            {
                _S448 = (T_0.t_0.data_5[_S480].kind_0) == u32(2);
            }
            else
            {
                _S448 = false;
            }
            var _S486 : bool;
            if(_S448)
            {
                var _S487 : vec3<f32> = vec3<f32>(uvs_0[_S481], 0.0f);
                if(_S483)
                {
                    _S486 = true;
                }
                else
                {
                    _S486 = (items_0[placement_0].coords3_0) == u32(16);
                }
                if(_S486)
                {
                    d_2 = _S477[_S481];
                }
                else
                {
                    if(_S482 != u32(0))
                    {
                        d_2 = vec3<f32>(genUv_0(k_4, _S449.posEye_0, _S449.normalEye_0, _S449.posLocal_0, _S449.normalLocal_0, front_2), 0.0f);
                    }
                    else
                    {
                        d_2 = _S487;
                    }
                }
                var _S488 : u32 = k_4;
                var _S489 : vec4<f32> = sample3D_0(k_4, d_2);
                texels_0[_S488] = _S489;
                duvx_1 = duvx_0;
                duvy_1 = duvy_0;
            }
            else
            {
                var _S490 : vec2<f32> = uvs_0[_S481];
                var ux_0 : vec2<f32> = dxs_0[_S481];
                var uy_0 : vec2<f32> = dys_0[_S481];
                var uv_6 : vec2<f32>;
                var ux_1 : vec2<f32>;
                var uy_1 : vec2<f32>;
                if(sprite_0)
                {
                    var uv_7 : vec2<f32> = transformUv_0(k_4, uvs_0[_S481]);
                    var _S491 : vec2<f32> = transformUv_0(k_4, uvs_0[_S481] + ux_0) - uv_7;
                    var _S492 : vec2<f32> = transformUv_0(k_4, uvs_0[_S481] + uy_0) - uv_7;
                    uv_6 = uv_7;
                    ux_1 = _S491;
                    uy_1 = _S492;
                }
                else
                {
                    if(!plainTextures)
                    {
                        _S486 = _S482 != u32(0);
                    }
                    else
                    {
                        _S486 = false;
                    }
                    if(_S486)
                    {
                        var uv_8 : vec2<f32> = genUv_0(k_4, _S449.posEye_0, _S449.normalEye_0, _S449.posLocal_0, _S449.normalLocal_0, front_2);
                        var _S493 : vec2<f32> = genUv_0(k_4, _S449.posEye_0 + _S457, _S449.normalEye_0 + _S470, _S449.posLocal_0 + _S472, _S449.normalLocal_0 + _S474, front_2) - uv_8;
                        var _S494 : vec2<f32> = genUv_0(k_4, _S449.posEye_0 + _S458, _S449.normalEye_0 + _S471, _S449.posLocal_0 + _S473, _S449.normalLocal_0 + _S475, front_2) - uv_8;
                        uv_6 = uv_8;
                        ux_1 = _S493;
                        uy_1 = _S494;
                    }
                    else
                    {
                        uv_6 = _S490;
                        ux_1 = ux_0;
                        uy_1 = uy_0;
                    }
                }
                var _S495 : u32 = k_4;
                var _S496 : vec4<f32> = sampleTex_0(k_4, uv_6, ux_1, uy_1);
                texels_0[_S495] = _S496;
                if(k_4 == u32(4))
                {
                    duvx_1 = ux_1;
                    duvy_1 = uy_1;
                }
                else
                {
                    duvx_1 = duvx_0;
                    duvy_1 = duvy_0;
                }
            }
        }
        var _S497 : u32 = k_4 + u32(1);
        duvx_0 = duvx_1;
        duvy_0 = duvy_1;
        k_4 = _S497;
    }
    var _S498 : Material_std430_0 = items_0[placement_0].material_0;
    var _S499 : bool = !front_2;
    if(_S499)
    {
        _S450 = (items_0[placement_0].hasBack_0) != u32(0);
    }
    else
    {
        _S450 = false;
    }
    var m_3 : Material_0;
    if(_S450)
    {
        var _S500 : u32 = placement_0;
        m_3.diffuse_0 = items_0[_S500].backMaterial_0.diffuse_0;
        m_3.emissive_0 = items_0[_S500].backMaterial_0.emissive_0;
        m_3.ambientIntensity_0 = items_0[_S500].backMaterial_0.ambientIntensity_0;
        m_3.specular_0 = items_0[_S500].backMaterial_0.specular_0;
        m_3.shininess_0 = items_0[_S500].backMaterial_0.shininess_0;
        m_3.metallic_0 = items_0[_S500].backMaterial_0.metallic_0;
        m_3.roughness_0 = items_0[_S500].backMaterial_0.roughness_0;
        m_3.normalScale_0 = items_0[_S500].backMaterial_0.normalScale_0;
        m_3.occlusionStrength_0 = items_0[_S500].backMaterial_0.occlusionStrength_0;
    }
    else
    {
        m_3.diffuse_0 = _S498.diffuse_0;
        m_3.emissive_0 = _S498.emissive_0;
        m_3.ambientIntensity_0 = _S498.ambientIntensity_0;
        m_3.specular_0 = _S498.specular_0;
        m_3.shininess_0 = _S498.shininess_0;
        m_3.metallic_0 = _S498.metallic_0;
        m_3.roughness_0 = _S498.roughness_0;
        m_3.normalScale_0 = _S498.normalScale_0;
        m_3.occlusionStrength_0 = _S498.occlusionStrength_0;
    }
    var _S501 : bool = (items_0[placement_0].shading_0) == u32(1);
    if(!classicSurface)
    {
        _S450 = (items_0[placement_0].shading_0) == u32(2);
    }
    else
    {
        _S450 = false;
    }
    var _S502 : Material_0 = m_3;
    var base_2 : vec3<f32> = select(select(m_3.diffuse_0.xyz, m_3.emissive_0, _S501), _S449.color_2.xyz, (items_0[placement_0].hasColors_0) != u32(0));
    var _S503 : vec4<f32> = vec4<f32>(base_2, select(m_3.diffuse_0.w, _S449.color_2.w, (items_0[placement_0].hasColors_0) == u32(2)));
    if(classicSurface)
    {
        _S447 = (T_0.stages_0) != u32(0);
    }
    else
    {
        _S447 = false;
    }
    var acc_0 : vec4<f32>;
    if(_S447)
    {
        var _S504 : vec4<f32> = at_3(u32(0), u32(0), _S449.uv01_0.xy, false);
        acc_0 = clamp(_S504 * _S503, _S478, vec4<f32>(1.0f));
    }
    else
    {
        acc_0 = _S503;
    }
    k_4 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S447 = (k_4 < (T_0.stages_0));
        }
        else
        {
            _S447 = false;
        }
        if(_S447)
        {
        }
        else
        {
            break;
        }
        var _S505 : u32 = k_4;
        var _S506 : u32 = T_0.t_0.data_5[_S505].source_0;
        var a2_1 : vec4<f32>;
        if((T_0.t_0.data_5[_S505].source_0) == u32(1))
        {
            a2_1 = vec4<f32>(base_2, _S503.w);
        }
        else
        {
            if(_S506 == u32(2))
            {
                a2_1 = vec4<f32>(select(m_3.specular_0, vec3<f32>(1.0f), (items_0[placement_0].shading_0) != u32(0)), _S503.w);
            }
            else
            {
                if(_S506 == u32(3))
                {
                    a2_1 = T_0.t_0.data_5[_S505].factor_0;
                }
                else
                {
                    a2_1 = acc_0;
                }
            }
        }
        var _S507 : f32 = _S503.w;
        var _S508 : f32 = T_0.t_0.data_5[_S505].factor_0.w;
        var acc_1 : vec4<f32> = vec4<f32>(combine_0(T_0.t_0.data_5[_S505].modeRGB_0, texels_0[k_4], a2_1, acc_0, _S507, _S508).xyz, combine_0(T_0.t_0.data_5[_S505].modeA_0, texels_0[k_4], a2_1, acc_0, _S507, _S508).w);
        var _S509 : u32 = T_0.t_0.data_5[_S505].func_0;
        if((T_0.t_0.data_5[_S505].func_0) == u32(1))
        {
            acc_0 = vec4<f32>(1.0f) - acc_1;
        }
        else
        {
            var acc_2 : vec4<f32>;
            if(_S509 == u32(2))
            {
                acc_2 = vec4<f32>(acc_1.w);
            }
            else
            {
                acc_2 = acc_1;
            }
            acc_0 = acc_2;
        }
        k_4 = k_4 + u32(1);
    }
    var base_3 : vec3<f32> = acc_0.xyz;
    var alpha_0 : f32 = acc_0.w;
    if(!fullCoverage)
    {
        _S447 = (items_0[placement_0].alphaMode_0) == u32(2);
    }
    else
    {
        _S447 = false;
    }
    if(_S447)
    {
        _S447 = (alpha_0 < (items_0[placement_0].alphaCutoff_0));
    }
    else
    {
        _S447 = false;
    }
    if(_S447)
    {
        discard;
    }
    if(shadowPass)
    {
        return _S478;
    }
    if(_S501)
    {
        return vec4<f32>(clamp(applyFog_0(base_3, _S449.posEye_0, _S449.tc3aFog_0.w), vec3<f32>(0.0f), vec3<f32>(1.0f)), alpha_0);
    }
    var Ngeo_0 : vec3<f32> = normalize(_S449.normalEye_0);
    if(_S499)
    {
        d_2 = - Ngeo_0;
    }
    else
    {
        d_2 = Ngeo_0;
    }
    if((items_0[placement_0].hasNormals_0) == u32(0))
    {
        d_2 = normalize(cross(_S458, _S457));
    }
    var N_3 : vec3<f32>;
    if(mapped_0(u32(4)))
    {
        var tsN_0 : vec3<f32> = texels_0[i32(4)].xyz * vec3<f32>(2.0f) - vec3<f32>(1.0f);
        var tsN_1 : vec3<f32> = normalize(vec3<f32>(tsN_0.xy * vec2<f32>(m_3.normalScale_0), tsN_0.z));
        var _S510 : f32 = duvx_0.x;
        var _S511 : f32 = duvy_0.y;
        var _S512 : f32 = duvx_0.y;
        var _S513 : f32 = duvy_0.x;
        var _S514 : f32 = _S510 * _S511 - _S512 * _S513;
        if((T_0.t_0.data_5[i32(4)].channel_0) == _S479)
        {
            _S447 = (any(((_S449.frame_0) != vec4<f32>(0.0f))));
        }
        else
        {
            _S447 = false;
        }
        if(_S447)
        {
            if(((_S449.frame_0.x) <= 1.0f))
            {
                var _S515 : vec3<f32> = decodeOct_0(_S449.frame_0.xy);
                var _S516 : vec3<f32> = _S515 - vec3<f32>(dot(_S515, d_2)) * d_2;
                if(((dot(_S516, _S516)) > 0.0f))
                {
                    var _S517 : vec3<f32> = normalize(_S516);
                    N_3 = normalize(_S517 * vec3<f32>(tsN_1.x) + cross(d_2, _S517) * vec3<f32>(f32((i32(sign((dot(d_2, decodeOct_0(_S449.frame_0.zw)))))))) * vec3<f32>(tsN_1.y) + d_2 * vec3<f32>(tsN_1.z));
                }
                else
                {
                    N_3 = d_2;
                }
            }
            else
            {
                N_3 = d_2;
            }
        }
        else
        {
            if(((abs(_S514)) > 9.99999997475242708e-07f))
            {
                var _S518 : vec3<f32> = vec3<f32>(_S514);
                var Tg_0 : vec3<f32> = normalize((_S457 * vec3<f32>(_S511) - _S458 * vec3<f32>(_S512)) / _S518);
                var Tg_1 : vec3<f32> = normalize(Tg_0 - vec3<f32>(dot(Tg_0, d_2)) * d_2);
                var B_0 : vec3<f32> = cross(d_2, Tg_1);
                if(((dot(B_0, (_S458 * vec3<f32>(_S510) - _S457 * vec3<f32>(_S513)) / _S518)) < 0.0f))
                {
                    N_3 = - B_0;
                }
                else
                {
                    N_3 = B_0;
                }
                N_3 = normalize(Tg_1 * vec3<f32>(tsN_1.x) + N_3 * vec3<f32>(tsN_1.y) + d_2 * vec3<f32>(tsN_1.z));
            }
            else
            {
                N_3 = d_2;
            }
        }
    }
    else
    {
        N_3 = d_2;
    }
    var _S519 : vec3<f32> = normalize(- _S449.posEye_0);
    var emissive_1 : vec3<f32>;
    if(mapped_0(u32(5)))
    {
        emissive_1 = _S502.emissive_0 * texels_0[i32(5)].xyz;
    }
    else
    {
        emissive_1 = _S502.emissive_0;
    }
    var _S520 : vec3<f32> = vec3<f32>(0.0f);
    var S_2 : Surface_0 = Surface_x24init_0(_S520, _S520, _S520, _S520, _S520, 0.0f, false, 0.0f, _S520, _S520, 0.0f);
    S_2.N_0 = N_3;
    S_2.V_0 = _S519;
    S_2.base_0 = base_3;
    S_2.physical_0 = _S450;
    S_2.specCol_0 = m_3.specular_0;
    if(!_S450)
    {
        _S447 = mapped_0(u32(6));
    }
    else
    {
        _S447 = false;
    }
    if(_S447)
    {
        S_2.specCol_0 = S_2.specCol_0 * texels_0[i32(6)].xyz;
    }
    S_2.ambient_3 = vec3<f32>(m_3.ambientIntensity_0) * base_3;
    if(mapped_0(u32(8)))
    {
        S_2.ambient_3 = S_2.ambient_3 * texels_0[i32(8)].xyz;
    }
    var shin_0 : f32;
    if(mapped_0(u32(9)))
    {
        shin_0 = texels_0[i32(9)].w;
    }
    else
    {
        shin_0 = 1.0f;
    }
    S_2.expo_0 = m_3.shininess_0 * shin_0 * 128.0f;
    var _S521 : Material_0 = m_3;
    var _S522 : Material_0 = m_3;
    if(_S450)
    {
        _S447 = mapped_0(u32(6));
    }
    else
    {
        _S447 = false;
    }
    var roughness_3 : f32;
    var metallic_1 : f32;
    if(_S447)
    {
        var metallic_2 : f32 = _S521.metallic_0 * texels_0[i32(6)].z;
        roughness_3 = _S522.roughness_0 * texels_0[i32(6)].y;
        metallic_1 = metallic_2;
    }
    else
    {
        roughness_3 = _S522.roughness_0;
        metallic_1 = _S521.metallic_0;
    }
    var _S523 : f32 = max(roughness_3 * roughness_3, 0.0010000000474974513f);
    S_2.alpha2_0 = _S523 * _S523;
    S_2.NdV_0 = max(dot(N_3, _S519), 0.0f);
    S_2.F0_0 = mix(vec3<f32>(0.039999999105930328f), base_3, vec3<f32>(metallic_1));
    S_2.diffColor_0 = vec3<f32>((1.0f - metallic_1)) * base_3;
    var _S524 : u32 = lightIndices_0[items_0[placement_0].lightStart_0];
    var j_2 : u32 = u32(0);
    var lit_0 : vec3<f32> = _S520;
    loop
    {
        if((j_2 < (_S524 + F_0.headlight_0)))
        {
        }
        else
        {
            break;
        }
        var _S525 : u32 = F_0.numLights_0;
        if((j_2 < _S524))
        {
            i_13 = lightIndices_0[items_0[placement_0].lightStart_0 + u32(1) + j_2];
        }
        else
        {
            i_13 = _S525;
        }
        var _S526 : Light_std430_0 = lights_0[i_13];
        var att_1 : f32 = 1.0f;
        var L_2 : vec3<f32>;
        var _S527 : bool = resolveLight_0(&(_S526), _S449.posEye_0, &(L_2), &(att_1));
        if(!_S527)
        {
            j_2 = j_2 + u32(1);
            continue;
        }
        var _S528 : u32 = _S526.faceCount_0;
        if((_S526.faceCount_0) != u32(0))
        {
            att_1 = att_1 * visibility_0(_S526.firstFace_0, _S528, _S526.shadowIntensity_1, _S449.posEye_0, d_2);
        }
        lit_0 = lit_0 + lightTerm_0(S_2, L_2, _S526.color_1 * vec3<f32>(att_1), _S526.ambient_1 * vec3<f32>(att_1));
        j_2 = j_2 + u32(1);
    }
    i_13 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S447 = !plainTextures;
        }
        else
        {
            _S447 = false;
        }
        if(_S447)
        {
            _S448 = (i_13 < (F_0.numProjectors_0));
        }
        else
        {
            _S448 = false;
        }
        if(_S448)
        {
        }
        else
        {
            break;
        }
        if((((items_0[placement_0].projectorMask_0) & (((u32(1) << (i_13)))))) == u32(0))
        {
            i_13 = i_13 + u32(1);
            continue;
        }
        var _S529 : u32 = i_13;
        var filt_0 : vec3<f32>;
        var _S530 : bool = projected_0(i_13, _S449.posWorld_0, &(filt_0));
        if(!_S530)
        {
            i_13 = i_13 + u32(1);
            continue;
        }
        var _S531 : bool = (F_0.projectors_0.data_2[_S529].parallel_0) != u32(0);
        var _S532 : vec3<f32> = F_0.projectors_0.data_2[_S529].at_0.xyz;
        var _S533 : vec3<f32> = select(_S532 - _S449.posEye_0, - _S532, _S531);
        var _S534 : f32 = length(_S533);
        var _S535 : vec3<f32> = select(_S520, _S533 / vec3<f32>(_S534), (_S534 > 9.999999960041972e-13f));
        if(((F_0.projectors_0.data_2[_S529].shadowIntensity_0) > 0.0f))
        {
            var _S536 : f32 = projectorVisibility_0(i_13, _S449.posEye_0, _S535, _S534);
            filt_0 = filt_0 * vec3<f32>(_S536);
        }
        lit_0 = lit_0 + lightTerm_0(S_2, select(select(vec3<f32>(0.0f, 0.0f, 1.0f), _S533 * vec3<f32>((1.0f / _S534)), (_S534 > 9.99999997475242708e-07f)), _S535, _S531), F_0.projectors_0.data_2[_S529].color_0.xyz * filt_0, F_0.projectors_0.data_2[_S529].ambient_0.xyz * filt_0);
        i_13 = i_13 + u32(1);
    }
    if(environmentLighting)
    {
        var _S537 : vec3<f32> = (((mat3x3<f32>(F_0.eyeToWorld_0.data_3[i32(0)][i32(0)], F_0.eyeToWorld_0.data_3[i32(0)][i32(1)], F_0.eyeToWorld_0.data_3[i32(0)][i32(2)], F_0.eyeToWorld_0.data_3[i32(1)][i32(0)], F_0.eyeToWorld_0.data_3[i32(1)][i32(1)], F_0.eyeToWorld_0.data_3[i32(1)][i32(2)], F_0.eyeToWorld_0.data_3[i32(2)][i32(0)], F_0.eyeToWorld_0.data_3[i32(2)][i32(1)], F_0.eyeToWorld_0.data_3[i32(2)][i32(2)])) * (N_3)));
        var _S538 : vec3<f32> = (((mat3x3<f32>(F_0.eyeToWorld_0.data_3[i32(0)][i32(0)], F_0.eyeToWorld_0.data_3[i32(0)][i32(1)], F_0.eyeToWorld_0.data_3[i32(0)][i32(2)], F_0.eyeToWorld_0.data_3[i32(1)][i32(0)], F_0.eyeToWorld_0.data_3[i32(1)][i32(1)], F_0.eyeToWorld_0.data_3[i32(1)][i32(2)], F_0.eyeToWorld_0.data_3[i32(2)][i32(0)], F_0.eyeToWorld_0.data_3[i32(2)][i32(1)], F_0.eyeToWorld_0.data_3[i32(2)][i32(2)])) * (reflect(- _S519, N_3))));
        j_2 = u32(0);
        loop
        {
            if((j_2 < (items_0[placement_0].envCount_0)))
            {
            }
            else
            {
                break;
            }
            var lit_1 : vec3<f32> = lit_0 + environmentTerm_0(envIndices_0[items_0[placement_0].envStart_0 + j_2], S_2, roughness_3, _S537, _S538);
            j_2 = j_2 + u32(1);
            lit_0 = lit_1;
        }
    }
    if(mapped_0(u32(7)))
    {
        lit_0 = lit_0 * vec3<f32>(mix(1.0f, texels_0[i32(7)].x, m_3.occlusionStrength_0));
    }
    var lit_2 : vec3<f32> = lit_0 + emissive_1;
    if(_S450)
    {
        lit_0 = linearToSrgb_0(lit_2);
    }
    else
    {
        lit_0 = lit_2;
    }
    return vec4<f32>(applyFog_0(lit_0, _S449.posEye_0, _S449.tc3aFog_0.w), alpha_0);
}

fn size_3( image_0 : texture_2d<f32>) -> vec2<i32>
{
    var w_0 : u32;
    var h_3 : u32;
    {var dim = textureDimensions((image_0));((w_0)) = dim.x;((h_3)) = dim.y;};
    return vec2<i32>(i32(w_0), i32(h_3));
}

fn ink_0( at_4 : vec2<i32>) -> f32
{
    var _S539 : vec3<i32> = vec3<i32>(clamp(at_4, vec2<i32>(i32(0)), size_3(glyphAtlas_0) - vec2<i32>(i32(1))), i32(0));
    var _S540 : vec4<f32> = (textureLoad((glyphAtlas_0), ((_S539)).xy, ((_S539)).z));
    return min(_S540.x, _S540.w);
}

fn glyphCoverage_0( uv_9 : vec2<f32>) -> f32
{
    var _S541 : vec2<f32> = vec2<f32>(0.5f);
    var _S542 : vec2<f32> = vec2<f32>(size_3(glyphAtlas_0));
    var _S543 : vec2<f32> = clamp(uv_9, _S541 / _S542, vec2<f32>(1.0f) - _S541 / _S542) * _S542 - _S541;
    var _S544 : vec2<f32> = floor(_S543);
    var _S545 : vec2<i32> = vec2<i32>(_S544);
    var _S546 : vec2<f32> = _S543 - _S544;
    var _S547 : f32 = _S546.x;
    return mix(mix(ink_0(_S545), ink_0(_S545 + vec2<i32>(i32(1), i32(0))), _S547), mix(ink_0(_S545 + vec2<i32>(i32(0), i32(1))), ink_0(_S545 + vec2<i32>(i32(1), i32(1))), _S547), _S546.y);
}

fn cutAway_0( v_5 : VOut_0) -> bool
{
    if(fullCoverage)
    {
        return false;
    }
    var k_5 : u32 = u32(0);
    loop
    {
        if((k_5 < (items_0[placement_0].clipCount_0)))
        {
        }
        else
        {
            break;
        }
        if(((dot(items_0[placement_0].clip_0[k_5], vec4<f32>(v_5.posWorld_0, 1.0f))) < 0.0f))
        {
            return true;
        }
        k_5 = k_5 + u32(1);
    }
    var _S548 : bool;
    if(!smoothText)
    {
        _S548 = (items_0[placement_0].glyph_0) != u32(0);
    }
    else
    {
        _S548 = false;
    }
    if(_S548)
    {
        _S548 = ((glyphCoverage_0(v_5.uv23_0.zw)) < 0.5f);
    }
    else
    {
        _S548 = false;
    }
    return _S548;
}

fn shade_0( v_6 : VOut_0,  front_3 : bool,  sprite_1 : bool) -> vec4<f32>
{
    var _S549 : vec4<f32> = surfaceColor_0(v_6, front_3, sprite_1);
    if(cutAway_0(v_6))
    {
        discard;
    }
    return _S549;
}

override premultiply : bool = false;

fn storedBytes_0( c_21 : vec4<f32>) -> vec4<f32>
{
    var _S550 : vec4<f32> = vec4<f32>(255.0f);
    return floor(clamp(c_21, vec4<f32>(0.0f), vec4<f32>(1.0f)) * _S550 + vec4<f32>(0.5f)) / _S550;
}

fn primColor_0( c_22 : vec4<f32>) -> vec4<f32>
{
    var _S551 : bool;
    if(premultiply)
    {
        _S551 = (items_0[placement_0].primitiveBlend_0) != u32(0);
    }
    else
    {
        _S551 = false;
    }
    if(_S551)
    {
        var _S552 : f32 = c_22.w;
        return vec4<f32>(c_22.xyz * vec3<f32>(_S552), _S552);
    }
    if(!byteTarget)
    {
        _S551 = true;
    }
    else
    {
        _S551 = (items_0[placement_0].primitiveBlend_0) != u32(0);
    }
    if(_S551)
    {
        return c_22;
    }
    return storedBytes_0(c_22);
}

fn fsStamp_0( v_7 : ptr<function, VOut_0>) -> vec4<f32>
{
    var _S553 : bool;
    if((items_0[placement_0].hasNormals_0) != u32(0))
    {
        _S553 = true;
    }
    else
    {
        _S553 = (items_0[placement_0].pointSprite_0) != u32(0);
    }
    if(_S553)
    {
        var _S554 : vec4<f32> = shade_0((*v_7), true, (items_0[placement_0].pointSprite_0) != u32(0));
        return primColor_0(_S554);
    }
    return primColor_0(vec4<f32>(select(items_0[placement_0].material_0.emissive_0, (*v_7).color_2.xyz, (items_0[placement_0].hasColors_0) != u32(0)), select(items_0[placement_0].material_0.diffuse_0.w, (*v_7).color_2.w, (items_0[placement_0].hasColors_0) == u32(2))));
}

struct pixelOutput_0
{
    @location(0) output_1 : vec4<f32>,
};

struct pixelInput_0
{
    @interpolate(flat) @location(4) frame_2 : vec4<f32>,
    @location(0) posEye_7 : vec3<f32>,
    @location(1) normalEye_5 : vec3<f32>,
    @location(2) color_6 : vec4<f32>,
    @location(3) posWorld_2 : vec3<f32>,
    @location(5) uv01_7 : vec4<f32>,
    @location(6) uv23_7 : vec4<f32>,
    @location(7) posLocal_2 : vec3<f32>,
    @location(8) normalLocal_2 : vec3<f32>,
    @location(9) tc3aFog_2 : vec4<f32>,
    @location(10) tc3b_6 : vec3<f32>,
    @location(11) tc3c_6 : vec3<f32>,
    @location(12) tc3d_6 : vec3<f32>,
    @location(13) weights_7 : vec4<f32>,
    @interpolate(flat) @location(14) slot_21 : u32,
};

@fragment
fn fsStamp( _S555 : pixelInput_0, @builtin(position) clip_5 : vec4<f32>) -> pixelOutput_0
{
    var _S556 : VOut_0 = VOut_0( clip_5, _S555.frame_2, _S555.posEye_7, _S555.normalEye_5, _S555.color_6, _S555.posWorld_2, _S555.uv01_7, _S555.uv23_7, _S555.posLocal_2, _S555.normalLocal_2, _S555.tc3aFog_2, _S555.tc3b_6, _S555.tc3c_6, _S555.tc3d_6, _S555.weights_7, _S555.slot_21 );
    var _S557 : bool;
    if((items_0[placement_0].hasNormals_0) != u32(0))
    {
        _S557 = true;
    }
    else
    {
        _S557 = (items_0[placement_0].pointSprite_0) != u32(0);
    }
    if(_S557)
    {
        var _S558 : vec4<f32> = shade_0(_S556, true, (items_0[placement_0].pointSprite_0) != u32(0));
        var _S559 : pixelOutput_0 = pixelOutput_0( primColor_0(_S558) );
        return _S559;
    }
    var _S560 : pixelOutput_0 = pixelOutput_0( primColor_0(vec4<f32>(select(items_0[placement_0].material_0.emissive_0, _S555.color_6.xyz, (items_0[placement_0].hasColors_0) != u32(0)), select(items_0[placement_0].material_0.diffuse_0.w, _S555.color_6.w, (items_0[placement_0].hasColors_0) == u32(2)))) );
    return _S560;
}

fn segmentOn_0( v_8 : VOut_0) -> bool
{
    var _S561 : bool;
    var _S562 : vec2<f32> = v_8.uv01_0.xy;
    var _S563 : vec2<f32> = v_8.uv01_0.zw;
    var _S564 : u32 = u32(v_8.uv23_0.y + 0.5f);
    var _S565 : f32 = select(0.0f, stampSide_0(items_0[placement_0].lineWidth_0) * 0.5f, wideLine);
    var first_2 : f32 = 0.0f;
    var last_0 : f32 = 1.0f;
    var k_6 : i32 = i32(0);
    loop
    {
        if((k_6 < i32(2)))
        {
        }
        else
        {
            break;
        }
        var _S566 : i32 = k_6;
        var _S567 : f32 = abs(_S563[k_6]);
        if((_S567 < 0.0010000000474974513f))
        {
            _S561 = true;
        }
        else
        {
            if(!wideLine)
            {
                _S561 = (_S567 < (abs(_S563[i32(1) - k_6])));
            }
            else
            {
                _S561 = false;
            }
        }
        if(_S561)
        {
            k_6 = k_6 + i32(1);
            continue;
        }
        var _S568 : f32 = _S562[k_6] / _S563[_S566];
        var _S569 : f32 = _S565 / _S567;
        var _S570 : f32 = min(last_0, _S568 + _S569);
        first_2 = max(first_2, _S568 - _S569);
        last_0 = _S570;
        k_6 = k_6 + i32(1);
    }
    var _S571 : f32 = length(_S563);
    var _S572 : f32 = v_8.uv23_0.x;
    var _S573 : f32 = v_8.uv23_0.z;
    if(linetypeOn_0(_S564, _S572 + first_2 * _S571, _S573))
    {
        _S561 = true;
    }
    else
    {
        _S561 = linetypeOn_0(_S564, _S572 + last_0 * _S571, _S573);
    }
    return _S561;
}

struct pixelOutput_1
{
    @location(0) output_2 : vec4<f32>,
};

struct pixelInput_1
{
    @interpolate(flat) @location(4) frame_3 : vec4<f32>,
    @location(0) posEye_8 : vec3<f32>,
    @location(1) normalEye_6 : vec3<f32>,
    @location(2) color_7 : vec4<f32>,
    @location(3) posWorld_3 : vec3<f32>,
    @location(5) uv01_8 : vec4<f32>,
    @location(6) uv23_8 : vec4<f32>,
    @location(7) posLocal_3 : vec3<f32>,
    @location(8) normalLocal_3 : vec3<f32>,
    @location(9) tc3aFog_3 : vec4<f32>,
    @location(10) tc3b_7 : vec3<f32>,
    @location(11) tc3c_7 : vec3<f32>,
    @location(12) tc3d_7 : vec3<f32>,
    @location(13) weights_8 : vec4<f32>,
    @interpolate(flat) @location(14) slot_22 : u32,
};

@fragment
fn fsSegment( _S574 : pixelInput_1, @builtin(position) clip_6 : vec4<f32>) -> pixelOutput_1
{
    var _S575 : VOut_0;
    _S575.clip_1 = clip_6;
    _S575.frame_0 = _S574.frame_3;
    _S575.posEye_0 = _S574.posEye_8;
    _S575.normalEye_0 = _S574.normalEye_6;
    _S575.color_2 = _S574.color_7;
    _S575.posWorld_0 = _S574.posWorld_3;
    _S575.uv01_0 = _S574.uv01_8;
    _S575.uv23_0 = _S574.uv23_8;
    _S575.posLocal_0 = _S574.posLocal_3;
    _S575.normalLocal_0 = _S574.normalLocal_3;
    _S575.tc3aFog_0 = _S574.tc3aFog_3;
    _S575.tc3b_0 = _S574.tc3b_7;
    _S575.tc3c_0 = _S574.tc3c_7;
    _S575.tc3d_0 = _S574.tc3d_7;
    _S575.weights_0 = _S574.weights_8;
    _S575.slot_1 = _S574.slot_22;
    var _S576 : bool;
    if(((_S575.uv23_0.y) < 1.5f))
    {
        _S576 = true;
    }
    else
    {
        _S576 = segmentOn_0(_S575);
    }
    var _S577 : vec4<f32> = vec4<f32>(0.0f);
    _S575.uv01_0 = _S577;
    _S575.uv23_0 = _S577;
    var _S578 : VOut_0 = _S575;
    var _S579 : vec4<f32> = fsStamp_0(&(_S578));
    if(!_S576)
    {
        discard;
    }
    var _S580 : pixelOutput_1 = pixelOutput_1( _S579 );
    return _S580;
}

fn hatchAt_0( pos_1 : vec2<f32>,  height_0 : i32) -> bool
{
    var _S581 : i32 = i32(pos_1.x);
    var _S582 : i32 = height_0 - i32(1) - i32(pos_1.y);
    var _S583 : bool = (_S581 % i32(8)) == i32(0);
    var _S584 : bool = (_S582 % i32(8)) == i32(0);
    var _S585 : bool = ((_S581 - _S582) % i32(8)) == i32(0);
    var _S586 : bool = ((_S581 + _S582) % i32(8)) == i32(0);
    var _S587 : bool;
    switch(items_0[placement_0].hatchStyle_0)
    {
    case i32(2):
        {
            return _S583;
        }
    case i32(3):
        {
            return _S585;
        }
    case i32(4):
        {
            return _S586;
        }
    case i32(5):
        {
            if(_S583)
            {
                _S587 = true;
            }
            else
            {
                _S587 = _S584;
            }
            return _S587;
        }
    case i32(6):
        {
            if(_S585)
            {
                _S587 = true;
            }
            else
            {
                _S587 = _S586;
            }
            return _S587;
        }
    default :
        {
            return _S584;
        }
    }
}

fn triangleColor_0( v_9 : VOut_0,  front_4 : bool) -> vec4<f32>
{
    var _S588 : vec4<f32> = shade_0(v_9, front_4, false);
    var _S589 : bool;
    if((items_0[placement_0].hatched_0) != u32(0))
    {
        _S589 = hatchAt_0(v_9.clip_1.xy, items_0[placement_0].framebufferHeight_0);
    }
    else
    {
        _S589 = false;
    }
    if(_S589)
    {
        return vec4<f32>(applyFog_0(items_0[placement_0].hatchColor_0, v_9.posEye_0, v_9.tc3aFog_0.w), _S588.w);
    }
    if(!fullCoverage)
    {
        _S589 = (items_0[placement_0].filled_0) == u32(0);
    }
    else
    {
        _S589 = false;
    }
    if(_S589)
    {
        discard;
    }
    return _S588;
}

struct pixelOutput_2
{
    @location(0) output_3 : vec4<f32>,
};

struct pixelInput_2
{
    @interpolate(flat) @location(4) frame_4 : vec4<f32>,
    @location(0) posEye_9 : vec3<f32>,
    @location(1) normalEye_7 : vec3<f32>,
    @location(2) color_8 : vec4<f32>,
    @location(3) posWorld_4 : vec3<f32>,
    @location(5) uv01_9 : vec4<f32>,
    @location(6) uv23_9 : vec4<f32>,
    @location(7) posLocal_4 : vec3<f32>,
    @location(8) normalLocal_4 : vec3<f32>,
    @location(9) tc3aFog_4 : vec4<f32>,
    @location(10) tc3b_8 : vec3<f32>,
    @location(11) tc3c_8 : vec3<f32>,
    @location(12) tc3d_8 : vec3<f32>,
    @location(13) weights_9 : vec4<f32>,
    @interpolate(flat) @location(14) slot_23 : u32,
};

@fragment
fn fs( _S590 : pixelInput_2, @builtin(front_facing) front_5 : bool, @builtin(position) clip_7 : vec4<f32>) -> pixelOutput_2
{
    var _S591 : VOut_0 = VOut_0( clip_7, _S590.frame_4, _S590.posEye_9, _S590.normalEye_7, _S590.color_8, _S590.posWorld_4, _S590.uv01_9, _S590.uv23_9, _S590.posLocal_4, _S590.normalLocal_4, _S590.tc3aFog_4, _S590.tc3b_8, _S590.tc3c_8, _S590.tc3d_8, _S590.weights_9, _S590.slot_23 );
    placement_0 = _S590.slot_23;
    var _S592 : vec4<f32> = triangleColor_0(_S591, front_5);
    var _S593 : pixelOutput_2 = pixelOutput_2( primColor_0(_S592) );
    return _S593;
}

struct pixelOutput_3
{
    @location(0) output_4 : vec4<f32>,
};

struct pixelInput_3
{
    @interpolate(flat) @location(4) frame_5 : vec4<f32>,
    @location(0) posEye_10 : vec3<f32>,
    @location(1) normalEye_8 : vec3<f32>,
    @location(2) color_9 : vec4<f32>,
    @location(3) posWorld_5 : vec3<f32>,
    @location(5) uv01_10 : vec4<f32>,
    @location(6) uv23_10 : vec4<f32>,
    @location(7) posLocal_5 : vec3<f32>,
    @location(8) normalLocal_5 : vec3<f32>,
    @location(9) tc3aFog_5 : vec4<f32>,
    @location(10) tc3b_9 : vec3<f32>,
    @location(11) tc3c_9 : vec3<f32>,
    @location(12) tc3d_9 : vec3<f32>,
    @location(13) weights_10 : vec4<f32>,
    @interpolate(flat) @location(14) slot_24 : u32,
};

@fragment
fn fsCorner( _S594 : pixelInput_3, @builtin(position) clip_8 : vec4<f32>) -> pixelOutput_3
{
    var _S595 : VOut_0 = VOut_0( clip_8, _S594.frame_5, _S594.posEye_10, _S594.normalEye_8, _S594.color_9, _S594.posWorld_5, _S594.uv01_10, _S594.uv23_10, _S594.posLocal_5, _S594.normalLocal_5, _S594.tc3aFog_5, _S594.tc3b_9, _S594.tc3c_9, _S594.tc3d_9, _S594.weights_10, _S594.slot_24 );
    placement_0 = _S594.slot_24;
    var _S596 : vec4<f32> = triangleColor_0(_S595, ((dot(_S594.normalEye_8, _S594.posEye_10)) <= 0.0f));
    var _S597 : pixelOutput_3 = pixelOutput_3( primColor_0(_S596) );
    return _S597;
}

struct pixelOutput_4
{
    @location(0) output_5 : vec4<f32>,
};

struct pixelInput_4
{
    @interpolate(flat) @location(4) frame_6 : vec4<f32>,
    @location(0) posEye_11 : vec3<f32>,
    @location(1) normalEye_9 : vec3<f32>,
    @location(2) color_10 : vec4<f32>,
    @location(3) posWorld_6 : vec3<f32>,
    @location(5) uv01_11 : vec4<f32>,
    @location(6) uv23_11 : vec4<f32>,
    @location(7) posLocal_6 : vec3<f32>,
    @location(8) normalLocal_6 : vec3<f32>,
    @location(9) tc3aFog_6 : vec4<f32>,
    @location(10) tc3b_10 : vec3<f32>,
    @location(11) tc3c_10 : vec3<f32>,
    @location(12) tc3d_10 : vec3<f32>,
    @location(13) weights_11 : vec4<f32>,
    @interpolate(flat) @location(14) slot_25 : u32,
};

@fragment
fn fsText( _S598 : pixelInput_4, @builtin(front_facing) front_6 : bool, @builtin(sample_index) k_7 : u32, @builtin(position) clip_9 : vec4<f32>) -> pixelOutput_4
{
    var _S599 : VOut_0 = VOut_0( clip_9, _S598.frame_6, _S598.posEye_11, _S598.normalEye_9, _S598.color_10, _S598.posWorld_6, _S598.uv01_11, _S598.uv23_11, _S598.posLocal_6, _S598.normalLocal_6, _S598.tc3aFog_6, _S598.tc3b_10, _S598.tc3c_10, _S598.tc3d_10, _S598.weights_11, _S598.slot_25 );
    placement_0 = _S598.slot_25;
    var _S600 : u32 = (k_7 & (u32(3)));
    var _S601 : vec2<f32> = _S598.uv23_11.zw;
    var _S602 : vec2<f32> = _S601 + dpdxFine(_S601) * vec2<f32>(samples_0[_S600].x) + dpdyFine(_S601) * vec2<f32>(samples_0[_S600].y);
    var _S603 : vec4<f32> = triangleColor_0(_S599, front_6);
    var _S604 : vec4<f32> = primColor_0(_S603);
    if(((glyphCoverage_0(_S602)) < 0.5f))
    {
        discard;
    }
    var _S605 : pixelOutput_4 = pixelOutput_4( _S604 );
    return _S605;
}

struct pixelInput_5
{
    @interpolate(flat) @location(4) frame_7 : vec4<f32>,
    @location(0) posEye_12 : vec3<f32>,
    @location(1) normalEye_10 : vec3<f32>,
    @location(2) color_11 : vec4<f32>,
    @location(3) posWorld_7 : vec3<f32>,
    @location(5) uv01_12 : vec4<f32>,
    @location(6) uv23_12 : vec4<f32>,
    @location(7) posLocal_7 : vec3<f32>,
    @location(8) normalLocal_7 : vec3<f32>,
    @location(9) tc3aFog_7 : vec4<f32>,
    @location(10) tc3b_11 : vec3<f32>,
    @location(11) tc3c_11 : vec3<f32>,
    @location(12) tc3d_11 : vec3<f32>,
    @location(13) weights_12 : vec4<f32>,
    @interpolate(flat) @location(14) slot_26 : u32,
};

@fragment
fn fsShadow( _S606 : pixelInput_5, @builtin(front_facing) front_7 : bool, @builtin(position) clip_10 : vec4<f32>)
{
    var _S607 : VOut_0 = VOut_0( clip_10, _S606.frame_7, _S606.posEye_12, _S606.normalEye_10, _S606.color_11, _S606.posWorld_7, _S606.uv01_12, _S606.uv23_12, _S606.posLocal_7, _S606.normalLocal_7, _S606.tc3aFog_7, _S606.tc3b_11, _S606.tc3c_11, _S606.tc3d_11, _S606.weights_12, _S606.slot_26 );
    placement_0 = _S606.slot_26;
    var _S608 : bool;
    if((items_0[_S606.slot_26].filled_0) == u32(0))
    {
        if((items_0[placement_0].hatched_0) == u32(0))
        {
            _S608 = true;
        }
        else
        {
            _S608 = !hatchAt_0(clip_10.xy, i32(1024));
        }
    }
    else
    {
        _S608 = false;
    }
    if(_S608)
    {
        discard;
    }
    var _S609 : vec4<f32> = shade_0(_S607, front_7, false);
    return;
}

fn triangleIds_0( first_3 : u32) -> vec3<u32>
{
    var _S610 : u32 = first_3 + u32(1);
    var _S611 : u32 = first_3 + u32(2);
    var _S612 : vec3<u32> = vec3<u32>(first_3, _S610, _S611);
    if((((items_0[placement_0].indexed_0) & (u32(1)))) != u32(0))
    {
        return vec3<u32>(indices_0[first_3], indices_0[_S610], indices_0[_S611]);
    }
    return _S612;
}

fn vertexFloat_0( i_14 : u32,  k_8 : u32) -> u32
{
    if(wideVertex)
    {
        return i_14 * u32(35) + k_8;
    }
    return i_14 * u32(22) + select(u32(19) + (k_8 - u32(19)) % u32(3), k_8, (k_8 < u32(22)));
}

fn vertexValue_0( i_15 : u32,  k_9 : u32) -> f32
{
    var _S613 : f32 = verts_0[vertexFloat_0(i_15, k_9)];
    var _S614 : bool;
    if(!wideVertex)
    {
        _S614 = true;
    }
    else
    {
        _S614 = (((items_0[placement_0].coords3_0) & (u32(32)))) == u32(0);
    }
    if(_S614)
    {
        _S614 = true;
    }
    else
    {
        _S614 = (k_9 < u32(11));
    }
    if(_S614)
    {
        _S614 = true;
    }
    else
    {
        _S614 = (k_9 >= u32(31));
    }
    if(_S614)
    {
        return _S613;
    }
    return _S613 * verts_0[vertexFloat_0(i_15, u32(31) + select((k_9 - u32(19)) / u32(3), (k_9 - u32(11)) / u32(2), (k_9 < u32(19))))];
}

fn unpackVertex_0( d_4 : array<f32, i32(35)>) -> VOut_0
{
    var tc3_1 : array<vec3<f32>, i32(4)>;
    var k_10 : u32 = u32(0);
    loop
    {
        if((k_10 < u32(4)))
        {
        }
        else
        {
            break;
        }
        var _S615 : u32 = u32(19) + u32(3) * k_10;
        tc3_1[k_10] = vec3<f32>(d_4[_S615], d_4[_S615 + u32(1)], d_4[_S615 + u32(2)]);
        k_10 = k_10 + u32(1);
    }
    return triangleVertex_0(vec3<f32>(d_4[i32(0)], d_4[i32(1)], d_4[i32(2)]), vec3<f32>(d_4[i32(3)], d_4[i32(4)], d_4[i32(5)]), vec4<f32>(d_4[i32(6)], d_4[i32(7)], d_4[i32(8)], d_4[i32(9)]), d_4[i32(10)], vec4<f32>(d_4[i32(11)], d_4[i32(12)], d_4[i32(13)], d_4[i32(14)]), vec4<f32>(d_4[i32(15)], d_4[i32(16)], d_4[i32(17)], d_4[i32(18)]), tc3_1, vec4<f32>(d_4[i32(31)], d_4[i32(32)], d_4[i32(33)], d_4[i32(34)]));
}

fn captureVertex_0( i_16 : u32) -> VOut_0
{
    var d_5 : array<f32, i32(35)>;
    var k_11 : u32 = u32(0);
    loop
    {
        if((k_11 < u32(35)))
        {
        }
        else
        {
            break;
        }
        d_5[k_11] = vertexValue_0(i_16, k_11);
        k_11 = k_11 + u32(1);
    }
    return unpackVertex_0(d_5);
}

fn localPosition_0( id_0 : u32) -> vec3<f32>
{
    var _S616 : u32 = vertexFloat_0(id_0, u32(0));
    return vec3<f32>(verts_0[_S616], verts_0[_S616 + u32(1)], verts_0[_S616 + u32(2)]);
}

fn encodeOct_0( v_10 : vec3<f32>) -> vec2<f32>
{
    var _S617 : vec2<f32> = v_10.xy / vec2<f32>(dot(abs(v_10), vec3<f32>(1.0f)));
    return select(_S617, wrapOct_0(_S617), ((v_10.z) < 0.0f));
}

fn frameOf_0( primitive_0 : u32,  ids_0 : vec3<u32>) -> vec4<f32>
{
    var _S618 : u32 = u32(4) * primitive_0;
    var _S619 : f32 = dash_0[_S618 + u32(2)];
    if(_S619 == 0.0f)
    {
        return vec4<f32>(2.0f);
    }
    var _S620 : vec3<f32> = localPosition_0(ids_0.x);
    var _S621 : mat4x4<f32> = (((mat4x4<f32>(F_0.view_1.data_1[i32(0)][i32(0)], F_0.view_1.data_1[i32(0)][i32(1)], F_0.view_1.data_1[i32(0)][i32(2)], F_0.view_1.data_1[i32(0)][i32(3)], F_0.view_1.data_1[i32(1)][i32(0)], F_0.view_1.data_1[i32(1)][i32(1)], F_0.view_1.data_1[i32(1)][i32(2)], F_0.view_1.data_1[i32(1)][i32(3)], F_0.view_1.data_1[i32(2)][i32(0)], F_0.view_1.data_1[i32(2)][i32(1)], F_0.view_1.data_1[i32(2)][i32(2)], F_0.view_1.data_1[i32(2)][i32(3)], F_0.view_1.data_1[i32(3)][i32(0)], F_0.view_1.data_1[i32(3)][i32(1)], F_0.view_1.data_1[i32(3)][i32(2)], F_0.view_1.data_1[i32(3)][i32(3)])) * (itemModel_0())));
    var _S622 : vec3<f32> = (((_S621) * (vec4<f32>(localPosition_0(ids_0.y) - _S620, 0.0f)))).xyz;
    var _S623 : vec3<f32> = (((_S621) * (vec4<f32>(localPosition_0(ids_0.z) - _S620, 0.0f)))).xyz;
    var _S624 : vec3<f32> = _S622 * vec3<f32>(dash_0[_S618]) + _S623 * vec3<f32>(dash_0[_S618 + u32(1)]);
    var _S625 : vec3<f32> = cross(_S622, _S623) * vec3<f32>(_S619);
    var _S626 : vec3<f32> = vec3<f32>(0.0f);
    var _S627 : bool;
    if((all((_S624 == _S626))))
    {
        _S627 = true;
    }
    else
    {
        _S627 = (all((_S625 == _S626)));
    }
    if(_S627)
    {
        return vec4<f32>(2.0f);
    }
    return vec4<f32>(encodeOct_0(_S624), encodeOct_0(_S625));
}

@vertex
fn vsMapped(@builtin(vertex_index) i_17 : u32, @builtin(instance_index) instance_2 : u32) -> VOut_0
{
    var _S628 : u32 = slots_0[instance_2];
    placement_0 = _S628;
    var _S629 : u32 = i_17 % u32(3);
    var _S630 : vec3<u32> = triangleIds_0(i_17 - _S629);
    var o_6 : VOut_0 = captureVertex_0(_S630[_S629]);
    o_6.frame_0 = frameOf_0(i_17 / u32(3), _S630);
    o_6.slot_1 = _S628;
    return o_6;
}

struct Triangle_0
{
    @builtin(position) clip_11 : vec4<f32>,
    @interpolate(flat) @location(8) frame_8 : vec4<f32>,
    @interpolate(flat) @location(0) ids_1 : vec3<u32>,
    @interpolate(flat) @location(1) sampleIndex_0 : u32,
    @interpolate(flat) @location(7) slot_27 : u32,
    @interpolate(flat) @location(2) ends_0 : vec3<u32>,
    @interpolate(flat) @location(3) weights_13 : vec3<f32>,
    @interpolate(flat) @location(4) screen0_0 : vec4<f32>,
    @interpolate(flat) @location(5) screen1_0 : vec4<f32>,
    @interpolate(flat) @location(6) screen2_0 : vec4<f32>,
};

fn Triangle_x24init_0( clip_12 : vec4<f32>,  frame_9 : vec4<f32>,  ids_2 : vec3<u32>,  sampleIndex_1 : u32,  slot_28 : u32,  ends_1 : vec3<u32>,  weights_14 : vec3<f32>,  screen0_1 : vec4<f32>,  screen1_1 : vec4<f32>,  screen2_1 : vec4<f32>) -> Triangle_0
{
    var _S631 : Triangle_0;
    _S631.clip_11 = clip_12;
    _S631.frame_8 = frame_9;
    _S631.ids_1 = ids_2;
    _S631.sampleIndex_0 = sampleIndex_1;
    _S631.slot_27 = slot_28;
    _S631.ends_0 = ends_1;
    _S631.weights_13 = weights_14;
    _S631.screen0_0 = screen0_1;
    _S631.screen1_0 = screen1_1;
    _S631.screen2_0 = screen2_1;
    return _S631;
}

struct Corner_0
{
     a_9 : u32,
     b_7 : u32,
     t_5 : f32,
     clip_13 : vec4<f32>,
};

fn Corner_x24init_0( a_10 : u32,  b_8 : u32,  t_6 : f32,  clip_14 : vec4<f32>) -> Corner_0
{
    var _S632 : Corner_0;
    _S632.a_9 = a_10;
    _S632.b_7 = b_8;
    _S632.t_5 = t_6;
    _S632.clip_13 = clip_14;
    return _S632;
}

fn captureScreen_0( c_23 : vec4<f32>) -> vec4<f32>
{
    var _S633 : f32 = c_23.w;
    var _S634 : f32 = 1.0f / select(9.999999960041972e-13f, _S633, _S633 != 0.0f);
    var _S635 : vec3<f32> = c_23.xyz * vec3<f32>(_S634);
    var _S636 : vec2<f32> = vec2<f32>(0.5f);
    return vec4<f32>(F_0.origin_0 + (_S635.xy * _S636 + _S636) * F_0.viewport_0, _S635.z, _S634);
}

fn coveragePosition_0( c_24 : vec4<f32>) -> vec4<f32>
{
    var _S637 : vec2<f32> = captureScreen_0(c_24).xy - F_0.origin_0;
    var _S638 : vec2<f32> = vec2<f32>(16.0f);
    return vec4<f32>((vec2<f32>((vec2<i32>(sign((_S637))))) * floor(abs(_S637) * _S638 + vec2<f32>(0.5f)) / _S638 / F_0.viewport_0 * vec2<f32>(2.0f) - vec2<f32>(1.0f)) * vec2<f32>(c_24.w), c_24.zw);
}

fn clipTriangle_0( ids_3 : vec3<u32>,  i_18 : u32,  t_7 : ptr<function, Triangle_0>)
{
    var _S639 : array<vec4<f32>, i32(3)> = array<vec4<f32>, i32(3)>( captureVertex_0(ids_3.x).clip_1, captureVertex_0(ids_3.y).clip_1, captureVertex_0(ids_3.z).clip_1 );
    var _S640 : Corner_0 = Corner_0( u32(0), u32(0), 0.0f, vec4<f32>(0.0f) );
    var polygon_0 : array<Corner_0, i32(4)>;
    polygon_0[i32(0)] = _S640;
    polygon_0[i32(1)] = _S640;
    polygon_0[i32(2)] = _S640;
    polygon_0[i32(3)] = _S640;
    var k_12 : u32 = u32(0);
    var count_1 : u32 = u32(0);
    loop
    {
        if((k_12 < u32(3)))
        {
        }
        else
        {
            break;
        }
        var _S641 : u32 = k_12 + u32(1);
        var _S642 : u32 = _S641 % u32(3);
        var _S643 : u32 = k_12;
        var _S644 : f32 = _S639[k_12].w - _S639[k_12].z;
        var _S645 : f32 = _S639[_S642].w - _S639[_S642].z;
        var _S646 : bool = (_S644 >= 0.0f);
        var count_2 : u32;
        if(_S646)
        {
            var _S647 : u32 = ids_3[k_12];
            polygon_0[count_1] = Corner_x24init_0(_S647, _S647, 0.0f, _S639[_S643]);
            count_2 = count_1 + u32(1);
        }
        else
        {
            count_2 = count_1;
        }
        if(_S646 != (_S645 >= 0.0f))
        {
            var _S648 : f32 = _S644 / (_S644 - _S645);
            polygon_0[count_2] = Corner_x24init_0(ids_3[k_12], ids_3[_S642], _S648, _S639[_S643] + product_0(_S639[_S642] - _S639[_S643], _S648));
            count_1 = count_2 + u32(1);
        }
        else
        {
            count_1 = count_2;
        }
        k_12 = _S641;
    }
    var _S649 : u32 = i_18 / u32(3) % u32(2);
    if((count_1 < (u32(3) + _S649)))
    {
        (*t_7).clip_11 = vec4<f32>(2.0f, 2.0f, 2.0f, 1.0f);
        return;
    }
    var _S650 : u32 = u32(1) + _S649;
    var _S651 : u32 = u32(2) + _S649;
    var corners_3 : array<Corner_0, i32(3)> = array<Corner_0, i32(3)>( polygon_0[i32(0)], polygon_0[_S650], polygon_0[_S651] );
    (*t_7).clip_11 = coveragePosition_0(corners_3[i_18 % u32(3)].clip_13);
    (*t_7).ids_1 = vec3<u32>(polygon_0[i32(0)].a_9, polygon_0[_S650].a_9, polygon_0[_S651].a_9);
    (*t_7).ends_0 = vec3<u32>(polygon_0[i32(0)].b_7, polygon_0[_S650].b_7, polygon_0[_S651].b_7);
    (*t_7).weights_13 = vec3<f32>(polygon_0[i32(0)].t_5, polygon_0[_S650].t_5, polygon_0[_S651].t_5);
    (*t_7).screen0_0 = captureScreen_0(polygon_0[i32(0)].clip_13);
    (*t_7).screen1_0 = captureScreen_0(polygon_0[_S650].clip_13);
    (*t_7).screen2_0 = captureScreen_0(polygon_0[_S651].clip_13);
    return;
}

@vertex
fn vsCapture(@builtin(vertex_index) i_19 : u32, @builtin(instance_index) instance_3 : u32) -> Triangle_0
{
    var _S652 : vec4<f32> = vec4<f32>(0.0f);
    var _S653 : vec3<u32> = vec3<u32>(u32(0));
    var t_8 : Triangle_0 = Triangle_x24init_0(_S652, _S652, _S653, u32(0), u32(0), _S653, vec3<f32>(0.0f), _S652, _S652, _S652);
    var _S654 : u32 = slots_0[instance_3];
    placement_0 = _S654;
    t_8.slot_27 = _S654;
    var _S655 : u32 = i_19 / u32(6) * u32(3);
    var _S656 : vec3<u32> = triangleIds_0(_S655);
    if((((items_0[_S654].indexed_0) & (u32(2)))) != u32(0))
    {
        t_8.frame_8 = frameOf_0(_S655 / u32(3), _S656);
    }
    clipTriangle_0(_S656, i_19, &(t_8));
    return t_8;
}

override cornerSide : f32 = 1.0f;

@vertex
fn vsCorner(@builtin(vertex_index) i_20 : u32, @builtin(instance_index) instance_4 : u32) -> VOut_0
{
    var _S657 : u32 = slots_0[instance_4];
    placement_0 = _S657;
    var o_7 : VOut_0 = captureVertex_0(i_20 / u32(6));
    o_7.slot_1 = _S657;
    var _S658 : vec2<f32> = o_7.clip_1.xy + (corner_0(corners_0[i_20 % u32(6)]) - vec2<f32>(0.5f)) * vec2<f32>(2.0f) * vec2<f32>(cornerSide) / F_0.viewport_0 * vec2<f32>(o_7.clip_1.w);
    o_7.clip_1.x = _S658.x;
    o_7.clip_1.y = _S658.y;
    return o_7;
}

fn edgeVertex_0( i_21 : u32,  j_3 : u32,  t_9 : f32) -> VOut_0
{
    var d_6 : array<f32, i32(35)>;
    var k_13 : u32 = u32(0);
    loop
    {
        if((k_13 < u32(35)))
        {
        }
        else
        {
            break;
        }
        var _S659 : f32 = vertexValue_0(i_21, k_13);
        d_6[k_13] = _S659 + (vertexValue_0(j_3, k_13) - _S659) * t_9;
        k_13 = k_13 + u32(1);
    }
    return unpackVertex_0(d_6);
}

fn edge_0( a_11 : vec2<f32>,  b_9 : vec2<f32>,  p_13 : vec2<f32>) -> f32
{
    var _S660 : f32 = a_11.x;
    var _S661 : f32 = a_11.y;
    return (b_9.x - _S660) * (p_13.y - _S661) - (b_9.y - _S661) * (p_13.x - _S660);
}

fn edges_0( a_12 : vec2<f32>,  b_10 : vec2<f32>,  c_25 : vec2<f32>,  p_14 : vec2<f32>) -> vec3<f32>
{
    return vec3<f32>(edge_0(b_10, c_25, p_14), edge_0(c_25, a_12, p_14), edge_0(a_12, b_10, p_14));
}

override msaa : bool = false;

struct Fragment_0
{
    @location(0) color_12 : vec4<f32>,
    @builtin(frag_depth) depth_0 : f32,
};

fn Fragment_x24init_0( color_13 : vec4<f32>,  depth_1 : f32) -> Fragment_0
{
    var _S662 : Fragment_0;
    _S662.color_12 = color_13;
    _S662.depth_0 = depth_1;
    return _S662;
}

fn capture_0( t_10 : Triangle_0,  front_8 : bool) -> Fragment_0
{
    placement_0 = t_10.slot_27;
    var _S663 : VOut_0 = edgeVertex_0(t_10.ids_1.x, t_10.ends_0.x, t_10.weights_13.x);
    var _S664 : VOut_0 = edgeVertex_0(t_10.ids_1.y, t_10.ends_0.y, t_10.weights_13.y);
    var _S665 : VOut_0 = edgeVertex_0(t_10.ids_1.z, t_10.ends_0.z, t_10.weights_13.z);
    var _S666 : vec2<f32> = t_10.screen0_0.xy;
    var _S667 : vec2<f32> = t_10.screen1_0.xy;
    var _S668 : vec2<f32> = t_10.screen2_0.xy;
    var _S669 : f32 = edge_0(_S666, _S667, _S668);
    if(((abs(_S669)) < 9.99999971718068537e-10f))
    {
        discard;
    }
    var _S670 : vec2<f32> = floor(t_10.clip_11.xy) + vec2<f32>(0.5f);
    var _S671 : vec2<f32> = vec2<f32>(_S670.x, f32(items_0[placement_0].framebufferHeight_0) - _S670.y);
    var _S672 : vec3<f32> = vec3<f32>((1.0f / _S669));
    var _S673 : vec3<f32> = edges_0(_S666, _S667, _S668, _S671) * _S672 * vec3<f32>(t_10.screen0_0.w, t_10.screen1_0.w, t_10.screen2_0.w);
    var _S674 : f32 = _S673.x;
    var _S675 : f32 = _S673.y;
    var _S676 : f32 = _S673.z;
    var _S677 : f32 = _S674 + _S675 + _S676;
    var _S678 : f32 = select(0.0f, 1.0f / _S677, ((abs(_S677)) > 9.999999960041972e-13f));
    var _S679 : vec4<f32> = vec4<f32>(0.0f);
    var _S680 : vec3<f32> = vec3<f32>(0.0f);
    var v_11 : VOut_0 = VOut_x24init_0(_S679, _S679, _S680, _S680, _S679, _S680, _S679, _S679, _S680, _S680, _S679, _S680, _S680, _S680, _S679, u32(0));
    v_11.frame_0 = t_10.frame_8;
    v_11.clip_1 = vec4<f32>(_S670, t_10.clip_11.zw);
    var _S681 : vec3<f32> = vec3<f32>(_S674);
    var _S682 : vec3<f32> = vec3<f32>(_S675);
    var _S683 : vec3<f32> = vec3<f32>(_S676);
    var _S684 : vec3<f32> = vec3<f32>(_S678);
    v_11.posEye_0 = (_S663.posEye_0 * _S681 + _S664.posEye_0 * _S682 + _S665.posEye_0 * _S683) * _S684;
    v_11.normalEye_0 = (_S663.normalEye_0 * _S681 + _S664.normalEye_0 * _S682 + _S665.normalEye_0 * _S683) * _S684;
    var _S685 : vec4<f32> = vec4<f32>(_S674);
    var _S686 : vec4<f32> = vec4<f32>(_S675);
    var _S687 : vec4<f32> = vec4<f32>(_S676);
    var _S688 : vec4<f32> = vec4<f32>(_S678);
    v_11.color_2 = (_S663.color_2 * _S685 + _S664.color_2 * _S686 + _S665.color_2 * _S687) * _S688;
    v_11.posWorld_0 = (_S663.posWorld_0 * _S681 + _S664.posWorld_0 * _S682 + _S665.posWorld_0 * _S683) * _S684;
    v_11.uv01_0 = (_S663.uv01_0 * _S685 + _S664.uv01_0 * _S686 + _S665.uv01_0 * _S687) * _S688;
    v_11.uv23_0 = (_S663.uv23_0 * _S685 + _S664.uv23_0 * _S686 + _S665.uv23_0 * _S687) * _S688;
    v_11.posLocal_0 = (_S663.posLocal_0 * _S681 + _S664.posLocal_0 * _S682 + _S665.posLocal_0 * _S683) * _S684;
    v_11.normalLocal_0 = (_S663.normalLocal_0 * _S681 + _S664.normalLocal_0 * _S682 + _S665.normalLocal_0 * _S683) * _S684;
    v_11.tc3aFog_0 = (_S663.tc3aFog_0 * _S685 + _S664.tc3aFog_0 * _S686 + _S665.tc3aFog_0 * _S687) * _S688;
    v_11.tc3b_0 = (_S663.tc3b_0 * _S681 + _S664.tc3b_0 * _S682 + _S665.tc3b_0 * _S683) * _S684;
    v_11.tc3c_0 = (_S663.tc3c_0 * _S681 + _S664.tc3c_0 * _S682 + _S665.tc3c_0 * _S683) * _S684;
    v_11.tc3d_0 = (_S663.tc3d_0 * _S681 + _S664.tc3d_0 * _S682 + _S665.tc3d_0 * _S683) * _S684;
    v_11.weights_0 = (_S663.weights_0 * _S685 + _S664.weights_0 * _S686 + _S665.weights_0 * _S687) * _S688;
    var _S689 : vec3<f32> = edges_0(_S666, _S667, _S668, _S671 + select(vec2<f32>(0.0f), offsets_0[t_10.sampleIndex_0], msaa)) * _S672;
    var _S690 : f32 = t_10.screen0_0.z;
    var _S691 : f32 = _S690 + _S689.y * (t_10.screen1_0.z - _S690) + _S689.z * (t_10.screen2_0.z - _S690);
    var o_8 : Fragment_0 = Fragment_x24init_0(_S679, 0.0f);
    var _S692 : vec4<f32> = triangleColor_0(v_11, front_8);
    o_8.color_12 = primColor_0(_S692);
    o_8.depth_0 = _S691;
    return o_8;
}

struct pixelInput_6
{
    @interpolate(flat) @location(8) frame_10 : vec4<f32>,
    @interpolate(flat) @location(0) ids_4 : vec3<u32>,
    @interpolate(flat) @location(1) sampleIndex_2 : u32,
    @interpolate(flat) @location(7) slot_29 : u32,
    @interpolate(flat) @location(2) ends_2 : vec3<u32>,
    @interpolate(flat) @location(3) weights_15 : vec3<f32>,
    @interpolate(flat) @location(4) screen0_2 : vec4<f32>,
    @interpolate(flat) @location(5) screen1_2 : vec4<f32>,
    @interpolate(flat) @location(6) screen2_2 : vec4<f32>,
};

@fragment
fn fsCapture( _S693 : pixelInput_6, @builtin(front_facing) front_9 : bool, @builtin(sample_index) sampleIndex_3 : u32, @builtin(position) clip_15 : vec4<f32>) -> Fragment_0
{
    var _S694 : Triangle_0 = Triangle_0( clip_15, _S693.frame_10, _S693.ids_4, _S693.sampleIndex_2, _S693.slot_29, _S693.ends_2, _S693.weights_15, _S693.screen0_2, _S693.screen1_2, _S693.screen2_2 );
    var _S695 : Fragment_0 = capture_0(_S694, front_9);
    var _S696 : bool;
    if(msaa)
    {
        _S696 = sampleIndex_3 != (_S693.sampleIndex_2);
    }
    else
    {
        _S696 = false;
    }
    if(_S696)
    {
        discard;
    }
    return _S695;
}

