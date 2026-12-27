struct Material_std140_0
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

struct Item_std140_0
{
    @align(16) slot_0 : u32,
    @align(16) material_0 : Material_std140_0,
    @align(16) backMaterial_0 : Material_std140_0,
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

@binding(0) @group(1) var<uniform> I_0 : Item_std140_0;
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

override classicSurface : bool = false;

const corners_1 : array<u32, i32(6)> = array<u32, i32(6)>( u32(0), u32(1), u32(2), u32(2), u32(1), u32(3) );
const around_0 : array<vec2<f32>, i32(6)> = array<vec2<f32>, i32(6)>( vec2<f32>(-1.0f, -1.0f), vec2<f32>(1.0f, -1.0f), vec2<f32>(1.0f, -1.0f), vec2<f32>(1.0f, 1.0f), vec2<f32>(-1.0f, 1.0f), vec2<f32>(-1.0f, 1.0f) );
const fan_0 : array<u32, i32(12)> = array<u32, i32(12)>( u32(0), u32(1), u32(2), u32(0), u32(2), u32(3), u32(0), u32(3), u32(4), u32(0), u32(4), u32(5) );
const corners_2 : array<u32, i32(6)> = array<u32, i32(6)>( u32(0), u32(1), u32(2), u32(2), u32(1), u32(3) );
fn itemModel_0() -> mat4x4<f32>
{
    var _S1 : Transform_std430_0 = transforms_0[I_0.slot_0];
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
    var _S7 : vertexOutput_0 = vertexOutput_0( snappedPosition_0(((((((mat4x4<f32>(F_0.proj_1.data_1[i32(0)][i32(0)], F_0.proj_1.data_1[i32(0)][i32(1)], F_0.proj_1.data_1[i32(0)][i32(2)], F_0.proj_1.data_1[i32(0)][i32(3)], F_0.proj_1.data_1[i32(1)][i32(0)], F_0.proj_1.data_1[i32(1)][i32(1)], F_0.proj_1.data_1[i32(1)][i32(2)], F_0.proj_1.data_1[i32(1)][i32(3)], F_0.proj_1.data_1[i32(2)][i32(0)], F_0.proj_1.data_1[i32(2)][i32(1)], F_0.proj_1.data_1[i32(2)][i32(2)], F_0.proj_1.data_1[i32(2)][i32(3)], F_0.proj_1.data_1[i32(3)][i32(0)], F_0.proj_1.data_1[i32(3)][i32(1)], F_0.proj_1.data_1[i32(3)][i32(2)], F_0.proj_1.data_1[i32(3)][i32(3)])) * ((((mat4x4<f32>(F_0.view_1.data_1[i32(0)][i32(0)], F_0.view_1.data_1[i32(0)][i32(1)], F_0.view_1.data_1[i32(0)][i32(2)], F_0.view_1.data_1[i32(0)][i32(3)], F_0.view_1.data_1[i32(1)][i32(0)], F_0.view_1.data_1[i32(1)][i32(1)], F_0.view_1.data_1[i32(1)][i32(2)], F_0.view_1.data_1[i32(1)][i32(3)], F_0.view_1.data_1[i32(2)][i32(0)], F_0.view_1.data_1[i32(2)][i32(1)], F_0.view_1.data_1[i32(2)][i32(2)], F_0.view_1.data_1[i32(2)][i32(3)], F_0.view_1.data_1[i32(3)][i32(0)], F_0.view_1.data_1[i32(3)][i32(1)], F_0.view_1.data_1[i32(3)][i32(2)], F_0.view_1.data_1[i32(3)][i32(3)])) * (itemModel_0()))))))) * (vec4<f32>(_S6.p_0, 1.0f))))) );
    return _S7;
}

struct VOut_0
{
    @builtin(position) clip_1 : vec4<f32>,
    @location(0) posEye_0 : vec3<f32>,
    @location(1) normalEye_0 : vec3<f32>,
    @location(2) color_2 : vec4<f32>,
    @location(3) posWorld_0 : vec3<f32>,
    @location(4) fogDepth_0 : f32,
    @location(5) uv01_0 : vec4<f32>,
    @location(6) uv23_0 : vec4<f32>,
    @location(7) posLocal_0 : vec3<f32>,
    @location(8) normalLocal_0 : vec3<f32>,
    @location(9) tc3a_0 : vec3<f32>,
    @location(10) tc3b_0 : vec3<f32>,
    @location(11) tc3c_0 : vec3<f32>,
    @location(12) tc3d_0 : vec3<f32>,
    @location(13) weights_0 : vec4<f32>,
};

fn VOut_x24init_0( clip_2 : vec4<f32>,  posEye_1 : vec3<f32>,  normalEye_1 : vec3<f32>,  color_3 : vec4<f32>,  posWorld_1 : vec3<f32>,  fogDepth_1 : f32,  uv01_1 : vec4<f32>,  uv23_1 : vec4<f32>,  posLocal_1 : vec3<f32>,  normalLocal_1 : vec3<f32>,  tc3a_1 : vec3<f32>,  tc3b_1 : vec3<f32>,  tc3c_1 : vec3<f32>,  tc3d_1 : vec3<f32>,  weights_1 : vec4<f32>) -> VOut_0
{
    var _S8 : VOut_0;
    _S8.clip_1 = clip_2;
    _S8.posEye_0 = posEye_1;
    _S8.normalEye_0 = normalEye_1;
    _S8.color_2 = color_3;
    _S8.posWorld_0 = posWorld_1;
    _S8.fogDepth_0 = fogDepth_1;
    _S8.uv01_0 = uv01_1;
    _S8.uv23_0 = uv23_1;
    _S8.posLocal_0 = posLocal_1;
    _S8.normalLocal_0 = normalLocal_1;
    _S8.tc3a_0 = tc3a_1;
    _S8.tc3b_0 = tc3b_1;
    _S8.tc3c_0 = tc3c_1;
    _S8.tc3d_0 = tc3d_1;
    _S8.weights_0 = weights_1;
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
    var _S12 : Transform_std430_0 = transforms_0[I_0.slot_0];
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
    var o_0 : VOut_0 = VOut_x24init_0(_S15, _S16, _S16, _S15, _S16, 0.0f, _S15, _S15, _S16, _S16, _S16, _S16, _S16, _S16, _S15);
    o_0.uv01_0 = uv01_2;
    o_0.uv23_0 = uv23_2;
    o_0.posLocal_0 = p_2;
    o_0.normalLocal_0 = n_1;
    o_0.tc3a_0 = tc3_0[i32(0)];
    o_0.tc3b_0 = tc3_0[i32(1)];
    o_0.tc3c_0 = tc3_0[i32(2)];
    o_0.tc3d_0 = tc3_0[i32(3)];
    o_0.weights_0 = weights_2;
    var _S17 : vec4<f32> = vec4<f32>(p_2, 1.0f);
    var _S18 : vec4<f32> = (((itemModel_0()) * (_S17)));
    o_0.posWorld_0 = _S18.xyz;
    o_0.fogDepth_0 = fd_0;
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
     fogDepth_2 : f32,
     uv01_3 : vec4<f32>,
     uv23_3 : vec4<f32>,
     tc3a_2 : vec3<f32>,
     tc3b_2 : vec3<f32>,
     tc3c_2 : vec3<f32>,
     tc3d_2 : vec3<f32>,
     weights_3 : vec4<f32>,
};

fn placedVertex_0( v_2 : Vertex_0) -> VOut_0
{
    var _S22 : vec4<f32> = vec4<f32>(1.0f);
    var q_0 : vec4<f32>;
    if((((I_0.coords3_0) & (u32(32)))) != u32(0))
    {
        q_0 = v_2.weights_3;
    }
    else
    {
        q_0 = _S22;
    }
    var _S23 : array<vec3<f32>, i32(4)> = array<vec3<f32>, i32(4)>( v_2.tc3a_2 * vec3<f32>(q_0.x), v_2.tc3b_2 * vec3<f32>(q_0.y), v_2.tc3c_2 * vec3<f32>(q_0.z), v_2.tc3d_2 * vec3<f32>(q_0.w) );
    return triangleVertex_0(v_2.p_3, v_2.n_2, v_2.c_3, v_2.fogDepth_2, v_2.uv01_3 * q_0.xxyy, v_2.uv23_3 * q_0.zzww, _S23, q_0);
}

struct vertexInput_1
{
    @location(0) p_4 : vec3<f32>,
    @location(1) n_3 : vec3<f32>,
    @location(2) c_4 : vec4<f32>,
    @location(3) fogDepth_3 : f32,
    @location(4) uv01_4 : vec4<f32>,
    @location(5) uv23_4 : vec4<f32>,
    @location(6) tc3a_3 : vec3<f32>,
    @location(7) tc3b_3 : vec3<f32>,
    @location(8) tc3c_3 : vec3<f32>,
    @location(9) tc3d_3 : vec3<f32>,
    @location(10) weights_4 : vec4<f32>,
};

@vertex
fn vs( _S24 : vertexInput_1) -> VOut_0
{
    var _S25 : Vertex_0 = Vertex_0( _S24.p_4, _S24.n_3, _S24.c_4, _S24.fogDepth_3, _S24.uv01_4, _S24.uv23_4, _S24.tc3a_3, _S24.tc3b_3, _S24.tc3c_3, _S24.tc3d_3, _S24.weights_4 );
    return placedVertex_0(_S25);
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
    var _S26 : Prim_0;
    _S26.clip_3 = clip_4;
    _S26.posEye_2 = posEye_3;
    _S26.normalEye_2 = normalEye_3;
    _S26.color_4 = color_5;
    _S26.fog_0 = fog_1;
    _S26.world_0 = world_1;
    return _S26;
}

fn primVertex_0( i_0 : u32) -> Prim_0
{
    var _S27 : u32 = i_0 * u32(22);
    var _S28 : vec3<f32> = vec3<f32>(verts_0[_S27 + u32(3)], verts_0[_S27 + u32(4)], verts_0[_S27 + u32(5)]);
    var _S29 : vec4<f32> = (((itemModel_0()) * (vec4<f32>(vec3<f32>(verts_0[_S27], verts_0[_S27 + u32(1)], verts_0[_S27 + u32(2)]), 1.0f))));
    var _S30 : vec4<f32> = (((mat4x4<f32>(F_0.view_1.data_1[i32(0)][i32(0)], F_0.view_1.data_1[i32(0)][i32(1)], F_0.view_1.data_1[i32(0)][i32(2)], F_0.view_1.data_1[i32(0)][i32(3)], F_0.view_1.data_1[i32(1)][i32(0)], F_0.view_1.data_1[i32(1)][i32(1)], F_0.view_1.data_1[i32(1)][i32(2)], F_0.view_1.data_1[i32(1)][i32(3)], F_0.view_1.data_1[i32(2)][i32(0)], F_0.view_1.data_1[i32(2)][i32(1)], F_0.view_1.data_1[i32(2)][i32(2)], F_0.view_1.data_1[i32(2)][i32(3)], F_0.view_1.data_1[i32(3)][i32(0)], F_0.view_1.data_1[i32(3)][i32(1)], F_0.view_1.data_1[i32(3)][i32(2)], F_0.view_1.data_1[i32(3)][i32(3)])) * (_S29)));
    var r_0 : Prim_0;
    r_0.world_0 = _S29.xyz;
    r_0.posEye_2 = _S30.xyz;
    r_0.clip_3 = (((mat4x4<f32>(F_0.proj_1.data_1[i32(0)][i32(0)], F_0.proj_1.data_1[i32(0)][i32(1)], F_0.proj_1.data_1[i32(0)][i32(2)], F_0.proj_1.data_1[i32(0)][i32(3)], F_0.proj_1.data_1[i32(1)][i32(0)], F_0.proj_1.data_1[i32(1)][i32(1)], F_0.proj_1.data_1[i32(1)][i32(2)], F_0.proj_1.data_1[i32(1)][i32(3)], F_0.proj_1.data_1[i32(2)][i32(0)], F_0.proj_1.data_1[i32(2)][i32(1)], F_0.proj_1.data_1[i32(2)][i32(2)], F_0.proj_1.data_1[i32(2)][i32(3)], F_0.proj_1.data_1[i32(3)][i32(0)], F_0.proj_1.data_1[i32(3)][i32(1)], F_0.proj_1.data_1[i32(3)][i32(2)], F_0.proj_1.data_1[i32(3)][i32(3)])) * (_S30)));
    r_0.normalEye_2 = eyeNormal_0(_S28);
    r_0.color_4 = vec4<f32>(verts_0[_S27 + u32(6)], verts_0[_S27 + u32(7)], verts_0[_S27 + u32(8)], verts_0[_S27 + u32(9)]);
    r_0.fog_0 = verts_0[_S27 + u32(10)];
    return r_0;
}

fn lerpPrim_0( a_2 : Prim_0,  b_2 : Prim_0,  t_1 : f32) -> Prim_0
{
    var r_1 : Prim_0;
    var _S31 : vec4<f32> = vec4<f32>(t_1);
    r_1.clip_3 = mix(a_2.clip_3, b_2.clip_3, _S31);
    var _S32 : vec3<f32> = vec3<f32>(t_1);
    r_1.posEye_2 = mix(a_2.posEye_2, b_2.posEye_2, _S32);
    r_1.normalEye_2 = mix(a_2.normalEye_2, b_2.normalEye_2, _S32);
    r_1.color_4 = mix(a_2.color_4, b_2.color_4, _S31);
    r_1.fog_0 = mix(a_2.fog_0, b_2.fog_0, t_1);
    r_1.world_0 = mix(a_2.world_0, b_2.world_0, _S32);
    return r_1;
}

fn screen_0( c_5 : vec4<f32>) -> vec3<f32>
{
    var _S33 : vec3<f32> = c_5.xyz * vec3<f32>((1.0f / c_5.w));
    return vec3<f32>((_S33.xy * vec2<f32>(0.5f) + vec2<f32>(0.5f)) * F_0.viewport_0, _S33.z);
}

fn clipSegment_0( seg_0 : u32,  fa_0 : ptr<function, Prim_0>,  fb_0 : ptr<function, Prim_0>,  sa_0 : ptr<function, vec3<f32>>,  sb_0 : ptr<function, vec3<f32>>) -> bool
{
    var _S34 : bool;
    var _S35 : vec4<f32> = vec4<f32>(0.0f);
    var _S36 : vec3<f32> = vec3<f32>(0.0f);
    var _S37 : Prim_0 = Prim_x24init_0(_S35, _S36, _S36, _S35, 0.0f, _S36);
    (*fa_0) = _S37;
    (*fb_0) = _S37;
    (*sa_0) = _S36;
    (*sb_0) = _S36;
    var _S38 : u32 = u32(2) * seg_0;
    var _S39 : Prim_0 = primVertex_0(indices_0[_S38]);
    var _S40 : Prim_0 = primVertex_0(indices_0[_S38 + u32(1)]);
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
        var _S41 : i32 = k_0 / i32(2);
        var _S42 : f32 = select(-1.0f, 1.0f, ((k_0 & (i32(1)))) == i32(1));
        var da_0 : f32;
        var db_0 : f32;
        if((_S41 < i32(2)))
        {
            var _S43 : f32 = _S40.clip_3.w + _S42 * _S40.clip_3[_S41];
            da_0 = _S39.clip_3.w + _S42 * _S39.clip_3[_S41];
            db_0 = _S43;
        }
        else
        {
            if((_S42 < 0.0f))
            {
                var _S44 : f32 = _S40.clip_3.z;
                da_0 = _S39.clip_3.z;
                db_0 = _S44;
            }
            else
            {
                var _S45 : f32 = _S40.clip_3.w - _S40.clip_3.z;
                da_0 = _S39.clip_3.w - _S39.clip_3.z;
                db_0 = _S45;
            }
        }
        var _S46 : bool = (da_0 < 0.0f);
        if(_S46)
        {
            _S34 = (db_0 < 0.0f);
        }
        else
        {
            _S34 = false;
        }
        if(_S34)
        {
            leave_0 = -1.0f;
        }
        else
        {
            var enter_1 : f32;
            var leave_1 : f32;
            if(_S46)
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
                var _S47 : f32 = enter_1;
                enter_1 = enter_0;
                leave_1 = _S47;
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
    (*fa_0) = lerpPrim_0(_S39, _S40, enter_0);
    (*fb_0) = lerpPrim_0(_S39, _S40, leave_0);
    if((((*fa_0).clip_3.w) > 0.0f))
    {
        _S34 = (((*fb_0).clip_3.w) > 0.0f);
    }
    else
    {
        _S34 = false;
    }
    if(!_S34)
    {
        return false;
    }
    (*sa_0) = screen_0((*fa_0).clip_3);
    (*sb_0) = screen_0((*fb_0).clip_3);
    return true;
}

fn culled_0() -> VOut_0
{
    var _S48 : vec4<f32> = vec4<f32>(0.0f);
    var _S49 : vec3<f32> = vec3<f32>(0.0f);
    var o_1 : VOut_0 = VOut_x24init_0(_S48, _S49, _S49, _S48, _S49, 0.0f, _S48, _S48, _S49, _S49, _S49, _S49, _S49, _S49, _S48);
    o_1.clip_1 = vec4<f32>(2.0f, 2.0f, 2.0f, 1.0f);
    return o_1;
}

fn walkedOffset_0( seg_1 : u32) -> f32
{
    var first_0 : u32 = seg_1;
    loop
    {
        var _S50 : bool;
        if((first_0 > u32(0)))
        {
            var _S51 : u32 = u32(2) * first_0;
            _S50 = indices_0[_S51 - u32(1)] == indices_0[_S51];
        }
        else
        {
            _S50 = false;
        }
        if(_S50)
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
        var _S52 : bool = clipSegment_0(i_1, &(fa_1), &(fb_1), &(sa_1), &(sb_1));
        if(_S52)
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
    var n_4 : i32;
    var runs_0 : array<f32, i32(6)>;
    switch(lt_0)
    {
    case u32(2):
        {
            n_4 = i32(2);
            runs_0[i32(0)] = 8.0f;
            runs_0[i32(1)] = 4.0f;
            runs_0[i32(2)] = 0.0f;
            runs_0[i32(3)] = 0.0f;
            runs_0[i32(4)] = 0.0f;
            runs_0[i32(5)] = 0.0f;
        }
    case u32(3):
        {
            n_4 = i32(2);
            runs_0[i32(0)] = 2.0f;
            runs_0[i32(1)] = 3.0f;
            runs_0[i32(2)] = 0.0f;
            runs_0[i32(3)] = 0.0f;
            runs_0[i32(4)] = 0.0f;
            runs_0[i32(5)] = 0.0f;
        }
    case u32(4):
        {
            n_4 = i32(4);
            runs_0[i32(0)] = 8.0f;
            runs_0[i32(1)] = 3.0f;
            runs_0[i32(2)] = 2.0f;
            runs_0[i32(3)] = 3.0f;
            runs_0[i32(4)] = 0.0f;
            runs_0[i32(5)] = 0.0f;
        }
    case u32(5):
        {
            n_4 = i32(6);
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
        if((i_2 < n_4))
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
    var _S53 : f32 = max(0.0f, along_0);
    var _S54 : f32 = _S53 - floor(_S53 / period_0) * period_0;
    i_2 = i32(0);
    var at_1 : f32 = _S54;
    loop
    {
        if((i_2 < n_4))
        {
        }
        else
        {
            break;
        }
        var _S55 : f32 = runs_0[i_2] * unit_0;
        if((at_1 < _S55))
        {
            return (i_2 % i32(2)) == i32(0);
        }
        var at_2 : f32 = at_1 - _S55;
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
    var _S56 : vec4<f32> = vec4<f32>(0.0f);
    var _S57 : vec3<f32> = vec3<f32>(0.0f);
    var o_2 : VOut_0 = VOut_x24init_0(_S56, _S57, _S57, _S56, _S57, 0.0f, _S56, _S56, _S57, _S57, _S57, _S57, _S57, _S57, _S56);
    o_2.clip_1 = vec4<f32>(px_0 / F_0.viewport_0 * vec2<f32>(2.0f) - vec2<f32>(1.0f), z_0, 1.0f);
    var _S58 : vec3<f32> = vec3<f32>(t_2);
    o_2.posEye_0 = mix(a_3.posEye_2, b_3.posEye_2, _S58);
    o_2.normalEye_0 = mix(a_3.normalEye_2, b_3.normalEye_2, _S58);
    o_2.color_2 = mix(a_3.color_4, b_3.color_4, vec4<f32>(t_2));
    o_2.fogDepth_0 = mix(a_3.fog_0, b_3.fog_0, t_2);
    o_2.posWorld_0 = mix(a_3.world_0, b_3.world_0, _S58);
    o_2.normalLocal_0 = vec3<f32>(0.0f, 0.0f, 1.0f);
    return o_2;
}

@vertex
fn vsLine(@builtin(vertex_index) vertex_0 : u32, @builtin(instance_index) seg_3 : u32) -> VOut_0
{
    var fa_2 : Prim_0;
    var fb_2 : Prim_0;
    var sa_2 : vec3<f32>;
    var sb_2 : vec3<f32>;
    var _S59 : bool = clipSegment_0(seg_3, &(fa_2), &(fb_2), &(sa_2), &(sb_2));
    if(!_S59)
    {
        return culled_0();
    }
    var _S60 : u32 = max(u32(1), u32(ceil(max(abs(sb_2.x - sa_2.x), abs(sb_2.y - sa_2.y)))));
    var _S61 : u32 = select(vertex_0, vertex_0 / u32(6), wideLine);
    if((_S61 > _S60))
    {
        return culled_0();
    }
    var _S62 : f32 = f32(_S61) / f32(_S60);
    var _S63 : u32 = u32(dash_0[i32(0)]);
    var _S64 : bool;
    if((_S63 > u32(1)))
    {
        _S64 = !linetypeOn_0(_S63, patternOffset_0(seg_3) + _S62 * length(sb_2.xy - sa_2.xy), dash_0[i32(1)]);
    }
    else
    {
        _S64 = false;
    }
    if(_S64)
    {
        return culled_0();
    }
    var _S65 : f32 = sa_2.z + (sb_2.z - sa_2.z) * _S62;
    if((_S65 <= 0.0f))
    {
        _S64 = true;
    }
    else
    {
        _S64 = (_S65 > 1.0f);
    }
    if(_S64)
    {
        return culled_0();
    }
    var _S66 : vec2<f32> = vec2<f32>(lround_0(sa_2.x + (sb_2.x - sa_2.x) * _S62), lround_0(sa_2.y + (sb_2.y - sa_2.y) * _S62));
    var _S67 : vec2<f32> = _S66 + vec2<f32>(0.5f);
    var px_1 : vec2<f32>;
    if(wideLine)
    {
        var _S68 : f32 = stampSide_0(I_0.lineWidth_0);
        px_1 = _S66 - vec2<f32>(floor(_S68 * 0.5f)) + corner_0(corners_2[vertex_0 % u32(6)]) * vec2<f32>(_S68);
    }
    else
    {
        px_1 = _S67;
    }
    return primOut_0(px_1, _S65, fa_2, fb_2, _S62);
}

@vertex
fn vsSegment(@builtin(vertex_index) vertex_1 : u32, @builtin(instance_index) seg_4 : u32) -> VOut_0
{
    var fa_3 : Prim_0;
    var fb_3 : Prim_0;
    var sa_3 : vec3<f32>;
    var sb_3 : vec3<f32>;
    var _S69 : bool = clipSegment_0(seg_4, &(fa_3), &(fb_3), &(sa_3), &(sb_3));
    if(!_S69)
    {
        return culled_0();
    }
    var _S70 : vec2<f32> = sb_3.xy - sa_3.xy;
    var _S71 : vec2<f32> = select(vec2<f32>(-1.0f), vec2<f32>(1.0f), (_S70 >= vec2<f32>(0.0f)));
    var end_0 : bool;
    var beyond_0 : f32;
    var centre_0 : f32;
    var offset_0 : vec2<f32>;
    if(wideLine)
    {
        var _S72 : f32 = stampSide_0(I_0.lineWidth_0);
        var _S73 : u32 = vertex_1 % u32(12);
        if(((fan_0[_S73]) >= u32(2)))
        {
            end_0 = ((fan_0[_S73]) <= u32(4));
        }
        else
        {
            end_0 = false;
        }
        var _S74 : f32 = _S72 * 0.5f;
        var centre_1 : f32 = _S74 - floor(_S74);
        var _S75 : vec2<f32> = around_0[fan_0[_S73]] * _S71 * vec2<f32>(_S72) * vec2<f32>(0.5f) + vec2<f32>(centre_1);
        beyond_0 = 0.0f;
        offset_0 = _S75;
        centre_0 = centre_1;
    }
    else
    {
        var _S76 : vec2<f32> = vec2<f32>(0.5f);
        var _S77 : vec2<f32> = corner_0(corners_1[vertex_1 % u32(6)]) - _S76;
        var _S78 : f32 = abs(_S70.x);
        var _S79 : f32 = abs(_S70.y);
        var _S80 : bool = (_S78 >= _S79);
        var _S81 : f32 = select(_S79, _S78, _S80);
        var _S82 : f32 = _S77.x;
        var _S83 : f32 = _S82 / max(_S81, 1.0f);
        var _S84 : f32 = _S77.y;
        var _S85 : vec2<f32> = select(vec2<f32>(1.0f, 0.0f), _S70 / vec2<f32>(max(_S81, 9.99999997475242708e-07f)), (_S81 > 0.0f)) * vec2<f32>(_S82) + select(vec2<f32>(_S84, 0.0f), vec2<f32>(0.0f, _S84), _S80) + _S76;
        end_0 = (_S82 > 0.0f);
        beyond_0 = _S83;
        offset_0 = _S85;
        centre_0 = 0.5f;
    }
    var _S86 : f32 = select(0.0f, 1.0f, end_0);
    var _S87 : f32 = _S86 + beyond_0;
    var _S88 : vec2<f32> = mix(sa_3, sb_3, vec3<f32>(_S86)).xy;
    var o_3 : VOut_0 = primOut_0(_S88 + offset_0, clamp(mix(sa_3.z, sb_3.z, _S87), 0.0f, 1.0f), fa_3, fb_3, _S87);
    if((u32(dash_0[i32(0)]) > u32(1)))
    {
        o_3.uv01_0 = vec4<f32>(_S88 - sa_3.xy + offset_0 - vec2<f32>(centre_0), _S70);
        o_3.uv23_0 = vec4<f32>(patternOffset_0(seg_4), dash_0[i32(0)], dash_0[i32(1)], 0.0f);
    }
    return o_3;
}

@vertex
fn vsPoint(@builtin(vertex_index) vertex_2 : u32, @builtin(instance_index) i_4 : u32) -> VOut_0
{
    var _S89 : Prim_0 = primVertex_0(indices_0[i_4]);
    var _S90 : f32 = _S89.clip_3.w;
    var _S91 : bool;
    if(!(_S90 > 0.0f))
    {
        _S91 = true;
    }
    else
    {
        _S91 = ((abs(_S89.clip_3.x)) > _S90);
    }
    if(_S91)
    {
        _S91 = true;
    }
    else
    {
        _S91 = ((abs(_S89.clip_3.y)) > _S90);
    }
    if(_S91)
    {
        return culled_0();
    }
    var _S92 : vec3<f32> = screen_0(_S89.clip_3);
    var _S93 : f32 = _S92.z;
    if((_S93 <= 0.0f))
    {
        _S91 = true;
    }
    else
    {
        _S91 = (_S93 > 1.0f);
    }
    if(_S91)
    {
        return culled_0();
    }
    var _S94 : f32 = length(_S89.posEye_2);
    var _S95 : f32 = I_0.pointAttenuation_0.x + I_0.pointAttenuation_0.y * _S94 + I_0.pointAttenuation_0.z * _S94 * _S94;
    var _S96 : f32 = I_0.pointMax_0;
    var size_2 : f32;
    if((_S95 > 0.0f))
    {
        var _S97 : f32 = I_0.pointScale_0 / _S95;
        size_2 = select(min(_S97, I_0.pointMax_0), I_0.pointMin_0, (_S97 < (I_0.pointMin_0)));
    }
    else
    {
        size_2 = _S96;
    }
    if(!(size_2 > 0.0f))
    {
        return culled_0();
    }
    var _S98 : f32 = stampSide_0(size_2);
    var _S99 : vec2<f32> = vec2<f32>(lround_0(_S92.x), lround_0(_S92.y)) - vec2<f32>(floor(_S98 * 0.5f));
    var o_4 : VOut_0 = primOut_0(_S99 + corner_0(vertex_2) * vec2<f32>(_S98), _S93, _S89, _S89, 0.0f);
    if((I_0.pointSprite_0) != u32(0))
    {
        o_4.uv01_0 = vec4<f32>(_S99 + F_0.origin_0, 1.0f / _S98, 0.0f);
    }
    return o_4;
}

fn perlinGrad_0( a_4 : i32,  b_4 : i32,  c_6 : i32,  dx_0 : f32,  dy_0 : f32,  dz_0 : f32,  seed_0 : u32) -> f32
{
    var h_0 : u32 = ((((((((u32(a_4) & (u32(255)))) * u32(374761393)) ^ ((((u32(b_4) & (u32(255)))) * u32(668265263))))) ^ ((((u32(c_6) & (u32(255)))) * u32(2246822519))))) ^ (seed_0));
    var h_1 : u32 = ((h_0 ^ (((h_0 >> (u32(13))))))) * u32(1274126177);
    var h_2 : u32 = (((h_1 ^ (((h_1 >> (u32(16))))))) & (u32(15)));
    var _S100 : f32 = select(dy_0, dx_0, (h_2 < u32(8)));
    var _S101 : bool = (h_2 < u32(4));
    var _S102 : bool;
    if(h_2 == u32(12))
    {
        _S102 = true;
    }
    else
    {
        _S102 = h_2 == u32(14);
    }
    var _S103 : f32 = select(select(dz_0, dx_0, _S102), dy_0, _S101);
    return select(_S100, - _S100, ((h_2 & (u32(1)))) != u32(0)) + select(_S103, - _S103, ((h_2 & (u32(2)))) != u32(0));
}

fn perlinNoise_0( p_5 : vec3<f32>,  seed_1 : u32) -> f32
{
    var _S104 : vec3<i32> = vec3<i32>(floor(p_5 % vec3<f32>(256.0f)));
    var _S105 : vec3<f32> = p_5 - floor(p_5);
    var _S106 : vec3<f32> = _S105 * _S105 * _S105 * (_S105 * (_S105 * vec3<f32>(6.0f) - vec3<f32>(15.0f)) + vec3<f32>(10.0f));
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
            var _S107 : i32 = _S104.x;
            var _S108 : i32 = _S104.y + j_0;
            var _S109 : i32 = _S104.z + k_1;
            var _S110 : f32 = _S105.x;
            var _S111 : f32 = _S105.y - f32(j_0);
            var _S112 : f32 = _S105.z - f32(k_1);
            b_5[j_0] = mix(perlinGrad_0(_S107, _S108, _S109, _S110, _S111, _S112, seed_1), perlinGrad_0(_S107 + i32(1), _S108, _S109, _S110 - 1.0f, _S111, _S112, seed_1), _S106.x);
            j_0 = j_0 + i32(1);
        }
        a_5[k_1] = mix(b_5[i32(0)], b_5[i32(1)], _S106.y);
        k_1 = k_1 + i32(1);
    }
    return mix(a_5[i32(0)], a_5[i32(1)], _S106.z);
}

fn genVec_0( mode_0 : u32,  slot_1 : u32,  pe_0 : vec3<f32>,  ne_0 : vec3<f32>,  pl_0 : vec3<f32>,  nlIn_0 : vec3<f32>,  front_0 : bool) -> vec3<f32>
{
    var _S113 : vec3<f32> = normalize(ne_0);
    var _S114 : vec3<f32> = select(- _S113, _S113, front_0);
    var _S115 : vec3<f32> = normalize(nlIn_0);
    var _S116 : vec3<f32> = select(- _S115, _S115, front_0);
    var _S117 : vec4<f32> = T_0.t_0.data_5[slot_1].gp0_0;
    var _S118 : vec4<f32> = T_0.t_0.data_5[slot_1].gp1_0;
    switch(mode_0)
    {
    case u32(5):
        {
            return _S116 * vec3<f32>(0.5f) + vec3<f32>(0.5f);
        }
    case u32(6):
        {
            return pl_0;
        }
    case u32(8), u32(9):
        {
            var _S119 : vec3<f32> = select(pe_0, pl_0, mode_0 == u32(8)) * _S117.xyz + vec3<f32>(_S117.w, _S118.x, _S118.y);
            return vec3<f32>(perlinNoise_0(_S119, u32(0)), perlinNoise_0(_S119, u32(1013)), perlinNoise_0(_S119, u32(2026)));
        }
    case u32(10), u32(11):
        {
            var _S120 : bool = mode_0 == u32(11);
            var _S121 : vec3<f32> = normalize(select(pe_0, pl_0 - _S117.yzw, _S120));
            var _S122 : vec3<f32> = - select(_S114, _S116, _S120);
            var _S123 : f32 = _S117.x;
            var _S124 : f32 = dot(_S122, _S121);
            var _S125 : f32 = 1.0f - _S123 * _S123 * (1.0f - _S124 * _S124);
            if((_S125 < 0.0f))
            {
                return vec3<f32>(0.0f);
            }
            return _S121 * vec3<f32>(_S123) - _S122 * vec3<f32>((_S123 * _S124 + sqrt(_S125)));
        }
    case u32(2):
        {
            return _S114;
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
            return _S114 * vec3<f32>(0.5f) + vec3<f32>(0.5f);
        }
    }
}

fn eyeSpaceGen_0( mode_1 : u32) -> bool
{
    var _S126 : bool;
    if(mode_1 == u32(2))
    {
        _S126 = true;
    }
    else
    {
        _S126 = mode_1 == u32(3);
    }
    if(_S126)
    {
        _S126 = true;
    }
    else
    {
        _S126 = mode_1 == u32(4);
    }
    if(_S126)
    {
        _S126 = true;
    }
    else
    {
        _S126 = mode_1 == u32(7);
    }
    if(_S126)
    {
        _S126 = true;
    }
    else
    {
        _S126 = mode_1 == u32(9);
    }
    if(_S126)
    {
        _S126 = true;
    }
    else
    {
        _S126 = mode_1 == u32(10);
    }
    return _S126;
}

struct CubeLookup_0
{
     uv_0 : vec2<f32>,
     face_0 : u32,
};

fn CubeLookup_x24init_0( uv_1 : vec2<f32>,  face_1 : u32) -> CubeLookup_0
{
    var _S127 : CubeLookup_0;
    _S127.uv_0 = uv_1;
    _S127.face_0 = face_1;
    return _S127;
}

fn cubeFaceUv_0( dir_1 : vec3<f32>) -> CubeLookup_0
{
    var _S128 : vec3<f32> = abs(dir_1);
    var _S129 : f32 = _S128.z;
    var _S130 : f32 = _S128.x;
    var _S131 : bool;
    if((_S129 >= _S130))
    {
        _S131 = (_S129 >= (_S128.y));
    }
    else
    {
        _S131 = false;
    }
    var uv_2 : vec2<f32>;
    var face_2 : u32;
    if(_S131)
    {
        var _S132 : f32 = dir_1.x / _S129;
        var _S133 : f32 = dir_1.y / _S129;
        if(((dir_1.z) < 0.0f))
        {
            uv_2 = vec2<f32>(_S132, _S133);
            face_2 = u32(0);
        }
        else
        {
            uv_2 = vec2<f32>(- _S132, _S133);
            face_2 = u32(1);
        }
    }
    else
    {
        var _S134 : f32 = _S128.y;
        if((_S130 >= _S134))
        {
            var _S135 : f32 = - dir_1.z / _S130;
            var _S136 : f32 = dir_1.y / _S130;
            if(((dir_1.x) > 0.0f))
            {
                uv_2 = vec2<f32>(- _S135, _S136);
                face_2 = u32(2);
            }
            else
            {
                uv_2 = vec2<f32>(_S135, _S136);
                face_2 = u32(3);
            }
        }
        else
        {
            var _S137 : f32 = dir_1.x / _S134;
            var _S138 : f32 = - dir_1.z / _S134;
            if(((dir_1.y) > 0.0f))
            {
                uv_2 = vec2<f32>(_S137, - _S138);
                face_2 = u32(4);
            }
            else
            {
                uv_2 = vec2<f32>(_S137, _S138);
                face_2 = u32(5);
            }
        }
    }
    var _S139 : vec2<f32> = vec2<f32>(0.5f);
    return CubeLookup_x24init_0(uv_2 * _S139 + _S139, face_2);
}

fn load_0( slot_2 : u32,  p_6 : vec2<i32>,  level_0 : u32,  layer_0 : u32) -> vec4<f32>
{
    switch(slot_2)
    {
    case u32(0):
        {
            var _S140 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t0_0), ((_S140)).xy, i32(((_S140)).z), ((_S140)).w));
        }
    case u32(1):
        {
            var _S141 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t1_0), ((_S141)).xy, i32(((_S141)).z), ((_S141)).w));
        }
    case u32(2):
        {
            var _S142 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t2_0), ((_S142)).xy, i32(((_S142)).z), ((_S142)).w));
        }
    case u32(3):
        {
            var _S143 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t3_0), ((_S143)).xy, i32(((_S143)).z), ((_S143)).w));
        }
    case u32(4):
        {
            var _S144 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t4_0), ((_S144)).xy, i32(((_S144)).z), ((_S144)).w));
        }
    case u32(5):
        {
            var _S145 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t5_0), ((_S145)).xy, i32(((_S145)).z), ((_S145)).w));
        }
    case u32(6):
        {
            var _S146 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t6_0), ((_S146)).xy, i32(((_S146)).z), ((_S146)).w));
        }
    case u32(7):
        {
            var _S147 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t7_0), ((_S147)).xy, i32(((_S147)).z), ((_S147)).w));
        }
    case u32(8):
        {
            var _S148 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t8_0), ((_S148)).xy, i32(((_S148)).z), ((_S148)).w));
        }
    case u32(9):
        {
            var _S149 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t9_0), ((_S149)).xy, i32(((_S149)).z), ((_S149)).w));
        }
    default :
        {
            return vec4<f32>(1.0f);
        }
    }
}

fn unormBytes_0( texel_0 : vec4<f32>) -> vec4<f32>
{
    var _S150 : vec4<f32> = round(texel_0 * vec4<f32>(255.0f));
    return (vec4<f32>((vec4<u32>(_S150) << (vec4<u32>(u32(8))))) + _S150 * vec4<f32>(1.0039216279983521f)) * vec4<f32>(1.52587890625e-05f);
}

fn srgbToLinear_0( c_7 : vec3<f32>) -> vec3<f32>
{
    return select(pow((c_7 + vec3<f32>(0.054999999701976776f)) / vec3<f32>(1.0549999475479126f), vec3<f32>(2.4000000953674316f)), c_7 / vec3<f32>(12.920000076293945f), (c_7 <= vec3<f32>(0.040449999272823334f)));
}

fn decode_0( c_8 : vec4<f32>) -> vec4<f32>
{
    return vec4<f32>(srgbToLinear_0(c_8.xyz), c_8.w);
}

fn fetch_0( slot_3 : u32,  p_7 : vec2<i32>,  level_1 : u32,  layer_1 : u32) -> vec4<f32>
{
    var _S151 : vec4<f32> = unormBytes_0(load_0(slot_3, p_7, level_1, layer_1));
    return select(_S151, decode_0(_S151), (T_0.t_0.data_5[slot_3].srgb_0) != u32(0));
}

fn faceTexel_0( slot_4 : u32,  f_0 : vec4<f32>,  x_1 : i32,  y_0 : i32) -> vec4<f32>
{
    return fetch_0(slot_4, vec2<i32>(clamp(x_1, i32(0), i32(f_0.y) - i32(1)), clamp(y_0, i32(0), i32(f_0.z) - i32(1)) + i32(f_0.x)), u32(0), u32(f_0.w) - u32(1));
}

fn sampleCube_0( slot_5 : u32,  dir_2 : vec3<f32>) -> vec4<f32>
{
    var _S152 : bool;
    if((T_0.t_0.data_5[slot_5].bound_0) == u32(0))
    {
        _S152 = true;
    }
    else
    {
        _S152 = (all((dir_2 == vec3<f32>(0.0f))));
    }
    if(_S152)
    {
        return vec4<f32>(1.0f);
    }
    var _S153 : CubeLookup_0 = cubeFaceUv_0(dir_2);
    var _S154 : vec4<f32> = T_0.t_0.data_5[slot_5].faces_0[_S153.face_0];
    if((T_0.t_0.data_5[slot_5].faces_0[_S153.face_0].w) == 0.0f)
    {
        return vec4<f32>(1.0f);
    }
    var _S155 : vec2<f32> = vec2<f32>(_S154.y, _S154.z);
    var _S156 : vec2<f32> = vec2<f32>(0.5f);
    var _S157 : vec2<f32> = _S156 / _S155;
    var _S158 : vec2<f32> = clamp(_S153.uv_0, _S157, vec2<f32>(1.0f) - _S157) * _S155 - _S156;
    var _S159 : u32 = T_0.t_0.data_5[slot_5].mag_1;
    if((T_0.t_0.data_5[slot_5].mag_1) == u32(3))
    {
        _S152 = true;
    }
    else
    {
        _S152 = _S159 == u32(4);
    }
    if(_S152)
    {
        return faceTexel_0(slot_5, _S154, i32(floor(_S158.x + 0.5f)), i32(floor(_S158.y + 0.5f)));
    }
    var _S160 : i32 = i32(floor(_S158.x));
    var _S161 : i32 = i32(floor(_S158.y));
    var _S162 : vec2<f32> = _S158 - floor(_S158);
    var _S163 : vec4<f32> = faceTexel_0(slot_5, _S154, _S160, _S161);
    var _S164 : i32 = _S161 + i32(1);
    var _S165 : vec4<f32> = faceTexel_0(slot_5, _S154, _S160, _S164);
    var _S166 : i32 = _S160 + i32(1);
    var _S167 : vec4<f32> = vec4<f32>(_S162.x);
    var _S168 : vec4<f32> = _S163 + (faceTexel_0(slot_5, _S154, _S166, _S161) - _S163) * _S167;
    return _S168 + (_S165 + (faceTexel_0(slot_5, _S154, _S166, _S164) - _S165) * _S167 - _S168) * vec4<f32>(_S162.y);
}

fn transformUv_0( slot_6 : u32,  uv_3 : vec2<f32>) -> vec2<f32>
{
    var _S169 : vec3<f32> = vec3<f32>(uv_3, 1.0f);
    var _S170 : f32 = dot(T_0.t_0.data_5[slot_6].gx2_0.xyz, _S169);
    return vec2<f32>(dot(T_0.t_0.data_5[slot_6].gx0_0.xyz, _S169), dot(T_0.t_0.data_5[slot_6].gx1_0.xyz, _S169)) / vec2<f32>(select(1.0f, _S170, _S170 != 0.0f));
}

fn genUv_0( slot_7 : u32,  pe_1 : vec3<f32>,  ne_1 : vec3<f32>,  pl_1 : vec3<f32>,  nl_0 : vec3<f32>,  front_1 : bool) -> vec2<f32>
{
    return transformUv_0(slot_7, genVec_0(T_0.t_0.data_5[slot_7].genMode_0, slot_7, pe_1, ne_1, pl_1, nl_0, front_1).xy);
}

fn volTexel_0( slot_8 : u32,  i_5 : vec3<i32>) -> vec4<f32>
{
    var _S171 : vec3<i32> = vec3<i32>(T_0.t_0.data_5[slot_8].faces_0[i32(0)].xyz);
    var _S172 : vec4<f32> = T_0.t_0.data_5[slot_8].faces_0[i32(1)];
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
        if((_S172[a_6]) == 1.0f)
        {
            var _S173 : i32 = a_6;
            var _S174 : i32 = a_6;
            var _S175 : i32 = i_5[a_6] % _S171[a_6];
            var _S176 : i32 = (_S175 + _S171[_S174]) % _S171[_S174];
            j_1[_S173] = _S176;
        }
        else
        {
            j_1[a_6] = clamp(i_5[a_6], i32(0), _S171[a_6] - i32(1));
        }
        a_6 = a_6 + i32(1);
    }
    var _S177 : i32 = i32(T_0.t_0.data_5[slot_8].faces_0[i32(0)].w);
    var _S178 : i32 = j_1.x;
    var _S179 : i32 = j_1.y;
    var _S180 : i32 = j_1.z % _S177;
    var _S181 : vec2<i32> = vec2<i32>(_S178, _S179 + _S180 * _S171.y);
    var _S182 : i32 = j_1.z / _S177;
    return load_0(slot_8, _S181, u32(0), u32(_S182));
}

fn sample3D_0( slot_9 : u32,  strIn_0 : vec3<f32>) -> vec4<f32>
{
    if((T_0.t_0.data_5[slot_9].bound_0) == u32(0))
    {
        return vec4<f32>(1.0f);
    }
    var _S183 : vec4<f32> = (((mat4x4<f32>(T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(0)][i32(0)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(0)][i32(1)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(0)][i32(2)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(0)][i32(3)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(1)][i32(0)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(1)][i32(1)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(1)][i32(2)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(1)][i32(3)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(2)][i32(0)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(2)][i32(1)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(2)][i32(2)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(2)][i32(3)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(3)][i32(0)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(3)][i32(1)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(3)][i32(2)], T_0.t_0.data_5[slot_9].m3d_0.data_1[i32(3)][i32(3)])) * (vec4<f32>(strIn_0, 1.0f))));
    var _S184 : f32 = _S183.w;
    var _S185 : vec3<f32> = _S183.xyz / vec3<f32>(select(1.0f, _S184, _S184 != 0.0f));
    var _S186 : vec3<f32> = T_0.t_0.data_5[slot_9].faces_0[i32(0)].xyz;
    var _S187 : vec4<f32> = T_0.t_0.data_5[slot_9].faces_0[i32(1)];
    var c_9 : vec3<f32>;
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
        var _S188 : i32 = a_7;
        var _S189 : i32 = a_7;
        var x_2 : f32;
        var _S190 : bool;
        if((_S187[a_7]) == 5.0f)
        {
            var _S191 : f32 = _S185[_S188] - 2.0f * floor(_S185[_S188] * 0.5f);
            x_2 = select(_S191, 2.0f - _S191, (_S191 > 1.0f));
        }
        else
        {
            if((_S187[_S189]) == 2.0f)
            {
                _S190 = true;
            }
            else
            {
                _S190 = (_S187[_S189]) == 4.0f;
            }
            if(_S190)
            {
                if((_S187.w) != 0.0f)
                {
                    var _S192 : bool;
                    if((_S187[_S189]) == 4.0f)
                    {
                        if(((_S185[_S188]) < 0.0f))
                        {
                            _S192 = true;
                        }
                        else
                        {
                            _S192 = ((_S185[_S188]) >= 1.0f);
                        }
                    }
                    else
                    {
                        _S192 = false;
                    }
                    if(_S192)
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
                    var _S193 : i32 = a_7;
                    var _S194 : f32 = select(0.0f, 0.5f / _S186[a_7], (_S187[_S189]) == 4.0f);
                    var _S195 : f32 = clamp(_S185[_S188], - _S194, 1.0f + _S194) * _S186[a_7];
                    if((_S195 < 0.5f))
                    {
                        x_2 = inside_0 * (0.5f + _S195);
                    }
                    else
                    {
                        if((_S195 > (_S186[_S193] - 0.5f)))
                        {
                            x_2 = inside_0 * (_S186[_S193] + 0.5f - _S195);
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
            var _S196 : f32 = x_2;
            x_2 = _S185[_S188];
            inside_0 = _S196;
        }
        if(x_2 != x_2)
        {
            _S190 = true;
        }
        else
        {
            _S190 = ((abs(x_2)) > 3.39999995214436425e+38f);
        }
        if(_S190)
        {
            c_9[a_7] = 0.0f;
        }
        else
        {
            if((_S187[_S189]) == 1.0f)
            {
                c_9[a_7] = x_2 - floor(x_2);
            }
            else
            {
                c_9[a_7] = clamp(x_2, -1.0f, 2.0f);
            }
        }
        a_7 = a_7 + i32(1);
    }
    if((_S187.w) != 0.0f)
    {
        var _S197 : vec4<f32> = volTexel_0(slot_9, vec3<i32>(floor(c_9 * _S186)));
        return select(T_0.t_0.data_5[slot_9].border_1, select(_S197, decode_0(_S197), (T_0.t_0.data_5[slot_9].srgb_0) != u32(0)), inside_0 == 1.0f);
    }
    var _S198 : vec3<f32> = c_9 * _S186 - vec3<f32>(0.5f);
    var _S199 : vec3<f32> = floor(_S198);
    var _S200 : vec3<i32> = vec3<i32>(_S199);
    var _S201 : vec3<f32> = _S198 - _S199;
    var _S202 : vec4<f32> = vec4<f32>(0.0f);
    var k_2 : i32 = i32(0);
    var sum_0 : vec4<f32> = _S202;
    loop
    {
        if((k_2 < i32(8)))
        {
        }
        else
        {
            break;
        }
        var _S203 : i32 = (k_2 & (i32(1)));
        var _S204 : i32 = (((k_2 >> (u32(1)))) & (i32(1)));
        var _S205 : i32 = (((k_2 >> (u32(2)))) & (i32(1)));
        var _S206 : f32 = _S201.x;
        var _S207 : f32 = _S201.y;
        var _S208 : f32 = _S201.z;
        var _S209 : f32 = select(1.0f - _S206, _S206, _S203 == i32(1)) * select(1.0f - _S207, _S207, _S204 == i32(1)) * select(1.0f - _S208, _S208, _S205 == i32(1));
        var _S210 : vec4<f32> = volTexel_0(slot_9, _S200 + vec3<i32>(_S203, _S204, _S205));
        var sum_1 : vec4<f32> = sum_0 + _S210 * vec4<f32>(_S209);
        k_2 = k_2 + i32(1);
        sum_0 = sum_1;
    }
    var sum_2 : vec4<f32> = select(sum_0, decode_0(sum_0), (T_0.t_0.data_5[slot_9].srgb_0) != u32(0));
    if(inside_0 == 1.0f)
    {
        return sum_2;
    }
    return mix(T_0.t_0.data_5[slot_9].border_1, sum_2, vec4<f32>(inside_0));
}

fn levelSize_0( slot_10 : u32,  level_2 : u32) -> vec2<i32>
{
    var _S211 : vec2<i32> = vec2<i32>(T_0.t_0.data_5[slot_10].size_0);
    return max(vec2<i32>(i32(1)), vec2<i32>(((_S211.x) >> (level_2)), ((_S211.y) >> (level_2))));
}

fn wrapf_0( c_10 : f32,  m_1 : u32,  n_5 : i32) -> f32
{
    var _S212 : f32 = 0.5f / f32(n_5);
    if(m_1 == u32(1))
    {
        return c_10 - floor(c_10);
    }
    if(m_1 == u32(5))
    {
        var _S213 : f32 = floor(c_10);
        var _S214 : f32 = c_10 - _S213;
        return clamp(select(_S214, 1.0f - _S214, ((i32(_S213) & (i32(1)))) != i32(0)), _S212, 1.0f - _S212);
    }
    if(m_1 == u32(2))
    {
        return clamp(c_10, 0.0f, 1.0f);
    }
    if(m_1 == u32(3))
    {
        return clamp(c_10, _S212, 1.0f - _S212);
    }
    if(m_1 == u32(4))
    {
        return clamp(c_10, - _S212, 1.0f + _S212);
    }
    return clamp(c_10, 0.0f, 1.0f);
}

fn wrapIndex_0( x_3 : i32,  n_6 : i32,  m_2 : u32) -> i32
{
    if(m_2 == u32(1))
    {
        var _S215 : i32 = x_3 % n_6;
        var _S216 : i32 = (_S215 + n_6) % n_6;
        return _S216;
    }
    if(m_2 == u32(5))
    {
        var _S217 : i32 = i32(2) * n_6;
        var _S218 : i32 = x_3 % _S217;
        var _S219 : i32 = (_S218 + _S217) % _S217;
        return select(_S217 - i32(1) - _S219, _S219, (_S219 < n_6));
    }
    if(m_2 == u32(3))
    {
        return clamp(x_3, i32(0), n_6 - i32(1));
    }
    var _S220 : bool;
    if((x_3 < i32(0)))
    {
        _S220 = true;
    }
    else
    {
        _S220 = (x_3 >= n_6);
    }
    if(_S220)
    {
        return i32(-1);
    }
    return x_3;
}

fn texel_1( slot_11 : u32,  level_3 : u32,  x_4 : i32,  y_1 : i32) -> vec4<f32>
{
    var _S221 : vec2<i32> = levelSize_0(slot_11, level_3);
    var _S222 : vec2<u32> = T_0.t_0.data_5[slot_11].wrap_1;
    var _S223 : i32 = wrapIndex_0(x_4, _S221.x, T_0.t_0.data_5[slot_11].wrap_1.x);
    var _S224 : i32 = wrapIndex_0(y_1, _S221.y, _S222.y);
    var _S225 : bool;
    if((_S223 < i32(0)))
    {
        _S225 = true;
    }
    else
    {
        _S225 = (_S224 < i32(0));
    }
    if(_S225)
    {
        return T_0.t_0.data_5[slot_11].border_1;
    }
    return fetch_0(slot_11, vec2<i32>(_S223, _S224), level_3, u32(0));
}

fn nearestTexel_0( slot_12 : u32,  level_4 : u32,  fx_0 : f32,  fy_0 : f32) -> vec4<f32>
{
    var _S226 : vec2<i32> = levelSize_0(slot_12, level_4);
    var _S227 : vec2<u32> = T_0.t_0.data_5[slot_12].wrap_1;
    var ix_0 : i32 = i32(floor(fx_0 + 0.5f));
    var iy_0 : i32 = i32(floor(fy_0 + 0.5f));
    var _S228 : bool;
    if((T_0.t_0.data_5[slot_12].wrap_1.x) == u32(2))
    {
        _S228 = (ix_0 >= (_S226.x));
    }
    else
    {
        _S228 = false;
    }
    var ix_1 : i32;
    if(_S228)
    {
        ix_1 = _S226.x - i32(1);
    }
    else
    {
        ix_1 = ix_0;
    }
    if((_S227.y) == u32(2))
    {
        _S228 = (iy_0 >= (_S226.y));
    }
    else
    {
        _S228 = false;
    }
    var iy_1 : i32;
    if(_S228)
    {
        iy_1 = _S226.y - i32(1);
    }
    else
    {
        iy_1 = iy_0;
    }
    var _S229 : vec4<f32> = texel_1(slot_12, level_4, ix_1, iy_1);
    return _S229;
}

fn lerpTexel_0( a_8 : vec4<f32>,  b_6 : vec4<f32>,  t_3 : f32) -> vec4<f32>
{
    return a_8 + (b_6 - a_8) * vec4<f32>(t_3);
}

fn bilinear_0( slot_13 : u32,  level_5 : u32,  fx_1 : f32,  fy_1 : f32) -> vec4<f32>
{
    var _S230 : i32 = i32(floor(fx_1));
    var _S231 : i32 = i32(floor(fy_1));
    var _S232 : f32 = fx_1 - f32(_S230);
    var _S233 : f32 = fy_1 - f32(_S231);
    var _S234 : vec4<f32> = texel_1(slot_13, level_5, _S230, _S231);
    var _S235 : i32 = _S230 + i32(1);
    var _S236 : vec4<f32> = texel_1(slot_13, level_5, _S235, _S231);
    var _S237 : vec4<f32> = lerpTexel_0(_S234, _S236, _S232);
    var _S238 : i32 = _S231 + i32(1);
    var _S239 : vec4<f32> = texel_1(slot_13, level_5, _S230, _S238);
    var _S240 : vec4<f32> = texel_1(slot_13, level_5, _S235, _S238);
    return lerpTexel_0(_S237, lerpTexel_0(_S239, _S240, _S232), _S233);
}

fn at_3( slot_14 : u32,  level_6 : u32,  uv_4 : vec2<f32>,  nearest_0 : bool) -> vec4<f32>
{
    var _S241 : vec2<i32> = levelSize_0(slot_14, level_6);
    var _S242 : i32 = _S241.x;
    var _S243 : f32 = wrapf_0(uv_4.x, T_0.t_0.data_5[slot_14].wrap_1.x, _S242) * f32(_S242) - 0.5f;
    var _S244 : i32 = _S241.y;
    var _S245 : f32 = wrapf_0(uv_4.y, T_0.t_0.data_5[slot_14].wrap_1.y, _S244) * f32(_S244) - 0.5f;
    if(nearest_0)
    {
        var _S246 : vec4<f32> = nearestTexel_0(slot_14, level_6, _S243, _S245);
        return _S246;
    }
    var _S247 : vec4<f32> = bilinear_0(slot_14, level_6, _S243, _S245);
    return _S247;
}

fn sampleMinified_0( slot_15 : u32,  uv_5 : vec2<f32>,  lodIn_0 : f32) -> vec4<f32>
{
    var _S248 : u32 = T_0.t_0.data_5[slot_15].minf_0;
    var _S249 : bool;
    if((T_0.t_0.data_5[slot_15].minf_0) == u32(5))
    {
        _S249 = true;
    }
    else
    {
        _S249 = _S248 == u32(6);
    }
    if(_S249)
    {
        _S249 = true;
    }
    else
    {
        _S249 = _S248 == u32(7);
    }
    if(_S249)
    {
        _S249 = true;
    }
    else
    {
        _S249 = _S248 == u32(8);
    }
    var _S250 : bool = _S248 == u32(3);
    var _S251 : bool;
    if(_S250)
    {
        _S251 = true;
    }
    else
    {
        _S251 = _S248 == u32(4);
    }
    if(_S251)
    {
        _S251 = true;
    }
    else
    {
        _S251 = _S248 == u32(6);
    }
    if(_S251)
    {
        _S251 = true;
    }
    else
    {
        _S251 = _S248 == u32(7);
    }
    var _S252 : bool;
    if(_S250)
    {
        _S252 = true;
    }
    else
    {
        _S252 = _S248 == u32(6);
    }
    var _S253 : u32 = T_0.t_0.data_5[slot_15].levels_0 - u32(1);
    if(!_S251)
    {
        _S251 = true;
    }
    else
    {
        _S251 = _S253 == u32(0);
    }
    if(_S251)
    {
        var _S254 : vec4<f32> = at_3(slot_15, u32(0), uv_5, _S249);
        return _S254;
    }
    var _S255 : f32 = clamp(lodIn_0, 0.0f, f32(_S253));
    if(!_S252)
    {
        var _S256 : vec4<f32> = at_3(slot_15, u32(floor(_S255 + 0.5f)), uv_5, _S249);
        return _S256;
    }
    var _S257 : u32 = u32(floor(_S255));
    var _S258 : vec4<f32> = at_3(slot_15, _S257, uv_5, _S249);
    var _S259 : vec4<f32> = at_3(slot_15, min(_S257 + u32(1), _S253), uv_5, _S249);
    return mix(_S258, _S259, vec4<f32>((_S255 - f32(_S257))));
}

fn sampleTex_0( slot_16 : u32,  uv_6 : vec2<f32>,  dx_1 : vec2<f32>,  dy_1 : vec2<f32>) -> vec4<f32>
{
    if((T_0.t_0.data_5[slot_16].bound_0) == u32(0))
    {
        return vec4<f32>(1.0f);
    }
    var _S260 : f32 = dx_1.x;
    var _S261 : f32 = T_0.t_0.data_5[slot_16].size_0.x;
    var _S262 : f32 = dx_1.y;
    var _S263 : f32 = T_0.t_0.data_5[slot_16].size_0.y;
    var _S264 : f32 = sqrt(_S260 * _S260 * _S261 * _S261 + _S262 * _S262 * _S263 * _S263);
    var _S265 : f32 = dy_1.x;
    var _S266 : f32 = dy_1.y;
    var _S267 : f32 = sqrt(_S265 * _S265 * _S261 * _S261 + _S266 * _S266 * _S263 * _S263);
    var _S268 : f32 = max(_S264, _S267);
    var _S269 : f32 = max(min(_S264, _S267), 1.0f);
    if((_S268 <= 1.0f))
    {
        var _S270 : bool;
        if((T_0.t_0.data_5[slot_16].mag_1) == u32(3))
        {
            _S270 = true;
        }
        else
        {
            _S270 = (T_0.t_0.data_5[slot_16].mag_1) == u32(4);
        }
        var _S271 : vec4<f32> = at_3(slot_16, u32(0), uv_6, _S270);
        return _S271;
    }
    var _S272 : i32 = i32(ceil(min(_S268 / _S269, clamp(T_0.t_0.data_5[slot_16].aniso_0, 1.0f, 16.0f))));
    var _S273 : f32 = f32(_S272);
    var _S274 : f32 = log2(max(_S268 / _S273, 1.0f));
    var _S275 : vec2<f32> = select(dy_1, dx_1, (_S264 >= _S267));
    var _S276 : vec4<f32> = vec4<f32>(0.0f);
    var i_6 : i32 = i32(0);
    var r_2 : vec4<f32> = _S276;
    loop
    {
        if((i_6 < _S272))
        {
        }
        else
        {
            break;
        }
        var _S277 : vec4<f32> = sampleMinified_0(slot_16, uv_6 + _S275 * vec2<f32>(((f32(i_6) + 0.5f) / _S273 - 0.5f)), _S274);
        var r_3 : vec4<f32> = r_2 + _S277;
        i_6 = i_6 + i32(1);
        r_2 = r_3;
    }
    return r_2 * vec4<f32>((1.0f / _S273));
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
            var _S278 : f32 = previous_0.w;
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
                        al_0 = _S278;
                    }
                }
            }
            r_4 = a1_0 * vec4<f32>(al_0) + a2_0 * vec4<f32>((1.0f - al_0));
        }
    case u32(15):
        {
            var _S279 : f32 = a1_0.w;
            r_4 = vec4<f32>(a1_0.xyz + a2_0.xyz * vec3<f32>(_S279), _S279 * a2_0.w);
        }
    case u32(16):
        {
            var _S280 : f32 = a1_0.w;
            r_4 = vec4<f32>(a1_0.xyz + a2_0.xyz * vec3<f32>((1.0f - _S280)), _S280 * a2_0.w);
        }
    case u32(17):
        {
            var _S281 : f32 = a1_0.w;
            r_4 = vec4<f32>((vec3<f32>(1.0f) - a1_0.xyz) * a2_0.xyz + vec3<f32>(_S281), _S281 * a2_0.w);
        }
    case u32(18):
        {
            var _S282 : vec3<f32> = vec3<f32>(2.0f);
            var _S283 : vec3<f32> = vec3<f32>(1.0f);
            r_4 = vec4<f32>(dot(a1_0.xyz * _S282 - _S283, a2_0.xyz * _S282 - _S283));
        }
    default :
        {
            r_4 = a1_0 * a2_0;
        }
    }
    return clamp(r_4, vec4<f32>(0.0f), vec4<f32>(1.0f));
}

fn applyFog_0( c_11 : vec3<f32>,  posEye_4 : vec3<f32>,  fogDepth_4 : f32) -> vec3<f32>
{
    var _S284 : f32 = I_0.fogRange_0;
    var _S285 : bool;
    if((I_0.fogType_0) == 0.0f)
    {
        _S285 = true;
    }
    else
    {
        _S285 = (_S284 <= 0.0f);
    }
    if(_S285)
    {
        return c_11;
    }
    if((fogDepth_4 >= 0.0f))
    {
        return mix(c_11, I_0.fogColor_0, vec3<f32>(min(fogDepth_4, 1.0f)));
    }
    var _S286 : f32 = length(posEye_4);
    var f_1 : f32;
    if((_S286 < _S284))
    {
        var _S287 : f32 = _S284 - _S286;
        f_1 = select(_S287 / _S284, exp(- _S286 / _S287), (I_0.fogType_0) == 2.0f);
    }
    else
    {
        f_1 = 0.0f;
    }
    return c_11 * vec3<f32>(f_1) + I_0.fogColor_0 * vec3<f32>((1.0f - f_1));
}

fn mapped_0( slot_17 : u32) -> bool
{
    var _S288 : bool;
    if(!classicSurface)
    {
        _S288 = (T_0.t_0.data_5[slot_17].bound_0) != u32(0);
    }
    else
    {
        _S288 = false;
    }
    return _S288;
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
    var _S289 : Surface_0;
    _S289.N_0 = N_1;
    _S289.V_0 = V_1;
    _S289.base_0 = base_1;
    _S289.ambient_3 = ambient_4;
    _S289.specCol_0 = specCol_1;
    _S289.expo_0 = expo_1;
    _S289.physical_0 = physical_1;
    _S289.NdV_0 = NdV_1;
    _S289.F0_0 = F0_1;
    _S289.diffColor_0 = diffColor_1;
    _S289.alpha2_0 = alpha2_1;
    return _S289;
}

fn spotAngle_0( axis_0 : vec3<f32>,  fromLight_0 : vec3<f32>,  d_0 : f32) -> f32
{
    var _S290 : f32 = length(axis_0);
    var _S291 : f32 = clamp(dot(axis_0 / vec3<f32>(select(1.0f, _S290, (_S290 > 9.999999960041972e-13f))), fromLight_0) / d_0, -1.0f, 1.0f);
    return atan2(sqrt((1.0f - _S291) * (1.0f + _S291)), _S291);
}

fn resolveLight_0( L_0 : ptr<function, Light_std430_0>,  posEye_5 : vec3<f32>,  Lout_0 : ptr<function, vec3<f32>>,  att_0 : ptr<function, f32>) -> bool
{
    (*att_0) = 0.0f;
    var _S292 : f32 = (*L_0).kind_1;
    if(((*L_0).kind_1) == 0.0f)
    {
        (*Lout_0) = select(vec3<f32>(0.0f), normalize(- (*L_0).dir_0), ((length((*L_0).dir_0)) > 9.999999960041972e-13f));
        (*att_0) = 1.0f;
        return true;
    }
    var _S293 : vec3<f32> = (*L_0).pos_0 - posEye_5;
    var _S294 : f32 = length(_S293);
    (*Lout_0) = select(vec3<f32>(0.0f, 0.0f, 1.0f), _S293 * vec3<f32>((1.0f / _S294)), (_S294 > 9.99999997475242708e-07f));
    var _S295 : mat3x3<f32> = mat3x3<f32>((*L_0).eyeToFalloff_0.data_6[i32(0)][i32(0)], (*L_0).eyeToFalloff_0.data_6[i32(0)][i32(1)], (*L_0).eyeToFalloff_0.data_6[i32(0)][i32(2)], (*L_0).eyeToFalloff_0.data_6[i32(1)][i32(0)], (*L_0).eyeToFalloff_0.data_6[i32(1)][i32(1)], (*L_0).eyeToFalloff_0.data_6[i32(1)][i32(2)], (*L_0).eyeToFalloff_0.data_6[i32(2)][i32(0)], (*L_0).eyeToFalloff_0.data_6[i32(2)][i32(1)], (*L_0).eyeToFalloff_0.data_6[i32(2)][i32(2)]);
    var _S296 : vec3<f32> = (((_S295) * (- _S293)));
    var _S297 : f32 = length(_S296);
    if((_S297 > ((*L_0).radius_0)))
    {
        return false;
    }
    (*att_0) = 1.0f / max((*L_0).atten_0.x + (*L_0).atten_0.y * _S297 + (*L_0).atten_0.z * _S297 * _S297, 1.0f);
    var _S298 : bool;
    if(_S292 == 2.0f)
    {
        _S298 = (_S297 > 0.0f);
    }
    else
    {
        _S298 = false;
    }
    if(_S298)
    {
        var _S299 : f32 = spotAngle_0((((_S295) * ((*L_0).dir_0))), _S296, _S297);
        var _S300 : f32 = (*L_0).cutoff_0;
        if((_S299 >= ((*L_0).cutoff_0)))
        {
            return false;
        }
        var _S301 : f32 = (*L_0).beam_0;
        if((_S299 > ((*L_0).beam_0)))
        {
            _S298 = (_S300 > _S301);
        }
        else
        {
            _S298 = false;
        }
        if(_S298)
        {
            (*att_0) = (*att_0) * ((_S300 - _S299) / (_S300 - _S301));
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
        var _S302 : mat4x4<f32> = mat4x4<f32>(F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(3)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(3)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(3)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(3)]);
        var c_12 : vec4<f32> = (((_S302) * (vec4<f32>(posEye_6, 1.0f))));
        var _S303 : f32 = c_12.w;
        var _S304 : bool;
        if((_S303 > 0.0f))
        {
            _S304 = (all((((abs(c_12.xy)) <= (c_12.ww)))));
        }
        else
        {
            _S304 = false;
        }
        var _S305 : bool;
        if(_S304)
        {
            _S305 = ((c_12.z) >= 0.0f);
        }
        else
        {
            _S305 = false;
        }
        var _S306 : bool;
        if(_S305)
        {
            _S306 = ((c_12.z) <= _S303);
        }
        else
        {
            _S306 = false;
        }
        if(!_S306)
        {
            i_7 = i_7 + u32(1);
            continue;
        }
        var _S307 : f32 = 2.0f * _S303 / (1024.0f * length(vec3<f32>(_S302[i32(0)].x, _S302[i32(1)].x, _S302[i32(2)].x)));
        var _S308 : f32 = length(normalEye_4);
        if((_S308 > 0.5f))
        {
            _S304 = (_S308 < 2.0f);
        }
        else
        {
            _S304 = false;
        }
        var c_13 : vec4<f32>;
        if(_S304)
        {
            var c_14 : vec4<f32> = (((_S302) * (vec4<f32>(posEye_6 + normalEye_4 * vec3<f32>(_S307), 1.0f))));
            if(!((c_14.w) > 0.0f))
            {
                return 1.0f;
            }
            c_13 = c_14;
        }
        else
        {
            c_13 = c_12;
        }
        var _S309 : f32 = c_13.w;
        var _S310 : vec2<i32> = vec2<i32>(i32(0));
        var _S311 : vec2<i32> = vec2<i32>(i32(1023));
        var _S312 : vec2<i32> = clamp(vec2<i32>(floor((vec2<f32>(0.5f) + vec2<f32>(0.5f, -0.5f) * (c_13.xy / vec2<f32>(_S309))) * vec2<f32>(1024.0f))), _S310, _S311);
        var _S313 : f32 = c_13.z / _S309 - 9.5367431640625e-07f;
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
                var _S314 : vec4<i32> = vec4<i32>(clamp(_S312 + vec2<i32>(dx_2, dy_2), _S310, _S311), i32(i_7), i32(0));
                if((_S313 > (textureLoad((shadowDepth_0), ((_S314)).xy, i32(((_S314)).z), ((_S314)).w))))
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
        var _S315 : f32 = max(dot(S_0.N_0, L_1), 0.0f);
        var _S316 : bool;
        if((_S315 <= 0.0f))
        {
            _S316 = true;
        }
        else
        {
            _S316 = ((S_0.NdV_0) <= 0.0f);
        }
        if(_S316)
        {
            return r_5;
        }
        var _S317 : vec3<f32> = L_1 + S_0.V_0;
        var _S318 : f32 = length(_S317);
        var _S319 : vec3<f32> = select(vec3<f32>(0.0f), _S317 / vec3<f32>(_S318), (_S318 > 9.999999960041972e-13f));
        var _S320 : f32 = max(dot(S_0.N_0, _S319), 0.0f);
        var _S321 : f32 = _S320 * _S320 * (S_0.alpha2_0 - 1.0f) + 1.0f;
        var _S322 : f32 = S_0.NdV_0;
        var _S323 : f32 = 1.0f - S_0.alpha2_0;
        var _S324 : f32 = 1.0f - max(dot(S_0.V_0, _S319), 0.0f);
        var _S325 : f32 = _S324 * _S324 * _S324 * _S324 * _S324;
        return r_5 + (S_0.diffColor_0 * vec3<f32>((0.95999997854232788f * (1.0f - _S325) / 3.1415927410125732f)) + vec3<f32>((S_0.alpha2_0 / (3.1415927410125732f * _S321 * _S321) * (0.5f / max(_S315 * sqrt(_S322 * _S322 * _S323 + S_0.alpha2_0) + S_0.NdV_0 * sqrt(_S315 * _S315 * _S323 + S_0.alpha2_0), 9.9999997473787516e-06f)))) * (S_0.F0_0 + (vec3<f32>(1.0f) - S_0.F0_0) * vec3<f32>(_S325))) * direct_1 * vec3<f32>(_S315);
    }
    var _S326 : vec3<f32> = L_1 + S_0.V_0;
    var _S327 : f32 = length(_S326);
    return S_0.ambient_3 * amb_0 + S_0.base_0 * direct_1 * vec3<f32>(max(dot(S_0.N_0, L_1), 0.0f)) + S_0.specCol_0 * direct_1 * vec3<f32>(select(1.0f, pow(select(0.0f, max(dot(S_0.N_0, _S326) / _S327, 0.0f), (_S327 > 9.99999997475242708e-07f)), S_0.expo_0), ((S_0.expo_0) > 0.0f)));
}

fn shBasis_0( d_1 : vec3<f32>,  _S328 : ptr<function, array<f32, i32(9)>>)
{
    var _S329 : f32 = d_1.y;
    var _S330 : f32 = 0.48860299587249756f * _S329;
    var _S331 : f32 = d_1.z;
    var _S332 : f32 = 0.48860299587249756f * _S331;
    var _S333 : f32 = d_1.x;
    var _S334 : f32 = 0.48860299587249756f * _S333;
    var _S335 : f32 = 1.0925480127334595f * _S333;
    var _S336 : f32 = _S335 * _S329;
    var _S337 : f32 = 1.0925480127334595f * _S329 * _S331;
    var _S338 : f32 = 0.31539198756217957f * (3.0f * _S331 * _S331 - 1.0f);
    var _S339 : f32 = _S335 * _S331;
    var _S340 : f32 = 0.54627400636672974f * (_S333 * _S333 - _S329 * _S329);
    (*_S328)[i32(0)] = 0.28209498524665833f;
    (*_S328)[i32(1)] = _S330;
    (*_S328)[i32(2)] = _S332;
    (*_S328)[i32(3)] = _S334;
    (*_S328)[i32(4)] = _S336;
    (*_S328)[i32(5)] = _S337;
    (*_S328)[i32(6)] = _S338;
    (*_S328)[i32(7)] = _S339;
    (*_S328)[i32(8)] = _S340;
    return;
}

fn irradiance_0( i_8 : u32,  direction_0 : vec3<f32>) -> vec3<f32>
{
    var _S341 : f32 = length(direction_0);
    var _S342 : vec3<f32> = vec3<f32>(0.0f);
    var _S343 : array<f32, i32(9)>;
    shBasis_0(select(_S342, direction_0 / vec3<f32>(_S341), (_S341 > 9.999999960041972e-13f)), &(_S343));
    var _S344 : array<f32, i32(9)> = _S343;
    var k_3 : u32 = u32(0);
    var e_0 : vec3<f32> = _S342;
    loop
    {
        if((k_3 < u32(9)))
        {
        }
        else
        {
            break;
        }
        var e_1 : vec3<f32> = e_0 + environment_0[i_8].sh_0[k_3].xyz * vec3<f32>(_S344[k_3]);
        k_3 = k_3 + u32(1);
        e_0 = e_1;
    }
    return max(e_0, _S342);
}

fn envTexel_0( p_8 : vec2<i32>,  layer_2 : i32,  physical_2 : bool) -> vec3<f32>
{
    var _S345 : vec4<i32> = vec4<i32>(p_8, layer_2, i32(0));
    var _S346 : vec4<f32> = (textureLoad((specularAtlas_0), ((_S345)).xy, i32(((_S345)).z), ((_S345)).w));
    return select(_S346.xyz, decode_0(_S346).xyz, physical_2);
}

fn envSpecular_0( i_9 : u32,  direction_1 : vec3<f32>,  physical_3 : bool) -> vec3<f32>
{
    if((all((direction_1 == vec3<f32>(0.0f)))))
    {
        return vec3<f32>(1.0f);
    }
    var _S347 : CubeLookup_0 = cubeFaceUv_0(direction_1);
    var _S348 : vec2<i32> = vec2<i32>(environment_0[i_9].faceSize_0[_S347.face_0]);
    if((_S348.x) == i32(0))
    {
        return vec3<f32>(1.0f);
    }
    var _S349 : vec2<f32> = vec2<f32>(_S348);
    var _S350 : vec2<f32> = vec2<f32>(0.5f) / _S349;
    var _S351 : vec2<f32> = vec2<f32>(0.5f);
    var _S352 : vec2<f32> = clamp(_S347.uv_0, _S350, vec2<f32>(1.0f) - _S350) * _S349 - _S351;
    var _S353 : vec2<i32> = vec2<i32>(i32(0), i32(environment_0[i_9].region_1.x));
    var _S354 : i32 = i32(environment_0[i_9].region_1.y + _S347.face_0);
    if((((environment_0[i_9].nearestMask_0) & (((u32(1) << ((_S347.face_0))))))) != u32(0))
    {
        return envTexel_0(vec2<i32>(floor(_S352 + _S351)) + _S353, _S354, physical_3);
    }
    var _S355 : vec2<i32> = vec2<i32>(floor(_S352));
    var _S356 : vec2<i32> = max(_S355, vec2<i32>(i32(0))) + _S353;
    var _S357 : vec2<i32> = vec2<i32>(i32(1));
    var _S358 : vec2<i32> = min(_S355 + _S357, _S348 - _S357) + _S353;
    var _S359 : vec2<f32> = fract(_S352);
    var _S360 : vec3<f32> = envTexel_0(_S356, _S354, physical_3);
    var _S361 : vec3<f32> = envTexel_0(vec2<i32>(_S356.x, _S358.y), _S354, physical_3);
    var _S362 : vec3<f32> = vec3<f32>(_S359.x);
    var _S363 : vec3<f32> = _S360 + (envTexel_0(vec2<i32>(_S358.x, _S356.y), _S354, physical_3) - _S360) * _S362;
    return _S363 + (_S361 + (envTexel_0(_S358, _S354, physical_3) - _S361) * _S362 - _S363) * vec3<f32>(_S359.y);
}

fn envBRDF_0( F0_2 : vec3<f32>,  roughness_1 : f32,  NdV_2 : f32) -> vec3<f32>
{
    var _S364 : vec4<f32> = vec4<f32>(-1.0f, -0.027499999850988388f, -0.57200002670288086f, 0.02199999988079071f) * vec4<f32>(roughness_1) + vec4<f32>(1.0f, 0.042500000447034836f, 1.0399999618530273f, -0.039999999105930328f);
    var _S365 : f32 = _S364.x;
    var _S366 : f32 = min(_S365 * _S365, exp2(-9.2799997329711914f * NdV_2)) * _S365 + _S364.y;
    return F0_2 * vec3<f32>((-1.0399999618530273f * _S366 + _S364.z)) + vec3<f32>((1.0399999618530273f * _S366 + _S364.w));
}

fn linearToSrgbUnbounded_0( c_15 : vec3<f32>) -> vec3<f32>
{
    return select(vec3<f32>(1.0549999475479126f) * pow(c_15, vec3<f32>(0.4166666567325592f)) - vec3<f32>(0.054999999701976776f), c_15 * vec3<f32>(12.920000076293945f), (c_15 < vec3<f32>(0.0031308000907301903f)));
}

fn environmentTerm_0( i_10 : u32,  S_1 : Surface_0,  roughness_2 : f32,  N_2 : vec3<f32>,  R_0 : vec3<f32>) -> vec3<f32>
{
    var _S367 : mat3x3<f32> = transpose(mat3x3<f32>(environment_0[i_10].environmentToWorld_0.data_6[i32(0)][i32(0)], environment_0[i_10].environmentToWorld_0.data_6[i32(0)][i32(1)], environment_0[i_10].environmentToWorld_0.data_6[i32(0)][i32(2)], environment_0[i_10].environmentToWorld_0.data_6[i32(1)][i32(0)], environment_0[i_10].environmentToWorld_0.data_6[i32(1)][i32(1)], environment_0[i_10].environmentToWorld_0.data_6[i32(1)][i32(2)], environment_0[i_10].environmentToWorld_0.data_6[i32(2)][i32(0)], environment_0[i_10].environmentToWorld_0.data_6[i32(2)][i32(1)], environment_0[i_10].environmentToWorld_0.data_6[i32(2)][i32(2)]));
    var _S368 : vec3<f32> = (((_S367) * (R_0)));
    var _S369 : bool = (environment_0[i_10].diffuseWorld_0) != u32(0);
    var _S370 : vec3<f32> = irradiance_0(i_10, select((((_S367) * (N_2))), N_2, _S369));
    var _S371 : bool = (environment_0[i_10].hasSpecular_0) != u32(0);
    var _S372 : vec3<f32> = vec3<f32>(0.0f);
    var specular_1 : vec3<f32>;
    if(_S371)
    {
        specular_1 = envSpecular_0(i_10, select(_S368, R_0, (environment_0[i_10].specularWorld_0) != u32(0)), S_1.physical_0);
    }
    else
    {
        specular_1 = _S372;
    }
    var _S373 : vec3<f32> = environment_0[i_10].direct_0;
    var _S374 : vec3<f32> = environment_0[i_10].ambient_2;
    if(S_1.physical_0)
    {
        var radiance_0 : vec3<f32> = irradiance_0(i_10, select(_S368, R_0, _S369));
        var radiance_1 : vec3<f32>;
        if(_S371)
        {
            radiance_1 = specular_1 + (radiance_0 - specular_1) * vec3<f32>(roughness_2);
        }
        else
        {
            radiance_1 = radiance_0;
        }
        return S_1.diffColor_0 * _S374 + (S_1.diffColor_0 * vec3<f32>((1.0f - envBRDF_0(vec3<f32>(0.039999999105930328f), roughness_2, S_1.NdV_0).x)) * _S370 + radiance_1 * envBRDF_0(S_1.F0_0, roughness_2, S_1.NdV_0)) * _S373;
    }
    return S_1.ambient_3 * _S374 + S_1.base_0 * linearToSrgbUnbounded_0(_S370) * _S373 + S_1.specCol_0 * specular_1 * _S373;
}

fn linearToSrgb_0( c_16 : vec3<f32>) -> vec3<f32>
{
    return select(vec3<f32>(1.0549999475479126f) * pow(clamp(c_16, vec3<f32>(0.0f), vec3<f32>(1.0f)), vec3<f32>(0.4166666567325592f)) - vec3<f32>(0.054999999701976776f), c_16 * vec3<f32>(12.920000076293945f), (c_16 < vec3<f32>(0.0031308000907301903f)));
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

fn projTexel_0( _S375 : u32,  _S376 : i32,  _S377 : i32) -> vec4<f32>
{
    var _S378 : vec4<f32> = F_0.projectors_0.data_2[_S375].region_0;
    var _S379 : vec2<i32> = vec2<i32>(F_0.projectors_0.data_2[_S375].region_0.yz);
    var _S380 : vec2<u32> = F_0.projectors_0.data_2[_S375].wrap_0;
    var _S381 : i32 = wrapIndex_0(_S376, _S379.x, F_0.projectors_0.data_2[_S375].wrap_0.x);
    var _S382 : i32 = wrapIndex_0(_S377, _S379.y, _S380.y);
    var _S383 : bool;
    if((_S381 < i32(0)))
    {
        _S383 = true;
    }
    else
    {
        _S383 = (_S382 < i32(0));
    }
    if(_S383)
    {
        return F_0.projectors_0.data_2[_S375].border_0;
    }
    var _S384 : vec3<i32> = vec3<i32>(vec2<i32>(_S381, _S382 + i32(_S378.x)), i32(0));
    return (textureLoad((projectorAtlas_0), ((_S384)).xy, ((_S384)).z));
}

fn projected_0( _S385 : u32,  _S386 : vec3<f32>,  _S387 : ptr<function, vec3<f32>>) -> bool
{
    var _S388 : vec4<f32> = (((mat4x4<f32>(F_0.projectors_0.data_2[_S385].view_0.data_1[i32(0)][i32(0)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(0)][i32(1)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(0)][i32(2)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(0)][i32(3)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(1)][i32(0)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(1)][i32(1)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(1)][i32(2)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(1)][i32(3)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(2)][i32(0)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(2)][i32(1)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(2)][i32(2)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(2)][i32(3)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(3)][i32(0)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(3)][i32(1)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(3)][i32(2)], F_0.projectors_0.data_2[_S385].view_0.data_1[i32(3)][i32(3)])) * (vec4<f32>(_S386, 1.0f))));
    var _S389 : f32 = - _S388.z;
    if(select((_S389 <= 0.0f), (_S389 < 0.0f), (F_0.projectors_0.data_2[_S385].parallel_0) != u32(0)))
    {
        return false;
    }
    var _S390 : f32 = F_0.projectors_0.data_2[_S385].near_0;
    var _S391 : bool;
    if(((F_0.projectors_0.data_2[_S385].near_0) > 0.0f))
    {
        _S391 = (_S389 < _S390);
    }
    else
    {
        _S391 = false;
    }
    if(_S391)
    {
        return false;
    }
    var _S392 : f32 = F_0.projectors_0.data_2[_S385].far_0;
    if(((F_0.projectors_0.data_2[_S385].far_0) > 0.0f))
    {
        _S391 = (_S389 > _S392);
    }
    else
    {
        _S391 = false;
    }
    if(_S391)
    {
        return false;
    }
    var _S393 : vec4<f32> = (((mat4x4<f32>(F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(0)][i32(0)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(0)][i32(1)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(0)][i32(2)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(0)][i32(3)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(1)][i32(0)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(1)][i32(1)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(1)][i32(2)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(1)][i32(3)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(2)][i32(0)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(2)][i32(1)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(2)][i32(2)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(2)][i32(3)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(3)][i32(0)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(3)][i32(1)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(3)][i32(2)], F_0.projectors_0.data_2[_S385].proj_0.data_1[i32(3)][i32(3)])) * (_S388)));
    var _S394 : f32 = _S393.w;
    if((_S394 <= 0.0f))
    {
        _S391 = true;
    }
    else
    {
        _S391 = ((_S393.x) < (- _S394));
    }
    if(_S391)
    {
        _S391 = true;
    }
    else
    {
        _S391 = ((_S393.x) > _S394);
    }
    if(_S391)
    {
        _S391 = true;
    }
    else
    {
        _S391 = ((_S393.y) < (- _S394));
    }
    if(_S391)
    {
        _S391 = true;
    }
    else
    {
        _S391 = ((_S393.y) > _S394);
    }
    if(_S391)
    {
        return false;
    }
    var _S395 : vec4<f32> = F_0.projectors_0.data_2[_S385].region_0;
    if((F_0.projectors_0.data_2[_S385].region_0.w) == 0.0f)
    {
        (*_S387) = vec3<f32>(1.0f);
        return true;
    }
    var _S396 : vec2<f32> = _S393.xy / vec2<f32>(_S394) * vec2<f32>(0.5f) + vec2<f32>(0.5f);
    var _S397 : vec2<i32> = vec2<i32>(_S395.yz);
    var _S398 : u32 = F_0.projectors_0.data_2[_S385].wrap_0.x;
    var _S399 : i32 = _S397.x;
    var _S400 : f32 = wrapf_0(_S396.x, _S398, _S399) * f32(_S399) - 0.5f;
    var _S401 : u32 = F_0.projectors_0.data_2[_S385].wrap_0.y;
    var _S402 : i32 = _S397.y;
    var _S403 : f32 = wrapf_0(_S396.y, _S401, _S402) * f32(_S402) - 0.5f;
    var _S404 : u32 = F_0.projectors_0.data_2[_S385].mag_0;
    if((F_0.projectors_0.data_2[_S385].mag_0) == u32(3))
    {
        _S391 = true;
    }
    else
    {
        _S391 = _S404 == u32(4);
    }
    var t_4 : vec4<f32>;
    if(_S391)
    {
        var ix_2 : i32 = i32(floor(_S400 + 0.5f));
        var iy_2 : i32 = i32(floor(_S403 + 0.5f));
        if(_S398 == u32(2))
        {
            _S391 = (ix_2 >= _S399);
        }
        else
        {
            _S391 = false;
        }
        var ix_3 : i32;
        if(_S391)
        {
            ix_3 = _S399 - i32(1);
        }
        else
        {
            ix_3 = ix_2;
        }
        if(_S401 == u32(2))
        {
            _S391 = (iy_2 >= _S402);
        }
        else
        {
            _S391 = false;
        }
        var iy_3 : i32;
        if(_S391)
        {
            iy_3 = _S402 - i32(1);
        }
        else
        {
            iy_3 = iy_2;
        }
        var _S405 : vec4<f32> = projTexel_0(_S385, ix_3, iy_3);
        t_4 = _S405;
    }
    else
    {
        var _S406 : i32 = i32(floor(_S400));
        var _S407 : i32 = i32(floor(_S403));
        var _S408 : f32 = _S400 - f32(_S406);
        var _S409 : f32 = _S403 - f32(_S407);
        var _S410 : vec4<f32> = projTexel_0(_S385, _S406, _S407);
        var _S411 : i32 = _S406 + i32(1);
        var _S412 : vec4<f32> = projTexel_0(_S385, _S411, _S407);
        var _S413 : vec4<f32> = vec4<f32>(_S408);
        var _S414 : vec4<f32> = mix(_S410, _S412, _S413);
        var _S415 : i32 = _S407 + i32(1);
        var _S416 : vec4<f32> = projTexel_0(_S385, _S406, _S415);
        var _S417 : vec4<f32> = projTexel_0(_S385, _S411, _S415);
        t_4 = mix(_S414, mix(_S416, _S417, _S413), vec4<f32>(_S409));
    }
    (*_S387) = t_4.xyz * vec3<f32>(t_4.w);
    return true;
}

fn elements_0() -> u32
{
    var _S418 : vec2<u32> = vec2<u32>(arrayLength(&projectorNodes_0), 48);
    return _S418.x;
}

fn projectorVisibility_0( _S419 : u32,  _S420 : vec3<f32>,  _S421 : vec3<f32>,  _S422 : f32) -> f32
{
    var _S423 : vec3<f32> = _S420 * vec3<f32>(F_0.projectors_0.data_2[_S419].inverseScale_0) + _S421 * vec3<f32>(9.9999997473787516e-06f);
    var _S424 : f32 = _S422 * F_0.projectors_0.data_2[_S419].inverseScale_0 - 9.9999997473787516e-06f;
    var _S425 : vec3<f32> = vec3<f32>(9.99999968265522539e-21f);
    var _S426 : vec3<f32> = vec3<f32>(1.0f) / select(_S421, _S425, ((abs(_S421)) < _S425));
    var _S427 : u32 = elements_0();
    var i_11 : u32 = u32(0);
    loop
    {
        if((i_11 < _S427))
        {
        }
        else
        {
            break;
        }
        var _S428 : ProjectorNode_std430_0 = projectorNodes_0[i_11];
        var _S429 : u32 = i_11 + u32(1);
        var _S430 : bool;
        var _S431 : bool;
        if((_S428.skip_0) != u32(0))
        {
            var _S432 : vec3<f32> = (_S428.a_0 - _S423) * _S426;
            var _S433 : vec3<f32> = (_S428.b_0 - _S423) * _S426;
            var _S434 : vec3<f32> = min(_S432, _S433);
            var _S435 : vec3<f32> = max(_S432, _S433);
            var _S436 : f32 = max(max(_S434.x, _S434.y), _S434.z);
            var _S437 : f32 = min(min(_S435.x, _S435.y), _S435.z);
            if((_S436 <= _S437))
            {
                _S430 = (_S437 >= 0.0f);
            }
            else
            {
                _S430 = false;
            }
            if(_S430)
            {
                if((F_0.projectors_0.data_2[_S419].parallel_0) != u32(0))
                {
                    _S431 = true;
                }
                else
                {
                    _S431 = (_S436 <= _S424);
                }
            }
            else
            {
                _S431 = false;
            }
            var i_12 : u32;
            if(!_S431)
            {
                i_12 = _S428.skip_0;
            }
            else
            {
                i_12 = _S429;
            }
            i_11 = i_12;
            continue;
        }
        var _S438 : vec3<f32> = _S428.b_0 - _S428.a_0;
        var _S439 : vec3<f32> = _S428.c_0 - _S428.a_0;
        var _S440 : vec3<f32> = cross(_S421, _S439);
        var _S441 : f32 = dot(_S438, _S440);
        if(((abs(_S441)) <= (8.88178419700125232e-16f * dot(abs(_S438), abs(_S440)))))
        {
            i_11 = _S429;
            continue;
        }
        var _S442 : vec3<f32> = _S423 - _S428.a_0;
        var _S443 : vec3<f32> = cross(_S442, _S438);
        var _S444 : f32 = dot(_S442, _S440) / _S441;
        var _S445 : f32 = dot(_S421, _S443) / _S441;
        var _S446 : f32 = dot(_S439, _S443) / _S441;
        if((_S444 >= 0.0f))
        {
            _S430 = (_S445 >= 0.0f);
        }
        else
        {
            _S430 = false;
        }
        if(_S430)
        {
            _S431 = ((_S444 + _S445) <= 1.0f);
        }
        else
        {
            _S431 = false;
        }
        var _S447 : bool;
        if(_S431)
        {
            _S447 = (_S446 > 9.9999997473787516e-06f);
        }
        else
        {
            _S447 = false;
        }
        var _S448 : bool;
        if(_S447)
        {
            if((F_0.projectors_0.data_2[_S419].parallel_0) != u32(0))
            {
                _S448 = true;
            }
            else
            {
                _S448 = (_S446 < _S424);
            }
        }
        else
        {
            _S448 = false;
        }
        if(_S448)
        {
            return 1.0f - F_0.projectors_0.data_2[_S419].shadowIntensity_0;
        }
        i_11 = _S429;
    }
    return 1.0f;
}

fn surfaceColor_0( v_3 : VOut_0,  front_2 : bool,  sprite_0 : bool) -> vec4<f32>
{
    var _S449 : bool;
    var d_2 : vec3<f32>;
    var i_13 : u32;
    var _S450 : VOut_0 = v_3;
    var _S451 : bool;
    if(shadowPass)
    {
        _S451 = (I_0.alphaMode_0) != u32(2);
    }
    else
    {
        _S451 = false;
    }
    if(_S451)
    {
        return vec4<f32>(0.0f);
    }
    if((((I_0.coords3_0) & (u32(32)))) != u32(0))
    {
        var _S452 : vec4<f32> = select(vec4<f32>(1.0f), _S450.weights_0, (_S450.weights_0) != vec4<f32>(0.0f));
        _S450.uv01_0 = _S450.uv01_0 / _S452.xxyy;
        _S450.uv23_0 = _S450.uv23_0 / _S452.zzww;
        _S450.tc3a_0 = _S450.tc3a_0 / vec3<f32>(_S452.x);
        _S450.tc3b_0 = _S450.tc3b_0 / vec3<f32>(_S452.y);
        _S450.tc3c_0 = _S450.tc3c_0 / vec3<f32>(_S452.z);
        _S450.tc3d_0 = _S450.tc3d_0 / vec3<f32>(_S452.w);
    }
    var _S453 : vec4<f32> = dpdxFine(_S450.uv01_0);
    var _S454 : vec4<f32> = dpdyFine(_S450.uv01_0);
    var _S455 : vec4<f32> = dpdxFine(_S450.uv23_0);
    var _S456 : vec4<f32> = dpdyFine(_S450.uv23_0);
    var _S457 : vec3<f32> = dpdxFine(_S450.posEye_0);
    var _S458 : vec3<f32> = dpdyFine(_S450.posEye_0);
    var _S459 : vec2<f32> = _S450.uv01_0.zw;
    var _S460 : vec2<f32> = _S450.uv23_0.xy;
    var _S461 : vec2<f32> = _S450.uv23_0.zw;
    var uvs_0 : array<vec2<f32>, i32(4)>;
    uvs_0[i32(0)] = _S450.uv01_0.xy;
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
        var _S468 : vec2<f32> = vec2<f32>(_S450.clip_1.x, f32(I_0.framebufferHeight_0) - _S450.clip_1.y);
        var _S469 : f32 = _S450.uv01_0.z;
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
            uvs_0[k_4] = (_S468 - _S450.uv01_0.xy) * vec2<f32>(_S469);
            dxs_0[k_4] = vec2<f32>(_S469, 0.0f);
            dys_0[k_4] = vec2<f32>(0.0f, _S469);
            k_4 = k_4 + u32(1);
        }
    }
    var _S470 : vec3<f32> = dpdxFine(_S450.normalEye_0);
    var _S471 : vec3<f32> = dpdyFine(_S450.normalEye_0);
    var _S472 : vec3<f32> = dpdxFine(_S450.posLocal_0);
    var _S473 : vec3<f32> = dpdyFine(_S450.posLocal_0);
    var _S474 : vec3<f32> = dpdxFine(_S450.normalLocal_0);
    var _S475 : vec3<f32> = dpdyFine(_S450.normalLocal_0);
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
    var _S477 : array<vec3<f32>, i32(4)> = array<vec3<f32>, i32(4)>( _S450.tc3a_0, _S450.tc3b_0, _S450.tc3c_0, _S450.tc3d_0 );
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
    var normalUV_0 : vec2<f32> = uvs_0[_S479];
    k_4 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S451 = (k_4 < u32(10));
        }
        else
        {
            _S451 = false;
        }
        if(_S451)
        {
        }
        else
        {
            break;
        }
        var _S480 : u32 = k_4;
        var _S481 : u32 = min(T_0.t_0.data_5[_S480].channel_0, u32(3));
        var _S482 : u32 = T_0.t_0.data_5[_S480].genMode_0;
        var _S483 : bool = (((((I_0.coords3_0) >> (_S481))) & (u32(1)))) != u32(0);
        var duvx_1 : vec2<f32>;
        var duvy_1 : vec2<f32>;
        var normalUV_1 : vec2<f32>;
        if((T_0.t_0.data_5[_S480].kind_0) == u32(1))
        {
            if(_S482 != u32(0))
            {
                var d_3 : vec3<f32> = genVec_0(_S482, k_4, _S450.posEye_0, _S450.normalEye_0, _S450.posLocal_0, _S450.normalLocal_0, front_2);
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
                    d_2 = (((eyeToWorld_1) * (genVec_0(u32(4), k_4, _S450.posEye_0, _S450.normalEye_0, _S450.posLocal_0, _S450.normalLocal_0, front_2))));
                }
            }
            var _S484 : vec4<f32> = (((mat4x4<f32>(T_0.t_0.data_5[_S480].m3d_0.data_1[i32(0)][i32(0)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(0)][i32(1)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(0)][i32(2)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(0)][i32(3)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(1)][i32(0)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(1)][i32(1)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(1)][i32(2)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(1)][i32(3)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(2)][i32(0)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(2)][i32(1)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(2)][i32(2)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(2)][i32(3)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(3)][i32(0)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(3)][i32(1)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(3)][i32(2)], T_0.t_0.data_5[_S480].m3d_0.data_1[i32(3)][i32(3)])) * (vec4<f32>(d_2, 1.0f))));
            var _S485 : f32 = _S484.w;
            texels_0[k_4] = sampleCube_0(k_4, _S484.xyz / vec3<f32>(select(1.0f, _S485, _S485 != 0.0f)));
            duvx_1 = duvx_0;
            duvy_1 = duvy_0;
            normalUV_1 = normalUV_0;
        }
        else
        {
            if((T_0.t_0.data_5[_S480].kind_0) == u32(2))
            {
                var _S486 : vec3<f32> = vec3<f32>(uvs_0[_S481], 0.0f);
                if(_S483)
                {
                    _S449 = true;
                }
                else
                {
                    _S449 = (I_0.coords3_0) == u32(16);
                }
                if(_S449)
                {
                    d_2 = _S477[_S481];
                }
                else
                {
                    if(_S482 != u32(0))
                    {
                        d_2 = vec3<f32>(genUv_0(k_4, _S450.posEye_0, _S450.normalEye_0, _S450.posLocal_0, _S450.normalLocal_0, front_2), 0.0f);
                    }
                    else
                    {
                        d_2 = _S486;
                    }
                }
                var _S487 : u32 = k_4;
                var _S488 : vec4<f32> = sample3D_0(k_4, d_2);
                texels_0[_S487] = _S488;
                duvx_1 = duvx_0;
                duvy_1 = duvy_0;
                normalUV_1 = normalUV_0;
            }
            else
            {
                var _S489 : vec2<f32> = uvs_0[_S481];
                var ux_0 : vec2<f32> = dxs_0[_S481];
                var uy_0 : vec2<f32> = dys_0[_S481];
                var uv_7 : vec2<f32>;
                var ux_1 : vec2<f32>;
                var uy_1 : vec2<f32>;
                if(sprite_0)
                {
                    var uv_8 : vec2<f32> = transformUv_0(k_4, uvs_0[_S481]);
                    var _S490 : vec2<f32> = transformUv_0(k_4, uvs_0[_S481] + ux_0) - uv_8;
                    var _S491 : vec2<f32> = transformUv_0(k_4, uvs_0[_S481] + uy_0) - uv_8;
                    uv_7 = uv_8;
                    ux_1 = _S490;
                    uy_1 = _S491;
                }
                else
                {
                    if(_S482 != u32(0))
                    {
                        var uv_9 : vec2<f32> = genUv_0(k_4, _S450.posEye_0, _S450.normalEye_0, _S450.posLocal_0, _S450.normalLocal_0, front_2);
                        var _S492 : vec2<f32> = genUv_0(k_4, _S450.posEye_0 + _S457, _S450.normalEye_0 + _S470, _S450.posLocal_0 + _S472, _S450.normalLocal_0 + _S474, front_2) - uv_9;
                        var _S493 : vec2<f32> = genUv_0(k_4, _S450.posEye_0 + _S458, _S450.normalEye_0 + _S471, _S450.posLocal_0 + _S473, _S450.normalLocal_0 + _S475, front_2) - uv_9;
                        uv_7 = uv_9;
                        ux_1 = _S492;
                        uy_1 = _S493;
                    }
                    else
                    {
                        uv_7 = _S489;
                        ux_1 = ux_0;
                        uy_1 = uy_0;
                    }
                }
                var _S494 : u32 = k_4;
                var _S495 : vec4<f32> = sampleTex_0(k_4, uv_7, ux_1, uy_1);
                texels_0[_S494] = _S495;
                if(k_4 == u32(4))
                {
                    duvx_1 = ux_1;
                    duvy_1 = uy_1;
                    normalUV_1 = uv_7;
                }
                else
                {
                    duvx_1 = duvx_0;
                    duvy_1 = duvy_0;
                    normalUV_1 = normalUV_0;
                }
            }
        }
        var _S496 : u32 = k_4 + u32(1);
        duvx_0 = duvx_1;
        duvy_0 = duvy_1;
        normalUV_0 = normalUV_1;
        k_4 = _S496;
    }
    var _S497 : vec4<f32> = I_0.material_0.diffuse_0;
    var _S498 : vec3<f32> = I_0.material_0.emissive_0;
    var _S499 : f32 = I_0.material_0.ambientIntensity_0;
    var _S500 : vec3<f32> = I_0.material_0.specular_0;
    var _S501 : f32 = I_0.material_0.shininess_0;
    var _S502 : f32 = I_0.material_0.metallic_0;
    var _S503 : f32 = I_0.material_0.roughness_0;
    var _S504 : f32 = I_0.material_0.normalScale_0;
    var _S505 : f32 = I_0.material_0.occlusionStrength_0;
    var _S506 : bool = !front_2;
    if(_S506)
    {
        _S451 = (I_0.hasBack_0) != u32(0);
    }
    else
    {
        _S451 = false;
    }
    var m_3 : Material_0;
    if(_S451)
    {
        m_3.diffuse_0 = I_0.backMaterial_0.diffuse_0;
        m_3.emissive_0 = I_0.backMaterial_0.emissive_0;
        m_3.ambientIntensity_0 = I_0.backMaterial_0.ambientIntensity_0;
        m_3.specular_0 = I_0.backMaterial_0.specular_0;
        m_3.shininess_0 = I_0.backMaterial_0.shininess_0;
        m_3.metallic_0 = I_0.backMaterial_0.metallic_0;
        m_3.roughness_0 = I_0.backMaterial_0.roughness_0;
        m_3.normalScale_0 = I_0.backMaterial_0.normalScale_0;
        m_3.occlusionStrength_0 = I_0.backMaterial_0.occlusionStrength_0;
    }
    else
    {
        m_3.diffuse_0 = _S497;
        m_3.emissive_0 = _S498;
        m_3.ambientIntensity_0 = _S499;
        m_3.specular_0 = _S500;
        m_3.shininess_0 = _S501;
        m_3.metallic_0 = _S502;
        m_3.roughness_0 = _S503;
        m_3.normalScale_0 = _S504;
        m_3.occlusionStrength_0 = _S505;
    }
    var _S507 : bool = (I_0.shading_0) == u32(1);
    if(!classicSurface)
    {
        _S451 = (I_0.shading_0) == u32(2);
    }
    else
    {
        _S451 = false;
    }
    var _S508 : Material_0 = m_3;
    var base_2 : vec3<f32> = select(select(m_3.diffuse_0.xyz, m_3.emissive_0, _S507), _S450.color_2.xyz, (I_0.hasColors_0) != u32(0));
    var _S509 : vec4<f32> = vec4<f32>(base_2, select(m_3.diffuse_0.w, _S450.color_2.w, (I_0.hasColors_0) == u32(2)));
    if(classicSurface)
    {
        _S449 = (T_0.stages_0) != u32(0);
    }
    else
    {
        _S449 = false;
    }
    var acc_0 : vec4<f32>;
    if(_S449)
    {
        var _S510 : vec4<f32> = at_3(u32(0), u32(0), _S450.uv01_0.xy, false);
        acc_0 = clamp(_S510 * _S509, _S478, vec4<f32>(1.0f));
    }
    else
    {
        acc_0 = _S509;
    }
    k_4 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S449 = (k_4 < (T_0.stages_0));
        }
        else
        {
            _S449 = false;
        }
        if(_S449)
        {
        }
        else
        {
            break;
        }
        var _S511 : u32 = k_4;
        var _S512 : u32 = T_0.t_0.data_5[_S511].source_0;
        var a2_1 : vec4<f32>;
        if((T_0.t_0.data_5[_S511].source_0) == u32(1))
        {
            a2_1 = vec4<f32>(base_2, _S509.w);
        }
        else
        {
            if(_S512 == u32(2))
            {
                a2_1 = vec4<f32>(select(m_3.specular_0, vec3<f32>(1.0f), (I_0.shading_0) != u32(0)), _S509.w);
            }
            else
            {
                if(_S512 == u32(3))
                {
                    a2_1 = T_0.t_0.data_5[_S511].factor_0;
                }
                else
                {
                    a2_1 = acc_0;
                }
            }
        }
        var _S513 : f32 = _S509.w;
        var _S514 : f32 = T_0.t_0.data_5[_S511].factor_0.w;
        var acc_1 : vec4<f32> = vec4<f32>(combine_0(T_0.t_0.data_5[_S511].modeRGB_0, texels_0[k_4], a2_1, acc_0, _S513, _S514).xyz, combine_0(T_0.t_0.data_5[_S511].modeA_0, texels_0[k_4], a2_1, acc_0, _S513, _S514).w);
        var _S515 : u32 = T_0.t_0.data_5[_S511].func_0;
        if((T_0.t_0.data_5[_S511].func_0) == u32(1))
        {
            acc_0 = vec4<f32>(1.0f) - acc_1;
        }
        else
        {
            var acc_2 : vec4<f32>;
            if(_S515 == u32(2))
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
        _S449 = (I_0.alphaMode_0) == u32(2);
    }
    else
    {
        _S449 = false;
    }
    if(_S449)
    {
        _S449 = (alpha_0 < (I_0.alphaCutoff_0));
    }
    else
    {
        _S449 = false;
    }
    if(_S449)
    {
        discard;
    }
    if(shadowPass)
    {
        return _S478;
    }
    if(_S507)
    {
        return vec4<f32>(clamp(applyFog_0(base_3, _S450.posEye_0, _S450.fogDepth_0), vec3<f32>(0.0f), vec3<f32>(1.0f)), alpha_0);
    }
    var Ngeo_0 : vec3<f32> = normalize(_S450.normalEye_0);
    if(_S506)
    {
        d_2 = - Ngeo_0;
    }
    else
    {
        d_2 = Ngeo_0;
    }
    if((I_0.hasNormals_0) == u32(0))
    {
        d_2 = normalize(cross(_S458, _S457));
    }
    var N_3 : vec3<f32>;
    if(mapped_0(u32(4)))
    {
        var tsN_0 : vec3<f32> = texels_0[i32(4)].xyz * vec3<f32>(2.0f) - vec3<f32>(1.0f);
        var tsN_1 : vec3<f32> = normalize(vec3<f32>(tsN_0.xy * vec2<f32>(m_3.normalScale_0), tsN_0.z));
        var _S516 : vec2<f32> = max(max(abs(duvx_0), abs(duvy_0)), vec2<f32>(9.99999991097578965e-38f));
        var _S517 : vec2<f32> = duvx_0 / _S516;
        var _S518 : vec2<f32> = duvy_0 / _S516;
        var _S519 : vec2<f32> = vec2<f32>(9.99999997475242708e-07f) * abs(normalUV_0) / _S516 + vec2<f32>(2.384185791015625e-07f) * (abs(_S517) * vec2<f32>(F_0.viewport_0.x) + abs(_S518) * vec2<f32>(F_0.viewport_0.y));
        var _S520 : f32 = _S517.x;
        var _S521 : f32 = _S518.y;
        var _S522 : f32 = _S517.y;
        var _S523 : f32 = _S518.x;
        var _S524 : f32 = _S520 * _S521 - _S522 * _S523;
        if(((abs(_S524)) > (9.99999997475242708e-07f + _S519.x + _S519.y)))
        {
            var _S525 : vec3<f32> = vec3<f32>(f32((i32(sign((_S524))))));
            var Tg_0 : vec3<f32> = normalize((_S457 * vec3<f32>(_S521) - _S458 * vec3<f32>(_S522)) * _S525);
            var Tg_1 : vec3<f32> = normalize(Tg_0 - vec3<f32>(dot(Tg_0, d_2)) * d_2);
            var B_0 : vec3<f32> = cross(d_2, Tg_1);
            if(((dot(B_0, (_S458 * vec3<f32>(_S520) - _S457 * vec3<f32>(_S523)) * _S525)) < 0.0f))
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
    else
    {
        N_3 = d_2;
    }
    var _S526 : vec3<f32> = normalize(- _S450.posEye_0);
    var emissive_1 : vec3<f32>;
    if(mapped_0(u32(5)))
    {
        emissive_1 = _S508.emissive_0 * texels_0[i32(5)].xyz;
    }
    else
    {
        emissive_1 = _S508.emissive_0;
    }
    var _S527 : vec3<f32> = vec3<f32>(0.0f);
    var S_2 : Surface_0 = Surface_x24init_0(_S527, _S527, _S527, _S527, _S527, 0.0f, false, 0.0f, _S527, _S527, 0.0f);
    S_2.N_0 = N_3;
    S_2.V_0 = _S526;
    S_2.base_0 = base_3;
    S_2.physical_0 = _S451;
    S_2.specCol_0 = m_3.specular_0;
    if(!_S451)
    {
        _S449 = mapped_0(u32(6));
    }
    else
    {
        _S449 = false;
    }
    if(_S449)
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
    var _S528 : Material_0 = m_3;
    var _S529 : Material_0 = m_3;
    if(_S451)
    {
        _S449 = mapped_0(u32(6));
    }
    else
    {
        _S449 = false;
    }
    var roughness_3 : f32;
    var metallic_1 : f32;
    if(_S449)
    {
        var metallic_2 : f32 = _S528.metallic_0 * texels_0[i32(6)].z;
        roughness_3 = _S529.roughness_0 * texels_0[i32(6)].y;
        metallic_1 = metallic_2;
    }
    else
    {
        roughness_3 = _S529.roughness_0;
        metallic_1 = _S528.metallic_0;
    }
    var _S530 : f32 = max(roughness_3 * roughness_3, 0.0010000000474974513f);
    S_2.alpha2_0 = _S530 * _S530;
    S_2.NdV_0 = max(dot(N_3, _S526), 0.0f);
    S_2.F0_0 = mix(vec3<f32>(0.039999999105930328f), base_3, vec3<f32>(metallic_1));
    S_2.diffColor_0 = vec3<f32>((1.0f - metallic_1)) * base_3;
    var _S531 : u32 = lightIndices_0[I_0.lightStart_0];
    var j_2 : u32 = u32(0);
    var lit_0 : vec3<f32> = _S527;
    loop
    {
        if((j_2 < (_S531 + F_0.headlight_0)))
        {
        }
        else
        {
            break;
        }
        var _S532 : u32 = F_0.numLights_0;
        if((j_2 < _S531))
        {
            i_13 = lightIndices_0[I_0.lightStart_0 + u32(1) + j_2];
        }
        else
        {
            i_13 = _S532;
        }
        var _S533 : Light_std430_0 = lights_0[i_13];
        var att_1 : f32 = 1.0f;
        var L_2 : vec3<f32>;
        var _S534 : bool = resolveLight_0(&(_S533), _S450.posEye_0, &(L_2), &(att_1));
        if(!_S534)
        {
            j_2 = j_2 + u32(1);
            continue;
        }
        var _S535 : u32 = _S533.faceCount_0;
        if((_S533.faceCount_0) != u32(0))
        {
            att_1 = att_1 * visibility_0(_S533.firstFace_0, _S535, _S533.shadowIntensity_1, _S450.posEye_0, d_2);
        }
        lit_0 = lit_0 + lightTerm_0(S_2, L_2, _S533.color_1 * vec3<f32>(att_1), _S533.ambient_1 * vec3<f32>(att_1));
        j_2 = j_2 + u32(1);
    }
    i_13 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S449 = (i_13 < (F_0.numProjectors_0));
        }
        else
        {
            _S449 = false;
        }
        if(_S449)
        {
        }
        else
        {
            break;
        }
        if((((I_0.projectorMask_0) & (((u32(1) << (i_13)))))) == u32(0))
        {
            i_13 = i_13 + u32(1);
            continue;
        }
        var _S536 : u32 = i_13;
        var filt_0 : vec3<f32>;
        var _S537 : bool = projected_0(i_13, _S450.posWorld_0, &(filt_0));
        if(!_S537)
        {
            i_13 = i_13 + u32(1);
            continue;
        }
        var _S538 : bool = (F_0.projectors_0.data_2[_S536].parallel_0) != u32(0);
        var _S539 : vec3<f32> = F_0.projectors_0.data_2[_S536].at_0.xyz;
        var _S540 : vec3<f32> = select(_S539 - _S450.posEye_0, - _S539, _S538);
        var _S541 : f32 = length(_S540);
        var _S542 : vec3<f32> = select(_S527, _S540 / vec3<f32>(_S541), (_S541 > 9.999999960041972e-13f));
        if(((F_0.projectors_0.data_2[_S536].shadowIntensity_0) > 0.0f))
        {
            var _S543 : f32 = projectorVisibility_0(i_13, _S450.posEye_0, _S542, _S541);
            filt_0 = filt_0 * vec3<f32>(_S543);
        }
        lit_0 = lit_0 + lightTerm_0(S_2, select(select(vec3<f32>(0.0f, 0.0f, 1.0f), _S540 * vec3<f32>((1.0f / _S541)), (_S541 > 9.99999997475242708e-07f)), _S542, _S538), F_0.projectors_0.data_2[_S536].color_0.xyz * filt_0, F_0.projectors_0.data_2[_S536].ambient_0.xyz * filt_0);
        i_13 = i_13 + u32(1);
    }
    if(environmentLighting)
    {
        var _S544 : vec3<f32> = (((mat3x3<f32>(F_0.eyeToWorld_0.data_3[i32(0)][i32(0)], F_0.eyeToWorld_0.data_3[i32(0)][i32(1)], F_0.eyeToWorld_0.data_3[i32(0)][i32(2)], F_0.eyeToWorld_0.data_3[i32(1)][i32(0)], F_0.eyeToWorld_0.data_3[i32(1)][i32(1)], F_0.eyeToWorld_0.data_3[i32(1)][i32(2)], F_0.eyeToWorld_0.data_3[i32(2)][i32(0)], F_0.eyeToWorld_0.data_3[i32(2)][i32(1)], F_0.eyeToWorld_0.data_3[i32(2)][i32(2)])) * (N_3)));
        var _S545 : vec3<f32> = (((mat3x3<f32>(F_0.eyeToWorld_0.data_3[i32(0)][i32(0)], F_0.eyeToWorld_0.data_3[i32(0)][i32(1)], F_0.eyeToWorld_0.data_3[i32(0)][i32(2)], F_0.eyeToWorld_0.data_3[i32(1)][i32(0)], F_0.eyeToWorld_0.data_3[i32(1)][i32(1)], F_0.eyeToWorld_0.data_3[i32(1)][i32(2)], F_0.eyeToWorld_0.data_3[i32(2)][i32(0)], F_0.eyeToWorld_0.data_3[i32(2)][i32(1)], F_0.eyeToWorld_0.data_3[i32(2)][i32(2)])) * (reflect(- _S526, N_3))));
        j_2 = u32(0);
        loop
        {
            if((j_2 < (I_0.envCount_0)))
            {
            }
            else
            {
                break;
            }
            var lit_1 : vec3<f32> = lit_0 + environmentTerm_0(envIndices_0[I_0.envStart_0 + j_2], S_2, roughness_3, _S544, _S545);
            j_2 = j_2 + u32(1);
            lit_0 = lit_1;
        }
    }
    if(mapped_0(u32(7)))
    {
        lit_0 = lit_0 * vec3<f32>(mix(1.0f, texels_0[i32(7)].x, m_3.occlusionStrength_0));
    }
    var lit_2 : vec3<f32> = lit_0 + emissive_1;
    if(_S451)
    {
        lit_0 = linearToSrgb_0(lit_2);
    }
    else
    {
        lit_0 = lit_2;
    }
    return vec4<f32>(applyFog_0(lit_0, _S450.posEye_0, _S450.fogDepth_0), alpha_0);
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
    var _S546 : vec3<i32> = vec3<i32>(clamp(at_4, vec2<i32>(i32(0)), size_3(glyphAtlas_0) - vec2<i32>(i32(1))), i32(0));
    var _S547 : vec4<f32> = (textureLoad((glyphAtlas_0), ((_S546)).xy, ((_S546)).z));
    return min(_S547.x, _S547.w);
}

fn glyphCoverage_0( uv_10 : vec2<f32>) -> f32
{
    var _S548 : vec2<f32> = vec2<f32>(0.5f);
    var _S549 : vec2<f32> = vec2<f32>(size_3(glyphAtlas_0));
    var _S550 : vec2<f32> = clamp(uv_10, _S548 / _S549, vec2<f32>(1.0f) - _S548 / _S549) * _S549 - _S548;
    var _S551 : vec2<f32> = floor(_S550);
    var _S552 : vec2<i32> = vec2<i32>(_S551);
    var _S553 : vec2<f32> = _S550 - _S551;
    var _S554 : f32 = _S553.x;
    return mix(mix(ink_0(_S552), ink_0(_S552 + vec2<i32>(i32(1), i32(0))), _S554), mix(ink_0(_S552 + vec2<i32>(i32(0), i32(1))), ink_0(_S552 + vec2<i32>(i32(1), i32(1))), _S554), _S553.y);
}

fn cutAway_0( v_4 : VOut_0) -> bool
{
    if(fullCoverage)
    {
        return false;
    }
    var k_5 : u32 = u32(0);
    loop
    {
        if((k_5 < (I_0.clipCount_0)))
        {
        }
        else
        {
            break;
        }
        if(((dot(I_0.clip_0[k_5], vec4<f32>(v_4.posWorld_0, 1.0f))) < 0.0f))
        {
            return true;
        }
        k_5 = k_5 + u32(1);
    }
    var _S555 : bool;
    if(!smoothText)
    {
        _S555 = (I_0.glyph_0) != u32(0);
    }
    else
    {
        _S555 = false;
    }
    if(_S555)
    {
        _S555 = ((glyphCoverage_0(v_4.uv23_0.zw)) < 0.5f);
    }
    else
    {
        _S555 = false;
    }
    return _S555;
}

fn shade_0( v_5 : VOut_0,  front_3 : bool,  sprite_1 : bool) -> vec4<f32>
{
    var _S556 : vec4<f32> = surfaceColor_0(v_5, front_3, sprite_1);
    if(cutAway_0(v_5))
    {
        discard;
    }
    return _S556;
}

override premultiply : bool = false;

fn storedBytes_0( c_17 : vec4<f32>) -> vec4<f32>
{
    var _S557 : vec4<f32> = vec4<f32>(255.0f);
    return floor(clamp(c_17, vec4<f32>(0.0f), vec4<f32>(1.0f)) * _S557 + vec4<f32>(0.5f)) / _S557;
}

fn primColor_0( c_18 : vec4<f32>) -> vec4<f32>
{
    var _S558 : bool;
    if(premultiply)
    {
        _S558 = (I_0.primitiveBlend_0) != u32(0);
    }
    else
    {
        _S558 = false;
    }
    if(_S558)
    {
        var _S559 : f32 = c_18.w;
        return vec4<f32>(c_18.xyz * vec3<f32>(_S559), _S559);
    }
    if(!byteTarget)
    {
        _S558 = true;
    }
    else
    {
        _S558 = (I_0.primitiveBlend_0) != u32(0);
    }
    if(_S558)
    {
        return c_18;
    }
    return storedBytes_0(c_18);
}

fn fsStamp_0( v_6 : ptr<function, VOut_0>) -> vec4<f32>
{
    var _S560 : bool;
    if((I_0.hasNormals_0) != u32(0))
    {
        _S560 = true;
    }
    else
    {
        _S560 = (I_0.pointSprite_0) != u32(0);
    }
    if(_S560)
    {
        var _S561 : vec4<f32> = shade_0((*v_6), true, (I_0.pointSprite_0) != u32(0));
        return primColor_0(_S561);
    }
    return primColor_0(vec4<f32>(select(I_0.material_0.emissive_0, (*v_6).color_2.xyz, (I_0.hasColors_0) != u32(0)), select(I_0.material_0.diffuse_0.w, (*v_6).color_2.w, (I_0.hasColors_0) == u32(2))));
}

struct pixelOutput_0
{
    @location(0) output_1 : vec4<f32>,
};

struct pixelInput_0
{
    @location(0) posEye_7 : vec3<f32>,
    @location(1) normalEye_5 : vec3<f32>,
    @location(2) color_6 : vec4<f32>,
    @location(3) posWorld_2 : vec3<f32>,
    @location(4) fogDepth_5 : f32,
    @location(5) uv01_5 : vec4<f32>,
    @location(6) uv23_5 : vec4<f32>,
    @location(7) posLocal_2 : vec3<f32>,
    @location(8) normalLocal_2 : vec3<f32>,
    @location(9) tc3a_4 : vec3<f32>,
    @location(10) tc3b_4 : vec3<f32>,
    @location(11) tc3c_4 : vec3<f32>,
    @location(12) tc3d_4 : vec3<f32>,
    @location(13) weights_5 : vec4<f32>,
};

@fragment
fn fsStamp( _S562 : pixelInput_0, @builtin(position) clip_5 : vec4<f32>) -> pixelOutput_0
{
    var _S563 : VOut_0 = VOut_0( clip_5, _S562.posEye_7, _S562.normalEye_5, _S562.color_6, _S562.posWorld_2, _S562.fogDepth_5, _S562.uv01_5, _S562.uv23_5, _S562.posLocal_2, _S562.normalLocal_2, _S562.tc3a_4, _S562.tc3b_4, _S562.tc3c_4, _S562.tc3d_4, _S562.weights_5 );
    var _S564 : bool;
    if((I_0.hasNormals_0) != u32(0))
    {
        _S564 = true;
    }
    else
    {
        _S564 = (I_0.pointSprite_0) != u32(0);
    }
    if(_S564)
    {
        var _S565 : vec4<f32> = shade_0(_S563, true, (I_0.pointSprite_0) != u32(0));
        var _S566 : pixelOutput_0 = pixelOutput_0( primColor_0(_S565) );
        return _S566;
    }
    var _S567 : pixelOutput_0 = pixelOutput_0( primColor_0(vec4<f32>(select(I_0.material_0.emissive_0, _S562.color_6.xyz, (I_0.hasColors_0) != u32(0)), select(I_0.material_0.diffuse_0.w, _S562.color_6.w, (I_0.hasColors_0) == u32(2)))) );
    return _S567;
}

fn segmentOn_0( v_7 : VOut_0) -> bool
{
    var _S568 : bool;
    var _S569 : vec2<f32> = v_7.uv01_0.xy;
    var _S570 : vec2<f32> = v_7.uv01_0.zw;
    var _S571 : u32 = u32(v_7.uv23_0.y + 0.5f);
    var _S572 : f32 = select(0.0f, stampSide_0(I_0.lineWidth_0) * 0.5f, wideLine);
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
        var _S573 : i32 = k_6;
        var _S574 : f32 = abs(_S570[k_6]);
        if((_S574 < 0.0010000000474974513f))
        {
            _S568 = true;
        }
        else
        {
            if(!wideLine)
            {
                _S568 = (_S574 < (abs(_S570[i32(1) - k_6])));
            }
            else
            {
                _S568 = false;
            }
        }
        if(_S568)
        {
            k_6 = k_6 + i32(1);
            continue;
        }
        var _S575 : f32 = _S569[k_6] / _S570[_S573];
        var _S576 : f32 = _S572 / _S574;
        var _S577 : f32 = min(last_0, _S575 + _S576);
        first_2 = max(first_2, _S575 - _S576);
        last_0 = _S577;
        k_6 = k_6 + i32(1);
    }
    var _S578 : f32 = length(_S570);
    var _S579 : f32 = v_7.uv23_0.x;
    var _S580 : f32 = v_7.uv23_0.z;
    if(linetypeOn_0(_S571, _S579 + first_2 * _S578, _S580))
    {
        _S568 = true;
    }
    else
    {
        _S568 = linetypeOn_0(_S571, _S579 + last_0 * _S578, _S580);
    }
    return _S568;
}

struct pixelOutput_1
{
    @location(0) output_2 : vec4<f32>,
};

struct pixelInput_1
{
    @location(0) posEye_8 : vec3<f32>,
    @location(1) normalEye_6 : vec3<f32>,
    @location(2) color_7 : vec4<f32>,
    @location(3) posWorld_3 : vec3<f32>,
    @location(4) fogDepth_6 : f32,
    @location(5) uv01_6 : vec4<f32>,
    @location(6) uv23_6 : vec4<f32>,
    @location(7) posLocal_3 : vec3<f32>,
    @location(8) normalLocal_3 : vec3<f32>,
    @location(9) tc3a_5 : vec3<f32>,
    @location(10) tc3b_5 : vec3<f32>,
    @location(11) tc3c_5 : vec3<f32>,
    @location(12) tc3d_5 : vec3<f32>,
    @location(13) weights_6 : vec4<f32>,
};

@fragment
fn fsSegment( _S581 : pixelInput_1, @builtin(position) clip_6 : vec4<f32>) -> pixelOutput_1
{
    var _S582 : VOut_0;
    _S582.clip_1 = clip_6;
    _S582.posEye_0 = _S581.posEye_8;
    _S582.normalEye_0 = _S581.normalEye_6;
    _S582.color_2 = _S581.color_7;
    _S582.posWorld_0 = _S581.posWorld_3;
    _S582.fogDepth_0 = _S581.fogDepth_6;
    _S582.uv01_0 = _S581.uv01_6;
    _S582.uv23_0 = _S581.uv23_6;
    _S582.posLocal_0 = _S581.posLocal_3;
    _S582.normalLocal_0 = _S581.normalLocal_3;
    _S582.tc3a_0 = _S581.tc3a_5;
    _S582.tc3b_0 = _S581.tc3b_5;
    _S582.tc3c_0 = _S581.tc3c_5;
    _S582.tc3d_0 = _S581.tc3d_5;
    _S582.weights_0 = _S581.weights_6;
    var _S583 : bool;
    if(((_S582.uv23_0.y) < 1.5f))
    {
        _S583 = true;
    }
    else
    {
        _S583 = segmentOn_0(_S582);
    }
    var _S584 : vec4<f32> = vec4<f32>(0.0f);
    _S582.uv01_0 = _S584;
    _S582.uv23_0 = _S584;
    var _S585 : VOut_0 = _S582;
    var _S586 : vec4<f32> = fsStamp_0(&(_S585));
    if(!_S583)
    {
        discard;
    }
    var _S587 : pixelOutput_1 = pixelOutput_1( _S586 );
    return _S587;
}

fn hatchAt_0( pos_1 : vec2<f32>,  height_0 : i32) -> bool
{
    var _S588 : i32 = i32(pos_1.x);
    var _S589 : i32 = height_0 - i32(1) - i32(pos_1.y);
    var _S590 : bool = (_S588 % i32(8)) == i32(0);
    var _S591 : bool = (_S589 % i32(8)) == i32(0);
    var _S592 : bool = ((_S588 - _S589) % i32(8)) == i32(0);
    var _S593 : bool = ((_S588 + _S589) % i32(8)) == i32(0);
    var _S594 : bool;
    switch(I_0.hatchStyle_0)
    {
    case i32(2):
        {
            return _S590;
        }
    case i32(3):
        {
            return _S592;
        }
    case i32(4):
        {
            return _S593;
        }
    case i32(5):
        {
            if(_S590)
            {
                _S594 = true;
            }
            else
            {
                _S594 = _S591;
            }
            return _S594;
        }
    case i32(6):
        {
            if(_S592)
            {
                _S594 = true;
            }
            else
            {
                _S594 = _S593;
            }
            return _S594;
        }
    default :
        {
            return _S591;
        }
    }
}

fn triangleColor_0( v_8 : VOut_0,  front_4 : bool) -> vec4<f32>
{
    var _S595 : vec4<f32> = shade_0(v_8, front_4, false);
    var _S596 : bool;
    if((I_0.hatched_0) != u32(0))
    {
        _S596 = hatchAt_0(v_8.clip_1.xy, I_0.framebufferHeight_0);
    }
    else
    {
        _S596 = false;
    }
    if(_S596)
    {
        return vec4<f32>(applyFog_0(I_0.hatchColor_0, v_8.posEye_0, v_8.fogDepth_0), _S595.w);
    }
    if(!fullCoverage)
    {
        _S596 = (I_0.filled_0) == u32(0);
    }
    else
    {
        _S596 = false;
    }
    if(_S596)
    {
        discard;
    }
    return _S595;
}

struct pixelOutput_2
{
    @location(0) output_3 : vec4<f32>,
};

struct pixelInput_2
{
    @location(0) posEye_9 : vec3<f32>,
    @location(1) normalEye_7 : vec3<f32>,
    @location(2) color_8 : vec4<f32>,
    @location(3) posWorld_4 : vec3<f32>,
    @location(4) fogDepth_7 : f32,
    @location(5) uv01_7 : vec4<f32>,
    @location(6) uv23_7 : vec4<f32>,
    @location(7) posLocal_4 : vec3<f32>,
    @location(8) normalLocal_4 : vec3<f32>,
    @location(9) tc3a_6 : vec3<f32>,
    @location(10) tc3b_6 : vec3<f32>,
    @location(11) tc3c_6 : vec3<f32>,
    @location(12) tc3d_6 : vec3<f32>,
    @location(13) weights_7 : vec4<f32>,
};

@fragment
fn fs( _S597 : pixelInput_2, @builtin(front_facing) front_5 : bool, @builtin(position) clip_7 : vec4<f32>) -> pixelOutput_2
{
    var _S598 : VOut_0 = VOut_0( clip_7, _S597.posEye_9, _S597.normalEye_7, _S597.color_8, _S597.posWorld_4, _S597.fogDepth_7, _S597.uv01_7, _S597.uv23_7, _S597.posLocal_4, _S597.normalLocal_4, _S597.tc3a_6, _S597.tc3b_6, _S597.tc3c_6, _S597.tc3d_6, _S597.weights_7 );
    var _S599 : vec4<f32> = triangleColor_0(_S598, front_5);
    var _S600 : pixelOutput_2 = pixelOutput_2( primColor_0(_S599) );
    return _S600;
}

struct pixelOutput_3
{
    @location(0) output_4 : vec4<f32>,
};

struct pixelInput_3
{
    @location(0) posEye_10 : vec3<f32>,
    @location(1) normalEye_8 : vec3<f32>,
    @location(2) color_9 : vec4<f32>,
    @location(3) posWorld_5 : vec3<f32>,
    @location(4) fogDepth_8 : f32,
    @location(5) uv01_8 : vec4<f32>,
    @location(6) uv23_8 : vec4<f32>,
    @location(7) posLocal_5 : vec3<f32>,
    @location(8) normalLocal_5 : vec3<f32>,
    @location(9) tc3a_7 : vec3<f32>,
    @location(10) tc3b_7 : vec3<f32>,
    @location(11) tc3c_7 : vec3<f32>,
    @location(12) tc3d_7 : vec3<f32>,
    @location(13) weights_8 : vec4<f32>,
};

@fragment
fn fsCorner( _S601 : pixelInput_3, @builtin(position) clip_8 : vec4<f32>) -> pixelOutput_3
{
    var _S602 : VOut_0 = VOut_0( clip_8, _S601.posEye_10, _S601.normalEye_8, _S601.color_9, _S601.posWorld_5, _S601.fogDepth_8, _S601.uv01_8, _S601.uv23_8, _S601.posLocal_5, _S601.normalLocal_5, _S601.tc3a_7, _S601.tc3b_7, _S601.tc3c_7, _S601.tc3d_7, _S601.weights_8 );
    var _S603 : vec4<f32> = triangleColor_0(_S602, ((dot(_S601.normalEye_8, _S601.posEye_10)) <= 0.0f));
    var _S604 : pixelOutput_3 = pixelOutput_3( primColor_0(_S603) );
    return _S604;
}

struct pixelOutput_4
{
    @location(0) output_5 : vec4<f32>,
};

struct pixelInput_4
{
    @location(0) posEye_11 : vec3<f32>,
    @location(1) normalEye_9 : vec3<f32>,
    @location(2) color_10 : vec4<f32>,
    @location(3) posWorld_6 : vec3<f32>,
    @location(4) fogDepth_9 : f32,
    @location(5) uv01_9 : vec4<f32>,
    @location(6) uv23_9 : vec4<f32>,
    @location(7) posLocal_6 : vec3<f32>,
    @location(8) normalLocal_6 : vec3<f32>,
    @location(9) tc3a_8 : vec3<f32>,
    @location(10) tc3b_8 : vec3<f32>,
    @location(11) tc3c_8 : vec3<f32>,
    @location(12) tc3d_8 : vec3<f32>,
    @location(13) weights_9 : vec4<f32>,
};

@fragment
fn fsText( _S605 : pixelInput_4, @builtin(front_facing) front_6 : bool, @builtin(sample_index) k_7 : u32, @builtin(position) clip_9 : vec4<f32>) -> pixelOutput_4
{
    var _S606 : VOut_0 = VOut_0( clip_9, _S605.posEye_11, _S605.normalEye_9, _S605.color_10, _S605.posWorld_6, _S605.fogDepth_9, _S605.uv01_9, _S605.uv23_9, _S605.posLocal_6, _S605.normalLocal_6, _S605.tc3a_8, _S605.tc3b_8, _S605.tc3c_8, _S605.tc3d_8, _S605.weights_9 );
    var _S607 : u32 = (k_7 & (u32(3)));
    var _S608 : vec2<f32> = _S605.uv23_9.zw;
    var _S609 : vec2<f32> = _S608 + dpdxFine(_S608) * vec2<f32>(samples_0[_S607].x) + dpdyFine(_S608) * vec2<f32>(samples_0[_S607].y);
    var _S610 : vec4<f32> = triangleColor_0(_S606, front_6);
    var _S611 : vec4<f32> = primColor_0(_S610);
    if(((glyphCoverage_0(_S609)) < 0.5f))
    {
        discard;
    }
    var _S612 : pixelOutput_4 = pixelOutput_4( _S611 );
    return _S612;
}

struct pixelInput_5
{
    @location(0) posEye_12 : vec3<f32>,
    @location(1) normalEye_10 : vec3<f32>,
    @location(2) color_11 : vec4<f32>,
    @location(3) posWorld_7 : vec3<f32>,
    @location(4) fogDepth_10 : f32,
    @location(5) uv01_10 : vec4<f32>,
    @location(6) uv23_10 : vec4<f32>,
    @location(7) posLocal_7 : vec3<f32>,
    @location(8) normalLocal_7 : vec3<f32>,
    @location(9) tc3a_9 : vec3<f32>,
    @location(10) tc3b_9 : vec3<f32>,
    @location(11) tc3c_9 : vec3<f32>,
    @location(12) tc3d_9 : vec3<f32>,
    @location(13) weights_10 : vec4<f32>,
};

@fragment
fn fsShadow( _S613 : pixelInput_5, @builtin(front_facing) front_7 : bool, @builtin(position) clip_10 : vec4<f32>)
{
    var _S614 : VOut_0 = VOut_0( clip_10, _S613.posEye_12, _S613.normalEye_10, _S613.color_11, _S613.posWorld_7, _S613.fogDepth_10, _S613.uv01_10, _S613.uv23_10, _S613.posLocal_7, _S613.normalLocal_7, _S613.tc3a_9, _S613.tc3b_9, _S613.tc3c_9, _S613.tc3d_9, _S613.weights_10 );
    var _S615 : bool;
    if((I_0.filled_0) == u32(0))
    {
        if((I_0.hatched_0) == u32(0))
        {
            _S615 = true;
        }
        else
        {
            _S615 = !hatchAt_0(clip_10.xy, i32(1024));
        }
    }
    else
    {
        _S615 = false;
    }
    if(_S615)
    {
        discard;
    }
    var _S616 : vec4<f32> = shade_0(_S614, front_7, false);
    return;
}

struct Triangle_0
{
    @builtin(position) clip_11 : vec4<f32>,
    @interpolate(flat) @location(0) ids_0 : vec3<u32>,
    @interpolate(flat) @location(1) sampleIndex_0 : u32,
    @interpolate(flat) @location(2) ends_0 : vec3<u32>,
    @interpolate(flat) @location(3) weights_11 : vec3<f32>,
    @interpolate(flat) @location(4) screen0_0 : vec4<f32>,
    @interpolate(flat) @location(5) screen1_0 : vec4<f32>,
    @interpolate(flat) @location(6) screen2_0 : vec4<f32>,
};

fn Triangle_x24init_0( clip_12 : vec4<f32>,  ids_1 : vec3<u32>,  sampleIndex_1 : u32,  ends_1 : vec3<u32>,  weights_12 : vec3<f32>,  screen0_1 : vec4<f32>,  screen1_1 : vec4<f32>,  screen2_1 : vec4<f32>) -> Triangle_0
{
    var _S617 : Triangle_0;
    _S617.clip_11 = clip_12;
    _S617.ids_0 = ids_1;
    _S617.sampleIndex_0 = sampleIndex_1;
    _S617.ends_0 = ends_1;
    _S617.weights_11 = weights_12;
    _S617.screen0_0 = screen0_1;
    _S617.screen1_0 = screen1_1;
    _S617.screen2_0 = screen2_1;
    return _S617;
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
    var _S618 : f32 = verts_0[vertexFloat_0(i_15, k_9)];
    var _S619 : bool;
    if(!wideVertex)
    {
        _S619 = true;
    }
    else
    {
        _S619 = (((I_0.coords3_0) & (u32(32)))) == u32(0);
    }
    if(_S619)
    {
        _S619 = true;
    }
    else
    {
        _S619 = (k_9 < u32(11));
    }
    if(_S619)
    {
        _S619 = true;
    }
    else
    {
        _S619 = (k_9 >= u32(31));
    }
    if(_S619)
    {
        return _S618;
    }
    return _S618 * verts_0[vertexFloat_0(i_15, u32(31) + select((k_9 - u32(19)) / u32(3), (k_9 - u32(11)) / u32(2), (k_9 < u32(19))))];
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
        var _S620 : u32 = u32(19) + u32(3) * k_10;
        tc3_1[k_10] = vec3<f32>(d_4[_S620], d_4[_S620 + u32(1)], d_4[_S620 + u32(2)]);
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

struct Corner_0
{
     a_9 : u32,
     b_7 : u32,
     t_5 : f32,
     clip_13 : vec4<f32>,
};

fn Corner_x24init_0( a_10 : u32,  b_8 : u32,  t_6 : f32,  clip_14 : vec4<f32>) -> Corner_0
{
    var _S621 : Corner_0;
    _S621.a_9 = a_10;
    _S621.b_7 = b_8;
    _S621.t_5 = t_6;
    _S621.clip_13 = clip_14;
    return _S621;
}

fn captureScreen_0( c_19 : vec4<f32>) -> vec4<f32>
{
    var _S622 : f32 = c_19.w;
    var _S623 : f32 = 1.0f / select(9.999999960041972e-13f, _S622, _S622 != 0.0f);
    var _S624 : vec3<f32> = c_19.xyz * vec3<f32>(_S623);
    var _S625 : vec2<f32> = vec2<f32>(0.5f);
    return vec4<f32>(F_0.origin_0 + (_S624.xy * _S625 + _S625) * F_0.viewport_0, _S624.z, _S623);
}

fn coveragePosition_0( c_20 : vec4<f32>) -> vec4<f32>
{
    var _S626 : vec2<f32> = captureScreen_0(c_20).xy - F_0.origin_0;
    var _S627 : vec2<f32> = vec2<f32>(16.0f);
    return vec4<f32>((vec2<f32>((vec2<i32>(sign((_S626))))) * floor(abs(_S626) * _S627 + vec2<f32>(0.5f)) / _S627 / F_0.viewport_0 * vec2<f32>(2.0f) - vec2<f32>(1.0f)) * vec2<f32>(c_20.w), c_20.zw);
}

fn clipTriangle_0( ids_2 : vec3<u32>,  i_17 : u32,  t_7 : ptr<function, Triangle_0>)
{
    var _S628 : array<vec4<f32>, i32(3)> = array<vec4<f32>, i32(3)>( captureVertex_0(ids_2.x).clip_1, captureVertex_0(ids_2.y).clip_1, captureVertex_0(ids_2.z).clip_1 );
    var _S629 : Corner_0 = Corner_0( u32(0), u32(0), 0.0f, vec4<f32>(0.0f) );
    var polygon_0 : array<Corner_0, i32(4)>;
    polygon_0[i32(0)] = _S629;
    polygon_0[i32(1)] = _S629;
    polygon_0[i32(2)] = _S629;
    polygon_0[i32(3)] = _S629;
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
        var _S630 : u32 = k_12 + u32(1);
        var _S631 : u32 = _S630 % u32(3);
        var _S632 : u32 = k_12;
        var _S633 : f32 = _S628[k_12].w - _S628[k_12].z;
        var _S634 : f32 = _S628[_S631].w - _S628[_S631].z;
        var _S635 : bool = (_S633 >= 0.0f);
        var count_2 : u32;
        if(_S635)
        {
            var _S636 : u32 = ids_2[k_12];
            polygon_0[count_1] = Corner_x24init_0(_S636, _S636, 0.0f, _S628[_S632]);
            count_2 = count_1 + u32(1);
        }
        else
        {
            count_2 = count_1;
        }
        if(_S635 != (_S634 >= 0.0f))
        {
            var _S637 : f32 = _S633 / (_S633 - _S634);
            polygon_0[count_2] = Corner_x24init_0(ids_2[k_12], ids_2[_S631], _S637, _S628[_S632] + product_0(_S628[_S631] - _S628[_S632], _S637));
            count_1 = count_2 + u32(1);
        }
        else
        {
            count_1 = count_2;
        }
        k_12 = _S630;
    }
    var _S638 : u32 = i_17 / u32(3) % u32(2);
    if((count_1 < (u32(3) + _S638)))
    {
        (*t_7).clip_11 = vec4<f32>(2.0f, 2.0f, 2.0f, 1.0f);
        return;
    }
    var _S639 : u32 = u32(1) + _S638;
    var _S640 : u32 = u32(2) + _S638;
    var corners_3 : array<Corner_0, i32(3)> = array<Corner_0, i32(3)>( polygon_0[i32(0)], polygon_0[_S639], polygon_0[_S640] );
    (*t_7).clip_11 = coveragePosition_0(corners_3[i_17 % u32(3)].clip_13);
    (*t_7).ids_0 = vec3<u32>(polygon_0[i32(0)].a_9, polygon_0[_S639].a_9, polygon_0[_S640].a_9);
    (*t_7).ends_0 = vec3<u32>(polygon_0[i32(0)].b_7, polygon_0[_S639].b_7, polygon_0[_S640].b_7);
    (*t_7).weights_11 = vec3<f32>(polygon_0[i32(0)].t_5, polygon_0[_S639].t_5, polygon_0[_S640].t_5);
    (*t_7).screen0_0 = captureScreen_0(polygon_0[i32(0)].clip_13);
    (*t_7).screen1_0 = captureScreen_0(polygon_0[_S639].clip_13);
    (*t_7).screen2_0 = captureScreen_0(polygon_0[_S640].clip_13);
    return;
}

@vertex
fn vsCapture(@builtin(vertex_index) i_18 : u32, @builtin(instance_index) instance_1 : u32) -> Triangle_0
{
    var _S641 : vec4<f32> = vec4<f32>(0.0f);
    var _S642 : vec3<u32> = vec3<u32>(u32(0));
    var t_8 : Triangle_0 = Triangle_x24init_0(_S641, _S642, u32(0), _S642, vec3<f32>(0.0f), _S641, _S641, _S641);
    t_8.sampleIndex_0 = instance_1;
    var _S643 : u32 = i_18 / u32(6) * u32(3);
    var _S644 : u32 = _S643 + u32(1);
    var _S645 : u32 = _S643 + u32(2);
    var ids_3 : vec3<u32> = vec3<u32>(_S643, _S644, _S645);
    var ids_4 : vec3<u32>;
    if((I_0.indexed_0) != u32(0))
    {
        ids_4 = vec3<u32>(indices_0[_S643], indices_0[_S644], indices_0[_S645]);
    }
    else
    {
        ids_4 = ids_3;
    }
    clipTriangle_0(ids_4, i_18, &(t_8));
    return t_8;
}

override cornerSide : f32 = 1.0f;

@vertex
fn vsCorner(@builtin(vertex_index) i_19 : u32, @builtin(instance_index) instance_2 : u32) -> VOut_0
{
    var o_5 : VOut_0 = captureVertex_0(i_19 / u32(6));
    var _S646 : vec2<f32> = o_5.clip_1.xy + (corner_0(corners_0[i_19 % u32(6)]) - vec2<f32>(0.5f)) * vec2<f32>(2.0f) * vec2<f32>(cornerSide) / F_0.viewport_0 * vec2<f32>(o_5.clip_1.w);
    o_5.clip_1.x = _S646.x;
    o_5.clip_1.y = _S646.y;
    return o_5;
}

fn edgeVertex_0( i_20 : u32,  j_3 : u32,  t_9 : f32) -> VOut_0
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
        var _S647 : f32 = vertexValue_0(i_20, k_13);
        d_6[k_13] = _S647 + (vertexValue_0(j_3, k_13) - _S647) * t_9;
        k_13 = k_13 + u32(1);
    }
    return unpackVertex_0(d_6);
}

fn edge_0( a_11 : vec2<f32>,  b_9 : vec2<f32>,  p_9 : vec2<f32>) -> f32
{
    var _S648 : f32 = a_11.x;
    var _S649 : f32 = a_11.y;
    return (b_9.x - _S648) * (p_9.y - _S649) - (b_9.y - _S649) * (p_9.x - _S648);
}

fn edges_0( a_12 : vec2<f32>,  b_10 : vec2<f32>,  c_21 : vec2<f32>,  p_10 : vec2<f32>) -> vec3<f32>
{
    return vec3<f32>(edge_0(b_10, c_21, p_10), edge_0(c_21, a_12, p_10), edge_0(a_12, b_10, p_10));
}

override msaa : bool = false;

struct Fragment_0
{
    @location(0) color_12 : vec4<f32>,
    @builtin(frag_depth) depth_0 : f32,
};

fn Fragment_x24init_0( color_13 : vec4<f32>,  depth_1 : f32) -> Fragment_0
{
    var _S650 : Fragment_0;
    _S650.color_12 = color_13;
    _S650.depth_0 = depth_1;
    return _S650;
}

fn capture_0( t_10 : Triangle_0,  front_8 : bool) -> Fragment_0
{
    var _S651 : VOut_0 = edgeVertex_0(t_10.ids_0.x, t_10.ends_0.x, t_10.weights_11.x);
    var _S652 : VOut_0 = edgeVertex_0(t_10.ids_0.y, t_10.ends_0.y, t_10.weights_11.y);
    var _S653 : VOut_0 = edgeVertex_0(t_10.ids_0.z, t_10.ends_0.z, t_10.weights_11.z);
    var _S654 : vec2<f32> = t_10.screen0_0.xy;
    var _S655 : vec2<f32> = t_10.screen1_0.xy;
    var _S656 : vec2<f32> = t_10.screen2_0.xy;
    var _S657 : f32 = edge_0(_S654, _S655, _S656);
    if(((abs(_S657)) < 9.99999971718068537e-10f))
    {
        discard;
    }
    var _S658 : vec2<f32> = floor(t_10.clip_11.xy) + vec2<f32>(0.5f);
    var _S659 : vec2<f32> = vec2<f32>(_S658.x, f32(I_0.framebufferHeight_0) - _S658.y);
    var _S660 : vec3<f32> = vec3<f32>((1.0f / _S657));
    var _S661 : vec3<f32> = edges_0(_S654, _S655, _S656, _S659) * _S660 * vec3<f32>(t_10.screen0_0.w, t_10.screen1_0.w, t_10.screen2_0.w);
    var _S662 : f32 = _S661.x;
    var _S663 : f32 = _S661.y;
    var _S664 : f32 = _S661.z;
    var _S665 : f32 = _S662 + _S663 + _S664;
    var _S666 : f32 = select(0.0f, 1.0f / _S665, ((abs(_S665)) > 9.999999960041972e-13f));
    var _S667 : vec4<f32> = vec4<f32>(0.0f);
    var _S668 : vec3<f32> = vec3<f32>(0.0f);
    var v_9 : VOut_0 = VOut_x24init_0(_S667, _S668, _S668, _S667, _S668, 0.0f, _S667, _S667, _S668, _S668, _S668, _S668, _S668, _S668, _S667);
    v_9.clip_1 = vec4<f32>(_S658, t_10.clip_11.zw);
    var _S669 : vec3<f32> = vec3<f32>(_S662);
    var _S670 : vec3<f32> = vec3<f32>(_S663);
    var _S671 : vec3<f32> = vec3<f32>(_S664);
    var _S672 : vec3<f32> = vec3<f32>(_S666);
    v_9.posEye_0 = (_S651.posEye_0 * _S669 + _S652.posEye_0 * _S670 + _S653.posEye_0 * _S671) * _S672;
    v_9.normalEye_0 = (_S651.normalEye_0 * _S669 + _S652.normalEye_0 * _S670 + _S653.normalEye_0 * _S671) * _S672;
    var _S673 : vec4<f32> = vec4<f32>(_S662);
    var _S674 : vec4<f32> = vec4<f32>(_S663);
    var _S675 : vec4<f32> = vec4<f32>(_S664);
    var _S676 : vec4<f32> = vec4<f32>(_S666);
    v_9.color_2 = (_S651.color_2 * _S673 + _S652.color_2 * _S674 + _S653.color_2 * _S675) * _S676;
    v_9.posWorld_0 = (_S651.posWorld_0 * _S669 + _S652.posWorld_0 * _S670 + _S653.posWorld_0 * _S671) * _S672;
    v_9.fogDepth_0 = (_S651.fogDepth_0 * _S662 + _S652.fogDepth_0 * _S663 + _S653.fogDepth_0 * _S664) * _S666;
    v_9.uv01_0 = (_S651.uv01_0 * _S673 + _S652.uv01_0 * _S674 + _S653.uv01_0 * _S675) * _S676;
    v_9.uv23_0 = (_S651.uv23_0 * _S673 + _S652.uv23_0 * _S674 + _S653.uv23_0 * _S675) * _S676;
    v_9.posLocal_0 = (_S651.posLocal_0 * _S669 + _S652.posLocal_0 * _S670 + _S653.posLocal_0 * _S671) * _S672;
    v_9.normalLocal_0 = (_S651.normalLocal_0 * _S669 + _S652.normalLocal_0 * _S670 + _S653.normalLocal_0 * _S671) * _S672;
    v_9.tc3a_0 = (_S651.tc3a_0 * _S669 + _S652.tc3a_0 * _S670 + _S653.tc3a_0 * _S671) * _S672;
    v_9.tc3b_0 = (_S651.tc3b_0 * _S669 + _S652.tc3b_0 * _S670 + _S653.tc3b_0 * _S671) * _S672;
    v_9.tc3c_0 = (_S651.tc3c_0 * _S669 + _S652.tc3c_0 * _S670 + _S653.tc3c_0 * _S671) * _S672;
    v_9.tc3d_0 = (_S651.tc3d_0 * _S669 + _S652.tc3d_0 * _S670 + _S653.tc3d_0 * _S671) * _S672;
    v_9.weights_0 = (_S651.weights_0 * _S673 + _S652.weights_0 * _S674 + _S653.weights_0 * _S675) * _S676;
    var _S677 : vec3<f32> = edges_0(_S654, _S655, _S656, _S659 + select(vec2<f32>(0.0f), offsets_0[t_10.sampleIndex_0], msaa)) * _S660;
    var _S678 : f32 = t_10.screen0_0.z;
    var _S679 : f32 = _S678 + _S677.y * (t_10.screen1_0.z - _S678) + _S677.z * (t_10.screen2_0.z - _S678);
    var o_6 : Fragment_0 = Fragment_x24init_0(_S667, 0.0f);
    var _S680 : vec4<f32> = triangleColor_0(v_9, front_8);
    o_6.color_12 = primColor_0(_S680);
    o_6.depth_0 = _S679;
    return o_6;
}

struct pixelInput_6
{
    @interpolate(flat) @location(0) ids_5 : vec3<u32>,
    @interpolate(flat) @location(1) sampleIndex_2 : u32,
    @interpolate(flat) @location(2) ends_2 : vec3<u32>,
    @interpolate(flat) @location(3) weights_13 : vec3<f32>,
    @interpolate(flat) @location(4) screen0_2 : vec4<f32>,
    @interpolate(flat) @location(5) screen1_2 : vec4<f32>,
    @interpolate(flat) @location(6) screen2_2 : vec4<f32>,
};

@fragment
fn fsCapture( _S681 : pixelInput_6, @builtin(front_facing) front_9 : bool, @builtin(sample_index) sampleIndex_3 : u32, @builtin(position) clip_15 : vec4<f32>) -> Fragment_0
{
    var _S682 : Triangle_0 = Triangle_0( clip_15, _S681.ids_5, _S681.sampleIndex_2, _S681.ends_2, _S681.weights_13, _S681.screen0_2, _S681.screen1_2, _S681.screen2_2 );
    var _S683 : Fragment_0 = capture_0(_S682, front_9);
    var _S684 : bool;
    if(msaa)
    {
        _S684 = sampleIndex_3 != (_S681.sampleIndex_2);
    }
    else
    {
        _S684 = false;
    }
    if(_S684)
    {
        discard;
    }
    return _S683;
}

